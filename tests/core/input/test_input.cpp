/**************************************************************************/
/*  test_input.cpp                                                        */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_input)

#include "core/config/project_settings.h"
#include "core/input/input.h"

namespace TestInput {

struct SensorPad : public Input::JoypadFeatures {
	bool has_joy_motion_sensors() const override { return true; }
	void set_joy_motion_sensors_enabled(bool) override {}
};

static void connect_pad(const String &in_guid) {
	Input::get_singleton()->joy_connection_changed(0, true, "Test pad", in_guid);
}

TEST_CASE("[Stage][Input] A button mapped to a trigger lets go of it on release") {
	Input *input = Input::get_singleton();
	input->add_joy_mapping("trigger_test,Trigger Pad,lefttrigger:b0");
	connect_pad("trigger_test");

	input->joy_button(0, JoyButton::A, true);
	CHECK(input->get_joy_axis(0, JoyAxis::TRIGGER_LEFT) == 1.0f);
	input->joy_button(0, JoyButton::A, false);
	CHECK(input->get_joy_axis(0, JoyAxis::TRIGGER_LEFT) == 0.0f);
}

TEST_CASE("[Stage][Input] A joypad whose mapping is removed takes the fallback") {
	Input *input = Input::get_singleton();
	input->add_joy_mapping("fallback_test,Fallback Pad,b:b0");
	input->add_joy_mapping("removed_test,Removed Pad,x:b0");
	input->set_fallback_mapping("fallback_test");
	connect_pad("removed_test");

	input->remove_joy_mapping("removed_test");
	input->joy_button(0, JoyButton::A, true);
	CHECK(input->is_joy_button_pressed(0, JoyButton::B));
	CHECK_FALSE(input->is_joy_button_pressed(0, JoyButton::X));
}

TEST_CASE("[Stage][Input] Starting a calibration drops the previous one") {
	Input *input = Input::get_singleton();
	SensorPad pad;
	connect_pad("sensor_test");
	input->set_joy_features(0, &pad);
	input->set_joy_motion_sensors_enabled(0, true);
	input->set_joy_motion_sensors_calibration(0, Dictionary());
	CHECK(input->is_joy_motion_sensors_calibrated(0));

	input->start_joy_motion_sensors_calibration(0);
	CHECK(input->is_joy_motion_sensors_calibrating(0));
	CHECK_FALSE(input->is_joy_motion_sensors_calibrated(0));
}

#ifdef TOOLS_ENABLED
static bool offers_action(const String &in_method, int in_argument) {
	List<String> options;
	Input::get_singleton()->get_argument_options(in_method, in_argument, &options);
	return options.find("\"test_jump\"") != nullptr;
}

TEST_CASE("[Stage][Input] Action names are offered for action arguments only") {
	ProjectSettings::get_singleton()->set_setting("input/test_jump", Dictionary());

	CHECK(offers_action("get_vector", 3));
	CHECK_FALSE(offers_action("get_vector", 4));
	CHECK(offers_action("get_axis", 1));
	CHECK_FALSE(offers_action("get_axis", 2));
	CHECK(offers_action("action_release", 0));
	CHECK_FALSE(offers_action("action_release", 1));

	ProjectSettings::get_singleton()->clear("input/test_jump");
}
#endif

} // namespace TestInput
