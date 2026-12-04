/**************************************************************************/
/*  audio_effect_record.cpp                                               */

#include "audio_effect_record.h"

#include "core/object/class_registry.h"
#include "core/os/os.h"
#include "scene/resources/audio/wav_codecs.h"
#include "systems/audio/audio_system.h"

namespace AudioRecordSupport {

// How long the worker sleeps between two passes over the ring. A short nap keeps it from spinning a core.
constexpr uint32_t WORKER_NAP_USEC = 500;

// Turns interleaved stereo floats into the data bytes of an AudioStreamWAV with the given format.
// Returns false only when the output buffer cannot be allocated.
[[nodiscard]] bool encode(AudioStreamWAV::Format in_format, const Vector<float> &in_samples, float in_mix_rate, Vector<uint8_t> &out_bytes) {
	switch (in_format) {
		case AudioStreamWAV::FORMAT_8_BITS:
			return WavCodecs::encode_pcm8(in_samples, out_bytes);
		case AudioStreamWAV::FORMAT_16_BITS:
			return WavCodecs::encode_pcm16(in_samples, out_bytes);
		case AudioStreamWAV::FORMAT_IMA_ADPCM:
			WavCodecs::encode_ima_adpcm_stereo(in_samples, out_bytes);
			return true;
		case AudioStreamWAV::FORMAT_QOA: {
			qoa_desc header = {};
			header.samples = in_samples.size() / 2;
			header.samplerate = in_mix_rate;
			header.channels = 2;
			WavCodecs::encode_qoa(in_samples, header, out_bytes);
			return true;
		}
	}
	// An out-of-range value set from a script still gives a sample, with no data.
	PRINT_ERROR("Format not implemented.");
	return true;
}

// The smallest power of two above the number of frames the ring has to hold.
unsigned int ring_size_for(float in_mix_rate, int in_buffer_ms) {
	const int wanted_frames = (int)(in_buffer_ms / 1000.0f * in_mix_rate);
	unsigned int size = 1;
	while (size <= (unsigned int)MAX(wanted_frames, 0)) {
		size <<= 1;
	}
	return size;
}

} // namespace AudioRecordSupport

void AudioEffectRecordInstance::process(const AudioFrame *in_src_frames, AudioFrame *in_dst_frames, int in_frame_count) {
	if (!recording.is_set()) {
		for (int i = 0; i < in_frame_count; i++) {
			in_dst_frames[i] = in_src_frames[i];
		}
		return;
	}

	AudioFrame *ring_frames = ring.ptrw();
	unsigned int write_position = frames_written.get();
	for (int i = 0; i < in_frame_count; i++) {
		in_dst_frames[i] = in_src_frames[i];
		ring_frames[write_position & ring_mask] = in_src_frames[i];
		write_position++;
	}
	// One release store per call tells the worker every frame above is in place.
	frames_written.set(write_position);
}

bool AudioEffectRecordInstance::process_silence() const {
	return true;
}

void AudioEffectRecordInstance::drain_ring() {
	const AudioFrame *ring_frames = ring.ptr();
	unsigned int write_position = frames_written.get();
	while (frames_read != write_position) {
		const AudioFrame &frame = ring_frames[frames_read & ring_mask];
		recording_data.push_back(frame.left);
		recording_data.push_back(frame.right);
		frames_read++;

		// The audio thread keeps writing while this copies, so look again before giving up.
		if (frames_read == write_position) {
			write_position = frames_written.get();
		}
	}
}

void AudioEffectRecordInstance::run_worker() {
	while (recording.is_set()) {
		drain_ring();
		if (recording.is_set()) {
			OS::get_singleton()->delay_usec(AudioRecordSupport::WORKER_NAP_USEC);
		}
	}
}

void AudioEffectRecordInstance::start() {
	// Only the audio thread moves the write counter, so the reader catches up to it instead of resetting it.
	frames_read = frames_written.get();
	recording_data.clear();
	recording.set();

	worker.start([](void *in_instance) { static_cast<AudioEffectRecordInstance *>(in_instance)->run_worker(); }, this);
}

void AudioEffectRecordInstance::stop() {
	recording.clear();
	if (worker.is_started()) {
		worker.wait_to_finish();
		// The worker may have left while the audio thread still had frames to hand over.
		drain_ring();
	}
}

Ref<AudioEffectInstance> AudioEffectRecord::instantiate() {
	Ref<AudioEffectRecordInstance> instance;
	instance.instantiate();

	const unsigned int ring_size = AudioRecordSupport::ring_size_for(AudioSystem::get_singleton()->get_mix_rate(), RING_BUFFER_MS);
	instance->ring_mask = ring_size - 1;
	instance->ring.resize(ring_size);

	if (current_instance.is_valid()) {
		current_instance->stop();
	}
	current_instance = instance;

	return instance;
}

void AudioEffectRecord::set_recording_active(bool in_record) {
	if (current_instance.is_null()) {
		if (in_record) {
			PRINT_WARNING("Recording should not be set as active before Orblit has initialized.");
		}
		return;
	}

	// Stopping first joins the worker, so a restart never leaves two workers behind.
	current_instance->stop();
	if (in_record) {
		current_instance->start();
	}
}

bool AudioEffectRecord::is_recording_active() const {
	return current_instance.is_valid() && current_instance->recording.is_set();
}

void AudioEffectRecord::set_format(AudioStreamWAV::Format in_format) {
	format = in_format;
}

AudioStreamWAV::Format AudioEffectRecord::get_format() const {
	return format;
}

Ref<AudioStreamWAV> AudioEffectRecord::get_recording() const {
	RETURN_VALUE_IF(current_instance.is_null(), nullptr);
	RETURN_VALUE_IF(current_instance->recording_data.is_empty(), nullptr);

	const float mix_rate = AudioSystem::get_singleton()->get_mix_rate();
	Vector<uint8_t> bytes;
	RETURN_VALUE_IF(!AudioRecordSupport::encode(format, current_instance->recording_data, mix_rate, bytes), nullptr);

	Ref<AudioStreamWAV> sample;
	sample.instantiate();
	sample->set_data(bytes);
	sample->set_format(format);
	sample->set_mix_rate(mix_rate);
	sample->set_loop_mode(AudioStreamWAV::LOOP_DISABLED);
	sample->set_loop_begin(0);
	sample->set_loop_end(0);
	// Recording one channel is not supported, so the sample is always stereo.
	sample->set_stereo(true);

	return sample;
}

void AudioEffectRecord::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_recording_active", "record"), &AudioEffectRecord::set_recording_active);
	ClassRegistry::bind_method(D_METHOD("is_recording_active"), &AudioEffectRecord::is_recording_active);
	ClassRegistry::bind_method(D_METHOD("set_format", "format"), &AudioEffectRecord::set_format);
	ClassRegistry::bind_method(D_METHOD("get_format"), &AudioEffectRecord::get_format);
	ClassRegistry::bind_method(D_METHOD("get_recording"), &AudioEffectRecord::get_recording);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "format", PROPERTY_HINT_ENUM, "8-Bit,16-Bit,IMA ADPCM,Quite OK Audio"), "set_format", "get_format");
}

AudioEffectRecord::~AudioEffectRecord() {
	if (current_instance.is_valid()) {
		current_instance->stop();
	}
}
