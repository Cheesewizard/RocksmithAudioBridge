#include "GameMixFeedWriter.hpp"
#include <sddl.h>
#include <algorithm>
#include <cstring>

namespace GameMixFeed
{
	bool Writer::Open()
	{
		if (m_shared.load(std::memory_order_acquire)) return true;
		SECURITY_ATTRIBUTES sa{ sizeof(sa), nullptr, FALSE };
		PSECURITY_DESCRIPTOR sd = nullptr;
		if (ConvertStringSecurityDescriptorToSecurityDescriptorW(kSecurityDescriptor, SDDL_REVISION_1, &sd, nullptr))
			sa.lpSecurityDescriptor = sd;
		m_mapping = CreateFileMappingW(INVALID_HANDLE_VALUE, sd ? &sa : nullptr, PAGE_READWRITE, 0, sizeof(Shared), kMappingName);
		if (sd) LocalFree(sd);
		if (!m_mapping) return false;
		auto* shared = static_cast<Shared*>(MapViewOfFile(m_mapping, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(Shared)));
		if (!shared) { CloseHandle(m_mapping); m_mapping = nullptr; return false; }
		// A block OBS created first is zero-filled; one left by an earlier game run keeps its counters, and the
		// epoch bump below tells the reader to resync either way.
		if (shared->magic != kMagic || shared->size != static_cast<LONG>(sizeof(Shared)))
		{
			shared->version = kVersion;
			shared->size = static_cast<LONG>(sizeof(Shared));
			shared->magic = kMagic;
		}
		InterlockedExchange(&shared->sampleRate, 48000);
		InterlockedIncrement(&shared->streamEpoch);
		InterlockedExchange(&shared->writerPid, static_cast<LONG>(GetCurrentProcessId()));
		m_shared.store(shared, std::memory_order_release);
		return true;
	}

	void Writer::Close()
	{
		Shared* shared = m_shared.exchange(nullptr, std::memory_order_acq_rel);
		if (shared)
		{
			InterlockedExchange(&shared->writerPid, 0);
			UnmapViewOfFile(shared);
		}
		if (m_mapping) { CloseHandle(m_mapping); m_mapping = nullptr; }
	}

	void Writer::Write(const float* stereo, long frames, long sampleRate) noexcept
	{
		Shared* shared = m_shared.load(std::memory_order_acquire);
		if (!shared || !stereo || frames <= 0) return;
		if (frames > kRingFrames) { stereo += static_cast<size_t>(frames - kRingFrames) * kChannels; frames = kRingFrames; }
		if (shared->sampleRate != sampleRate) InterlockedExchange(&shared->sampleRate, sampleRate);
		const uint32_t start = static_cast<uint32_t>(shared->writeFrames);
		const uint32_t mask = static_cast<uint32_t>(kRingFrames - 1);
		const uint32_t first = start & mask;
		const uint32_t head = (std::min)(static_cast<uint32_t>(frames), static_cast<uint32_t>(kRingFrames) - first);
		memcpy(&shared->samples[first * kChannels], stereo, head * kChannels * sizeof(float));
		if (head < static_cast<uint32_t>(frames))
			memcpy(&shared->samples[0], stereo + head * kChannels, (frames - head) * kChannels * sizeof(float));
		InterlockedExchange(&shared->writeFrames, static_cast<LONG>(start + static_cast<uint32_t>(frames)));
	}
}
