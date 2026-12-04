/**************************************************************************/
/*  audio_driver_web.cpp                                                  */

#include "audio_driver_web.h"

#include "audio.h"

#include "core/config/engine.h"
#include "core/math/math_funcs_binary.h"
#include "core/object/object.h"
#include "scene/resources/audio/audio_stream.h"
#include "systems/audio/audio_system.h"

#include <emscripten.h>

AudioDriverWeb::AudioContext AudioDriverWeb::audio_context;

bool AudioDriverWeb::is_available() {
	return orblit_audio_is_available() != 0;
}

void AudioDriverWeb::_state_change_callback(int in_state_arg) {
	AudioDriverWeb::audio_context.state = in_state_arg;
}

void AudioDriverWeb::_latency_update_callback(float in_latency) {
	AudioDriverWeb::audio_context.output_latency = in_latency;
}

void AudioDriverWeb::_sample_playback_finished_callback(const char *in_playback_object_id) {
	const ObjectID playback_id = ObjectID(String::to_int(in_playback_object_id));

	Object *playback_object = ObjectRegistry::get_instance(playback_id);
	if (playback_object == nullptr) {
		return;
	}
	Ref<AudioSamplePlayback> playback = Object::cast_to<AudioSamplePlayback>(playback_object);
	if (playback.is_null()) {
		return;
	}

	AudioSystem::get_singleton()->stop_sample_playback(playback);
}

void AudioDriverWeb::_audio_driver_process(int in_from, int in_samples_arg) {
	int32_t *stream_buffer = reinterpret_cast<int32_t *>(output_rb);
	const int max_samples = memarr_len(output_rb);

	int write_pos = in_from;
	int to_write = in_samples_arg;
	if (to_write == 0) {
		to_write = max_samples;
	}
	// High part
	if (write_pos + to_write > max_samples) {
		const int samples_high = max_samples - write_pos;
		audio_system_process(samples_high / channel_count, &stream_buffer[write_pos]);
		for (int i = write_pos; i < max_samples; i++) {
			output_rb[i] = float(stream_buffer[i] >> 16) / 32768.f;
		}
		to_write -= samples_high;
		write_pos = 0;
	}
	// Leftover
	audio_system_process(to_write / channel_count, &stream_buffer[write_pos]);
	for (int i = write_pos; i < write_pos + to_write; i++) {
		output_rb[i] = float(stream_buffer[i] >> 16) / 32768.f;
	}
}

void AudioDriverWeb::_audio_driver_capture(int in_from, int in_samples_arg) {
	if (get_input_buffer().is_empty()) {
		return; // Input capture stopped.
	}
	const int max_samples = memarr_len(input_rb);

	int read_pos = in_from;
	int to_read = in_samples_arg;
	if (to_read == 0) {
		to_read = max_samples;
	}
	// High part
	if (read_pos + to_read > max_samples) {
		const int samples_high = max_samples - read_pos;
		for (int i = read_pos; i < max_samples; i++) {
			input_buffer_write(int32_t(input_rb[i] * 32768.f) * (1U << 16));
		}
		to_read -= samples_high;
		read_pos = 0;
	}
	// Leftover
	for (int i = read_pos; i < read_pos + to_read; i++) {
		input_buffer_write(int32_t(input_rb[i] * 32768.f) * (1U << 16));
	}
}

Error AudioDriverWeb::init() {
	int latency = Engine::get_singleton()->get_audio_output_latency();
	if (!audio_context.inited) {
		audio_context.mix_rate = _get_configured_mix_rate();
		audio_context.channel_count = orblit_audio_init(&audio_context.mix_rate, latency, &_state_change_callback, &_latency_update_callback);
		audio_context.inited = true;
	}
	mix_rate = audio_context.mix_rate;
	channel_count = audio_context.channel_count;
	buffer_length = Math::closest_power_of_2(uint32_t(latency * mix_rate / 1000));
	RETURN_IF_ERROR(create(buffer_length, channel_count));
	if (output_rb) {
		heap_delete_array(output_rb);
	}
	const size_t array_size = buffer_length * (size_t)channel_count;
	output_rb = heap_new_array(float, array_size);
	if (!output_rb) {
		return ERR_OUT_OF_MEMORY;
	}
	if (input_rb) {
		heap_delete_array(input_rb);
	}
	input_rb = heap_new_array(float, array_size);
	if (!input_rb) {
		return ERR_OUT_OF_MEMORY;
	}

	orblit_audio_sample_set_finished_callback(&_sample_playback_finished_callback);

	return OK;
}

void AudioDriverWeb::start() {
	start(output_rb, memarr_len(output_rb), input_rb, memarr_len(input_rb));
}

void AudioDriverWeb::resume() {
	if (audio_context.state == 0) { // 'suspended'
		orblit_audio_resume();
	}
}

float AudioDriverWeb::get_latency() {
	return audio_context.output_latency + (float(buffer_length) / mix_rate);
}

int AudioDriverWeb::get_mix_rate() const {
	return mix_rate;
}

AudioDriver::SpeakerMode AudioDriverWeb::get_speaker_mode() const {
	return get_speaker_mode_by_total_channels(channel_count);
}

void AudioDriverWeb::finish() {
	finish_driver();
	if (output_rb) {
		heap_delete_array(output_rb);
		output_rb = nullptr;
	}
	if (input_rb) {
		heap_delete_array(input_rb);
		input_rb = nullptr;
	}
}

Error AudioDriverWeb::input_start() {
	lock();
	input_buffer_init(buffer_length);
	unlock();
	if (orblit_audio_input_start()) {
		return FAILED;
	}
	return OK;
}

Error AudioDriverWeb::input_stop() {
	orblit_audio_input_stop();
	lock();
	input_buffer.clear();
	unlock();
	return OK;
}

bool AudioDriverWeb::is_stream_registered_as_sample(const Ref<AudioStream> &in_stream) const {
	RETURN_VALUE_IF_MSG(in_stream.is_null(), false, "Parameter p_stream is null.");
	return orblit_audio_sample_stream_is_registered(itos(in_stream->get_instance_id()).utf8().get_data()) != 0;
}

void AudioDriverWeb::register_sample(const Ref<AudioSample> &in_sample) {
	RETURN_IF_MSG(in_sample.is_null(), "Parameter p_sample is null.");
	RETURN_IF_MSG(in_sample->stream.is_null(), "Parameter p_sample->stream is null.");

	String loop_mode;
	switch (in_sample->loop_mode) {
		case AudioSample::LoopMode::LOOP_DISABLED: {
			loop_mode = "disabled";
		} break;

		case AudioSample::LoopMode::LOOP_FORWARD: {
			loop_mode = "forward";
		} break;

		case AudioSample::LoopMode::LOOP_PINGPONG: {
			loop_mode = "pingpong";
		} break;

		case AudioSample::LoopMode::LOOP_BACKWARD: {
			loop_mode = "backward";
		} break;
	}

	double length = in_sample->stream->get_length();

	Vector<AudioFrame> frames;
	int frames_total = mix_rate * length;
	{
		Ref<AudioStreamPlayback> stream_playback = in_sample->stream->instantiate_playback();
		frames.resize(frames_total);
		AudioFrame *frames_ptr = frames.ptrw();
		stream_playback->start();
		stream_playback->mix(frames_ptr, 1.0f, frames_total);
	}

	PackedFloat32Array data;
	data.resize(frames_total * 2);
	float *data_ptrw = data.ptrw();
	for (int i = 0; i < frames_total; i++) {
		data_ptrw[i] = frames[i].left;
		data_ptrw[i + frames_total] = frames[i].right;
	}

	// Adjust loop start/end to match mix rate.
	const int sample_rate = in_sample->sample_rate;
	int loop_begin = in_sample->loop_begin;
	int loop_end = in_sample->loop_end;
	if (sample_rate != mix_rate) {
		loop_begin = Math::round(loop_begin * (float(mix_rate) / sample_rate));
		loop_end = Math::round(loop_end * (float(mix_rate) / sample_rate));
	}

	orblit_audio_sample_register_stream(
			itos(in_sample->stream->get_instance_id()).utf8().get_data(),
			data_ptrw,
			frames_total,
			loop_mode.utf8().get_data(),
			loop_begin,
			loop_end);
}

void AudioDriverWeb::unregister_sample(const Ref<AudioSample> &in_sample) {
	RETURN_IF_MSG(in_sample.is_null(), "Parameter p_sample is null.");
	RETURN_IF_MSG(in_sample->stream.is_null(), "Parameter p_sample->stream is null.");

	orblit_audio_sample_unregister_stream(itos(in_sample->stream->get_instance_id()).utf8().get_data());
}

void AudioDriverWeb::start_sample_playback(const Ref<AudioSamplePlayback> &in_playback) {
	RETURN_IF_MSG(in_playback.is_null(), "Parameter p_playback is null.");
	RETURN_IF_MSG(in_playback->stream.is_null(), "Parameter p_playback->stream is null.");

	constexpr int real_max_channels = AuSC::MAX_CHANNELS_PER_BUS * 2;
	PackedFloat32Array volume;
	volume.resize(real_max_channels);
	float *volume_ptrw = volume.ptrw();
	for (int i = 0; i < real_max_channels; i += 2) {
		if (in_playback->volume_vector.is_empty()) {
			volume_ptrw[i] = 0;
			volume_ptrw[i + 1] = 0;
		} else {
			const AudioFrame &frame = in_playback->volume_vector[i / 2];
			volume_ptrw[i] = frame.left;
			volume_ptrw[i + 1] = frame.right;
		}
	}
	orblit_audio_sample_start(
			itos(in_playback->get_instance_id()).utf8().get_data(),
			itos(in_playback->stream->get_instance_id()).utf8().get_data(),
			AudioSystem::get_singleton()->get_bus_index(in_playback->bus),
			in_playback->offset,
			in_playback->pitch_scale,
			volume_ptrw);
}

void AudioDriverWeb::stop_sample_playback(const Ref<AudioSamplePlayback> &in_playback) {
	RETURN_IF_MSG(in_playback.is_null(), "Parameter p_playback is null.");
	orblit_audio_sample_stop(itos(in_playback->get_instance_id()).utf8().get_data());
}

void AudioDriverWeb::set_sample_playback_pause(const Ref<AudioSamplePlayback> &in_playback, bool in_paused) {
	RETURN_IF_MSG(in_playback.is_null(), "Parameter p_playback is null.");
	orblit_audio_sample_set_pause(itos(in_playback->get_instance_id()).utf8().get_data(), in_paused);
}

bool AudioDriverWeb::is_sample_playback_active(const Ref<AudioSamplePlayback> &in_playback) {
	RETURN_VALUE_IF_MSG(in_playback.is_null(), false, "Parameter p_playback is null.");
	return orblit_audio_sample_is_active(itos(in_playback->get_instance_id()).utf8().get_data()) != 0;
}

double AudioDriverWeb::get_sample_playback_position(const Ref<AudioSamplePlayback> &in_playback) {
	RETURN_VALUE_IF_MSG(in_playback.is_null(), false, "Parameter p_playback is null.");
	return orblit_audio_get_sample_playback_position(itos(in_playback->get_instance_id()).utf8().get_data());
}

void AudioDriverWeb::update_sample_playback_pitch_scale(const Ref<AudioSamplePlayback> &in_playback, float in_pitch_scale) {
	RETURN_IF_MSG(in_playback.is_null(), "Parameter p_playback is null.");
	orblit_audio_sample_update_pitch_scale(
			itos(in_playback->get_instance_id()).utf8().get_data(),
			in_pitch_scale);
}

void AudioDriverWeb::set_sample_playback_bus_volumes_linear(const Ref<AudioSamplePlayback> &in_playback, const HashMap<StringName, Vector<AudioFrame>> &in_bus_volumes) {
	RETURN_IF_MSG(in_playback.is_null(), "Parameter p_playback is null.");

	constexpr int real_max_channels = AuSC::MAX_CHANNELS_PER_BUS * 2;

	PackedInt32Array buses;
	buses.resize(in_bus_volumes.size());
	int32_t *buses_ptrw = buses.ptrw();
	PackedFloat32Array values;
	values.resize(in_bus_volumes.size() * AuSC::MAX_CHANNELS_PER_BUS * 2);
	float *values_ptrw = values.ptrw();
	int idx = 0;
	for (KeyValue<StringName, Vector<AudioFrame>> pair : in_bus_volumes) {
		int bus_index = AudioSystem::get_singleton()->get_bus_index(pair.key);
		buses_ptrw[idx] = bus_index;
		RETURN_IF(pair.value.size() != AuSC::MAX_CHANNELS_PER_BUS);
		for (int i = 0; i < real_max_channels; i += 2) {
			const AudioFrame &frame = pair.value[i / 2];
			values_ptrw[(idx * real_max_channels) + i] = frame.left;
			values_ptrw[(idx * real_max_channels) + i + 1] = frame.right;
		}
		idx++;
	}
	orblit_audio_sample_set_volumes_linear(
			itos(in_playback->get_instance_id()).utf8().get_data(),
			buses_ptrw,
			buses.size(),
			values_ptrw,
			values.size());
}

void AudioDriverWeb::set_sample_bus_count(int in_count) {
	orblit_audio_sample_bus_set_count(in_count);
}

void AudioDriverWeb::remove_sample_bus(int in_index) {
	orblit_audio_sample_bus_remove(in_index);
}

void AudioDriverWeb::add_sample_bus(int in_at_pos) {
	orblit_audio_sample_bus_add(in_at_pos);
}

void AudioDriverWeb::move_sample_bus(int in_bus, int in_to_pos) {
	orblit_audio_sample_bus_move(in_bus, in_to_pos);
}

void AudioDriverWeb::set_sample_bus_send(int in_bus, const StringName &in_send) {
	orblit_audio_sample_bus_set_send(in_bus, AudioSystem::get_singleton()->get_bus_index(in_send));
}

void AudioDriverWeb::set_sample_bus_volume_db(int in_bus, float in_volume_db) {
	orblit_audio_sample_bus_set_volume_db(in_bus, in_volume_db);
}

void AudioDriverWeb::set_sample_bus_solo(int in_bus, bool in_enable) {
	orblit_audio_sample_bus_set_solo(in_bus, in_enable);
}

void AudioDriverWeb::set_sample_bus_mute(int in_bus, bool in_enable) {
	orblit_audio_sample_bus_set_mute(in_bus, in_enable);
}

#ifdef THREADS_ENABLED

/// AudioWorkletNode implementation (threads)
void AudioDriverWorklet::_audio_thread_func(void *in_data_arg) {
	AudioDriverWorklet *driver = static_cast<AudioDriverWorklet *>(in_data_arg);
	const int out_samples = memarr_len(driver->get_output_rb());
	const int in_samples = memarr_len(driver->get_input_rb());
	int wpos = 0;
	int to_write = out_samples;
	int rpos = 0;
	int to_read = 0;
	int32_t step = 0;
	while (!driver->quit) {
		if (to_read) {
			driver->lock();
			driver->_audio_driver_capture(rpos, to_read);
			orblit_audio_worklet_state_add(driver->state, STATE_SAMPLES_IN, -to_read);
			driver->unlock();
			rpos += to_read;
			if (rpos >= in_samples) {
				rpos -= in_samples;
			}
		}
		if (to_write) {
			driver->lock();
			driver->_audio_driver_process(wpos, to_write);
			orblit_audio_worklet_state_add(driver->state, STATE_SAMPLES_OUT, to_write);
			driver->unlock();
			wpos += to_write;
			if (wpos >= out_samples) {
				wpos -= out_samples;
			}
		}
		step = orblit_audio_worklet_state_wait(driver->state, STATE_PROCESS, step, 1);
		to_write = out_samples - orblit_audio_worklet_state_get(driver->state, STATE_SAMPLES_OUT);
		to_read = orblit_audio_worklet_state_get(driver->state, STATE_SAMPLES_IN);
	}
}

Error AudioDriverWorklet::create(int &in_buffer_size, int in_channels_arg) {
	if (!orblit_audio_has_worklet()) {
		return ERR_UNAVAILABLE;
	}
	return (Error)orblit_audio_worklet_create(in_channels_arg);
}

void AudioDriverWorklet::start(float *in_out_buf, int in_out_buf_size, float *in_in_buf, int in_in_buf_size) {
	orblit_audio_worklet_start(in_in_buf, in_in_buf_size, in_out_buf, in_out_buf_size, state);
	thread.start(_audio_thread_func, this);
}

void AudioDriverWorklet::lock() {
	mutex.lock();
}

void AudioDriverWorklet::unlock() {
	mutex.unlock();
}

void AudioDriverWorklet::finish_driver() {
	if (thread.is_started()) {
		quit = true; // Ask thread to quit.
		thread.wait_to_finish();
	}
}

#else // No threads.

/// AudioWorkletNode implementation (no threads)
AudioDriverWorklet *AudioDriverWorklet::singleton = nullptr;

Error AudioDriverWorklet::create(int &in_buffer_size, int in_channels_arg) {
	if (!orblit_audio_has_worklet()) {
		return ERR_UNAVAILABLE;
	}
	return (Error)orblit_audio_worklet_create(in_channels_arg);
}

void AudioDriverWorklet::start(float *in_out_buf, int in_out_buf_size, float *in_in_buf, int in_in_buf_size) {
	_audio_driver_process();
	orblit_audio_worklet_start_no_threads(in_out_buf, in_out_buf_size, &_process_callback, in_in_buf, in_in_buf_size, &_capture_callback);
}

void AudioDriverWorklet::_process_callback(int in_pos_arg, int in_samples_arg) {
	AudioDriverWorklet *driver = AudioDriverWorklet::get_singleton();
	driver->_audio_driver_process(in_pos_arg, in_samples_arg);
}

void AudioDriverWorklet::_capture_callback(int in_pos_arg, int in_samples_arg) {
	AudioDriverWorklet *driver = AudioDriverWorklet::get_singleton();
	driver->_audio_driver_capture(in_pos_arg, in_samples_arg);
}

#endif // THREADS_ENABLED

/// ScriptProcessorNode implementation
AudioDriverScriptProcessor *AudioDriverScriptProcessor::singleton = nullptr;

void AudioDriverScriptProcessor::_process_callback() {
	AudioDriverScriptProcessor::get_singleton()->_audio_driver_capture();
	AudioDriverScriptProcessor::get_singleton()->_audio_driver_process();
}

Error AudioDriverScriptProcessor::create(int &in_buffer_samples, int in_channels_arg) {
	if (!orblit_audio_has_script_processor()) {
		return ERR_UNAVAILABLE;
	}
	return (Error)orblit_audio_script_create(&in_buffer_samples, in_channels_arg);
}

void AudioDriverScriptProcessor::start(float *in_out_buf, int in_out_buf_size, float *in_in_buf, int in_in_buf_size) {
	orblit_audio_script_start(in_in_buf, in_in_buf_size, in_out_buf, in_out_buf_size, &_process_callback);
}
