// Luanti
// SPDX-License-Identifier: LGPL-2.1-or-later

#include "audio_stream_encoder.h"
#include "audio_stream.h"
#include "config.h"

#if USE_AUDIO_STREAMS

#include <vorbis/vorbisenc.h>

namespace {

class VorbisEncoder final : public AudioStreamEncoder
{
public:
	VorbisEncoder()
	{
		vorbis_info_init(&m_info);
		vorbis_comment_init(&m_comment);
	}

	~VorbisEncoder() override
	{
		if (m_started) {
			vorbis_block_clear(&m_block);
			vorbis_dsp_clear(&m_dsp);
		}
		vorbis_comment_clear(&m_comment);
		vorbis_info_clear(&m_info);
	}

	bool init(u32 rate, f32 quality)
	{
		if (vorbis_encode_init_vbr(&m_info, 1, rate, quality) != 0)
			return false;
		if (vorbis_analysis_init(&m_dsp, &m_info) != 0)
			return false;
		vorbis_block_init(&m_dsp, &m_block);
		m_started = true;

		ogg_packet id, comment, code;
		vorbis_analysis_headerout(&m_dsp, &m_comment, &id, &comment, &code);
		for (ogg_packet *p : {&id, &comment, &code})
			m_headers.emplace_back((const char *)p->packet, p->bytes);
		return true;
	}

	const std::vector<std::string> &headers() const override
	{
		return m_headers;
	}

	void encode(std::string_view pcm, std::vector<std::string> &out) override
	{
		int n = pcm.size() / 2;
		// Zero samples would mean the end of the stream
		if (n == 0)
			return;

		float **buf = vorbis_analysis_buffer(&m_dsp, n);
		const u8 *in = (const u8 *)pcm.data();
		for (int i = 0; i < n; i++) {
			s16 v = (s16)(in[2 * i] | (in[2 * i + 1] << 8));
			buf[0][i] = v / 32768.0f;
		}
		vorbis_analysis_wrote(&m_dsp, n);

		while (vorbis_analysis_blockout(&m_dsp, &m_block) == 1) {
			vorbis_analysis(&m_block, nullptr);
			vorbis_bitrate_addblock(&m_block);
			ogg_packet p;
			while (vorbis_bitrate_flushpacket(&m_dsp, &p) == 1)
				out.emplace_back((const char *)p.packet, p.bytes);
		}
	}

private:
	vorbis_info m_info;
	vorbis_comment m_comment;
	vorbis_dsp_state m_dsp;
	vorbis_block m_block;
	bool m_started = false;
	std::vector<std::string> m_headers;
};

} // namespace

std::unique_ptr<AudioStreamEncoder> AudioStreamEncoder::create(u32 rate, f32 quality)
{
	if (rate < AUDIO_STREAM_MIN_RATE || rate > AUDIO_STREAM_MAX_RATE)
		return nullptr;
	auto enc = std::make_unique<VorbisEncoder>();
	if (!enc->init(rate, quality))
		return nullptr;
	return enc;
}

#else

std::unique_ptr<AudioStreamEncoder> AudioStreamEncoder::create(u32, f32)
{
	return nullptr;
}

#endif
