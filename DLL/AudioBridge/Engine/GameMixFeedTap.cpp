#include "stdafx.h"
#include "GameMixFeedTap.hpp"
#include "AsioProxy/GameMixFeedWriter.hpp"
#include <atomic>
#include <mutex>

namespace Audio::GameMixFeedTap
{
	namespace
	{
		GameMixFeed::Writer g_writer;
		std::atomic<bool> g_open{ false };
		std::mutex g_openMutex;
	}

	void Open()
	{
		std::lock_guard<std::mutex> guard(g_openMutex);
		if (g_open.load()) return;
		if (GetModuleHandleW(L"RocksmithAudioBridgeAsio.dll"))
		{
			LOG_INFO("(GAME MIX FEED) the bridge's ASIO driver is loaded and feeds OBS itself" << std::endl);
			return;
		}
		if (!g_writer.Open()) { LOG_ERROR("(GAME MIX FEED) could not open the shared block (" << GetLastError() << ")" << std::endl); return; }
		g_open.store(true);
		LOG_INFO("(GAME MIX FEED) open on the Cable output engine" << std::endl);
	}

	void Write(const float* stereo, uint32_t frames) noexcept
	{
		if (!g_open.load(std::memory_order_acquire) || !g_writer.Wanted()) return;
		g_writer.Write(stereo, static_cast<long>(frames), 48000);
	}
}
