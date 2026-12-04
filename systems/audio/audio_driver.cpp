/**************************************************************************/
/*  audio_driver.cpp                                                      */

#include "audio_driver.h"

#include "core/config/project_settings.h"
#include "core/os/os.h"
#include "scene/resources/audio/audio_stream.h"
#include "systems/audio/audio_driver_dummy.h"
#include "systems/audio/audio_system.h"

AudioDriver *AudioDriver::singleton = nullptr;
AudioDriver *AudioDriver::get_singleton() {
	return singleton;
}

void AudioDriver::set_singleton() {
	singleton = this;
}

#ifdef DEBUG_ENABLED
void AudioDriver::start_counting_ticks() {
	prof_ticks.set(OS::get_singleton()->get_ticks_usec());
}

void AudioDriver::stop_counting_ticks() {
	prof_time.add(OS::get_singleton()->get_ticks_usec() - prof_ticks.get());
}
#endif // DEBUG_ENABLED

void AudioDriver::audio_system_process(int in_frames, int32_t *in_buffer_arg, bool in_update_mix_time) {
	if (in_update_mix_time) {
		update_mix_time(in_frames);
	}

	if (AudioSystem::get_singleton()) {
		AudioSystem::get_singleton()->_driver_process(in_frames, in_buffer_arg);
	}
}

void AudioDriver::update_mix_time(int in_frames) {
	_last_mix_frames = in_frames;
	if (OS::get_singleton()) {
		_last_mix_time = OS::get_singleton()->get_ticks_usec();
	}
}

double AudioDriver::get_time_since_last_mix() {
	lock();
	uint64_t last_mix_time = _last_mix_time;
	unlock();
	return (OS::get_singleton()->get_ticks_usec() - last_mix_time) / 1000000.0;
}

double AudioDriver::get_time_to_next_mix() {
	lock();
	uint64_t last_mix_time = _last_mix_time;
	uint64_t last_mix_frames = _last_mix_frames;
	unlock();
	double total = (OS::get_singleton()->get_ticks_usec() - last_mix_time) / 1000000.0;
	double mix_buffer = last_mix_frames / (double)get_mix_rate();
	return mix_buffer - total;
}

void AudioDriver::input_buffer_init(int driver_buffer_frames) {
	const int input_buffer_channels = 2;
	input_buffer.resize(driver_buffer_frames * input_buffer_channels * 4);
	input_position = 0;
	input_size = 0;
}

void AudioDriver::input_buffer_write(int32_t sample) {
	if ((int)input_position < input_buffer.size()) {
		input_buffer.write[input_position++] = sample;
		if ((int)input_position >= input_buffer.size()) {
			input_position = 0;
		}
		if ((int)input_size < input_buffer.size()) {
			input_size++;
		}
	} else {
		// This protection was added in GH-26505 due to a "possible crash".
		// This cannot have happened unless two non-locked threads entered function simultaneously, which was possible when multiple calls to
		// `AudioDriver::input_start()` did not raise an error condition.
		PRINT_WARNING("input_buffer_write: Invalid input_position=" + itos(input_position) + " input_buffer.size()=" + itos(input_buffer.size()));
	}
}

int AudioDriver::_get_configured_mix_rate() {
	StringName audio_driver_setting = "audio/driver/mix_rate";
	int mix_rate = GET_PROJECT_SETTING(audio_driver_setting);

#ifdef WEB_ENABLED
	// `0` is an acceptable value (resorts to the browser's default).
	return MAX(0, mix_rate);
#else // !WEB_ENABLED
	// In the case of invalid mix rate, let's default to a sensible value..
	if (mix_rate <= 0) {
		PRINT_WARNING(vformat("Invalid mix rate of %d, consider reassigning setting \'%s\'. \nDefaulting mix rate to value %d.",
				mix_rate, audio_driver_setting, AudioDriverManager::DEFAULT_MIX_RATE));
		mix_rate = AudioDriverManager::DEFAULT_MIX_RATE;
	}
	return mix_rate;
#endif
}

AudioDriver::SpeakerMode AudioDriver::get_speaker_mode_by_total_channels(int in_channels_arg) const {
	switch (in_channels_arg) {
		case 4:
			return SPEAKER_SURROUND_31;
		case 6:
			return SPEAKER_SURROUND_51;
		case 8:
			return SPEAKER_SURROUND_71;
	}

	// Default to STEREO
	return SPEAKER_MODE_STEREO;
}

int AudioDriver::get_total_channels_by_speaker_mode(AudioDriver::SpeakerMode in_mode) const {
	switch (in_mode) {
		case SPEAKER_MODE_STEREO:
			return 2;
		case SPEAKER_SURROUND_31:
			return 4;
		case SPEAKER_SURROUND_51:
			return 6;
		case SPEAKER_SURROUND_71:
			return 8;
	}

	RETURN_VALUE_AFTER_ERROR(2);
}

PackedStringArray AudioDriver::get_output_device_list() {
	PackedStringArray list;

	list.push_back("Default");

	return list;
}

String AudioDriver::get_output_device() {
	return "Default";
}

PackedStringArray AudioDriver::get_input_device_list() {
	PackedStringArray list;

	list.push_back("Default");

	return list;
}

void AudioDriver::start_sample_playback(const Ref<AudioSamplePlayback> &in_playback) {
	if (in_playback.is_valid()) {
		if (in_playback->stream.is_valid()) {
			PRINT_EDITOR_WARNING(vformat(R"(Trying to play stream (%s) as a sample (%s), but the driver doesn't support sample playback.)", in_playback->get_instance_id(), in_playback->stream->get_instance_id()));
		} else {
			PRINT_EDITOR_WARNING(vformat(R"(Trying to play stream (%s) as a null sample, but the driver doesn't support sample playback.)", in_playback->get_instance_id()));
		}
	} else {
		PRINT_EDITOR_WARNING("Trying to play a null sample playback from a driver that doesn't support sample playback.");
	}
}

AudioDriverDummy AudioDriverManager::dummy_driver;
AudioDriver *AudioDriverManager::drivers[MAX_DRIVERS] = {
	&AudioDriverManager::dummy_driver,
};
int AudioDriverManager::driver_count = 1;

void AudioDriverManager::add_driver(AudioDriver *in_driver) {
	RETURN_IF(driver_count >= MAX_DRIVERS);
	drivers[driver_count - 1] = in_driver;

	// Last driver is always our dummy driver
	drivers[driver_count++] = &AudioDriverManager::dummy_driver;
}

int AudioDriverManager::get_driver_count() {
	return driver_count;
}

void AudioDriverManager::initialize(int in_driver) {
	DEFINE_PROJECT_SETTING_RESTART("audio/driver/enable_input", false);
	DEFINE_PROJECT_SETTING_RESTART(PropertyInfo(Variant::INT, "audio/driver/mix_rate", PROPERTY_HINT_RANGE, "11025,192000,1,or_greater,suffix:Hz"), DEFAULT_MIX_RATE);
	DEFINE_PROJECT_SETTING_RESTART(PropertyInfo(Variant::INT, "audio/driver/mix_rate.web", PROPERTY_HINT_RANGE, "0,192000,1,or_greater,suffix:Hz"), 0); // Safer default output_latency for web (use browser default).

	int failed_driver = -1;

	// Check if there is a selected driver
	if (in_driver >= 0 && in_driver < driver_count) {
		if (drivers[in_driver]->init() == OK) {
			drivers[in_driver]->set_singleton();
			return;
		} else {
			failed_driver = in_driver;
		}
	}

	// No selected driver, try them all in order
	for (int i = 0; i < driver_count; i++) {
		// Don't re-init the driver if it failed above
		if (i == failed_driver) {
			continue;
		}

		if (drivers[i]->init() == OK) {
			drivers[i]->set_singleton();
			break;
		}
	}

	if (driver_count > 1 && String(AudioDriver::get_singleton()->get_name()) == "Dummy") {
		PRINT_WARNING("All audio drivers failed, falling back to the dummy driver.");
	}
}

AudioDriver *AudioDriverManager::get_driver(int in_driver) {
	RETURN_VALUE_IF_BAD_INDEX(in_driver, driver_count, nullptr);
	return drivers[in_driver];
}
