#pragma once

// Writer side of the game mix feed (GameMixFeed.hpp), inside Rocksmith's copy of the proxy driver.
// Open/Close run on control threads (start/stop); Write runs on the audio thread once per buffer and never
// allocates, locks or waits.

#include "GameMixFeed.hpp"
#include <atomic>

namespace GameMixFeed
{
	class Writer
	{
	public:
		~Writer() { Close(); }

		// Create (or reopen, when OBS made it first) the shared block. Safe to call again.
		bool Open();
		void Close();

		// True when a reader is polling: the caller converts the block only then.
		bool Wanted() const noexcept { return ReaderActive(m_shared.load(std::memory_order_acquire)); }
		// One block of interleaved float stereo.
		void Write(const float* stereo, long frames, long sampleRate) noexcept;

	private:
		std::atomic<Shared*> m_shared{ nullptr };
		HANDLE m_mapping = nullptr;
	};
}
