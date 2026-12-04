/**************************************************************************/
/*  audio_driver_dummy.cpp                                                */

#include "audio_driver_dummy.h"

#include "core/os/os.h"

AudioDriverDummy *AudioDriverDummy::singleton = nullptr;

Error AudioDriverDummy::init() {
	active.clear();
	exit_thread.clear();
	samples_in = nullptr;

	if (mix_rate == -1) {
		mix_rate = _get_configured_mix_rate();
	}

	channels = get_channels();
	samples_in = heap_new_array(int32_t, size_t(buffer_frames) * channels);

	if (use_threads) {
		thread.start(AudioDriverDummy::thread_func, this);
	}

	return OK;
}

void AudioDriverDummy::thread_func(void *in_udata) {
	AudioDriverDummy *ad = static_cast<AudioDriverDummy *>(in_udata);

	uint64_t usdelay = (ad->buffer_frames / float(ad->mix_rate)) * 1000000;

	while (!ad->exit_thread.is_set()) {
		if (ad->active.is_set()) {
			ad->lock();
			ad->start_counting_ticks();

			ad->audio_system_process(ad->buffer_frames, ad->samples_in);

			ad->stop_counting_ticks();
			ad->unlock();
		}

		OS::get_singleton()->delay_usec(usdelay);
	}
}

void AudioDriverDummy::start() {
	active.set();
}

int AudioDriverDummy::get_mix_rate() const {
	return mix_rate;
}

AudioDriver::SpeakerMode AudioDriverDummy::get_speaker_mode() const {
	return speaker_mode;
}

void AudioDriverDummy::lock() {
	mutex.lock();
}

void AudioDriverDummy::unlock() {
	mutex.unlock();
}

void AudioDriverDummy::set_use_threads(bool in_use_threads) {
	use_threads = in_use_threads;
}

void AudioDriverDummy::set_speaker_mode(SpeakerMode in_mode) {
	speaker_mode = in_mode;
}

void AudioDriverDummy::set_mix_rate(int in_rate) {
	mix_rate = in_rate;
}

uint32_t AudioDriverDummy::get_channels() const {
	static const int channels_for_mode[4] = { 2, 4, 8, 16 };
	return channels_for_mode[speaker_mode];
}

void AudioDriverDummy::mix_audio(int in_frames, int32_t *in_buffer_arg) {
	RETURN_IF(!active.is_set()); // If not active, should not mix.
	RETURN_IF(use_threads == true); // If using threads, this will not work well.

	uint32_t todo = in_frames;
	while (todo) {
		uint32_t to_mix = MIN(buffer_frames, todo);
		lock();
		audio_system_process(to_mix, samples_in);
		unlock();

		uint32_t total_samples = to_mix * channels;

		for (uint32_t i = 0; i < total_samples; i++) {
			in_buffer_arg[i] = samples_in[i];
		}

		todo -= to_mix;
		in_buffer_arg += total_samples;
	}
}

void AudioDriverDummy::finish() {
	if (use_threads) {
		exit_thread.set();
		if (thread.is_started()) {
			thread.wait_to_finish();
		}
	}

	if (samples_in) {
		heap_delete_array(samples_in);
	}
}

AudioDriverDummy::AudioDriverDummy() {
	singleton = this;
}
