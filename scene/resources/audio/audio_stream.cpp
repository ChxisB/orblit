/**************************************************************************/
/*  audio_stream.cpp                                                      */

#include "audio_stream.h"

#include "core/config/project_settings.h"
#include "core/object/class_registry.h"
#include "systems/audio/audio_driver.h"
#include "systems/audio/audio_system.h"

void AudioStreamPlayback::start(double in_from_pos) {
	ORBLIT_VIRTUAL_CALL(_start, in_from_pos);
}

void AudioStreamPlayback::stop() {
	ORBLIT_VIRTUAL_CALL(_stop);
}

bool AudioStreamPlayback::is_playing() const {
	bool ret = false;
	ORBLIT_VIRTUAL_CALL(_is_playing, ret);
	return ret;
}

int AudioStreamPlayback::get_loop_count() const {
	int ret = 0;
	ORBLIT_VIRTUAL_CALL(_get_loop_count, ret);
	return ret;
}

double AudioStreamPlayback::get_playback_position() const {
	double ret = 0.0;
	ORBLIT_VIRTUAL_CALL(_get_playback_position, ret);
	return ret;
}

void AudioStreamPlayback::seek(double in_time) {
	ORBLIT_VIRTUAL_CALL(_seek, in_time);
}

int AudioStreamPlayback::mix(AudioFrame *in_buffer_arg, float in_rate_scale, int in_frames) {
	int ret = 0;
	ORBLIT_VIRTUAL_CALL(_mix, in_buffer_arg, in_rate_scale, in_frames, ret);
	return ret;
}

PackedVector2Array AudioStreamPlayback::_mix_audio_bind(float in_rate_scale, int in_frames) {
	Vector<AudioFrame> frames = mix_audio(in_rate_scale, in_frames);

	PackedVector2Array res;
	res.resize(frames.size());

	Vector2 *res_ptrw = res.ptrw();
	for (int i = 0; i < frames.size(); i++) {
		res_ptrw[i] = Vector2(frames[i].left, frames[i].right);
	}

	return res;
}

Vector<AudioFrame> AudioStreamPlayback::mix_audio(float in_rate_scale, int in_frames) {
	Vector<AudioFrame> res;
	res.resize(in_frames);

	int frames = mix(res.ptrw(), in_rate_scale, in_frames);
	res.resize(frames);

	return res;
}

void AudioStreamPlayback::start_playback(double in_from_pos) {
	start(in_from_pos);
}

void AudioStreamPlayback::stop_playback() {
	stop();
}

void AudioStreamPlayback::seek_playback(double in_time) {
	seek(in_time);
}

void AudioStreamPlayback::tag_used_streams() {
	ORBLIT_VIRTUAL_CALL(_tag_used_streams);
}

void AudioStreamPlayback::set_parameter(const StringName &in_name_arg, const Variant &in_value) {
	ORBLIT_VIRTUAL_CALL(_set_parameter, in_name_arg, in_value);
}

Variant AudioStreamPlayback::get_parameter(const StringName &in_name_arg) const {
	Variant ret;
	ORBLIT_VIRTUAL_CALL(_get_parameter, in_name_arg, ret);
	return ret;
}

Ref<AudioSamplePlayback> AudioStreamPlayback::get_sample_playback() const {
	return nullptr;
}

void AudioStreamPlayback::register_members() {
	ORBLIT_VIRTUAL_BIND(_start, "from_pos")
	ORBLIT_VIRTUAL_BIND(_stop)
	ORBLIT_VIRTUAL_BIND(_is_playing)
	ORBLIT_VIRTUAL_BIND(_get_loop_count)
	ORBLIT_VIRTUAL_BIND(_get_playback_position)
	ORBLIT_VIRTUAL_BIND(_seek, "position")
	ORBLIT_VIRTUAL_BIND(_mix, "buffer", "rate_scale", "frames");
	ORBLIT_VIRTUAL_BIND(_tag_used_streams);
	ORBLIT_VIRTUAL_BIND(_set_parameter, "name", "value");
	ORBLIT_VIRTUAL_BIND(_get_parameter, "name");

	ClassRegistry::bind_method(D_METHOD("set_sample_playback", "playback_sample"), &AudioStreamPlayback::set_sample_playback);
	ClassRegistry::bind_method(D_METHOD("get_sample_playback"), &AudioStreamPlayback::get_sample_playback);
	ClassRegistry::bind_method(D_METHOD("mix_audio", "rate_scale", "frames"), &AudioStreamPlayback::_mix_audio_bind);
	ClassRegistry::bind_method(D_METHOD("start", "from_pos"), &AudioStreamPlayback::start_playback, DEFVAL(0.0));
	ClassRegistry::bind_method(D_METHOD("seek", "time"), &AudioStreamPlayback::seek_playback, DEFVAL(0.0));
	ClassRegistry::bind_method(D_METHOD("stop"), &AudioStreamPlayback::stop_playback);
	ClassRegistry::bind_method(D_METHOD("get_loop_count"), &AudioStreamPlayback::get_loop_count);
	ClassRegistry::bind_method(D_METHOD("get_playback_position"), &AudioStreamPlayback::get_playback_position);
	ClassRegistry::bind_method(D_METHOD("is_playing"), &AudioStreamPlayback::is_playing);
}

AudioStreamPlayback::AudioStreamPlayback() {}

AudioStreamPlayback::~AudioStreamPlayback() {
	if (get_sample_playback().is_valid() && likely(AudioSystem::get_singleton() != nullptr)) {
		AudioSystem::get_singleton()->stop_sample_playback(get_sample_playback());
	}
}

//////////////////////////////

void AudioStreamPlaybackResampled::begin_resample() {
	//clear cubic interpolation history
	internal_buffer[0] = AudioFrame(0.0, 0.0);
	internal_buffer[1] = AudioFrame(0.0, 0.0);
	internal_buffer[2] = AudioFrame(0.0, 0.0);
	internal_buffer[3] = AudioFrame(0.0, 0.0);
	//mix buffer
	_mix_internal(internal_buffer + 4, INTERNAL_BUFFER_LEN);
	mix_offset = 0;
}

int AudioStreamPlaybackResampled::_mix_internal(AudioFrame *in_buffer_arg, int in_frames) {
	int ret = 0;
	ORBLIT_VIRTUAL_CALL(_mix_resampled, in_buffer_arg, in_frames, ret);
	return ret;
}
float AudioStreamPlaybackResampled::get_stream_sampling_rate() {
	float ret = 0;
	ORBLIT_VIRTUAL_CALL(_get_stream_sampling_rate, ret);
	return ret;
}

void AudioStreamPlaybackResampled::register_members() {
	ClassRegistry::bind_method(D_METHOD("begin_resample"), &AudioStreamPlaybackResampled::begin_resample);

	ORBLIT_VIRTUAL_BIND(_mix_resampled, "dst_buffer", "frame_count");
	ORBLIT_VIRTUAL_BIND(_get_stream_sampling_rate);
}

int AudioStreamPlaybackResampled::mix(AudioFrame *in_buffer_arg, float in_rate_scale, int in_frames) {
	float target_rate = AudioSystem::get_singleton()->get_mix_rate();
	float playback_speed_scale = AudioSystem::get_singleton()->get_playback_speed_scale();

	uint64_t mix_increment = uint64_t(((get_stream_sampling_rate() * in_rate_scale * playback_speed_scale) / double(target_rate)) * double(FP_LEN));

	int mixed_frames_total = -1;

	int i;
	for (i = 0; i < in_frames; i++) {
		uint32_t idx = CUBIC_INTERP_HISTORY + uint32_t(mix_offset >> FP_BITS);
		//standard cubic interpolation (great quality/performance ratio)
		//this used to be moved to a LUT for greater performance, but nowadays CPU speed is generally faster than memory.
		float mu = (mix_offset & FP_MASK) / float(FP_LEN);
		AudioFrame y0 = internal_buffer[idx - 3];
		AudioFrame y1 = internal_buffer[idx - 2];
		AudioFrame y2 = internal_buffer[idx - 1];
		AudioFrame y3 = internal_buffer[idx - 0];

		if (idx >= internal_buffer_end && mixed_frames_total == -1) {
			// The internal buffer ends somewhere in this range, and we haven't yet recorded the number of good frames we have.
			mixed_frames_total = i;
		}

		float mu2 = mu * mu;
		float h11 = mu2 * (mu - 1);
		float z = mu2 - h11;
		float h01 = z - h11;
		float h10 = mu - z;

		in_buffer_arg[i] = y1 + (y2 - y1) * h01 + ((y2 - y0) * h10 + (y3 - y1) * h11) * 0.5;

		mix_offset += mix_increment;

		while ((mix_offset >> FP_BITS) >= INTERNAL_BUFFER_LEN) {
			internal_buffer[0] = internal_buffer[INTERNAL_BUFFER_LEN + 0];
			internal_buffer[1] = internal_buffer[INTERNAL_BUFFER_LEN + 1];
			internal_buffer[2] = internal_buffer[INTERNAL_BUFFER_LEN + 2];
			internal_buffer[3] = internal_buffer[INTERNAL_BUFFER_LEN + 3];
			int mixed_frames = _mix_internal(internal_buffer + 4, INTERNAL_BUFFER_LEN);
			if (mixed_frames != INTERNAL_BUFFER_LEN) {
				// internal_buffer[mixed_frames] is the first frame of silence.
				internal_buffer_end = mixed_frames;
			} else {
				// The internal buffer does not contain the first frame of silence.
				internal_buffer_end = -1;
			}
			mix_offset -= (INTERNAL_BUFFER_LEN << FP_BITS);
		}
	}
	if (mixed_frames_total == -1 && i == in_frames) {
		mixed_frames_total = in_frames;
	}
	return mixed_frames_total;
}

////////////////////////////////

Ref<AudioStreamPlayback> AudioStream::instantiate_playback() {
	Ref<AudioStreamPlayback> ret;
	ORBLIT_VIRTUAL_CALL(_instantiate_playback, ret);
	return ret;
}

double AudioStream::get_length() const {
	double ret = 0;
	ORBLIT_VIRTUAL_CALL(_get_length, ret);
	return ret;
}

bool AudioStream::is_monophonic() const {
	bool ret = true;
	ORBLIT_VIRTUAL_CALL(_is_monophonic, ret);
	return ret;
}

double AudioStream::get_bpm() const {
	double ret = 0;
	ORBLIT_VIRTUAL_CALL(_get_bpm, ret);
	return ret;
}

bool AudioStream::has_loop() const {
	bool ret = false;
	ORBLIT_VIRTUAL_CALL(_has_loop, ret);
	return ret;
}

int AudioStream::get_bar_beats() const {
	int ret = 0;
	ORBLIT_VIRTUAL_CALL(_get_bar_beats, ret);
	return ret;
}

int AudioStream::get_beat_count() const {
	int ret = 0;
	ORBLIT_VIRTUAL_CALL(_get_beat_count, ret);
	return ret;
}

Dictionary AudioStream::get_tags() const {
	Dictionary ret;
	ORBLIT_VIRTUAL_CALL(_get_tags, ret);
	return ret;
}

void AudioStream::tag_used(float in_offset_arg) {
	if (tagged_frame != AudioSystem::get_singleton()->get_mixed_frames()) {
		offset_count = 0;
		tagged_frame = AudioSystem::get_singleton()->get_mixed_frames();
	}
	if (offset_count < MAX_TAGGED_OFFSETS) {
		tagged_offsets[offset_count++] = in_offset_arg;
	}
}

uint64_t AudioStream::get_tagged_frame() const {
	return tagged_frame;
}

uint32_t AudioStream::get_tagged_frame_count() const {
	return offset_count;
}

float AudioStream::get_tagged_frame_offset(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, MAX_TAGGED_OFFSETS, 0);
	return tagged_offsets[in_index];
}

void AudioStream::get_parameter_list(List<Parameter> *out_parameters) {
	TypedArray<Dictionary> ret;
	ORBLIT_VIRTUAL_CALL(_get_parameter_list, ret);
	for (int i = 0; i < ret.size(); i++) {
		Dictionary d = ret[i];
		CONTINUE_IF(!d.has("default_value"));
		out_parameters->push_back(Parameter(PropertyInfo::from_dict(d), d["default_value"]));
	}
}

Ref<AudioSample> AudioStream::generate_sample() const {
	RETURN_VALUE_IF_MSG(!can_be_sampled(), nullptr, "Cannot generate a sample for a stream that cannot be sampled.");
	Ref<AudioSample> sample;
	sample.instantiate();
	sample->stream = this;
	return sample;
}

void AudioStream::register_members() {
	ClassRegistry::bind_method(D_METHOD("get_length"), &AudioStream::get_length);
	ClassRegistry::bind_method(D_METHOD("is_monophonic"), &AudioStream::is_monophonic);
	ClassRegistry::bind_method(D_METHOD("instantiate_playback"), &AudioStream::instantiate_playback);
	ClassRegistry::bind_method(D_METHOD("can_be_sampled"), &AudioStream::can_be_sampled);
	ClassRegistry::bind_method(D_METHOD("generate_sample"), &AudioStream::generate_sample);
	ClassRegistry::bind_method(D_METHOD("is_meta_stream"), &AudioStream::is_meta_stream);

	ORBLIT_VIRTUAL_BIND(_instantiate_playback);
	ORBLIT_VIRTUAL_BIND(_get_length);
	ORBLIT_VIRTUAL_BIND(_is_monophonic);
	ORBLIT_VIRTUAL_BIND(_get_bpm)
	ORBLIT_VIRTUAL_BIND(_get_beat_count)
	ORBLIT_VIRTUAL_BIND(_get_tags);
	ORBLIT_VIRTUAL_BIND(_get_parameter_list)
	ORBLIT_VIRTUAL_BIND(_has_loop);
	ORBLIT_VIRTUAL_BIND(_get_bar_beats);

	ADD_SIGNAL(MethodInfo("parameter_list_changed"));
}
