// Rocksmith Audio Bridge OBS plugin: one audio source, "Rocksmith Game Mix", that plays the game's final output
// mix as the bridge hands it over in shared memory (DLL/AsioProxy/GameMixFeed.hpp).
//
// Why: on an ASIO setup the game's audio never passes through Windows audio, so OBS's Application Audio Capture
// and desktop audio hear nothing. The bridge's proxy driver already sees the post-mix output in both ASIO and
// Real Tone Cable mode; this source reads it.
//
// Each source runs one reader thread. Every few milliseconds it marks itself alive in the shared block (the
// game only copies audio while a reader is alive), copies whatever is new and hands it to OBS. With no game
// running the source is silent and keeps waiting; a game restart is picked up through the block's streamEpoch.
//
// Licence: this file is MIT like the rest of Rocksmith Audio Bridge. The plugin binary links libobs, which is
// GPL v2 or later, so the built plugin as a whole is distributed under the GPL v2 or later.

#include <obs-module.h>
#include <util/platform.h>
#include <util/util_uint64.h>

#include "../DLL/AsioProxy/GameMixFeed.hpp"

#include <sddl.h>
#include <algorithm>
#include <atomic>
#include <thread>
#include <vector>

OBS_DECLARE_MODULE()

namespace
{
	constexpr const char* kSourceId = "rocksmith_audio_bridge_game_mix";
	constexpr uint32_t kChunkFrames = 4096;      // largest block handed to OBS in one call
	constexpr uint32_t kResyncLag = GameMixFeed::kRingFrames / 2;   // further behind than this: jump to the newest audio
	constexpr DWORD kPollMs = 5;
	// The writer fills a block's slots before it publishes the block, so slots up to one block (8192 frames at
	// most, the largest ASIO buffer) past the published count may already hold newer audio.
	constexpr uint32_t kWriterBlockMargin = 8192;

	class Reader
	{
	public:
		explicit Reader(obs_source_t* source) : m_source(source), m_thread([this] { Run(); }) {}
		~Reader()
		{
			m_stop.store(true);
			if (m_thread.joinable()) m_thread.join();
		}

	private:
		bool OpenShared()
		{
			SECURITY_ATTRIBUTES sa{ sizeof(sa), nullptr, FALSE };
			PSECURITY_DESCRIPTOR sd = nullptr;
			if (ConvertStringSecurityDescriptorToSecurityDescriptorW(GameMixFeed::kSecurityDescriptor, SDDL_REVISION_1, &sd, nullptr))
				sa.lpSecurityDescriptor = sd;
			// Create rather than open, so OBS started before the game is already registered as a reader when the
			// game arrives. The writer fills in the header when it opens the block.
			m_mapping = CreateFileMappingW(INVALID_HANDLE_VALUE, sd ? &sa : nullptr, PAGE_READWRITE, 0, sizeof(GameMixFeed::Shared), GameMixFeed::kMappingName);
			if (sd) LocalFree(sd);
			if (!m_mapping) return false;
			m_shared = static_cast<GameMixFeed::Shared*>(MapViewOfFile(m_mapping, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(GameMixFeed::Shared)));
			if (!m_shared) { CloseHandle(m_mapping); m_mapping = nullptr; return false; }
			return true;
		}

		void CloseShared()
		{
			if (m_shared) { UnmapViewOfFile(m_shared); m_shared = nullptr; }
			if (m_mapping) { CloseHandle(m_mapping); m_mapping = nullptr; }
		}

		void Run()
		{
			HANDLE timer = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
			if (!timer) timer = CreateWaitableTimerW(nullptr, FALSE, nullptr);
			if (timer)
			{
				LARGE_INTEGER due{};
				due.QuadPart = -static_cast<LONGLONG>(kPollMs) * 10000;
				SetWaitableTimer(timer, &due, kPollMs, nullptr, nullptr, FALSE);
			}
			std::vector<float> chunk(static_cast<size_t>(kChunkFrames) * GameMixFeed::kChannels);
			DWORD lastOpenTry = 0;
			bool openLogged = false;
			while (!m_stop.load())
			{
				if (timer) WaitForSingleObject(timer, 100); else Sleep(kPollMs);
				if (!m_shared)
				{
					const DWORD now = GetTickCount();
					if (lastOpenTry && now - lastOpenTry < 1000) continue;
					lastOpenTry = now;
					if (!OpenShared())
					{
						if (!openLogged) blog(LOG_WARNING, "[Rocksmith Audio Bridge] could not open the game mix feed (error %lu)", GetLastError());
						openLogged = true;
						continue;
					}
					m_synced = false;
				}
				InterlockedExchange(&m_shared->readerPid, static_cast<LONG>(GetCurrentProcessId()));
				InterlockedExchange(&m_shared->readerTick, static_cast<LONG>(GetTickCount()));
				if (m_shared->magic != GameMixFeed::kMagic || m_shared->size != static_cast<LONG>(sizeof(GameMixFeed::Shared))) continue;   // no game yet
				Pump(chunk);
			}
			if (timer) CloseHandle(timer);
			CloseShared();
		}

		void Pump(std::vector<float>& chunk)
		{
			GameMixFeed::Shared* shared = m_shared;
			const LONG epoch = shared->streamEpoch;
			const uint32_t written = static_cast<uint32_t>(InterlockedCompareExchange(&shared->writeFrames, 0, 0));
			if (!m_synced || epoch != m_epoch)
			{
				m_epoch = epoch;
				m_readPos = written;
				m_synced = true;
				if (shared->writerPid) blog(LOG_INFO, "[Rocksmith Audio Bridge] game mix feed connected (game pid %ld, %ld Hz)", shared->writerPid, shared->sampleRate);
				return;
			}
			uint32_t available = written - m_readPos;
			if (available == 0) return;
			if (available > kResyncLag)
			{
				// OBS stalled, or the counter jumped: skip to the newest audio rather than play a stale backlog.
				m_readPos = written;
				return;
			}
			const uint32_t rate = shared->sampleRate > 0 ? static_cast<uint32_t>(shared->sampleRate) : 48000u;
			// The newest frame was produced about now; stamp the first frame of this batch that far back.
			uint64_t timestamp = os_gettime_ns() - util_mul_div64(available, 1000000000ULL, rate);
			const uint32_t mask = static_cast<uint32_t>(GameMixFeed::kRingFrames - 1);
			while (available > 0)
			{
				const uint32_t frames = (std::min)(available, kChunkFrames);
				for (uint32_t f = 0; f < frames; ++f)
				{
					const uint32_t slot = ((m_readPos + f) & mask) * GameMixFeed::kChannels;
					chunk[static_cast<size_t>(f) * 2] = shared->samples[slot];
					chunk[static_cast<size_t>(f) * 2 + 1] = shared->samples[slot + 1];
				}
				// The writer may have lapped this part of the ring while it was copied: drop it and resync.
				const uint32_t now = static_cast<uint32_t>(InterlockedCompareExchange(&shared->writeFrames, 0, 0));
				if (now - m_readPos > static_cast<uint32_t>(GameMixFeed::kRingFrames) - kWriterBlockMargin) { m_readPos = now; return; }

				obs_source_audio audio{};
				audio.data[0] = reinterpret_cast<const uint8_t*>(chunk.data());
				audio.frames = frames;
				audio.speakers = SPEAKERS_STEREO;
				audio.format = AUDIO_FORMAT_FLOAT;
				audio.samples_per_sec = rate;
				audio.timestamp = timestamp;
				obs_source_output_audio(m_source, &audio);

				timestamp += util_mul_div64(frames, 1000000000ULL, rate);
				m_readPos += frames;
				available -= frames;
			}
		}

		obs_source_t* m_source;
		std::atomic<bool> m_stop{ false };
		HANDLE m_mapping = nullptr;
		GameMixFeed::Shared* m_shared = nullptr;
		bool m_synced = false;
		LONG m_epoch = 0;
		uint32_t m_readPos = 0;
		std::thread m_thread;   // last: starts after every other member is initialised
	};

	const char* GetName(void*) { return "Rocksmith Game Mix"; }
	void* Create(obs_data_t*, obs_source_t* source) { return new Reader(source); }
	void Destroy(void* data) { delete static_cast<Reader*>(data); }
}

MODULE_EXPORT const char* obs_module_description(void)
{
	return "Rocksmith 2014 game audio from Rocksmith Audio Bridge, for ASIO and Real Tone Cable setups.";
}

bool obs_module_load(void)
{
	obs_source_info info{};
	info.id = kSourceId;
	info.type = OBS_SOURCE_TYPE_INPUT;
	info.output_flags = OBS_SOURCE_AUDIO | OBS_SOURCE_DO_NOT_DUPLICATE;
	info.get_name = GetName;
	info.create = Create;
	info.destroy = Destroy;
	info.icon_type = OBS_ICON_TYPE_AUDIO_OUTPUT;
	obs_register_source(&info);
	blog(LOG_INFO, "[Rocksmith Audio Bridge] OBS plugin loaded");
	return true;
}
