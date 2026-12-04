/**************************************************************************/
/*  audio_stream_wav.cpp                                                  */

#include "audio_stream_wav.h"

#include "core/io/file_access.h"
#include "core/object/class_registry.h"
#include "systems/audio/audio_system.h"

namespace WavPlayback {

// A source turns a frame number into one left and one right sample on the
// 16 bit scale. The mixer only needs to know how to step through frames, so
// every format hides its storage behind this one call.
template <typename Sample, bool IsStereo>
struct PcmSource {
	// 8 bit samples are widened to the 16 bit range.
	static constexpr int32_t SCALE = sizeof(Sample) == 1 ? 256 : 1;

	const Sample *samples;

	void read(int64_t in_frame, int32_t &out_left, int32_t &out_right) const {
		const int64_t at = IsStereo ? in_frame * 2 : in_frame;
		out_left = samples[at] * SCALE;
		out_right = IsStereo ? samples[at + 1] * SCALE : out_left;
	}
};

template <bool IsStereo>
struct ImaSource {
	WavCodecs::ImaAdpcmDecoder &decoder;
	const uint8_t *bytes;

	void read(int64_t in_frame, int32_t &out_left, int32_t &out_right) const {
		decoder.decode_up_to(in_frame, bytes, IsStereo ? 2 : 1);
		out_left = decoder.get_predicted_sample(0);
		out_right = IsStereo ? decoder.get_predicted_sample(1) : out_left;
	}
};

template <bool IsStereo>
struct QoaSource {
	WavCodecs::QoaDecoder &decoder;
	const uint8_t *bytes;

	void read(int64_t in_frame, int32_t &out_left, int32_t &out_right) const {
		decoder.read(bytes, in_frame, IsStereo, out_left, out_right);
	}
};

// Reads `in_count` frames, `in_step` frames apart, starting at `io_offset`.
template <typename Source>
void write_frames(const Source &in_source, int64_t &io_offset, int in_step, int in_count, AudioFrame *out_frames) {
	for (int i = 0; i < in_count; i++) {
		int32_t left = 0;
		int32_t right = 0;
		in_source.read(io_offset, left, right);
		out_frames[i].left = left / 32767.0;
		out_frames[i].right = right / 32767.0;
		io_offset += in_step;
	}
}

void write_silence(AudioFrame *out_frames, int in_count) {
	for (int i = 0; i < in_count; i++) {
		out_frames[i] = AudioFrame(0, 0);
	}
}

} // namespace WavPlayback

template <bool IsStereo>
void AudioStreamPlaybackWAV::decode_frames(AudioFrame *out_frames, int in_count) {
	const uint8_t *bytes = base->data.ptr();
	switch (base->format) {
		case AudioStreamWAV::FORMAT_8_BITS:
			WavPlayback::write_frames(WavPlayback::PcmSource<int8_t, IsStereo>{ reinterpret_cast<const int8_t *>(bytes) }, offset, sign, in_count, out_frames);
			break;
		case AudioStreamWAV::FORMAT_16_BITS:
			WavPlayback::write_frames(WavPlayback::PcmSource<int16_t, IsStereo>{ reinterpret_cast<const int16_t *>(bytes) }, offset, sign, in_count, out_frames);
			break;
		case AudioStreamWAV::FORMAT_IMA_ADPCM:
			WavPlayback::write_frames(WavPlayback::ImaSource<IsStereo>{ ima, bytes }, offset, sign, in_count, out_frames);
			break;
		case AudioStreamWAV::FORMAT_QOA:
			WavPlayback::write_frames(WavPlayback::QoaSource<IsStereo>{ qoa, bytes }, offset, sign, in_count, out_frames);
			break;
	}
}

AudioStreamPlaybackWAV::Window AudioStreamPlaybackWAV::make_window() const {
	const bool loops = base->loop_mode != AudioStreamWAV::LOOP_DISABLED;

	Window window;
	window.length = base->get_frame_count();
	window.loop_mode = base->loop_mode;
	// Loop points come from the file or a script and may lie past the data.
	const int64_t last_frame = window.length - 1;
	window.loop_begin = CLAMP((int64_t)base->loop_begin, (int64_t)0, last_frame);
	window.loop_end = CLAMP((int64_t)base->loop_end, (int64_t)0, last_frame);
	window.begin_limit = loops ? window.loop_begin : 0;
	window.end_limit = loops ? window.loop_end : window.length - 1;
	return window;
}

void AudioStreamPlaybackWAV::handle_backward_edge(const Window &in_window) {
	const bool passed_loop_begin = in_window.loop_mode != AudioStreamWAV::LOOP_DISABLED && offset < in_window.loop_begin;
	if (!passed_loop_begin) {
		// Without a loop to wrap into, playing past the first frame ends the sound.
		if (offset < 0) {
			active = false;
		}
		return;
	}

	const int64_t overshoot = in_window.loop_begin - offset;
	if (in_window.loop_mode == AudioStreamWAV::LOOP_PINGPONG) {
		offset = in_window.loop_begin + overshoot;
		sign = -sign;
	} else {
		offset = in_window.loop_end - overshoot;
	}
}

void AudioStreamPlaybackWAV::handle_forward_edge(const Window &in_window) {
	const bool passed_loop_end = in_window.loop_mode != AudioStreamWAV::LOOP_DISABLED && offset >= in_window.loop_end;
	if (!passed_loop_end) {
		if ((uint64_t)offset >= (uint64_t)in_window.length) {
			active = false;
		}
		return;
	}

	const int64_t overshoot = offset - in_window.loop_end;
	if (in_window.loop_mode == AudioStreamWAV::LOOP_PINGPONG) {
		offset = in_window.loop_end - overshoot;
		sign = -sign;
	} else if (base->format == AudioStreamWAV::FORMAT_IMA_ADPCM) {
		// An ADPCM stream cannot jump, so it goes back to the state it had at the loop start.
		ima.return_to_remembered_state();
		offset = in_window.loop_begin;
	} else {
		offset = in_window.loop_begin + overshoot;
	}
}

int AudioStreamPlaybackWAV::_mix_internal(AudioFrame *in_buffer_arg, int in_frames) {
	if (base->get_frame_count() == 0 || !active) {
		WavPlayback::write_silence(in_buffer_arg, in_frames);
		return 0;
	}

	if (base->loop_mode == AudioStreamWAV::LOOP_BACKWARD) {
		sign = -1;
	}

	Window window = make_window();
	if (base->format == AudioStreamWAV::FORMAT_IMA_ADPCM && base->loop_mode != AudioStreamWAV::LOOP_DISABLED) {
		// The decoder cannot play backwards, so every ADPCM loop runs forward from the saved state.
		ima.remember_state_at(window.loop_begin);
		window.loop_mode = AudioStreamWAV::LOOP_FORWARD;
	}

	AudioFrame *next_frame = in_buffer_arg;
	int frames_left = in_frames;
	while (frames_left > 0) {
		if (sign < 0) {
			handle_backward_edge(window);
		} else {
			handle_forward_edge(window);
		}
		if (!active) {
			break;
		}

		// Play up to the nearest edge, so the edge rules run once per stretch and not once per frame.
		const int64_t limit = sign < 0 ? window.begin_limit : window.end_limit;
		const int64_t frames_to_limit = (limit - offset) / sign + 1;
		const int count = (int)MIN(frames_to_limit, (int64_t)frames_left);
		if (count <= 0) {
			active = false;
			break;
		}

		if (base->stereo) {
			decode_frames<true>(next_frame, count);
		} else {
			decode_frames<false>(next_frame, count);
		}
		next_frame += count;
		frames_left -= count;
	}

	WavPlayback::write_silence(next_frame, frames_left);
	return in_frames - frames_left;
}

float AudioStreamPlaybackWAV::get_stream_sampling_rate() {
	return base->mix_rate;
}

void AudioStreamPlaybackWAV::start(double in_from_pos) {
	if (base->format == AudioStreamWAV::FORMAT_IMA_ADPCM) {
		// ADPCM can only be decoded from the beginning, so it cannot start part way in.
		ima.restart();
		offset = 0;
	} else {
		seek(in_from_pos);
	}

	sign = 1;
	active = true;
	begin_resample();
}

void AudioStreamPlaybackWAV::stop() {
	active = false;
}

bool AudioStreamPlaybackWAV::is_playing() const {
	return active;
}

int AudioStreamPlaybackWAV::get_loop_count() const {
	return 0;
}

double AudioStreamPlaybackWAV::get_playback_position() const {
	return double(offset) / base->mix_rate;
}

void AudioStreamPlaybackWAV::seek(double in_time) {
	if (base->format == AudioStreamWAV::FORMAT_IMA_ADPCM) {
		return;
	}

	// Stay just inside the sample so a seek to the end still has a frame to play.
	const double length = base->get_length();
	if (in_time < 0) {
		in_time = 0;
	} else if (in_time >= length) {
		in_time = length - 0.001;
	}

	offset = int64_t(in_time * base->mix_rate);
}

void AudioStreamPlaybackWAV::tag_used_streams() {
	base->tag_used(get_playback_position());
}

void AudioStreamPlaybackWAV::set_is_sample(bool in_is_sample) {
	as_sample = in_is_sample;
}

bool AudioStreamPlaybackWAV::get_is_sample() const {
	return as_sample;
}

Ref<AudioSamplePlayback> AudioStreamPlaybackWAV::get_sample_playback() const {
	return sample_playback;
}

void AudioStreamPlaybackWAV::set_sample_playback(const Ref<AudioSamplePlayback> &in_playback) {
	sample_playback = in_playback;
	if (sample_playback.is_valid()) {
		sample_playback->stream_playback = Ref<AudioStreamPlayback>(this);
	}
}

void AudioStreamWAV::set_format(Format in_format_arg) {
	format = in_format_arg;
}

AudioStreamWAV::Format AudioStreamWAV::get_format() const {
	return format;
}

void AudioStreamWAV::set_loop_mode(LoopMode in_loop_mode) {
	loop_mode = in_loop_mode;
}

AudioStreamWAV::LoopMode AudioStreamWAV::get_loop_mode() const {
	return loop_mode;
}

void AudioStreamWAV::set_loop_begin(int in_frame_arg) {
	loop_begin = in_frame_arg;
}

int AudioStreamWAV::get_loop_begin() const {
	return loop_begin;
}

void AudioStreamWAV::set_loop_end(int in_frame_arg) {
	loop_end = in_frame_arg;
}

int AudioStreamWAV::get_loop_end() const {
	return loop_end;
}

void AudioStreamWAV::set_mix_rate(int in_hz) {
	RETURN_IF(in_hz == 0);
	mix_rate = in_hz;
}

int AudioStreamWAV::get_mix_rate() const {
	return mix_rate;
}

void AudioStreamWAV::set_stereo(bool in_enable) {
	stereo = in_enable;
}

bool AudioStreamWAV::is_stereo() const {
	return stereo;
}

void AudioStreamWAV::set_tags(const Dictionary &in_tags) {
	tags = in_tags;
}

Dictionary AudioStreamWAV::get_tags() const {
	return tags;
}

uint64_t AudioStreamWAV::get_frame_count() const {
	uint64_t sample_count = 0;
	switch (format) {
		case FORMAT_8_BITS:
			sample_count = data.size();
			break;
		case FORMAT_16_BITS:
			sample_count = data.size() / 2;
			break;
		case FORMAT_IMA_ADPCM:
			sample_count = data.size() * 2;
			break;
		case FORMAT_QOA: {
			qoa_desc header = {};
			qoa_decode_header(data.ptr(), (int)data.size(), &header);
			sample_count = (uint64_t)header.samples * header.channels;
		} break;
	}
	return stereo ? sample_count / 2 : sample_count;
}

double AudioStreamWAV::get_length() const {
	return double(get_frame_count()) / mix_rate;
}

bool AudioStreamWAV::is_monophonic() const {
	return false;
}

void AudioStreamWAV::set_data(const Vector<uint8_t> &in_data_arg) {
	// The mixer thread reads `data`, so it must not run while the data is replaced.
	AudioSystem::get_singleton()->lock();
	data = in_data_arg;
	AudioSystem::get_singleton()->unlock();
}

Vector<uint8_t> AudioStreamWAV::get_data() const {
	return Vector<uint8_t>(data);
}

namespace WavSave {

struct PcmFormat {
	uint32_t channel_count;
	uint32_t bytes_per_sample;
	uint32_t sample_rate;
	uint32_t data_bytes;
};

// The 44 byte header of a PCM .wav file. Sizes count from the end of the
// RIFF size field, which is why the file size is the data size plus 36.
void write_header(FileAccess &io_file, const PcmFormat &in_format) {
	const uint32_t pcm_format_code = 1;
	const uint32_t format_chunk_bytes = 16;

	io_file.store_string("RIFF");
	io_file.store_32(in_format.data_bytes + 36);
	io_file.store_string("WAVE");
	io_file.store_string("fmt ");
	io_file.store_32(format_chunk_bytes);
	io_file.store_16(pcm_format_code);
	io_file.store_16(in_format.channel_count);
	io_file.store_32(in_format.sample_rate);
	io_file.store_32(in_format.sample_rate * in_format.channel_count * in_format.bytes_per_sample);
	io_file.store_16(in_format.channel_count * in_format.bytes_per_sample);
	io_file.store_16(in_format.bytes_per_sample * 8);
	io_file.store_string("data");
	io_file.store_32(in_format.data_bytes);
}

} // namespace WavSave

Error AudioStreamWAV::save_to_wav(const String &in_path) {
	if (format == FORMAT_IMA_ADPCM || format == FORMAT_QOA) {
		PRINT_WARNING("Saving IMA_ADPCM and QOA samples is not supported yet");
		return ERR_UNAVAILABLE;
	}

	const uint64_t data_bytes = data.size();
	RETURN_VALUE_IF_MSG(data_bytes > UINT32_MAX - 36, ERR_FILE_CANT_WRITE, "Data size exceeds maximum WAV file size of 4 GiB.");

	String file_path = in_path;
	if (!file_path.to_lower().ends_with(".wav")) {
		file_path += ".wav";
	}
	Ref<FileAccess> file = FileAccess::open(file_path, FileAccess::WRITE);
	RETURN_VALUE_IF(file.is_null(), ERR_FILE_CANT_WRITE);

	WavSave::PcmFormat pcm;
	pcm.channel_count = stereo ? 2 : 1;
	pcm.bytes_per_sample = format == FORMAT_8_BITS ? 1 : 2;
	pcm.sample_rate = mix_rate;
	pcm.data_bytes = (uint32_t)data_bytes;
	WavSave::write_header(*file.ptr(), pcm);

	if (format == FORMAT_8_BITS) {
		// Memory holds 8 bit samples as signed values and the file format holds them unsigned.
		Vector<uint8_t> unsigned_samples;
		unsigned_samples.resize(data_bytes);
		for (uint64_t i = 0; i < data_bytes; i++) {
			unsigned_samples.write[i] = data[i] + 128;
		}
		file->store_buffer(unsigned_samples);
	} else {
		// Both sides are little endian, and a trailing half sample is dropped.
		file->store_buffer(data.ptr(), data_bytes / 2 * 2);
	}

	return OK;
}

Ref<AudioStreamPlayback> AudioStreamWAV::instantiate_playback() {
	Ref<AudioStreamPlaybackWAV> playback;
	playback.instantiate();
	playback->base = Ref<AudioStreamWAV>(this);

	if (format == FORMAT_QOA) {
		RETURN_VALUE_IF(!playback->qoa.open(data.ptr(), data.size()), Ref<AudioStreamPlayback>());
	}

	return playback;
}

Ref<AudioSample> AudioStreamWAV::generate_sample() const {
	// AudioSample lists its loop modes in the same order as this class does.
	static const AudioSample::LoopMode SAMPLE_LOOP_MODES[] = {
		AudioSample::LoopMode::LOOP_DISABLED,
		AudioSample::LoopMode::LOOP_FORWARD,
		AudioSample::LoopMode::LOOP_PINGPONG,
		AudioSample::LoopMode::LOOP_BACKWARD,
	};

	Ref<AudioSample> sample;
	sample.instantiate();
	sample->stream = this;
	if ((unsigned)loop_mode < std_size(SAMPLE_LOOP_MODES)) {
		sample->loop_mode = SAMPLE_LOOP_MODES[loop_mode];
	}
	sample->loop_begin = loop_begin;
	sample->loop_end = loop_end;
	sample->sample_rate = mix_rate;
	return sample;
}

void AudioStreamWAV::register_members() {
	ClassRegistry::bind_static_method("AudioStreamWAV", D_METHOD("load_from_buffer", "stream_data", "options"), &AudioStreamWAV::load_from_buffer, DEFVAL(Dictionary()));
	ClassRegistry::bind_static_method("AudioStreamWAV", D_METHOD("load_from_file", "path", "options"), &AudioStreamWAV::load_from_file, DEFVAL(Dictionary()));

	ClassRegistry::bind_method(D_METHOD("set_data", "data"), &AudioStreamWAV::set_data);
	ClassRegistry::bind_method(D_METHOD("get_data"), &AudioStreamWAV::get_data);

	ClassRegistry::bind_method(D_METHOD("set_format", "format"), &AudioStreamWAV::set_format);
	ClassRegistry::bind_method(D_METHOD("get_format"), &AudioStreamWAV::get_format);

	ClassRegistry::bind_method(D_METHOD("set_loop_mode", "loop_mode"), &AudioStreamWAV::set_loop_mode);
	ClassRegistry::bind_method(D_METHOD("get_loop_mode"), &AudioStreamWAV::get_loop_mode);

	ClassRegistry::bind_method(D_METHOD("set_loop_begin", "loop_begin"), &AudioStreamWAV::set_loop_begin);
	ClassRegistry::bind_method(D_METHOD("get_loop_begin"), &AudioStreamWAV::get_loop_begin);

	ClassRegistry::bind_method(D_METHOD("set_loop_end", "loop_end"), &AudioStreamWAV::set_loop_end);
	ClassRegistry::bind_method(D_METHOD("get_loop_end"), &AudioStreamWAV::get_loop_end);

	ClassRegistry::bind_method(D_METHOD("set_mix_rate", "mix_rate"), &AudioStreamWAV::set_mix_rate);
	ClassRegistry::bind_method(D_METHOD("get_mix_rate"), &AudioStreamWAV::get_mix_rate);

	ClassRegistry::bind_method(D_METHOD("set_stereo", "stereo"), &AudioStreamWAV::set_stereo);
	ClassRegistry::bind_method(D_METHOD("is_stereo"), &AudioStreamWAV::is_stereo);

	ClassRegistry::bind_method(D_METHOD("set_tags", "tags"), &AudioStreamWAV::set_tags);
	ClassRegistry::bind_method(D_METHOD("get_tags"), &AudioStreamWAV::get_tags);

	ClassRegistry::bind_method(D_METHOD("save_to_wav", "path"), &AudioStreamWAV::save_to_wav);

	ADD_PROPERTY(PropertyInfo(Variant::PACKED_BYTE_ARRAY, "data", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR), "set_data", "get_data");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "format", PROPERTY_HINT_ENUM, "8-Bit,16-Bit,IMA ADPCM,Quite OK Audio"), "set_format", "get_format");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "loop_mode", PROPERTY_HINT_ENUM, "Disabled,Forward,Ping-Pong,Backward"), "set_loop_mode", "get_loop_mode");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "loop_begin"), "set_loop_begin", "get_loop_begin");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "loop_end"), "set_loop_end", "get_loop_end");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "mix_rate"), "set_mix_rate", "get_mix_rate");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "stereo"), "set_stereo", "is_stereo");
	ADD_PROPERTY(PropertyInfo(Variant::DICTIONARY, "tags", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR), "set_tags", "get_tags");

	BIND_ENUM_VALUE(FORMAT_8_BITS);
	BIND_ENUM_VALUE(FORMAT_16_BITS);
	BIND_ENUM_VALUE(FORMAT_IMA_ADPCM);
	BIND_ENUM_VALUE(FORMAT_QOA);

	BIND_ENUM_VALUE(LOOP_DISABLED);
	BIND_ENUM_VALUE(LOOP_FORWARD);
	BIND_ENUM_VALUE(LOOP_PINGPONG);
	BIND_ENUM_VALUE(LOOP_BACKWARD);
}
