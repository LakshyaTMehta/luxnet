// Luanti
// SPDX-License-Identifier: LGPL-2.1-or-later

#pragma once

#include "irrlichttypes.h"
#include <memory>
#include <string>
#include <string_view>
#include <vector>

/*
 * Encodes a mono audio stream into raw Vorbis packets (see audio_stream.h).
 * Only available if the engine was built with libvorbisenc
 * (USE_AUDIO_STREAMS); otherwise create() always fails.
 */
class AudioStreamEncoder
{
public:
	virtual ~AudioStreamEncoder() = default;

	/* Returns nullptr if audio streams are not available or the
	 * parameters are rejected. quality is Vorbis VBR quality, -0.1..1 */
	static std::unique_ptr<AudioStreamEncoder> create(u32 rate, f32 quality);

	/* The three Vorbis header packets, for listeners who join */
	virtual const std::vector<std::string> &headers() const = 0;

	/* Encodes 16-bit little-endian mono PCM (an odd trailing byte is
	 * ignored) and appends the packets that are complete. The encoder
	 * keeps up to a block (~40 ms) back until more samples come. */
	virtual void encode(std::string_view pcm, std::vector<std::string> &out) = 0;
};
