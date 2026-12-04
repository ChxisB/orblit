/**************************************************************************/
/*  audio_stream_generator.cpp                                            */

#include "audio_stream_generator.h"

#include "core/object/class_registry.h"
#include "systems/audio/audio_system.h"

void AudioStreamGenerator::set_mix_rate(float in_mix_rate) {
	mix_rate = in_mix_rate;
}

float AudioStreamGenerator::get_mix_rate() const {
	return mix_rate;
}

void AudioStreamGenerator::set_mix_rate_mode(AudioStreamGenerator::AudioStreamGeneratorMixRate in_mix_rate_mode) {
	RETURN_IF_BAD_INDEX(in_mix_rate_mode, AudioStreamGeneratorMixRate::MIX_RATE_MAX);
	mix_rate_mode = in_mix_rate_mode;
}

AudioStreamGenerator::AudioStreamGeneratorMixRate AudioStreamGenerator::get_mix_rate_mode() const {
	return mix_rate_mode;
}

void AudioStreamGenerator::set_buffer_length(float in_seconds) {
	buffer_len = in_seconds;
}

float AudioStreamGenerator::get_buffer_length() const {
	return buffer_len;
}

float AudioStreamGenerator::_get_target_rate() const {
	switch (mix_rate_mode) {
		case AudioStreamGeneratorMixRate::MIX_RATE_OUTPUT:
			return AudioSystem::get_singleton()->get_mix_rate();
		case AudioStreamGeneratorMixRate::MIX_RATE_INPUT:
			return AudioSystem::get_singleton()->get_input_mix_rate();
		default:
			return mix_rate;
	}
}

Ref<AudioStreamPlayback> AudioStreamGenerator::instantiate_playback() {
	Ref<AudioStreamGeneratorPlayback> playback;
	playback.instantiate();
	playback->generator = Ref<AudioStreamGenerator>(this);
	uint32_t target_buffer_size = _get_target_rate() * buffer_len;
	playback->buffer.resize(Math::nearest_shift(target_buffer_size));
	playback->buffer.clear();
	return playback;
}

double AudioStreamGenerator::get_length() const {
	return 0;
}

bool AudioStreamGenerator::is_monophonic() const {
	return true;
}

void AudioStreamGenerator::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_mix_rate", "hz"), &AudioStreamGenerator::set_mix_rate);
	ClassRegistry::bind_method(D_METHOD("get_mix_rate"), &AudioStreamGenerator::get_mix_rate);

	ClassRegistry::bind_method(D_METHOD("set_mix_rate_mode", "mode"), &AudioStreamGenerator::set_mix_rate_mode);
	ClassRegistry::bind_method(D_METHOD("get_mix_rate_mode"), &AudioStreamGenerator::get_mix_rate_mode);

	ClassRegistry::bind_method(D_METHOD("set_buffer_length", "seconds"), &AudioStreamGenerator::set_buffer_length);
	ClassRegistry::bind_method(D_METHOD("get_buffer_length"), &AudioStreamGenerator::get_buffer_length);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "mix_rate_mode", PROPERTY_HINT_ENUM, "System Output Rate,System Input Rate,Custom Rate"), "set_mix_rate_mode", "get_mix_rate_mode");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "mix_rate", PROPERTY_HINT_RANGE, "20,192000,1,suffix:Hz"), "set_mix_rate", "get_mix_rate");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "buffer_length", PROPERTY_HINT_RANGE, "0.01,10,0.01,suffix:s"), "set_buffer_length", "get_buffer_length");

	BIND_ENUM_VALUE(MIX_RATE_OUTPUT);
	BIND_ENUM_VALUE(MIX_RATE_INPUT);
	BIND_ENUM_VALUE(MIX_RATE_CUSTOM);
	BIND_ENUM_VALUE(MIX_RATE_MAX);
}

////////////////

bool AudioStreamGeneratorPlayback::push_frame(const Vector2 &in_frame_arg) {
	if (buffer.space_left() < 1) {
		return false;
	}

	AudioFrame f(in_frame_arg);

	buffer.write(&f, 1);
	return true;
}

bool AudioStreamGeneratorPlayback::can_push_buffer(int in_frames) const {
	return buffer.space_left() >= in_frames;
}

bool AudioStreamGeneratorPlayback::push_buffer(const PackedVector2Array &in_frames) {
	int to_write = in_frames.size();
	if (buffer.space_left() < to_write) {
		return false;
	}

	const Vector2 *r = in_frames.ptr();
	if constexpr (sizeof(real_t) == 4) {
		//write directly
		buffer.write((const AudioFrame *)r, to_write);
	} else {
		//convert from double
		AudioFrame buf[2048];
		int ofs = 0;
		while (to_write) {
			int w = MIN(to_write, 2048);
			for (int i = 0; i < w; i++) {
				buf[i] = AudioFrame(r[i + ofs]);
			}
			buffer.write(buf, w);
			ofs += w;
			to_write -= w;
		}
	}
	return true;
}

int AudioStreamGeneratorPlayback::get_frames_available() const {
	return buffer.space_left();
}

int AudioStreamGeneratorPlayback::get_skips() const {
	return skips;
}

void AudioStreamGeneratorPlayback::clear_buffer() {
	RETURN_IF(active);
	buffer.clear();
	mixed = 0;
}

int AudioStreamGeneratorPlayback::_mix_internal(AudioFrame *in_buffer_arg, int in_frames) {
	if (!active) {
		return 0;
	}

	int read_amount = buffer.data_left();
	if (in_frames < read_amount) {
		read_amount = in_frames;
	}

	buffer.read(in_buffer_arg, read_amount);

	if (read_amount < in_frames) {
		// Fill with zeros as fallback in case of buffer underrun.
		for (int i = read_amount; i < in_frames; i++) {
			in_buffer_arg[i] = AudioFrame(0, 0);
		}
		skips++;
	}

	mixed += in_frames / generator->_get_target_rate();
	return in_frames;
}

float AudioStreamGeneratorPlayback::get_stream_sampling_rate() {
	return generator->_get_target_rate();
}

void AudioStreamGeneratorPlayback::start(double in_from_pos) {
	if (mixed == 0.0) {
		begin_resample();
	}
	skips = 0;
	active = true;
	mixed = 0.0;
}

void AudioStreamGeneratorPlayback::stop() {
	active = false;
}

bool AudioStreamGeneratorPlayback::is_playing() const {
	return active;
}

int AudioStreamGeneratorPlayback::get_loop_count() const {
	return 0;
}

double AudioStreamGeneratorPlayback::get_playback_position() const {
	return mixed;
}

void AudioStreamGeneratorPlayback::seek(double in_time) {
	//no seek possible
}

void AudioStreamGeneratorPlayback::tag_used_streams() {
	generator->tag_used(0);
}

void AudioStreamGeneratorPlayback::register_members() {
	ClassRegistry::bind_method(D_METHOD("push_frame", "frame"), &AudioStreamGeneratorPlayback::push_frame);
	ClassRegistry::bind_method(D_METHOD("can_push_buffer", "amount"), &AudioStreamGeneratorPlayback::can_push_buffer);
	ClassRegistry::bind_method(D_METHOD("push_buffer", "frames"), &AudioStreamGeneratorPlayback::push_buffer);
	ClassRegistry::bind_method(D_METHOD("get_frames_available"), &AudioStreamGeneratorPlayback::get_frames_available);
	ClassRegistry::bind_method(D_METHOD("get_skips"), &AudioStreamGeneratorPlayback::get_skips);
	ClassRegistry::bind_method(D_METHOD("clear_buffer"), &AudioStreamGeneratorPlayback::clear_buffer);
}

AudioStreamGeneratorPlayback::AudioStreamGeneratorPlayback() {
	skips = 0;
	active = false;
	mixed = 0;
}
