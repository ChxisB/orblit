/**************************************************************************/
/*  audio_stream_wav_loader.cpp                                           */

#include "core/containers/hash_map.h"
#include "core/io/file_access_memory.h"
#include "core/io/marshalls.h"
#include "scene/resources/audio/audio_stream_wav.h"

// Loading has three steps. The reader collects the format, the sample data,
// the loop points and the tags from the RIFF chunks. The conversions apply the
// import options to the float samples. The encoder packs them into the format
// that AudioStreamWAV stores.
namespace WavLoader {

constexpr float TRIM_DB_LIMIT = -50;
constexpr int TRIM_FADE_OUT_FRAMES = 500;

// The header size does not count the 8 bytes of the "RIFF" tag and the size field.
constexpr int RIFF_SIZE_FIELD_OFFSET = 8;

constexpr uint16_t FORMAT_CODE_PCM = 1;
constexpr uint16_t FORMAT_CODE_IEEE_FLOAT = 3;

// The values of the importer's `edit/loop_mode` option.
constexpr int LOOP_OPTION_DETECT_FROM_FILE = 0;
constexpr int LOOP_OPTION_FIRST_FORCED_MODE = 2;

// The values of the importer's `compress/mode` option.
constexpr int COMPRESS_IMA_ADPCM = 1;
constexpr int COMPRESS_QOA = 2;

constexpr const char *PCM_BIT_DEPTH_ERROR = "Invalid amount of bits in the sample (should be one of 8, 16, 24 or 32).";

// Everything the importer options can ask for, read once at the start.
struct ImportSettings {
	int loop_mode_option = 0;
	int64_t loop_begin = 0;
	int64_t loop_end = 0;
	bool normalize = false;
	bool trim = false;
	bool limit_rate = false;
	uint32_t max_rate = 0;
	bool force_mono = false;
	bool force_8_bit = false;
	int compress_mode = 0;

	explicit ImportSettings(const Dictionary &in_options) {
		loop_mode_option = in_options.get("edit/loop_mode", 0);
		loop_begin = in_options.get("edit/loop_begin", 0);
		loop_end = in_options.get("edit/loop_end", 0);
		normalize = in_options.get("edit/normalize", false);
		trim = in_options.get("edit/trim", false);
		limit_rate = in_options.get("force/max_rate", false);
		max_rate = in_options.get("force/max_rate_hz", 0);
		force_mono = in_options.get("force/mono", false);
		force_8_bit = in_options.get("force/8_bit", false);
		compress_mode = in_options.get("compress/mode", 0);
	}
};

// What the file holds, with the samples already converted to floats from -1 to 1.
struct Contents {
	uint16_t format_code = FORMAT_CODE_PCM;
	uint16_t channels = 0;
	uint16_t bits = 0;
	uint32_t rate = 0;
	bool has_format = false;
	bool has_data = false;

	AudioStreamWAV::LoopMode loop_mode = AudioStreamWAV::LOOP_DISABLED;
	int64_t loop_begin = 0;
	int64_t loop_end = 0;

	int64_t frames = 0;
	Vector<float> samples;

	// The tags of a LIST/INFO chunk by their four letter id.
	HashMap<String, String> info_tags;
};

// A four letter chunk id. The extra character keeps it a valid C string.
struct FourCC {
	char text[5] = {};

	bool is(const char *in_id) const {
		return memcmp(text, in_id, 4) == 0;
	}
};

FourCC read_four_cc(FileAccess &io_file) {
	FourCC id;
	io_file.get_buffer((uint8_t *)id.text, 4);
	return id;
}

// Prints why the buffer is not a WAV file and returns false when it is not.
bool read_riff_header(FileAccess &io_file) {
	const FourCC riff = read_four_cc(io_file);
	if (!riff.is("RIFF")) {
		PRINT_ERROR(vformat("Not a WAV file. File should start with 'RIFF', but found '%s', in file of size %d bytes", riff.text, io_file.get_length()));
		return false;
	}

	const uint32_t expected_size = io_file.get_32() + RIFF_SIZE_FIELD_OFFSET;
	const uint64_t file_size = io_file.get_length();
	if (file_size != expected_size) {
		PRINT_WARNING(vformat("File size %d is %s than the expected size %d.", file_size, file_size > expected_size ? "larger" : "smaller", expected_size));
	}

	const FourCC wave = read_four_cc(io_file);
	if (!wave.is("WAVE")) {
		PRINT_ERROR(vformat("Not a WAV file. Header should contain 'WAVE', but found '%s', in file of size %d bytes", wave.text, io_file.get_length()));
		return false;
	}
	return true;
}

// Returns what is wrong with the sample size, or null when it can be read.
const char *find_bit_depth_problem(uint16_t in_format_code, uint16_t in_bits) {
	if (in_bits % 8 != 0 || in_bits == 0) {
		return PCM_BIT_DEPTH_ERROR;
	}
	if (in_format_code == FORMAT_CODE_IEEE_FLOAT) {
		return (in_bits == 32 || in_bits == 64) ? nullptr : "Invalid amount of bits in the IEEE float sample (should be 32 or 64).";
	}
	return in_bits > 32 ? PCM_BIT_DEPTH_ERROR : nullptr;
}

// One reader per sample layout. The decode loop is a template on the reader,
// so the compiler inlines the conversion into the loop.
struct Unsigned8Reader {
	static constexpr int BYTES = 1;
	static float read(const uint8_t *in_bytes) {
		return int8_t(in_bytes[0] - 128) / 128.f;
	}
};

struct Signed16Reader {
	static constexpr int BYTES = 2;
	static float read(const uint8_t *in_bytes) {
		return int16_t(decode_uint16(in_bytes)) / 32768.f;
	}
};

// Samples of 24 and 32 bits are cut down to their top 16 bits.
struct Signed24Reader {
	static constexpr int BYTES = 3;
	static float read(const uint8_t *in_bytes) {
		const uint32_t value = (uint32_t)in_bytes[0] | ((uint32_t)in_bytes[1] << 8) | ((uint32_t)in_bytes[2] << 16);
		return (int32_t(value << 8) >> 16) / 32768.f;
	}
};

struct Signed32Reader {
	static constexpr int BYTES = 4;
	static float read(const uint8_t *in_bytes) {
		return (int32_t(decode_uint32(in_bytes)) >> 16) / 32768.f;
	}
};

struct Float32Reader {
	static constexpr int BYTES = 4;
	static float read(const uint8_t *in_bytes) {
		return decode_float(in_bytes);
	}
};

struct Float64Reader {
	static constexpr int BYTES = 8;
	static float read(const uint8_t *in_bytes) {
		return decode_double(in_bytes);
	}
};

template <typename Reader>
void convert_samples(const uint8_t *in_bytes, uint64_t in_count, float *out_samples) {
	for (uint64_t i = 0; i < in_count; i++) {
		out_samples[i] = Reader::read(in_bytes + i * Reader::BYTES);
	}
}

// The bit depth has been checked already, so every case that can happen is listed.
void convert_samples_of_format(const Contents &in_contents, const uint8_t *in_bytes, uint64_t in_count, float *out_samples) {
	if (in_contents.format_code == FORMAT_CODE_IEEE_FLOAT) {
		if (in_contents.bits == 32) {
			convert_samples<Float32Reader>(in_bytes, in_count, out_samples);
		} else {
			convert_samples<Float64Reader>(in_bytes, in_count, out_samples);
		}
		return;
	}

	switch (in_contents.bits) {
		case 8:
			convert_samples<Unsigned8Reader>(in_bytes, in_count, out_samples);
			break;
		case 16:
			convert_samples<Signed16Reader>(in_bytes, in_count, out_samples);
			break;
		case 24:
			convert_samples<Signed24Reader>(in_bytes, in_count, out_samples);
			break;
		default:
			convert_samples<Signed32Reader>(in_bytes, in_count, out_samples);
			break;
	}
}

enum ChunkResult {
	CHUNK_DONE,
	STOP_READING,
	READ_FAILED,
};

struct Chunk {
	FourCC id;
	uint32_t size = 0;
	// Where the chunk body starts, which is also where to measure its size from.
	uint32_t body = 0;
};

// Walks the chunks that follow the RIFF header and fills in the Contents.
class ChunkReader {
	FileAccess &file;
	Contents &contents;
	const uint64_t file_size;
	const bool detect_loop;

	ChunkResult read_format();
	ChunkResult read_data(const Chunk &in_chunk);
	void read_loop();
	ChunkResult read_list(const Chunk &in_chunk);
	bool read_info_entry();
	ChunkResult read_chunk(const Chunk &in_chunk);

public:
	ChunkReader(FileAccess &io_file, Contents &out_contents, bool in_detect_loop) :
			file(io_file), contents(out_contents), file_size(io_file.get_length()), detect_loop(in_detect_loop) {}

	// Returns false when the file cannot be used. A file that ends early is still usable.
	bool read_all();
};

ChunkResult ChunkReader::read_format() {
	contents.format_code = file.get_16();
	if (contents.format_code != FORMAT_CODE_PCM && contents.format_code != FORMAT_CODE_IEEE_FLOAT) {
		PRINT_ERROR("Format not supported for WAVE file (not PCM). Save WAVE files as uncompressed PCM or IEEE float instead.");
		return READ_FAILED;
	}

	contents.channels = file.get_16();
	if (contents.channels != 1 && contents.channels != 2) {
		PRINT_ERROR("Format not supported for WAVE file (not stereo or mono).");
		return READ_FAILED;
	}

	contents.rate = file.get_32();
	file.get_32(); // Average bytes per second, which follows from the other fields.
	file.get_16(); // Block alignment, which follows from the other fields.
	contents.bits = file.get_16();

	const char *problem = find_bit_depth_problem(contents.format_code, contents.bits);
	if (problem) {
		PRINT_ERROR(problem);
		return READ_FAILED;
	}

	contents.has_format = true;
	return CHUNK_DONE;
}

ChunkResult ChunkReader::read_data(const Chunk &in_chunk) {
	contents.has_data = true;
	if (!contents.has_format) {
		PRINT_ERROR("'data' chunk before 'format' chunk found.");
		return STOP_READING;
	}

	// A chunk that claims more bytes than the file holds is cut to what is there.
	const uint64_t bytes_in_file = file_size - in_chunk.body;
	uint64_t byte_count = in_chunk.size;
	if (bytes_in_file < in_chunk.size) {
		PRINT_WARNING("Data chunk size is smaller than expected. Proceeding with actual data size.");
		byte_count = bytes_in_file;
	}

	const uint64_t bytes_per_sample = contents.bits / 8;
	contents.frames = byte_count / contents.channels / bytes_per_sample;
	const uint64_t sample_count = contents.frames * contents.channels;
	RETURN_VALUE_IF(contents.samples.resize(sample_count) != OK, READ_FAILED);

	Vector<uint8_t> bytes;
	RETURN_VALUE_IF(bytes.resize(sample_count * bytes_per_sample) != OK, READ_FAILED);
	file.get_buffer(bytes.ptrw(), bytes.size());
	convert_samples_of_format(contents, bytes.ptr(), sample_count, contents.samples.ptrw());
	return CHUNK_DONE;
}

void ChunkReader::read_loop() {
	// Skipped: nine fields about the instrument and the sampler, then the id of the first loop.
	for (int i = 0; i < 10; i++) {
		file.get_32();
	}

	// Loop types above 2 are reserved or sampler specific, so they leave the loop unset.
	static const AudioStreamWAV::LoopMode LOOP_TYPES[] = {
		AudioStreamWAV::LOOP_FORWARD,
		AudioStreamWAV::LOOP_PINGPONG,
		AudioStreamWAV::LOOP_BACKWARD,
	};
	const uint32_t loop_type = file.get_32();
	if (loop_type < std_size(LOOP_TYPES)) {
		contents.loop_mode = LOOP_TYPES[loop_type];
		contents.loop_begin = file.get_32();
		contents.loop_end = file.get_32();
	}
}

bool ChunkReader::read_info_entry() {
	const FourCC id = read_four_cc(file);
	const uint32_t text_size = file.get_32();
	if (text_size == 0) {
		return true;
	}

	Vector<char> text;
	RETURN_VALUE_IF(text.resize_initialized(text_size) != OK, false);
	file.get_buffer((uint8_t *)text.ptrw(), text_size);

	// Entries are padded to an even length.
	if (text_size & 1) {
		file.get_8();
	}

	// The text is ASCII, which UTF-8 contains.
	String tag;
	tag.append_utf8(id.text, 4);
	String value;
	value.append_utf8(text.ptr(), text_size);
	contents.info_tags[tag] = value;
	return true;
}

ChunkResult ChunkReader::read_list(const Chunk &in_chunk) {
	const FourCC list_type = read_four_cc(file);
	if (!list_type.is("INFO")) {
		return CHUNK_DONE;
	}

	// An entry takes at least 8 bytes for its id and size, so reading stops once 8 or fewer are left.
	const uint32_t end_of_entries = in_chunk.body + in_chunk.size - 8;
	while (file.get_position() < end_of_entries) {
		BREAK_IF_MSG(file.eof_reached(), "EOF reached while reading INFO chunk.");
		if (!read_info_entry()) {
			return READ_FAILED;
		}
	}
	return CHUNK_DONE;
}

ChunkResult ChunkReader::read_chunk(const Chunk &in_chunk) {
	if (in_chunk.id.is("fmt ") && !contents.has_format) {
		return read_format();
	}
	if (in_chunk.id.is("data") && !contents.has_data) {
		return read_data(in_chunk);
	}
	if (in_chunk.id.is("smpl") && detect_loop) {
		read_loop();
	}
	if (in_chunk.id.is("LIST")) {
		return read_list(in_chunk);
	}
	return CHUNK_DONE;
}

bool ChunkReader::read_all() {
	while (!file.eof_reached()) {
		Chunk chunk;
		chunk.id = read_four_cc(file);
		chunk.size = file.get_32();
		chunk.body = file.get_position();
		if (file.eof_reached()) {
			break;
		}

		const ChunkResult result = read_chunk(chunk);
		if (result == READ_FAILED) {
			return false;
		}
		if (result == STOP_READING) {
			break;
		}

		// Every chunk starts at an even offset, so one with an odd size is followed by a padding byte.
		file.seek(chunk.body + chunk.size + (chunk.size & 1));
	}
	return true;
}

// Cubic resampling of interleaved float samples to a lower rate.
struct Resampler {
	const float *source;
	float *target;
	int channels;
	int64_t source_frames;
	int64_t target_frames;
	// How many source frames pass for every target frame.
	float step;

	void resample_channel(int in_channel) const {
		float fraction = 0.0;
		int64_t position = 0;

		for (int64_t i = 0; i < target_frames; i++) {
			const float before = source[MAX(0, position - 1) * channels + in_channel];
			const float current = source[MIN(source_frames - 1, position) * channels + in_channel];
			const float next = source[MIN(source_frames - 1, position + 1) * channels + in_channel];
			const float after = source[MIN(source_frames - 1, position + 2) * channels + in_channel];
			target[i * channels + in_channel] = Math::cubic_interpolate(current, next, before, after, fraction);

			// Keeping the fraction below one avoids losing precision as the position grows.
			fraction += step;
			const int64_t whole_frames = (int64_t)Math::floor(fraction);
			position += whole_frames;
			fraction -= whole_frames;
		}
	}
};

bool resample(Contents &io_contents, uint32_t in_target_rate) {
	const int64_t target_frames = (int64_t)(io_contents.frames * (float)in_target_rate / (float)io_contents.rate);

	Vector<float> resampled;
	RETURN_VALUE_IF(resampled.resize(target_frames * io_contents.channels) != OK, false);

	Resampler resampler;
	resampler.source = io_contents.samples.ptr();
	resampler.target = resampled.ptrw();
	resampler.channels = io_contents.channels;
	resampler.source_frames = io_contents.frames;
	resampler.target_frames = target_frames;
	resampler.step = (float)io_contents.rate / (float)in_target_rate;
	for (int c = 0; c < io_contents.channels; c++) {
		resampler.resample_channel(c);
	}

	if (io_contents.loop_mode != AudioStreamWAV::LOOP_DISABLED) {
		io_contents.loop_begin = (int64_t)(io_contents.loop_begin * (float)target_frames / (float)io_contents.frames);
		io_contents.loop_end = (int64_t)(io_contents.loop_end * (float)target_frames / (float)io_contents.frames);
	}

	io_contents.samples = resampled;
	io_contents.rate = in_target_rate;
	io_contents.frames = target_frames;
	return true;
}

// Scales the samples so the loudest one reaches full volume.
void normalize(Vector<float> &io_samples) {
	float loudest = 0.0;
	for (int64_t i = 0; i < io_samples.size(); i++) {
		loudest = MAX(loudest, Math::abs(io_samples[i]));
	}
	if (loudest <= 0) {
		return;
	}

	const float gain = 1.0 / loudest;
	float *samples = io_samples.ptrw();
	for (int64_t i = 0; i < io_samples.size(); i++) {
		samples[i] *= gain;
	}
}

struct FrameRange {
	int64_t first = 0;
	int64_t last = 0;
};

// Finds the first and the last frame that is louder than the silence limit.
FrameRange find_loud_frames(const Contents &in_contents) {
	const int channels = in_contents.channels;
	const float *samples = in_contents.samples.ptr();
	const float silence = Math::db_to_linear(TRIM_DB_LIMIT);

	// A file with no loud frame keeps this starting range. For stereo it is
	// half the file, because `frames` is divided by the channel count again.
	FrameRange range;
	range.last = (in_contents.frames / channels) - 1;

	bool found = false;
	const int64_t frame_count = in_contents.samples.size() / channels;
	for (int64_t i = 0; i < frame_count; i++) {
		float channel_sum = 0.0;
		for (int c = 0; c < channels; c++) {
			channel_sum += Math::abs(samples[i * channels + c]);
		}
		if (Math::abs(channel_sum / (float)channels) <= silence) {
			continue;
		}
		if (!found) {
			range.first = i;
			found = true;
		}
		range.last = i;
	}
	return range;
}

// Cuts the silence off both ends. The last frames fade to nothing so the cut does not click.
bool trim_silence(Contents &io_contents) {
	const FrameRange range = find_loud_frames(io_contents);
	if (range.first >= range.last) {
		return true;
	}

	const int channels = io_contents.channels;
	Vector<float> trimmed;
	RETURN_VALUE_IF(trimmed.resize((range.last - range.first) * channels) != OK, false);

	const float *samples = io_contents.samples.ptr();
	float *out = trimmed.ptrw();
	for (int64_t i = range.first; i < range.last; i++) {
		float fade = 1.0;
		if (range.last - i < TRIM_FADE_OUT_FRAMES) {
			fade = ((float)(range.last - i - 1) / (float)TRIM_FADE_OUT_FRAMES);
		}
		for (int c = 0; c < channels; c++) {
			out[(i - range.first) * channels + c] = samples[i * channels + c] * fade;
		}
	}

	io_contents.samples = trimmed;
	io_contents.frames = trimmed.size() / channels;
	return true;
}

// A negative position counts back from the end, so -1 selects the last frame.
int64_t resolve_loop_point(int64_t in_option, int64_t in_frames) {
	if (in_option >= 0) {
		return in_option;
	}
	return CLAMP(in_option + in_frames, 0, in_frames - 1);
}

bool mix_down_to_mono(Contents &io_contents) {
	Vector<float> mono;
	RETURN_VALUE_IF(mono.resize(io_contents.samples.size() / 2) != OK, false);

	const float *stereo = io_contents.samples.ptr();
	float *out = mono.ptrw();
	for (int64_t i = 0; i < io_contents.frames; i++) {
		out[i] = (stereo[i * 2 + 0] + stereo[i * 2 + 1]) / 2.0;
	}

	io_contents.samples = mono;
	io_contents.channels = 1;
	return true;
}

// Applies the importer options to the samples, in the order the editor lists them.
bool apply_import_settings(Contents &io_contents, const ImportSettings &in_settings) {
	if (in_settings.limit_rate && io_contents.rate > in_settings.max_rate && io_contents.frames > 0) {
		RETURN_VALUE_IF(!resample(io_contents, in_settings.max_rate), false);
	}
	if (in_settings.normalize) {
		normalize(io_contents.samples);
	}
	if (in_settings.trim && io_contents.loop_mode == AudioStreamWAV::LOOP_DISABLED && io_contents.channels > 0) {
		RETURN_VALUE_IF(!trim_silence(io_contents), false);
	}
	if (in_settings.loop_mode_option >= LOOP_OPTION_FIRST_FORCED_MODE) {
		// The options count one above AudioStreamWAV::LoopMode, because 0 detects and 1 disables.
		io_contents.loop_mode = (AudioStreamWAV::LoopMode)(in_settings.loop_mode_option - 1);
		io_contents.loop_begin = resolve_loop_point(in_settings.loop_begin, io_contents.frames);
		io_contents.loop_end = resolve_loop_point(in_settings.loop_end, io_contents.frames);
	}
	if (in_settings.force_mono && io_contents.channels == 2) {
		RETURN_VALUE_IF(!mix_down_to_mono(io_contents), false);
	}
	return true;
}

struct EncodedSamples {
	AudioStreamWAV::Format format = AudioStreamWAV::FORMAT_16_BITS;
	Vector<uint8_t> bytes;
};

bool encode_samples(const Contents &in_contents, const ImportSettings &in_settings, EncodedSamples &out_encoded) {
	if (in_settings.compress_mode == COMPRESS_IMA_ADPCM) {
		out_encoded.format = AudioStreamWAV::FORMAT_IMA_ADPCM;
		if (in_contents.channels == 1) {
			WavCodecs::encode_ima_adpcm(in_contents.samples, out_encoded.bytes);
		} else {
			WavCodecs::encode_ima_adpcm_stereo(in_contents.samples, out_encoded.bytes);
		}
		return true;
	}

	if (in_settings.compress_mode == COMPRESS_QOA) {
		qoa_desc header = {};
		header.samplerate = in_contents.rate;
		header.samples = in_contents.frames;
		header.channels = in_contents.channels;
		out_encoded.format = AudioStreamWAV::FORMAT_QOA;
		WavCodecs::encode_qoa(in_contents.samples, header, out_encoded.bytes);
		return true;
	}

	if (in_contents.bits != 8 && !in_settings.force_8_bit) {
		out_encoded.format = AudioStreamWAV::FORMAT_16_BITS;
		return WavCodecs::encode_pcm16(in_contents.samples, out_encoded.bytes);
	}
	out_encoded.format = AudioStreamWAV::FORMAT_8_BITS;
	return WavCodecs::encode_pcm8(in_contents.samples, out_encoded.bytes);
}

struct TagName {
	const char *wav_id;
	const char *name;
};

// The names the other audio streams use for the same tags.
// See https://wiki.hydrogenaudio.org/index.php?title=Tag_Mapping#Mapping_Tables
const TagName TAG_NAMES[] = {
	{ "IARL", "location" },
	{ "IART", "artist" },
	{ "ICMS", "organization" },
	{ "ICMT", "comment" },
	{ "ICNT", "releasecountry" },
	{ "ICOP", "copyright" },
	{ "ICRD", "date" },
	{ "IENC", "encodedby" },
	{ "IENG", "engineer" },
	{ "IFRM", "tracktotal" },
	{ "IGNR", "genre" },
	{ "IKEY", "keywords" },
	{ "ILNG", "language" },
	{ "IMED", "media" },
	{ "IMUS", "composer" },
	{ "INAM", "title" },
	{ "IPRD", "album" },
	{ "IPRO", "producer" },
	{ "IPRT", "tracknumber" },
	{ "ISBJ", "description" },
	{ "ISFT", "encoder" },
	{ "ISRF", "media" },
	{ "ITCH", "encodedby" },
	{ "ITRK", "tracknumber" },
	{ "IWRI", "author" },
	{ "TLEN", "length" },
};

// Tags without an entry in the table keep their WAV id.
String get_tag_name(const String &in_wav_id) {
	for (const TagName &tag : TAG_NAMES) {
		if (in_wav_id == tag.wav_id) {
			return tag.name;
		}
	}
	return in_wav_id;
}

// Two ids can share a name, in which case the one read last wins.
Dictionary make_tag_dictionary(const HashMap<String, String> &in_info_tags) {
	Dictionary tags;
	for (const KeyValue<String, String> &entry : in_info_tags) {
		tags[get_tag_name(entry.key)] = entry.value;
	}
	return tags;
}

} // namespace WavLoader

Ref<AudioStreamWAV> AudioStreamWAV::load_from_buffer(const Vector<uint8_t> &in_stream_data, const Dictionary &in_options) {
	Ref<FileAccessMemory> file;
	file.instantiate();
	const Error err = file->open_custom(in_stream_data.ptr(), in_stream_data.size());
	RETURN_VALUE_IF_MSG(err != OK, Ref<AudioStreamWAV>(), "Cannot create memfile for WAV file buffer.");
	RETURN_VALUE_IF(!WavLoader::read_riff_header(*file.ptr()), Ref<AudioStreamWAV>());

	const WavLoader::ImportSettings settings(in_options);

	// A loop in the file is only used when the importer is set to detect it.
	WavLoader::Contents contents;
	WavLoader::ChunkReader reader(*file.ptr(), contents, settings.loop_mode_option == WavLoader::LOOP_OPTION_DETECT_FROM_FILE);
	RETURN_VALUE_IF(!reader.read_all(), Ref<AudioStreamWAV>());
	RETURN_VALUE_IF(!WavLoader::apply_import_settings(contents, settings), Ref<AudioStreamWAV>());

	WavLoader::EncodedSamples encoded;
	RETURN_VALUE_IF(!WavLoader::encode_samples(contents, settings, encoded), Ref<AudioStreamWAV>());

	Ref<AudioStreamWAV> sample;
	sample.instantiate();
	sample->set_data(encoded.bytes);
	sample->set_format(encoded.format);
	sample->set_mix_rate(contents.rate);
	sample->set_loop_mode(contents.loop_mode);
	sample->set_loop_begin(contents.loop_begin);
	sample->set_loop_end(contents.loop_end);
	sample->set_stereo(contents.channels == 2);
	if (!contents.info_tags.is_empty()) {
		sample->set_tags(WavLoader::make_tag_dictionary(contents.info_tags));
	}
	return sample;
}

Ref<AudioStreamWAV> AudioStreamWAV::load_from_file(const String &in_path, const Dictionary &in_options) {
	const Vector<uint8_t> stream_data = FileAccess::get_file_as_bytes(in_path);
	RETURN_VALUE_IF_MSG(stream_data.is_empty(), Ref<AudioStreamWAV>(), vformat("Cannot open file '%s'.", in_path));
	return load_from_buffer(stream_data, in_options);
}
