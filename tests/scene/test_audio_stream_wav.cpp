/**************************************************************************/
/*  test_audio_stream_wav.cpp                                             */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_audio_stream_wav)

#include "core/io/file_access.h"
#include "core/io/marshalls.h"
#include "core/math/math_funcs.h"
#include "scene/resources/audio/audio_stream_wav.h"
#include "tests/test_utils.h"

namespace TestAudioStreamWAV {

constexpr int TEST_RATE = 44100;

void put_text(Vector<uint8_t> &io_bytes, const char *in_text) {
	for (const char *c = in_text; *c != '\0'; c++) {
		io_bytes.push_back((uint8_t)*c);
	}
}

void put_u16(Vector<uint8_t> &io_bytes, uint16_t in_value) {
	io_bytes.push_back(in_value & 0xFF);
	io_bytes.push_back(in_value >> 8);
}

void put_u32(Vector<uint8_t> &io_bytes, uint32_t in_value) {
	put_u16(io_bytes, in_value & 0xFFFF);
	put_u16(io_bytes, in_value >> 16);
}

// A chunk is its id, its size and its body, followed by a pad byte when the size is odd.
Vector<uint8_t> make_chunk(const char *in_id, const Vector<uint8_t> &in_body) {
	Vector<uint8_t> chunk;
	put_text(chunk, in_id);
	put_u32(chunk, in_body.size());
	chunk.append_array(in_body);
	if (in_body.size() % 2 == 1) {
		chunk.push_back(0);
	}
	return chunk;
}

struct FormatSpec {
	uint16_t code = 1;
	uint16_t channels = 1;
	uint32_t rate = TEST_RATE;
	uint16_t bits = 16;
};

Vector<uint8_t> make_fmt_chunk(const FormatSpec &in_spec) {
	const uint16_t block_size = in_spec.channels * in_spec.bits / 8;
	Vector<uint8_t> body;
	put_u16(body, in_spec.code);
	put_u16(body, in_spec.channels);
	put_u32(body, in_spec.rate);
	put_u32(body, in_spec.rate * block_size);
	put_u16(body, block_size);
	put_u16(body, in_spec.bits);
	return make_chunk("fmt ", body);
}

Vector<uint8_t> make_riff(const Vector<uint8_t> &in_chunks) {
	Vector<uint8_t> file;
	put_text(file, "RIFF");
	put_u32(file, 4 + in_chunks.size());
	put_text(file, "WAVE");
	file.append_array(in_chunks);
	return file;
}

// A whole file: the format chunk, the data chunk, then any chunks that follow the data.
Vector<uint8_t> make_wav(const FormatSpec &in_spec, const Vector<uint8_t> &in_payload, const Vector<uint8_t> &in_trailing = Vector<uint8_t>()) {
	Vector<uint8_t> chunks = make_fmt_chunk(in_spec);
	chunks.append_array(make_chunk("data", in_payload));
	chunks.append_array(in_trailing);
	return make_riff(chunks);
}

Vector<uint8_t> make_pcm16_payload(const Vector<int> &in_samples) {
	Vector<uint8_t> payload;
	for (const int sample : in_samples) {
		put_u16(payload, (uint16_t)sample);
	}
	return payload;
}

Vector<uint8_t> make_smpl_chunk(uint32_t in_loop_type, uint32_t in_loop_begin, uint32_t in_loop_end) {
	Vector<uint8_t> body;
	for (int i = 0; i < 7; i++) {
		put_u32(body, 0); // Sampler fields that the loader skips.
	}
	put_u32(body, 1); // One loop.
	put_u32(body, 0); // No sampler specific data.
	put_u32(body, 0); // Loop id.
	put_u32(body, in_loop_type);
	put_u32(body, in_loop_begin);
	put_u32(body, in_loop_end);
	put_u32(body, 0); // Fraction.
	put_u32(body, 0); // Play count.
	return make_chunk("smpl", body);
}

Vector<uint8_t> text_bytes(const char *in_text) {
	Vector<uint8_t> bytes;
	put_text(bytes, in_text);
	return bytes;
}

Ref<AudioStreamWAV> load_wav(const Vector<uint8_t> &in_file, const Dictionary &in_options = Dictionary()) {
	return AudioStreamWAV::load_from_buffer(in_file, in_options);
}

// The samples of an 8 or 16 bit stream as plain integers.
Vector<int> read_samples(const Ref<AudioStreamWAV> &in_stream) {
	const Vector<uint8_t> data = in_stream->get_data();
	Vector<int> samples;
	if (in_stream->get_format() == AudioStreamWAV::FORMAT_8_BITS) {
		for (int i = 0; i < data.size(); i++) {
			samples.push_back((int8_t)data[i]);
		}
		return samples;
	}
	for (int i = 0; i + 1 < data.size(); i += 2) {
		samples.push_back((int16_t)decode_uint16(data.ptr() + i));
	}
	return samples;
}

// The left channel plays A4 and the right channel plays C4, so the two never match.
Vector<uint8_t> make_test_tone(AudioStreamWAV::Format in_format, bool in_stereo, int in_rate, int in_frames) {
	static const double CHANNEL_FREQUENCIES[] = { 440.0, 261.63 };
	const int channels = in_stereo ? 2 : 1;

	Vector<uint8_t> tone;
	for (int frame = 0; frame < in_frames; frame++) {
		for (int c = 0; c < channels; c++) {
			const double wave = Math::sin(Math::TAU * CHANNEL_FREQUENCIES[c] * frame / in_rate);
			if (in_format == AudioStreamWAV::FORMAT_16_BITS) {
				put_u16(tone, (uint16_t)(int16_t)Math::round(wave * 32767));
			} else {
				tone.push_back((uint8_t)(int8_t)Math::round(wave * 127));
			}
		}
	}
	return tone;
}

struct RoundTripSpec {
	const char *file_name;
	AudioStreamWAV::Format format;
	bool stereo;
	int rate;
	int frames;
};

// Saves a stream, loads the file back and expects the same stream.
void check_round_trip(const RoundTripSpec &in_spec) {
	const Vector<uint8_t> tone = make_test_tone(in_spec.format, in_spec.stereo, in_spec.rate, in_spec.frames);

	Ref<AudioStreamWAV> stream;
	stream.instantiate();
	stream->set_mix_rate(in_spec.rate);
	stream->set_format(in_spec.format);
	stream->set_stereo(in_spec.stereo);
	stream->set_data(tone);
	CHECK(stream->get_mix_rate() == in_spec.rate);
	CHECK(stream->get_format() == in_spec.format);
	CHECK(stream->is_stereo() == in_spec.stereo);
	CHECK(stream->get_data() == tone);
	CHECK(stream->get_length() == doctest::Approx(double(in_spec.frames) / in_spec.rate));

	const String path = TestUtils::get_temp_path(in_spec.file_name);
	REQUIRE(stream->save_to_wav(path) == OK);

	Ref<AudioStreamWAV> loaded = AudioStreamWAV::load_from_file(path, Dictionary());
	REQUIRE(loaded.is_valid());
	CHECK(loaded->get_format() == stream->get_format());
	CHECK(loaded->get_loop_mode() == stream->get_loop_mode());
	CHECK(loaded->get_loop_begin() == stream->get_loop_begin());
	CHECK(loaded->get_loop_end() == stream->get_loop_end());
	CHECK(loaded->get_mix_rate() == stream->get_mix_rate());
	CHECK(loaded->is_stereo() == stream->is_stereo());
	CHECK(loaded->get_length() == stream->get_length());
	CHECK(loaded->is_monophonic() == stream->is_monophonic());
	CHECK(loaded->get_data() == stream->get_data());
}

TEST_CASE("[Audio][AudioStreamWAV] Mono 8 bit saves and loads back") {
	check_round_trip({ "test_pcm8_mono.wav", AudioStreamWAV::FORMAT_8_BITS, false, TEST_RATE, TEST_RATE });
}

TEST_CASE("[Audio][AudioStreamWAV] Mono 16 bit saves and loads back") {
	check_round_trip({ "test_pcm16_mono.wav", AudioStreamWAV::FORMAT_16_BITS, false, TEST_RATE, TEST_RATE });
}

TEST_CASE("[Audio][AudioStreamWAV] Stereo 8 bit saves and loads back") {
	check_round_trip({ "test_pcm8_stereo.wav", AudioStreamWAV::FORMAT_8_BITS, true, TEST_RATE, TEST_RATE });
}

TEST_CASE("[Audio][AudioStreamWAV] Stereo 16 bit saves and loads back") {
	check_round_trip({ "test_pcm16_stereo.wav", AudioStreamWAV::FORMAT_16_BITS, true, TEST_RATE, TEST_RATE });
}

TEST_CASE("[Audio][AudioStreamWAV] An unusual mix rate survives a save") {
	check_round_trip({ "test_pcm16_stereo_38000Hz.wav", AudioStreamWAV::FORMAT_16_BITS, true, 38000, 38000 });
}

TEST_CASE("[Audio][AudioStreamWAV] A stream without data saves and loads back") {
	check_round_trip({ "test_empty.wav", AudioStreamWAV::FORMAT_8_BITS, false, TEST_RATE, 0 });
}

TEST_CASE("[Audio][AudioStreamWAV] save_to_wav appends the .wav extension when it is missing") {
	Ref<AudioStreamWAV> stream;
	stream.instantiate();
	stream->set_data(make_test_tone(AudioStreamWAV::FORMAT_8_BITS, false, TEST_RATE, 100));

	const String path = TestUtils::get_temp_path("test_wav_extension");
	REQUIRE(stream->save_to_wav(path) == OK);
	Error error;
	Ref<FileAccess> saved = FileAccess::open(path + ".wav", FileAccess::READ, &error);
	CHECK(error == OK);
}

TEST_CASE("[Audio][AudioStreamWAV] save_to_wav does not append .wav to an upper case extension") {
	Ref<AudioStreamWAV> stream;
	stream.instantiate();
	stream->set_data(make_test_tone(AudioStreamWAV::FORMAT_8_BITS, false, TEST_RATE, 100));

	const String path = TestUtils::get_temp_path("test_upper_extension.WAV");
	REQUIRE(stream->save_to_wav(path) == OK);
	Error error;
	Ref<FileAccess> saved = FileAccess::open(path, FileAccess::READ, &error);
	CHECK(error == OK);
}

TEST_CASE("[Audio][AudioStreamWAV] A new stream has the documented defaults") {
	Ref<AudioStreamWAV> stream;
	stream.instantiate();
	// Silent, empty, mono and not looping.
	CHECK(stream->get_data().is_empty());
	CHECK(stream->get_length() == 0.0);
	CHECK_FALSE(stream->is_stereo());
	CHECK_FALSE(stream->is_monophonic());
	CHECK(stream->get_format() == AudioStreamWAV::FORMAT_8_BITS);
	CHECK(stream->get_mix_rate() == TEST_RATE);
	CHECK(stream->get_loop_mode() == AudioStreamWAV::LOOP_DISABLED);
	CHECK(stream->get_loop_begin() == 0);
	CHECK(stream->get_loop_end() == 0);
}

TEST_CASE("[Audio][AudioStreamWAV] Compressed formats cannot be saved") {
	const AudioStreamWAV::Format compressed_formats[] = { AudioStreamWAV::FORMAT_IMA_ADPCM, AudioStreamWAV::FORMAT_QOA };
	for (const AudioStreamWAV::Format format : compressed_formats) {
		Ref<AudioStreamWAV> stream;
		stream.instantiate();
		stream->set_format(format);
		MUTE_ERROR_PRINTING;
		CHECK(stream->save_to_wav(TestUtils::get_temp_path("test_compressed.wav")) == ERR_UNAVAILABLE);
		UNMUTE_ERROR_PRINTING;
	}
}

TEST_CASE("[Audio][AudioStreamWAV] Loading reads every sample size") {
	FormatSpec spec;

	SUBCASE("8 bit samples are unsigned in the file and signed in memory") {
		spec.bits = 8;
		const Ref<AudioStreamWAV> stream = load_wav(make_wav(spec, Vector<uint8_t>{ 0, 128, 255, 64 }));
		REQUIRE(stream.is_valid());
		CHECK(stream->get_format() == AudioStreamWAV::FORMAT_8_BITS);
		CHECK(read_samples(stream) == Vector<int>{ -128, 0, 127, -64 });
	}

	SUBCASE("16 bit samples are kept as they are") {
		const Ref<AudioStreamWAV> stream = load_wav(make_wav(spec, make_pcm16_payload({ 0, 16384, -32768, 32767 })));
		REQUIRE(stream.is_valid());
		CHECK(stream->get_format() == AudioStreamWAV::FORMAT_16_BITS);
		CHECK(read_samples(stream) == Vector<int>{ 0, 16384, -32768, 32767 });
	}

	SUBCASE("24 bit samples keep their top 16 bits") {
		spec.bits = 24;
		Vector<uint8_t> payload{ 0x56, 0x34, 0x12, 0x00, 0x00, 0x80, 0xFF, 0xFF, 0xFF };
		const Ref<AudioStreamWAV> stream = load_wav(make_wav(spec, payload));
		REQUIRE(stream.is_valid());
		CHECK(read_samples(stream) == Vector<int>{ 0x1234, -32768, -1 });
	}

	SUBCASE("32 bit samples keep their top 16 bits") {
		spec.bits = 32;
		Vector<uint8_t> payload{ 0x78, 0x56, 0x34, 0x12, 0x00, 0x00, 0x00, 0x80, 0xFF, 0xFF, 0xFF, 0x7F };
		const Ref<AudioStreamWAV> stream = load_wav(make_wav(spec, payload));
		REQUIRE(stream.is_valid());
		CHECK(read_samples(stream) == Vector<int>{ 0x1234, -32768, 32767 });
	}

	SUBCASE("32 bit floats are scaled and clipped") {
		spec.code = 3;
		spec.bits = 32;
		Vector<uint8_t> payload;
		payload.resize(5 * 4);
		const float values[] = { 0.5f, -0.25f, 1.0f, -1.0f, 2.0f };
		for (int i = 0; i < 5; i++) {
			encode_float(values[i], payload.ptrw() + i * 4);
		}
		const Ref<AudioStreamWAV> stream = load_wav(make_wav(spec, payload));
		REQUIRE(stream.is_valid());
		CHECK(read_samples(stream) == Vector<int>{ 16384, -8192, 32767, -32768, 32767 });
	}

	SUBCASE("64 bit floats are scaled and clipped") {
		spec.code = 3;
		spec.bits = 64;
		Vector<uint8_t> payload;
		payload.resize(3 * 8);
		const double values[] = { 0.5, -0.25, -4.0 };
		for (int i = 0; i < 3; i++) {
			encode_double(values[i], payload.ptrw() + i * 8);
		}
		const Ref<AudioStreamWAV> stream = load_wav(make_wav(spec, payload));
		REQUIRE(stream.is_valid());
		CHECK(read_samples(stream) == Vector<int>{ 16384, -8192, -32768 });
	}

	SUBCASE("Stereo frames keep the left sample first") {
		spec.channels = 2;
		const Ref<AudioStreamWAV> stream = load_wav(make_wav(spec, make_pcm16_payload({ 100, -100, 200, -200 })));
		REQUIRE(stream.is_valid());
		CHECK(stream->is_stereo());
		CHECK(read_samples(stream) == Vector<int>{ 100, -100, 200, -200 });
	}

	SUBCASE("A rate in the file becomes the mix rate") {
		spec.rate = 22050;
		const Ref<AudioStreamWAV> stream = load_wav(make_wav(spec, make_pcm16_payload({ 1, 2 })));
		REQUIRE(stream.is_valid());
		CHECK(stream->get_mix_rate() == 22050);
	}
}

TEST_CASE("[Audio][AudioStreamWAV] Loading reads the loop of a smpl chunk") {
	FormatSpec spec;
	Vector<int> frames;
	frames.resize_initialized(100);
	const Vector<uint8_t> silence = make_pcm16_payload(frames);

	struct LoopCase {
		uint32_t file_type;
		AudioStreamWAV::LoopMode expected_mode;
		int64_t expected_begin;
		int64_t expected_end;
	};
	const LoopCase cases[] = {
		{ 0, AudioStreamWAV::LOOP_FORWARD, 10, 90 },
		{ 1, AudioStreamWAV::LOOP_PINGPONG, 10, 90 },
		{ 2, AudioStreamWAV::LOOP_BACKWARD, 10, 90 },
		// Types above 2 are not loops that the engine can play.
		{ 3, AudioStreamWAV::LOOP_DISABLED, 0, 0 },
	};
	for (const LoopCase &loop : cases) {
		const Ref<AudioStreamWAV> stream = load_wav(make_wav(spec, silence, make_smpl_chunk(loop.file_type, 10, 90)));
		REQUIRE(stream.is_valid());
		CHECK_MESSAGE(stream->get_loop_mode() == loop.expected_mode, vformat("loop type %d", (int)loop.file_type));
		CHECK(stream->get_loop_begin() == loop.expected_begin);
		CHECK(stream->get_loop_end() == loop.expected_end);
	}
}

// Reading past the data only shows under AddressSanitizer, which CI runs these tests with.
TEST_CASE("[Audio][AudioStreamWAV] Loop points past the data stay inside it") {
	Ref<AudioStreamWAV> stream;
	stream.instantiate();
	stream->set_data(PackedByteArray({ 1, 2, 3, 4 }));
	stream->set_loop_mode(AudioStreamWAV::LOOP_FORWARD);
	stream->set_loop_begin(1);
	stream->set_loop_end(100000);
	const Ref<AudioStreamPlayback> playback = stream->instantiate_playback();
	playback->start();
	Vector<AudioFrame> frames;
	frames.resize(256);
	CHECK(playback->mix(frames.ptrw(), 1.0f, frames.size()) == frames.size());
}

TEST_CASE("[Audio][AudioStreamWAV] The loop options override the file") {
	FormatSpec spec;
	Vector<int> frames;
	frames.resize_initialized(100);
	const Vector<uint8_t> file = make_wav(spec, make_pcm16_payload(frames), make_smpl_chunk(0, 10, 90));

	Dictionary options;
	SUBCASE("Option 1 turns the loop off") {
		options["edit/loop_mode"] = 1;
		const Ref<AudioStreamWAV> stream = load_wav(file, options);
		REQUIRE(stream.is_valid());
		CHECK(stream->get_loop_mode() == AudioStreamWAV::LOOP_DISABLED);
	}

	SUBCASE("Options 2 to 4 pick the mode and take the points from the options") {
		options["edit/loop_begin"] = 5;
		options["edit/loop_end"] = 50;
		const AudioStreamWAV::LoopMode modes[] = { AudioStreamWAV::LOOP_FORWARD, AudioStreamWAV::LOOP_PINGPONG, AudioStreamWAV::LOOP_BACKWARD };
		for (int i = 0; i < 3; i++) {
			options["edit/loop_mode"] = i + 2;
			const Ref<AudioStreamWAV> stream = load_wav(file, options);
			REQUIRE(stream.is_valid());
			CHECK(stream->get_loop_mode() == modes[i]);
			CHECK(stream->get_loop_begin() == 5);
			CHECK(stream->get_loop_end() == 50);
		}
	}

	SUBCASE("A negative point counts back from the end and stops at the first frame") {
		options["edit/loop_mode"] = 2;
		options["edit/loop_begin"] = -200;
		options["edit/loop_end"] = -1;
		const Ref<AudioStreamWAV> stream = load_wav(file, options);
		REQUIRE(stream.is_valid());
		CHECK(stream->get_loop_begin() == 0);
		CHECK(stream->get_loop_end() == 99);
	}
}

TEST_CASE("[Audio][AudioStreamWAV] Loading reads the tags of an INFO list") {
	Vector<uint8_t> entries;
	put_text(entries, "INFO");
	entries.append_array(make_chunk("INAM", text_bytes("Song")));
	// An odd length entry is followed by a pad byte.
	entries.append_array(make_chunk("IART", text_bytes("Bob")));
	entries.append_array(make_chunk("IABC", text_bytes("Hi")));

	FormatSpec spec;
	const Ref<AudioStreamWAV> stream = load_wav(make_wav(spec, make_pcm16_payload({ 1, 2 }), make_chunk("LIST", entries)));
	REQUIRE(stream.is_valid());

	const Dictionary tags = stream->get_tags();
	CHECK(tags.size() == 3);
	CHECK(tags["title"] == "Song");
	CHECK(tags["artist"] == "Bob");
	// An id without a common name keeps its id.
	CHECK(tags["IABC"] == "Hi");
}

TEST_CASE("[Audio][AudioStreamWAV] A file without tags has no tag dictionary") {
	FormatSpec spec;
	const Ref<AudioStreamWAV> stream = load_wav(make_wav(spec, make_pcm16_payload({ 1, 2 })));
	REQUIRE(stream.is_valid());
	CHECK(stream->get_tags().is_empty());
}

TEST_CASE("[Audio][AudioStreamWAV] Import options change the samples") {
	FormatSpec spec;
	Dictionary options;

	SUBCASE("Mono mixes both channels into one") {
		spec.channels = 2;
		options["force/mono"] = true;
		const Ref<AudioStreamWAV> stream = load_wav(make_wav(spec, make_pcm16_payload({ 1000, 3000, -2000, 0, 32767, 32767, -32768, -32768 })), options);
		REQUIRE(stream.is_valid());
		CHECK_FALSE(stream->is_stereo());
		CHECK(read_samples(stream) == Vector<int>{ 2000, -1000, 32767, -32768 });
	}

	SUBCASE("Mono has no effect on a mono file") {
		options["force/mono"] = true;
		const Ref<AudioStreamWAV> stream = load_wav(make_wav(spec, make_pcm16_payload({ 5, 6 })), options);
		REQUIRE(stream.is_valid());
		CHECK(read_samples(stream) == Vector<int>{ 5, 6 });
	}

	SUBCASE("8 bit stores a 16 bit file in one byte a sample") {
		options["force/8_bit"] = true;
		const Ref<AudioStreamWAV> stream = load_wav(make_wav(spec, make_pcm16_payload({ 16384, -32768 })), options);
		REQUIRE(stream.is_valid());
		CHECK(stream->get_format() == AudioStreamWAV::FORMAT_8_BITS);
		CHECK(read_samples(stream) == Vector<int>{ 64, -128 });
	}

	SUBCASE("Normalize raises the loudest sample to full scale") {
		options["edit/normalize"] = true;
		const Ref<AudioStreamWAV> stream = load_wav(make_wav(spec, make_pcm16_payload({ 8192, -16384, 4096 })), options);
		REQUIRE(stream.is_valid());
		CHECK(read_samples(stream) == Vector<int>{ 16384, -32768, 8192 });
	}

	SUBCASE("Normalize leaves silence alone") {
		options["edit/normalize"] = true;
		const Ref<AudioStreamWAV> stream = load_wav(make_wav(spec, make_pcm16_payload({ 0, 0, 0 })), options);
		REQUIRE(stream.is_valid());
		CHECK(read_samples(stream) == Vector<int>{ 0, 0, 0 });
	}

	SUBCASE("Trim cuts the silence at both ends and fades out the end") {
		options["edit/trim"] = true;
		Vector<int> samples;
		samples.resize_initialized(300);
		for (int i = 0; i < 1000; i++) {
			samples.push_back(16384);
		}
		for (int i = 0; i < 300; i++) {
			samples.push_back(0);
		}
		const Ref<AudioStreamWAV> stream = load_wav(make_wav(spec, make_pcm16_payload(samples)), options);
		REQUIRE(stream.is_valid());

		const Vector<int> trimmed = read_samples(stream);
		REQUIRE(trimmed.size() == 999);
		CHECK(trimmed[0] == 16384);
		CHECK(trimmed[998] == 0);
	}

	SUBCASE("A rate limit resamples a faster file") {
		options["force/max_rate"] = true;
		options["force/max_rate_hz"] = 22050;
		Vector<int> samples;
		for (int i = 0; i < 4410; i++) {
			samples.push_back(16384);
		}
		const Ref<AudioStreamWAV> stream = load_wav(make_wav(spec, make_pcm16_payload(samples)), options);
		REQUIRE(stream.is_valid());
		CHECK(stream->get_mix_rate() == 22050);

		const Vector<int> resampled = read_samples(stream);
		REQUIRE(resampled.size() == 2205);
		CHECK(resampled[0] == 16384);
		CHECK(resampled[2204] == 16384);
	}

	SUBCASE("A rate limit leaves a slower file alone") {
		options["force/max_rate"] = true;
		options["force/max_rate_hz"] = 48000;
		const Ref<AudioStreamWAV> stream = load_wav(make_wav(spec, make_pcm16_payload({ 1, 2, 3 })), options);
		REQUIRE(stream.is_valid());
		CHECK(stream->get_mix_rate() == TEST_RATE);
		CHECK(read_samples(stream) == Vector<int>{ 1, 2, 3 });
	}
}

TEST_CASE("[Audio][AudioStreamWAV] Compression options pick the stored format") {
	const int frames = 1000;
	FormatSpec spec;
	spec.channels = 2;
	const Vector<uint8_t> tone = make_test_tone(AudioStreamWAV::FORMAT_16_BITS, true, TEST_RATE, frames);

	Dictionary options;
	SUBCASE("IMA ADPCM") {
		options["compress/mode"] = 1;
		const Ref<AudioStreamWAV> stream = load_wav(make_wav(spec, tone), options);
		REQUIRE(stream.is_valid());
		CHECK(stream->get_format() == AudioStreamWAV::FORMAT_IMA_ADPCM);
		CHECK(stream->is_stereo());
		// Four bits a sample, so a stereo frame takes one byte.
		CHECK(stream->get_data().size() <= frames + 8);
		CHECK(stream->get_length() == doctest::Approx(double(frames) / TEST_RATE).epsilon(0.01));
	}

	SUBCASE("IMA ADPCM mono") {
		options["compress/mode"] = 1;
		options["force/mono"] = true;
		const Ref<AudioStreamWAV> stream = load_wav(make_wav(spec, tone), options);
		REQUIRE(stream.is_valid());
		CHECK(stream->get_format() == AudioStreamWAV::FORMAT_IMA_ADPCM);
		CHECK_FALSE(stream->is_stereo());
		CHECK(stream->get_length() == doctest::Approx(double(frames) / TEST_RATE).epsilon(0.01));
	}

	SUBCASE("QOA") {
		options["compress/mode"] = 2;
		const Ref<AudioStreamWAV> stream = load_wav(make_wav(spec, tone), options);
		REQUIRE(stream.is_valid());
		CHECK(stream->get_format() == AudioStreamWAV::FORMAT_QOA);
		CHECK(stream->is_stereo());
		CHECK(stream->get_length() == doctest::Approx(double(frames) / TEST_RATE));
	}
}

TEST_CASE("[Audio][AudioStreamWAV] Loading rejects files it cannot read") {
	FormatSpec spec;
	const Vector<uint8_t> payload = make_pcm16_payload({ 1, 2 });
	MUTE_ERROR_PRINTING;

	SUBCASE("A buffer that is not RIFF") {
		CHECK(load_wav(text_bytes("This is not a WAV file at all")).is_null());
	}

	SUBCASE("A RIFF file that is not WAVE") {
		Vector<uint8_t> file = make_wav(spec, payload);
		file.write[8] = 'X';
		CHECK(load_wav(file).is_null());
	}

	SUBCASE("A format that is not PCM or float") {
		spec.code = 2;
		CHECK(load_wav(make_wav(spec, payload)).is_null());
	}

	SUBCASE("More than two channels") {
		spec.channels = 3;
		CHECK(load_wav(make_wav(spec, payload)).is_null());
	}

	SUBCASE("A sample size that is not a whole number of bytes") {
		spec.bits = 12;
		CHECK(load_wav(make_wav(spec, payload)).is_null());
	}

	SUBCASE("A PCM sample larger than 32 bits") {
		spec.bits = 64;
		CHECK(load_wav(make_wav(spec, payload)).is_null());
	}

	SUBCASE("A float sample that is not 32 or 64 bits") {
		spec.code = 3;
		spec.bits = 16;
		CHECK(load_wav(make_wav(spec, payload)).is_null());
	}

	SUBCASE("A path that does not exist") {
		CHECK(AudioStreamWAV::load_from_file(TestUtils::get_temp_path("no_such_file.wav"), Dictionary()).is_null());
	}

	UNMUTE_ERROR_PRINTING;
}

TEST_CASE("[Audio][AudioStreamWAV] Loading survives damaged files") {
	FormatSpec spec;
	MUTE_ERROR_PRINTING;

	SUBCASE("A data chunk that is longer than the file keeps the bytes that are there") {
		Vector<uint8_t> chunks = make_fmt_chunk(spec);
		put_text(chunks, "data");
		put_u32(chunks, 1000);
		chunks.append_array(make_pcm16_payload({ 7, 8, 9 }));
		const Ref<AudioStreamWAV> stream = load_wav(make_riff(chunks));
		REQUIRE(stream.is_valid());
		CHECK(read_samples(stream) == Vector<int>{ 7, 8, 9 });
	}

	SUBCASE("A data chunk before the format chunk gives an empty stream") {
		Vector<uint8_t> chunks = make_chunk("data", make_pcm16_payload({ 1, 2 }));
		chunks.append_array(make_fmt_chunk(spec));
		const Ref<AudioStreamWAV> stream = load_wav(make_riff(chunks));
		REQUIRE(stream.is_valid());
		CHECK(stream->get_data().is_empty());
	}

	SUBCASE("Unknown chunks are skipped, including their pad byte") {
		Vector<uint8_t> chunks = make_fmt_chunk(spec);
		chunks.append_array(make_chunk("junk", text_bytes("odd")));
		chunks.append_array(make_chunk("data", make_pcm16_payload({ 4, 5 })));
		const Ref<AudioStreamWAV> stream = load_wav(make_riff(chunks));
		REQUIRE(stream.is_valid());
		CHECK(read_samples(stream) == Vector<int>{ 4, 5 });
	}

	UNMUTE_ERROR_PRINTING;
}

// Mixes a stream from its start until it has produced `in_blocks` blocks of 1000 frames.
Vector<AudioFrame> play_blocks(const Ref<AudioStreamWAV> &in_stream, int in_blocks, bool &out_still_playing) {
	Ref<AudioStreamPlayback> playback = in_stream->instantiate_playback();
	REQUIRE(playback.is_valid());
	playback->start(0.0);

	Vector<AudioFrame> played;
	Vector<AudioFrame> block;
	block.resize(1000);
	for (int i = 0; i < in_blocks; i++) {
		playback->mix(block.ptrw(), 1.0f, 1000);
		played.append_array(block);
	}
	out_still_playing = playback->is_playing();
	return played;
}

float loudest_frame(const Vector<AudioFrame> &in_frames, int in_from, int in_to) {
	float loudest = 0;
	for (int i = in_from; i < in_to; i++) {
		loudest = MAX(loudest, MAX(Math::abs(in_frames[i].left), Math::abs(in_frames[i].right)));
	}
	return loudest;
}

TEST_CASE("[Audio][AudioStreamWAV] A sample that does not loop plays once and goes quiet") {
	Ref<AudioStreamWAV> stream;
	stream.instantiate();
	stream->set_format(AudioStreamWAV::FORMAT_16_BITS);
	Vector<int> loud;
	for (int i = 0; i < 200; i++) {
		loud.push_back(16384);
	}
	stream->set_data(make_pcm16_payload(loud));

	bool still_playing = true;
	const Vector<AudioFrame> played = play_blocks(stream, 4, still_playing);
	CHECK(loudest_frame(played, 0, 150) > 0.4f);
	CHECK(loudest_frame(played, 1000, 4000) == 0.0f);
	CHECK_FALSE(still_playing);
}

TEST_CASE("[Audio][AudioStreamWAV] A forward loop keeps playing") {
	Ref<AudioStreamWAV> stream;
	stream.instantiate();
	stream->set_format(AudioStreamWAV::FORMAT_16_BITS);
	Vector<int> loud;
	for (int i = 0; i < 200; i++) {
		loud.push_back(16384);
	}
	stream->set_data(make_pcm16_payload(loud));
	stream->set_loop_mode(AudioStreamWAV::LOOP_FORWARD);
	stream->set_loop_begin(0);
	stream->set_loop_end(199);

	bool still_playing = false;
	const Vector<AudioFrame> played = play_blocks(stream, 4, still_playing);
	CHECK(loudest_frame(played, 3000, 4000) > 0.4f);
	CHECK(still_playing);
}

TEST_CASE("[Audio][AudioStreamWAV] Stereo playback keeps the channels apart") {
	Ref<AudioStreamWAV> stream;
	stream.instantiate();
	stream->set_format(AudioStreamWAV::FORMAT_16_BITS);
	stream->set_stereo(true);
	Vector<int> left_only;
	for (int i = 0; i < 200; i++) {
		left_only.push_back(16384);
		left_only.push_back(0);
	}
	stream->set_data(make_pcm16_payload(left_only));

	bool still_playing = true;
	const Vector<AudioFrame> played = play_blocks(stream, 1, still_playing);
	float right_peak = 0;
	for (int i = 0; i < 150; i++) {
		right_peak = MAX(right_peak, Math::abs(played[i].right));
	}
	CHECK(loudest_frame(played, 0, 150) > 0.4f);
	CHECK(right_peak == 0.0f);
}

TEST_CASE("[Audio][AudioStreamWAV] Compressed samples play") {
	const int frames = 4000;
	FormatSpec spec;
	const Vector<uint8_t> tone = make_test_tone(AudioStreamWAV::FORMAT_16_BITS, false, TEST_RATE, frames);
	Dictionary options;

	SUBCASE("IMA ADPCM") {
		options["compress/mode"] = 1;
	}

	SUBCASE("QOA") {
		options["compress/mode"] = 2;
	}

	const Ref<AudioStreamWAV> stream = load_wav(make_wav(spec, tone), options);
	REQUIRE(stream.is_valid());

	bool still_playing = false;
	const Vector<AudioFrame> played = play_blocks(stream, 1, still_playing);
	CHECK(loudest_frame(played, 0, 1000) > 0.5f);
}

} // namespace TestAudioStreamWAV
