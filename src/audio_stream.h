// Luanti
// SPDX-License-Identifier: LGPL-2.1-or-later

#pragma once

#include "irrlichttypes.h"
#include "irr_v3d.h"
#include <iostream>
#include <string>
#include <vector>

/*
	Audio streams: sound that a mod produces at runtime (e.g. a virtual
	machine's sound card) and that clients play at a position in the world.

	The server encodes the PCM a mod pushes and sends the encoded packets
	to the players the mod names. A player who was not listening yet first
	gets the codec headers (the packet has `reset` set), so players can
	start listening mid-stream.
*/

// First network protocol version that supports audio streams
constexpr u16 AUDIO_STREAM_MIN_PROTOCOL_VERSION = 56;

constexpr u32 AUDIO_STREAM_MIN_RATE = 8000;
constexpr u32 AUDIO_STREAM_MAX_RATE = 48000;
// Limits per network packet, checked when reading
constexpr u16 AUDIO_STREAM_MAX_PACKETS = 1024;
constexpr u32 AUDIO_STREAM_MAX_BYTES = 1 << 20;

enum AudioStreamCodec : u8
{
	// Raw Vorbis packets (no Ogg framing), mono
	AUDIO_STREAM_CODEC_VORBIS = 1,
};

struct AudioStreamPacket
{
	u32 id = 0;
	// The packets start with the codec headers: start a new decoder
	bool reset = false;
	AudioStreamCodec codec = AUDIO_STREAM_CODEC_VORBIS;
	// In nodes
	v3f pos;
	f32 gain = 1.0f;
	std::vector<std::string> packets;

	/// Writes the TOCLIENT_AUDIO_STREAM body
	void serialize(std::ostream &os) const;

	/// Reads a TOCLIENT_AUDIO_STREAM body
	/// @throws SerializationError if the data is malformed
	void deSerialize(std::istream &is);
};
