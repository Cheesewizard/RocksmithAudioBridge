#pragma once

#include <cstdint>

// The game mix feed for the OBS plugin (DLL/AsioProxy/GameMixFeed.hpp) on the Cable output engine.
//
// With RS_ASIO and the bridge's proxy driver, the driver writes the feed itself (AsioProxyDriver.cpp,
// FeedGameMix). In Cable mode RS_ASIO is off and the game plays through the mod's own output engine
// (OutputBackend.hpp), so that engine writes it instead: 48 kHz float stereo, after the Tone designer's return and
// after the output limiter / loudness match (as the ASIO driver's tap is), before the device volume, on an ASIO
// interface and on Windows outputs alike. Exception: on an exclusive device with other programs' sound mixed in, it
// takes the game before that mix (and so before the limiter), so a stream never carries those programs twice.
// When the proxy driver is loaded in the game this tap stays closed, so two writers never interleave.
namespace Audio::GameMixFeedTap
{
	// Control thread (the output engine's launch). Idempotent.
	void Open();
	// Audio thread. Copies only while an OBS source is reading.
	void Write(const float* stereo, uint32_t frames) noexcept;
}
