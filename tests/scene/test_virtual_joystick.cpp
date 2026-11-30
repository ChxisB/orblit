/**************************************************************************/
/*  test_virtual_joystick.cpp                                             */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_virtual_joystick)

#include "core/input/input.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "scene/ui/virtual_joystick.h"
#include "tests/display_system_mock.h"

namespace TestVirtualJoystick {

static VirtualJoystick *make_joystick() {
	VirtualJoystick *stick = memnew(VirtualJoystick);
	Stage::get_singleton()->get_root()->add_child(stick);
	stick->set_size(Size2(200, 200));
	stick->set_position(Point2());
	stick->set_joystick_size(100);
	return stick;
}

static void touch(const Point2 &p_pos, bool p_pressed) {
	SEND_GUI_TOUCH_EVENT(p_pos, p_pressed, false);
}

static void drag(const Point2 &p_pos) {
	Ref<InputEventScreenDrag> event;
	event.instantiate();
	event->set_position(p_pos);
	_SEND_DISPLAYSYSTEM_EVENT(event);
	MessageQueue::get_singleton()->flush();
}

// The base sits at (100, 100) with a radius of 50.
static void drag_from_centre(const Vector2 &p_offset) {
	touch(Point2(100, 100), true);
	drag(Point2(100, 100) + p_offset);
}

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

	memdelete(stick);
}

TEST_CASE("[Stage][VirtualJoystick] Inside the deadzone the value is zero") {
	VirtualJoystick *stick = make_joystick();
	stick->set_deadzone_ratio(0.2);

	drag_from_centre(Vector2(5, 0));
	CHECK(stick->get_value() == Vector2());
	touch(Point2(105, 100), false);

	memdelete(stick);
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

	memdelete(stick);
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

	memdelete(stick);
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

	memdelete(stick);
}

TEST_CASE("[Stage][VirtualJoystick] Device input leaves the stick alone when the option is off") {
	VirtualJoystick *stick = make_joystick();

	SEND_GUI_KEY_EVENT(Key::A);
	CHECK(stick->is_visible());

	memdelete(stick);
}

TEST_CASE("[Stage][VirtualJoystick] The four actions follow the drag as before") {
	VirtualJoystick *stick = make_joystick();
	Input *input = Input::get_singleton();

	drag_from_centre(Vector2(25, 0));
	CHECK(input->get_action_strength("ui_right") == doctest::Approx(0.5));
	CHECK_FALSE(input->is_action_pressed("ui_left"));

	touch(Point2(125, 100), false);
	CHECK_FALSE(input->is_action_pressed("ui_right"));

	memdelete(stick);
}

TEST_CASE("[Stage][VirtualJoystick] A press with haptics set still presses the stick") {
	VirtualJoystick *stick = make_joystick();
	stick->set_haptic_press_ms(20);
	stick->set_haptic_press_amplitude(0.5);

	touch(Point2(100, 100), true);
	CHECK(stick->is_active());
	touch(Point2(100, 100), false);

	memdelete(stick);
}

} // namespace TestVirtualJoystick
