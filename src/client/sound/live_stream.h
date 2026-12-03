// Luanti
// SPDX-License-Identifier: LGPL-2.1-or-later

#pragma once

#include "al_helpers.h"
#include "audio_stream.h"
#include <vorbis/codec.h>
#include <vector>

namespace sound {

/*
 * Plays an audio stream from the server (see audio_stream.h) at a position:
 * decodes its Vorbis packets and queues the samples on an OpenAL source in
 * small buffers. Lives in the sound thread.
 *
 * Jitter buffer: playback starts once START_SECONDS are queued, so packets
 * arriving a little late do not cut the sound. Packets come in bursts when
 * the client's main thread stalls (e.g. while the map loads), so each time
 * the queue runs dry the start threshold doubles (up to MAX_START_SECONDS),
 * and after STABLE_SECONDS of smooth play it shrinks again. If more than
 * twice the threshold (at least MAX_SECONDS) piles up, the oldest samples
 * are dropped, so the delay comes back down.
 */
class LiveAudioStream final
{
public:
	static constexpr f32 CHUNK_SECONDS = 0.02f;
	static constexpr f32 START_SECONDS = 0.06f;
	static constexpr f32 MAX_START_SECONDS = 0.5f;
	static constexpr f32 STABLE_SECONDS = 5.0f;
	static constexpr f32 MAX_SECONDS = 0.3f;
	static constexpr int MAX_BUFFERS = 32;

	LiveAudioStream(u32 id, ALuint source_id);
	~LiveAudioStream();

	DISABLE_CLASS_COPY(LiveAudioStream)

	/* Takes a packet from the server; a reset packet starts a new decoder */
	void feed(AudioStreamPacket &&packet);

	/* Moves decoded samples into OpenAL; call often (sound thread step) */
	void step();

	void pause() noexcept;
	void resume() noexcept;

	/* Samples decoded so far, for tests and debugging */
	u64 decodedSamples() const { return m_decoded_samples; }
	u32 underruns() const { return m_underruns; }

private:
	void resetDecoder();
	bool startDecoder(const std::vector<std::string> &packets);
	void decode(const std::string &data);
	size_t queuedBuffers() noexcept;
	void unqueueProcessed() noexcept;

	u32 m_id;
	ALuint m_source_id;
	std::vector<ALuint> m_free_buffers;
	// Every buffer made, to delete them all in the end
	std::vector<ALuint> m_all_buffers;
	std::vector<s16> m_pending;
	bool m_paused = false;
	bool m_was_playing = false;
	f32 m_start_seconds = START_SECONDS;
	u64 m_stable_since_ms = 0;
	u32 m_underruns = 0;
	u64 m_decoded_samples = 0;

	bool m_decoding = false;
	long m_packetno = 0;
	vorbis_info m_info;
	vorbis_comment m_comment;
	vorbis_dsp_state m_dsp;
	vorbis_block m_block;
};

} // namespace sound
