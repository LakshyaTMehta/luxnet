// Luanti
// SPDX-License-Identifier: LGPL-2.1-or-later

#include "audio_stream.h"
#include "exceptions.h"
#include "util/serialize.h"
#include <cmath>

void AudioStreamPacket::serialize(std::ostream &os) const
{
	writeU32(os, id);
	writeU8(os, reset ? 1 : 0);
	writeU8(os, codec);
	writeV3F32(os, pos);
	writeF32(os, gain);
	writeU16(os, packets.size());
	for (const std::string &p : packets)
		os << serializeString32(p);
}

void AudioStreamPacket::deSerialize(std::istream &is)
{
	id = readU32(is);
	reset = readU8(is) != 0;
	u8 c = readU8(is);
	if (c != AUDIO_STREAM_CODEC_VORBIS)
		throw SerializationError("unknown audio stream codec");
	codec = (AudioStreamCodec)c;
	pos = readV3F32(is);
	gain = readF32(is);
	if (!std::isfinite(pos.X) || !std::isfinite(pos.Y) ||
			!std::isfinite(pos.Z) || !std::isfinite(gain) || gain < 0.0f)
		throw SerializationError("invalid audio stream position or gain");

	u16 n = readU16(is);
	if (n > AUDIO_STREAM_MAX_PACKETS)
		throw SerializationError("too many audio stream packets");
	if (reset && n < 3)
		throw SerializationError("audio stream reset without headers");

	size_t total = 0;
	packets.clear();
	packets.reserve(n);
	for (u16 i = 0; i < n; i++) {
		packets.push_back(deSerializeString32(is));
		total += packets.back().size();
		if (total > AUDIO_STREAM_MAX_BYTES)
			throw SerializationError("audio stream packet too large");
	}
}
