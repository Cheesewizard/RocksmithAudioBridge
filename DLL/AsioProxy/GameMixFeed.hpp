#pragma once

// Game mix feed: hands Rocksmith's final output mix to another process (the OBS plugin, ObsPlugin/) through a
// block of shared memory, so a stream or recording hears the game on an ASIO setup, where OBS's own capture
// hears nothing (the audio never passes through Windows audio).
//
// One writer at a time, inside Rocksmith (GameMixFeedWriter.hpp), always after the output limiter:
//   - ASIO mode (RS_ASIO on): the bridge's proxy driver, from TapOutput (AsioProxyDriver.cpp);
//   - Cable mode (RS_ASIO off, the driver is not loaded): the mod's Cable output engine
//     (DLL/AudioBridge/Engine/GameMixFeedTap.cpp), which stays closed whenever the driver is loaded.
// In multiplayer the game has already mixed both players and the backing track into the output.
//
// The layout is one ring of interleaved float stereo plus a small header. It uses fixed-width types only and is
// identical in the 32-bit game build and the 64-bit OBS plugin.
//   - The writer copies each block into the ring, then publishes the new total in writeFrames
//     (InterlockedExchange, a full barrier, so the samples are visible before the count).
//   - The reader keeps its own read position, copies what is new, then re-reads writeFrames: if the writer has
//     lapped it meanwhile (more than the ring behind), the copy is discarded and it resyncs to the newest audio.
//   - The writer only copies while a reader has polled in the last kReaderTimeoutMs, so with OBS closed the
//     feed costs one tick-count compare per block.
//   - streamEpoch is bumped every time the writer (re)opens the block (game start, buffers re-created), and the
//     reader resyncs on it.
// Counters are 32-bit and wrap (about 24 hours of audio at 48 kHz); only differences are compared.

#include <Windows.h>
#include <cstdint>

namespace GameMixFeed
{
	constexpr wchar_t kMappingName[] = L"Local\\RocksmithAudioBridge.GameMix.v1";
	constexpr LONG kMagic = 0x584D4D47;     // "GMMX"
	constexpr LONG kVersion = 1;
	constexpr LONG kChannels = 2;
	constexpr LONG kRingFrames = 32768;     // power of two; 0.68 s at 48 kHz
	constexpr DWORD kReaderTimeoutMs = 3000;
	// Any process of this user may open it, so an elevated game and a normal OBS (or the other way round) still
	// meet; the low-integrity label lets either side create it. Same descriptor as the amp link (AmpLink.hpp).
	constexpr wchar_t kSecurityDescriptor[] = L"D:(A;;GA;;;AU)(A;;GA;;;SY)S:(ML;;NW;;;LW)";

#pragma pack(push, 8)
	struct Shared
	{
		LONG magic;
		LONG version;
		LONG size;                    // sizeof(Shared), a layout check between builds

		// Written by the writer (the game).
		volatile LONG writerPid;      // 0 = no game attached
		volatile LONG sampleRate;     // of the samples in the ring; 48000 in practice
		volatile LONG writeFrames;    // total frames written, published after the samples
		volatile LONG streamEpoch;    // bumped on every writer open

		// Written by the reader (OBS).
		volatile LONG readerPid;
		volatile LONG readerTick;     // GetTickCount() of the reader's last poll

		LONG reserved[7];
		float samples[kRingFrames * kChannels];   // interleaved L R
	};
#pragma pack(pop)

	inline bool ReaderActive(const Shared* shared) noexcept
	{
		if (!shared || shared->readerPid == 0) return false;
		return static_cast<DWORD>(GetTickCount()) - static_cast<DWORD>(shared->readerTick) < kReaderTimeoutMs;
	}
}
