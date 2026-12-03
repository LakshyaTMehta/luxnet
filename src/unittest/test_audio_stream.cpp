// Luanti
// SPDX-License-Identifier: LGPL-2.1-or-later

#include "test.h"

#include <cmath>
#include <sstream>

#include "audio_stream.h"
#include "audio_stream_encoder.h"
#include "config.h"
#include "exceptions.h"

#if USE_AUDIO_STREAMS
#include <vorbis/codec.h>
#endif

class TestAudioStream : public TestBase {
public:
	TestAudioStream() { TestManager::registerTestModule(this); }
	const char *getName() { return "TestAudioStream"; }

	void runTests(IGameDef *gamedef);

	void testPacketRoundTrip();
	void testPacketValidation();
	void testEncodeDecodeTone();
};

static TestAudioStream g_test_instance;

void TestAudioStream::runTests(IGameDef *gamedef)
{
	TEST(testPacketRoundTrip);
	TEST(testPacketValidation);
#if USE_AUDIO_STREAMS
	TEST(testEncodeDecodeTone);
#endif
}

static std::string serialize(const AudioStreamPacket &p)
{
	std::ostringstream os(std::ios::binary);
	p.serialize(os);
	return os.str();
}

static AudioStreamPacket deserialize(const std::string &data)
{
	std::istringstream is(data, std::ios::binary);
	AudioStreamPacket p;
	p.deSerialize(is);
	return p;
}

void TestAudioStream::testPacketRoundTrip()
{
	AudioStreamPacket p;
	p.id = 123456;
	p.reset = true;
	p.pos = v3f(1.5f, -2.0f, 300.0f);
	p.gain = 0.5f;
	p.packets = {"head1", "head2", "head3", std::string("\0\1\2", 3)};

	AudioStreamPacket q = deserialize(serialize(p));
	UASSERTEQ(u32, q.id, 123456);
	UASSERT(q.reset);
	UASSERT(q.pos == p.pos);
	UASSERTEQ(f32, q.gain, 0.5f);
	UASSERT(q.packets == p.packets);
}

void TestAudioStream::testPacketValidation()
{
	AudioStreamPacket p;
	p.id = 1;
	p.packets = {"x"};

	// A reset needs the three codec headers
	p.reset = true;
	EXCEPTION_CHECK(SerializationError, deserialize(serialize(p)));

	// Unknown codec
	p.reset = false;
	std::string data = serialize(p);
	data[5] = 9;
	EXCEPTION_CHECK(SerializationError, deserialize(data));

	// Negative gain
	p.gain = -1.0f;
	EXCEPTION_CHECK(SerializationError, deserialize(serialize(p)));

	// Truncated
	p.gain = 1.0f;
	data = serialize(p);
	data.pop_back();
	EXCEPTION_CHECK(SerializationError, deserialize(data));
}

#if USE_AUDIO_STREAMS

/* Encodes one second of a tone in server-step-sized pieces, sends it
 * through the packet format and decodes it like a client would; checks the
 * signal (frequency and level), not the bytes */
void TestAudioStream::testEncodeDecodeTone()
{
	const u32 rate = 48000;
	const f32 freq = 440.0f;

	UASSERT(!AudioStreamEncoder::create(1000, 0.2f));
	auto enc = AudioStreamEncoder::create(rate, 0.2f);
	UASSERT(enc);
	UASSERTEQ(size_t, enc->headers().size(), 3);

	std::vector<std::string> packets;
	const u32 piece = rate * 0.03f;
	for (u32 start = 0; start < rate; start += piece) {
		std::string pcm;
		for (u32 i = start; i < start + piece; i++) {
			s16 v = std::lround(16000.0f * std::sin(2.0f * M_PI * freq * i / rate));
			pcm.push_back(v & 0xff);
			pcm.push_back((v >> 8) & 0xff);
		}
		enc->encode(pcm, packets);
	}
	// The encoder holds back at most a block or two
	UASSERT(packets.size() > 20);

	AudioStreamPacket sent;
	sent.reset = true;
	sent.packets = enc->headers();
	sent.packets.insert(sent.packets.end(), packets.begin(), packets.end());
	AudioStreamPacket got = deserialize(serialize(sent));

	vorbis_info vi;
	vorbis_comment vc;
	vorbis_info_init(&vi);
	vorbis_comment_init(&vc);
	vorbis_dsp_state vd;
	vorbis_block vb;
	std::vector<f32> out;
	for (size_t i = 0; i < got.packets.size(); i++) {
		ogg_packet op{};
		op.packet = (unsigned char *)got.packets[i].data();
		op.bytes = got.packets[i].size();
		op.b_o_s = i == 0;
		op.granulepos = -1;
		op.packetno = i;
		if (i < 3) {
			UASSERTEQ(int, vorbis_synthesis_headerin(&vi, &vc, &op), 0);
			continue;
		}
		if (i == 3) {
			UASSERTEQ(int, vi.channels, 1);
			UASSERTEQ(long, vi.rate, (long)rate);
			UASSERTEQ(int, vorbis_synthesis_init(&vd, &vi), 0);
			vorbis_block_init(&vd, &vb);
		}
		if (vorbis_synthesis(&vb, &op) == 0)
			vorbis_synthesis_blockin(&vd, &vb);
		float **pcm;
		int n;
		while ((n = vorbis_synthesis_pcmout(&vd, &pcm)) > 0) {
			out.insert(out.end(), pcm[0], pcm[0] + n);
			vorbis_synthesis_read(&vd, n);
		}
	}
	vorbis_block_clear(&vb);
	vorbis_dsp_clear(&vd);
	vorbis_comment_clear(&vc);
	vorbis_info_clear(&vi);

	// Most of the second came out
	UASSERT(out.size() > rate * 0.8f);

	// Skip the start (encoder warm-up), measure the rest
	size_t from = rate / 10;
	f64 sum = 0;
	size_t crossings = 0;
	for (size_t i = from; i < out.size(); i++) {
		sum += out[i] * out[i];
		if (i > from && (out[i] >= 0) != (out[i - 1] >= 0))
			crossings++;
	}
	size_t n = out.size() - from;
	f32 rms = std::sqrt(sum / n);
	f32 measured = crossings / 2.0f / ((f32)n / rate);
	// 16000/32768 amplitude -> rms ~0.345
	UASSERT(rms > 0.30f && rms < 0.39f);
	UASSERT(std::fabs(measured - freq) < 5.0f);
}

#endif
