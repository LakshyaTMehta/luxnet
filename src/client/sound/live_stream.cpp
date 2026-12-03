// Luanti
// SPDX-License-Identifier: LGPL-2.1-or-later

#include "live_stream.h"
#include "log.h"
#include "porting.h"
#include <algorithm>
#include <cmath>

namespace sound {

LiveAudioStream::LiveAudioStream(u32 id, ALuint source_id) :
	m_id(id),
	m_source_id(source_id)
{
	vorbis_info_init(&m_info);
	vorbis_comment_init(&m_comment);
	// The stream is mono, so the position is what makes it positional
	alSourcei(m_source_id, AL_SOURCE_RELATIVE, false);
	alSourcef(m_source_id, AL_REFERENCE_DISTANCE, 1.0f);
	warn_if_al_error("LiveAudioStream::LiveAudioStream");
}

LiveAudioStream::~LiveAudioStream()
{
	alSourceStop(m_source_id);
	alSourcei(m_source_id, AL_BUFFER, 0);
	alDeleteSources(1, &m_source_id);
	if (!m_all_buffers.empty())
		alDeleteBuffers(m_all_buffers.size(), m_all_buffers.data());
	resetDecoder();
	vorbis_comment_clear(&m_comment);
	vorbis_info_clear(&m_info);
}

void LiveAudioStream::resetDecoder()
{
	if (m_decoding) {
		vorbis_block_clear(&m_block);
		vorbis_dsp_clear(&m_dsp);
		m_decoding = false;
	}
	vorbis_comment_clear(&m_comment);
	vorbis_info_clear(&m_info);
	vorbis_info_init(&m_info);
	vorbis_comment_init(&m_comment);
	m_packetno = 0;
}

static ogg_packet make_packet(const std::string &data, long packetno)
{
	ogg_packet p{};
	p.packet = (unsigned char *)data.data();
	p.bytes = data.size();
	p.b_o_s = packetno == 0;
	p.granulepos = -1;
	p.packetno = packetno;
	return p;
}

bool LiveAudioStream::startDecoder(const std::vector<std::string> &packets)
{
	resetDecoder();
	for (int i = 0; i < 3; i++) {
		ogg_packet p = make_packet(packets[i], m_packetno++);
		if (vorbis_synthesis_headerin(&m_info, &m_comment, &p) != 0)
			return false;
	}
	if (m_info.channels != 1)
		return false;
	if (vorbis_synthesis_init(&m_dsp, &m_info) != 0)
		return false;
	vorbis_block_init(&m_dsp, &m_block);
	m_decoding = true;
	return true;
}

void LiveAudioStream::decode(const std::string &data)
{
	ogg_packet p = make_packet(data, m_packetno++);
	if (vorbis_synthesis(&m_block, &p) != 0)
		return; // a bad packet only costs its own samples
	vorbis_synthesis_blockin(&m_dsp, &m_block);

	float **pcm;
	int n;
	while ((n = vorbis_synthesis_pcmout(&m_dsp, &pcm)) > 0) {
		size_t at = m_pending.size();
		m_pending.resize(at + n);
		for (int i = 0; i < n; i++) {
			f32 v = std::clamp(pcm[0][i], -1.0f, 1.0f);
			m_pending[at + i] = (s16)std::lround(v * 32767.0f);
		}
		vorbis_synthesis_read(&m_dsp, n);
		m_decoded_samples += n;
	}
}

void LiveAudioStream::feed(AudioStreamPacket &&packet)
{
	size_t first = 0;
	if (packet.reset) {
		// A new listener (again): forget what was queued before
		alSourceStop(m_source_id);
		unqueueProcessed();
		m_pending.clear();
		m_was_playing = false;
		if (!startDecoder(packet.packets)) {
			warningstream << "Audio stream " << packet.id
					<< ": bad codec headers" << std::endl;
			resetDecoder();
			return;
		}
		first = 3;
	}

	v3f pos = swap_handedness(packet.pos);
	alSource3f(m_source_id, AL_POSITION, pos.X, pos.Y, pos.Z);
	alSourcef(m_source_id, AL_GAIN, packet.gain);
	warn_if_al_error("LiveAudioStream::feed");

	if (!m_decoding)
		return; // no headers yet: wait for a reset
	for (size_t i = first; i < packet.packets.size(); i++)
		decode(packet.packets[i]);
}

void LiveAudioStream::unqueueProcessed() noexcept
{
	ALint processed = 0;
	alGetSourcei(m_source_id, AL_BUFFERS_PROCESSED, &processed);
	while (processed-- > 0) {
		ALuint buf;
		alSourceUnqueueBuffers(m_source_id, 1, &buf);
		m_free_buffers.push_back(buf);
	}
}

size_t LiveAudioStream::queuedBuffers() noexcept
{
	ALint queued = 0;
	alGetSourcei(m_source_id, AL_BUFFERS_QUEUED, &queued);
	return queued;
}

void LiveAudioStream::step()
{
	if (!m_decoding)
		return;

	unqueueProcessed();

	const size_t rate = m_info.rate;
	const size_t chunk = std::max<size_t>(1, rate * CHUNK_SECONDS);
	size_t queued = queuedBuffers();

	// Keep the delay bounded
	const size_t max_samples = rate * std::max(MAX_SECONDS, 2 * m_start_seconds);
	const size_t in_al = queued * chunk;
	if (m_pending.size() + in_al > max_samples) {
		size_t drop = std::min(m_pending.size(), m_pending.size() + in_al - max_samples);
		m_pending.erase(m_pending.begin(), m_pending.begin() + drop);
	}

	size_t used = 0;
	while (m_pending.size() - used >= chunk && queued < MAX_BUFFERS) {
		ALuint buf;
		if (!m_free_buffers.empty()) {
			buf = m_free_buffers.back();
			m_free_buffers.pop_back();
		} else {
			alGenBuffers(1, &buf);
			m_all_buffers.push_back(buf);
		}
		alBufferData(buf, AL_FORMAT_MONO16, &m_pending[used],
				chunk * sizeof(s16), rate);
		alSourceQueueBuffers(m_source_id, 1, &buf);
		used += chunk;
		queued++;
	}
	m_pending.erase(m_pending.begin(), m_pending.begin() + used);

	const u64 now = porting::getTimeMs();
	ALint state;
	alGetSourcei(m_source_id, AL_SOURCE_STATE, &state);
	if (state == AL_PLAYING) {
		m_was_playing = true;
		if (m_start_seconds > START_SECONDS &&
				now - m_stable_since_ms >= STABLE_SECONDS * 1000) {
			m_start_seconds = std::max(START_SECONDS, m_start_seconds * 0.75f);
			m_stable_since_ms = now;
		}
	} else if (!m_paused) {
		if (m_was_playing) {
			// Ran dry: buffer more from now on
			m_was_playing = false;
			m_underruns++;
			m_start_seconds = std::min(MAX_START_SECONDS, m_start_seconds * 2);
			infostream << "Audio stream " << m_id << " ran dry, buffering "
					<< (int)(m_start_seconds * 1000) << " ms" << std::endl;
		}
		if (queued * chunk >= (size_t)(rate * m_start_seconds)) {
			alSourcePlay(m_source_id);
			m_stable_since_ms = now;
		}
	}
	warn_if_al_error("LiveAudioStream::step");
}

void LiveAudioStream::pause() noexcept
{
	m_paused = true;
	alSourcePause(m_source_id);
}

void LiveAudioStream::resume() noexcept
{
	m_paused = false;
	// step() starts it again once enough is queued
}

} // namespace sound
