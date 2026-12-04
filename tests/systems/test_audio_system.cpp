/**************************************************************************/
/*  test_audio_system.cpp                                                 */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_audio_system)

#include "systems/audio/audio_driver_dummy.h"
#include "systems/audio/audio_system.h"
#include "systems/audio/effects/audio_effect_delay.h"

namespace TestAudioSystem {

static bool feeding = false;

// Plays a steady tone into the second bus from inside the mix.
static void feed_second_bus(void *) {
	if (!feeding) {
		return;
	}
	AudioSystem *audio = AudioSystem::get_singleton();
	AudioFrame *buffer = audio->thread_get_channel_mix_buffer(1, 0);
	for (int i = 0; i < audio->thread_get_mix_buffer_size(); i++) {
		buffer[i] = AudioFrame(0.5, 0.5);
	}
}

// Mixes on the test's thread and reports whether anything came out.
static bool mix_is_audible(int in_frames) {
	AudioDriverDummy *driver = AudioDriverDummy::get_dummy_singleton();
	LocalVector<int32_t> output;
	output.resize(in_frames * driver->get_channels());
	driver->mix_audio(in_frames, output.ptr());
	for (const int32_t sample : output) {
		if (sample != 0) {
			return true;
		}
	}
	return false;
}

TEST_CASE("[Audio][AudioSystem] A bus stays on for its echo, then switches off") {
	AudioDriverDummy *driver = AudioDriverDummy::get_dummy_singleton();
	driver->finish();
	driver->set_use_threads(false);
	driver->init();
	driver->start();

	AudioSystem *audio = AudioSystem::get_singleton();
	audio->add_bus();
	Ref<AudioEffectDelay> echo;
	echo.instantiate();
	echo->set_tap1_delay_ms(1000);
	echo->set_tap2_active(false);
	audio->add_bus_effect(1, echo);
	audio->add_bus_effect(1, echo);
	audio->set_bus_effect_enabled(1, 1, false);

	// A layout keeps which effects are off.
	const Ref<AudioBusLayout> layout = audio->generate_bus_layout();
	audio->set_bus_count(1);
	audio->set_bus_layout(layout);
	REQUIRE(audio->get_bus_count() == 2);
	CHECK(audio->is_bus_effect_enabled(1, 0));
	CHECK_FALSE(audio->is_bus_effect_enabled(1, 1));

	audio->add_mix_callback(&feed_second_bus, nullptr);
	feeding = true;
	CHECK(mix_is_audible(512));
#ifdef DEBUG_ENABLED
	audio->set_debug_mute(true);
	CHECK_FALSE(mix_is_audible(512));
	audio->set_debug_mute(false);
#endif // DEBUG_ENABLED
	feeding = false;

	// The echo after 1 s restarts the 2 s wait before the channel switches off.
	const int second = audio->get_mix_rate();
	mix_is_audible(second * 5 / 2);
	CHECK(audio->is_bus_channel_active(1, 0));
	mix_is_audible(second);
	CHECK_FALSE(audio->is_bus_channel_active(1, 0));

	audio->remove_mix_callback(&feed_second_bus, nullptr);
	audio->set_bus_count(1);
	driver->finish();
	driver->set_use_threads(true);
	driver->init();
	driver->start();
}

} // namespace TestAudioSystem
