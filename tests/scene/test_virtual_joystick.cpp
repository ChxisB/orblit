/**************************************************************************/
/*  test_virtual_joystick.cpp                                             */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_virtual_joystick)

#include "core/input/input.h"
#include "core/input/input_map.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "scene/ui/virtual_joystick.h"
#include "tests/display_system_mock.h"
#include "tests/signal_watcher.h"

namespace TestVirtualJoystick {

static VirtualJoystick *make_joystick() {
	VirtualJoystick *stick = heap_new(VirtualJoystick);
	Stage::get_singleton()->get_root()->add_child(stick);
	stick->set_size(Size2(200, 200));
	stick->set_position(Point2());
	stick->set_joystick_size(100);
	return stick;
}

static void touch(const Point2 &in_pos_arg, bool in_pressed) {
	SEND_GUI_TOUCH_EVENT(in_pos_arg, in_pressed, false);
}

static void drag(const Point2 &in_pos_arg) {
	Ref<InputEventScreenDrag> event;
	event.instantiate();
	event->set_position(in_pos_arg);
	_SEND_DISPLAYSYSTEM_EVENT(event);
	MessageQueue::get_singleton()->flush();
}

// The base sits at (100, 100) with a radius of 50.
static void drag_from_centre(const Vector2 &in_offset_arg) {
	touch(Point2(100, 100), true);
	drag(Point2(100, 100) + in_offset_arg);
}

// The input state outlives an erased action, so every fixture adds fresh names.
// Reused names would carry a press from one case into the next.
static StringName add_action(const String &in_name_arg) {
	InputMap::get_singleton()->add_action(in_name_arg);
	return in_name_arg;
}

struct ActionStick {
	VirtualJoystick *stick = make_joystick();
	StringName touch_action;
	StringName threshold_action;
	StringName release_action;
	StringName tap_action;

	ActionStick() {
		static int serial = 0;
		const String prefix = "joystick_test_" + itos(serial++) + "_";
		touch_action = add_action(prefix + "touch");
		threshold_action = add_action(prefix + "threshold");
		release_action = add_action(prefix + "release");
		tap_action = add_action(prefix + "tap");
		stick->set_action_touch(touch_action);
		stick->set_action_threshold(threshold_action);
		stick->set_action_release(release_action);
		stick->set_action_tap(tap_action);
	}

	~ActionStick() {
		heap_delete(stick);
		for (const StringName &action : { touch_action, threshold_action, release_action, tap_action }) {
			InputMap::get_singleton()->erase_action(action);
		}
	}
};

TEST_CASE("[Stage][VirtualJoystick] The value is the drag over the radius") {
	VirtualJoystick *stick = make_joystick();

	drag_from_centre(Vector2(25, 0));
	CHECK(stick->is_active());
	CHECK(stick->get_value().is_equal_approx(Vector2(0.5, 0)));

	drag(Point2(190, 100));
	CHECK(stick->get_value().is_equal_approx(Vector2(1, 0)));

	touch(Point2(190, 100), false);
	CHECK_FALSE(stick->is_active());
	CHECK(stick->get_value() == Vector2());

	heap_delete(stick);
}

TEST_CASE("[Stage][VirtualJoystick] Inside the deadzone the value is zero") {
	VirtualJoystick *stick = make_joystick();
	stick->set_deadzone_ratio(0.2);

	drag_from_centre(Vector2(5, 0));
	CHECK(stick->get_value() == Vector2());
	touch(Point2(105, 100), false);

	heap_delete(stick);
}

TEST_CASE("[Stage][VirtualJoystick] Snap turns a drag onto an axis or a diagonal") {
	VirtualJoystick *stick = make_joystick();
	const Vector2 drag_30_degrees = Vector2::from_angle(Math::deg_to_rad(30.0f)) * 25;

	stick->set_snap(VirtualJoystick::SNAP_FOUR);
	drag_from_centre(drag_30_degrees);
	CHECK(stick->get_value().is_equal_approx(Vector2(0.5, 0)));
	touch(Point2(100, 100), false);

	stick->set_snap(VirtualJoystick::SNAP_EIGHT);
	drag_from_centre(drag_30_degrees);
	CHECK(stick->get_value().is_equal_approx(Vector2::from_angle(Math::deg_to_rad(45.0f)) * 0.5));
	touch(Point2(100, 100), false);

	heap_delete(stick);
}

TEST_CASE("[Stage][VirtualJoystick] A touch outside the active region is ignored") {
	VirtualJoystick *stick = make_joystick();
	stick->set_active_region_ratio(Rect2(0.5, 0, 0.5, 1));

	touch(Point2(60, 100), true);
	CHECK_FALSE(stick->is_active());
	touch(Point2(60, 100), false);

	touch(Point2(110, 100), true);
	CHECK(stick->is_active());
	touch(Point2(110, 100), false);

	heap_delete(stick);
}

TEST_CASE("[Stage][VirtualJoystick] Device input hides the stick and a touch shows it") {
	VirtualJoystick *stick = make_joystick();
	stick->set_hide_on_device_input(true);
	CHECK(stick->is_visible());

	SEND_GUI_KEY_EVENT(Key::A);
	CHECK_FALSE(stick->is_visible());

	touch(Point2(100, 100), true);
	CHECK(stick->is_visible());
	CHECK(stick->is_active());
	touch(Point2(100, 100), false);

	heap_delete(stick);
}

TEST_CASE("[Stage][VirtualJoystick] A touch does not show a stick the game hid") {
	VirtualJoystick *stick = make_joystick();
	stick->set_hide_on_device_input(true);
	stick->set_visible(false);

	SEND_GUI_KEY_EVENT(Key::A);
	touch(Point2(100, 100), true);
	CHECK_FALSE(stick->is_visible());
	touch(Point2(100, 100), false);

	heap_delete(stick);
}

TEST_CASE("[Stage][VirtualJoystick] Device input leaves the stick alone when the option is off") {
	VirtualJoystick *stick = make_joystick();

	SEND_GUI_KEY_EVENT(Key::A);
	CHECK(stick->is_visible());

	heap_delete(stick);
}

TEST_CASE("[Stage][VirtualJoystick] The four actions follow the drag as before") {
	VirtualJoystick *stick = make_joystick();
	Input *input = Input::get_singleton();

	drag_from_centre(Vector2(25, 0));
	CHECK(input->get_action_strength("ui_right") == doctest::Approx(0.5));
	CHECK_FALSE(input->is_action_pressed("ui_left"));

	touch(Point2(125, 100), false);
	CHECK_FALSE(input->is_action_pressed("ui_right"));

	heap_delete(stick);
}

TEST_CASE("[Stage][VirtualJoystick] A press with haptics set still presses the stick") {
	VirtualJoystick *stick = make_joystick();
	stick->set_haptic_press_ms(20);
	stick->set_haptic_press_amplitude(0.5);

	touch(Point2(100, 100), true);
	CHECK(stick->is_active());
	touch(Point2(100, 100), false);

	heap_delete(stick);
}

TEST_CASE("[Stage][VirtualJoystick] A touch holds the touch action until the release") {
	ActionStick fixture;
	Input *input = Input::get_singleton();

	touch(Point2(100, 100), true);
	CHECK(input->is_action_pressed(fixture.touch_action));
	touch(Point2(100, 100), false);
	CHECK_FALSE(input->is_action_pressed(fixture.touch_action));
}

TEST_CASE("[Stage][VirtualJoystick] The threshold action follows a drag past the threshold ratio") {
	ActionStick fixture;
	Input *input = Input::get_singleton();
	CHECK(fixture.stick->get_threshold_ratio() == doctest::Approx(0.9));

	drag_from_centre(Vector2(25, 0));
	CHECK_FALSE(input->is_action_pressed(fixture.threshold_action));
	drag(Point2(146, 100));
	CHECK(input->is_action_pressed(fixture.threshold_action));
	drag(Point2(125, 100));
	CHECK_FALSE(input->is_action_pressed(fixture.threshold_action));
	touch(Point2(125, 100), false);

	fixture.stick->set_threshold_ratio(0.4);
	drag_from_centre(Vector2(25, 0));
	CHECK(input->is_action_pressed(fixture.threshold_action));
	touch(Point2(125, 100), false);
	CHECK_FALSE(input->is_action_pressed(fixture.threshold_action));
}

TEST_CASE("[Stage][VirtualJoystick] A tap pulses the tap action and the release action") {
	ActionStick fixture;
	Input *input = Input::get_singleton();
	SIGNAL_WATCH(fixture.stick, "tapped");

	touch(Point2(100, 100), true);
	touch(Point2(100, 100), false);

	CHECK(input->is_action_just_pressed(fixture.tap_action));
	CHECK(input->is_action_just_released(fixture.tap_action));
	CHECK_FALSE(input->is_action_pressed(fixture.tap_action));
	CHECK(input->is_action_just_pressed(fixture.release_action));
	CHECK(input->is_action_just_released(fixture.release_action));
	SIGNAL_CHECK("tapped", { {} });
	SIGNAL_UNWATCH(fixture.stick, "tapped");
}

TEST_CASE("[Stage][VirtualJoystick] A drag release pulses the release action and not the tap action") {
	ActionStick fixture;
	Input *input = Input::get_singleton();

	drag_from_centre(Vector2(25, 0));
	touch(Point2(125, 100), false);

	CHECK(input->is_action_just_pressed(fixture.release_action));
	CHECK_FALSE(input->is_action_just_pressed(fixture.tap_action));
}

TEST_CASE("[Stage][VirtualJoystick] Hiding the stick releases every held action") {
	ActionStick fixture;
	Input *input = Input::get_singleton();

	drag_from_centre(Vector2(46, 0));
	CHECK(input->is_action_pressed(fixture.touch_action));
	CHECK(input->is_action_pressed(fixture.threshold_action));
	CHECK(input->is_action_pressed("ui_right"));

	fixture.stick->hide();
	CHECK_FALSE(fixture.stick->is_active());
	CHECK_FALSE(input->is_action_pressed(fixture.touch_action));
	CHECK_FALSE(input->is_action_pressed(fixture.threshold_action));
	CHECK_FALSE(input->is_action_pressed("ui_right"));
}

TEST_CASE("[Stage][VirtualJoystick] Leaving the tree releases every held action") {
	ActionStick fixture;
	Input *input = Input::get_singleton();

	drag_from_centre(Vector2(46, 0));
	Stage::get_singleton()->get_root()->remove_child(fixture.stick);

	CHECK_FALSE(fixture.stick->is_active());
	CHECK_FALSE(input->is_action_pressed(fixture.touch_action));
	CHECK_FALSE(input->is_action_pressed(fixture.threshold_action));
	CHECK_FALSE(input->is_action_pressed("ui_right"));
}

TEST_CASE("[Stage][VirtualJoystick] An empty or missing action name changes nothing") {
	VirtualJoystick *stick = make_joystick();
	CHECK(stick->get_action_touch() == StringName());
	CHECK(stick->get_action_tap() == StringName());

	touch(Point2(100, 100), true);
	CHECK(stick->is_active());
	touch(Point2(100, 100), false);

	MUTE_ERROR_PRINTING;
	stick->set_action_touch("joystick_test_missing");
	touch(Point2(100, 100), true);
	CHECK(stick->is_active());
	touch(Point2(100, 100), false);
	UNMUTE_ERROR_PRINTING;
	CHECK_FALSE(InputMap::get_singleton()->has_action("joystick_test_missing"));

	heap_delete(stick);
}

TEST_CASE("[Stage][VirtualJoystick] The response curve bends the length and keeps the direction") {
	VirtualJoystick *stick = make_joystick();
	CHECK(stick->get_response_curve() == doctest::Approx(1.0));

	const Vector2 drag_offset = Vector2::from_angle(Math::deg_to_rad(30.0f)) * 25;
	drag_from_centre(drag_offset);
	CHECK(stick->get_value().is_equal_approx(drag_offset / 50));
	touch(Point2(100, 100), false);

	stick->set_response_curve(2.0);
	drag_from_centre(drag_offset);
	CHECK(stick->get_value().length() == doctest::Approx(0.25));
	CHECK(stick->get_value().normalized().is_equal_approx(drag_offset.normalized()));
	drag(Point2(150, 100));
	CHECK(stick->get_value().length() == doctest::Approx(1.0));
	touch(Point2(150, 100), false);

	stick->set_response_curve(0.5);
	drag_from_centre(Vector2(12.5, 0));
	CHECK(stick->get_value().length() == doctest::Approx(0.5));
	touch(Point2(112.5, 100), false);

	heap_delete(stick);
}

TEST_CASE("[Stage][VirtualJoystick] The response curve is clamped to its range") {
	VirtualJoystick *stick = make_joystick();
	stick->set_response_curve(0.0);
	CHECK(stick->get_response_curve() == doctest::Approx(0.25));
	stick->set_response_curve(10.0);
	CHECK(stick->get_response_curve() == doctest::Approx(4.0));
	heap_delete(stick);
}

TEST_CASE("[Stage][VirtualJoystick] The threshold reads the bent length") {
	VirtualJoystick *stick = make_joystick();
	stick->set_threshold_ratio(0.5);
	CHECK_FALSE(stick->is_past_threshold());

	drag_from_centre(Vector2(30, 0));
	CHECK(stick->is_past_threshold());
	stick->set_response_curve(2.0);
	drag(Point2(130, 100));
	CHECK_FALSE(stick->is_past_threshold());
	drag(Point2(140, 100));
	CHECK(stick->is_past_threshold());
	touch(Point2(140, 100), false);
	CHECK_FALSE(stick->is_past_threshold());

	heap_delete(stick);
}

} // namespace TestVirtualJoystick
