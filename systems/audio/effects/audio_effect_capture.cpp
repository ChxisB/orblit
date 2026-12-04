/**************************************************************************/
/*  audio_effect_capture.cpp                                              */

#include "audio_effect_capture.h"

#include "core/object/class_registry.h"
#include "systems/audio/audio_system.h"

bool AudioEffectCapture::can_get_buffer(int in_frames) const {
	return buffer.data_left() >= in_frames;
}

PackedVector2Array AudioEffectCapture::get_buffer(int in_frames) {
	RETURN_VALUE_IF(!buffer_initialized, PackedVector2Array());
	RETURN_VALUE_IF_BAD_INDEX(in_frames, buffer.size(), PackedVector2Array());
	int data_left = buffer.data_left();
	if (data_left < in_frames || in_frames == 0) {
		return PackedVector2Array();
	}

	PackedVector2Array ret;
	ret.resize(in_frames);

	Vector<AudioFrame> streaming_data;
	streaming_data.resize(in_frames);
	buffer.read(streaming_data.ptrw(), in_frames);
	for (int32_t i = 0; i < in_frames; i++) {
		ret.write[i] = Vector2(streaming_data[i].left, streaming_data[i].right);
	}
	return ret;
}

void AudioEffectCapture::clear_buffer() {
	const int32_t data_left = buffer.data_left();
	buffer.advance_read(data_left);
}

void AudioEffectCapture::register_members() {
	ClassRegistry::bind_method(D_METHOD("can_get_buffer", "frames"), &AudioEffectCapture::can_get_buffer);
	ClassRegistry::bind_method(D_METHOD("get_buffer", "frames"), &AudioEffectCapture::get_buffer);
	ClassRegistry::bind_method(D_METHOD("clear_buffer"), &AudioEffectCapture::clear_buffer);
	ClassRegistry::bind_method(D_METHOD("set_buffer_length", "buffer_length_seconds"), &AudioEffectCapture::set_buffer_length);
	ClassRegistry::bind_method(D_METHOD("get_buffer_length"), &AudioEffectCapture::get_buffer_length);
	ClassRegistry::bind_method(D_METHOD("get_frames_available"), &AudioEffectCapture::get_frames_available);
	ClassRegistry::bind_method(D_METHOD("get_discarded_frames"), &AudioEffectCapture::get_discarded_frames);
	ClassRegistry::bind_method(D_METHOD("get_buffer_length_frames"), &AudioEffectCapture::get_buffer_length_frames);
	ClassRegistry::bind_method(D_METHOD("get_pushed_frames"), &AudioEffectCapture::get_pushed_frames);

	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "buffer_length", PROPERTY_HINT_RANGE, "0.01,10,0.01,suffix:s"), "set_buffer_length", "get_buffer_length");
}

Ref<AudioEffectInstance> AudioEffectCapture::instantiate() {
	if (!buffer_initialized) {
		float target_buffer_size = AudioSystem::get_singleton()->get_mix_rate() * buffer_length_seconds;
		RETURN_VALUE_IF(target_buffer_size <= 0 || target_buffer_size >= (1 << 27), Ref<AudioEffectInstance>());
		buffer.resize(Math::nearest_shift((uint32_t)target_buffer_size));
		buffer_initialized = true;
	}

	clear_buffer();

	Ref<AudioEffectCaptureInstance> ins;
	ins.instantiate();
	ins->base = Ref<AudioEffectCapture>(this);

	return ins;
}

void AudioEffectCapture::set_buffer_length(float in_buffer_length_seconds) {
	buffer_length_seconds = in_buffer_length_seconds;
}

float AudioEffectCapture::get_buffer_length() {
	return buffer_length_seconds;
}

int AudioEffectCapture::get_frames_available() const {
	RETURN_VALUE_IF(!buffer_initialized, 0);
	return buffer.data_left();
}

int64_t AudioEffectCapture::get_discarded_frames() const {
	return discarded_frames.get();
}

int AudioEffectCapture::get_buffer_length_frames() const {
	RETURN_VALUE_IF(!buffer_initialized, 0);
	return buffer.size();
}

int64_t AudioEffectCapture::get_pushed_frames() const {
	return pushed_frames.get();
}

void AudioEffectCaptureInstance::process(const AudioFrame *in_src_frames, AudioFrame *in_dst_frames, int in_frame_count_arg) {
	RingBuffer<AudioFrame> &buffer = base->buffer;

	for (int i = 0; i < in_frame_count_arg; i++) {
		in_dst_frames[i] = in_src_frames[i];
	}

	if (buffer.space_left() >= in_frame_count_arg) {
		// Add incoming audio frames to the IO ring buffer
		int32_t ret = buffer.write(in_src_frames, in_frame_count_arg);
		RETURN_IF_MSG(ret != in_frame_count_arg, "Failed to add data to effect capture ring buffer despite sufficient space.");
		base->pushed_frames.add(in_frame_count_arg);
	} else {
		base->discarded_frames.add(in_frame_count_arg);
	}
}

bool AudioEffectCaptureInstance::process_silence() const {
	return true;
}
