/**************************************************************************/
/*  input_event_touch.cpp                                                 */

#include "core/input/input_event.h"
#include "core/math/transform_planar.h"
#include "core/object/class_registry.h"

RequiredResult<InputEvent> InputEventScreenTouch::xformed_by(const Transform2D &in_xform, const Vector2 &in_local_ofs) const {
	Ref<InputEventScreenTouch> copy = _new_copy<InputEventScreenTouch>();
	copy->set_index(index);
	copy->set_position(in_xform.xform(pos + in_local_ofs));
	copy->set_pressed(pressed);
	copy->set_canceled(canceled);
	copy->set_double_tap(double_tap);
	copy->set_long_press(long_press);

	copy->merge_meta_from(this);
	return copy;
}

String InputEventScreenTouch::as_text() const {
	const String status = canceled ? RTR("canceled") : (pressed ? RTR("touched") : RTR("released"));
	return vformat(RTR("Screen %s at (%s) with %s touch points"), status, String(pos), itos(index));
}

String InputEventScreenTouch::_to_string() {
	return vformat("InputEventScreenTouch: index=%d, pressed=%s, canceled=%s, position=(%s), double_tap=%s long_press=%s",
			index, _bool_text(pressed), _bool_text(canceled), String(pos), _bool_text(double_tap), _bool_text(long_press));
}

void InputEventScreenTouch::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_index", "index"), &InputEventScreenTouch::set_index);
	ClassRegistry::bind_method(D_METHOD("get_index"), &InputEventScreenTouch::get_index);

	ClassRegistry::bind_method(D_METHOD("set_position", "position"), &InputEventScreenTouch::set_position);
	ClassRegistry::bind_method(D_METHOD("get_position"), &InputEventScreenTouch::get_position);

	ClassRegistry::bind_method(D_METHOD("set_pressed", "pressed"), &InputEventScreenTouch::set_pressed);
	ClassRegistry::bind_method(D_METHOD("set_canceled", "canceled"), &InputEventScreenTouch::set_canceled);

	ClassRegistry::bind_method(D_METHOD("set_double_tap", "double_tap"), &InputEventScreenTouch::set_double_tap);
	ClassRegistry::bind_method(D_METHOD("is_double_tap"), &InputEventScreenTouch::is_double_tap);

	ClassRegistry::bind_method(D_METHOD("set_long_press", "long_press"), &InputEventScreenTouch::set_long_press);
	ClassRegistry::bind_method(D_METHOD("is_long_press"), &InputEventScreenTouch::is_long_press);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "index"), "set_index", "get_index");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "position", PROPERTY_HINT_NONE, "suffix:px"), "set_position", "get_position");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "canceled"), "set_canceled", "is_canceled");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "pressed"), "set_pressed", "is_pressed");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "double_tap"), "set_double_tap", "is_double_tap");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "long_press"), "set_long_press", "is_long_press");
}

RequiredResult<InputEvent> InputEventScreenDrag::xformed_by(const Transform2D &in_xform, const Vector2 &in_local_ofs) const {
	Ref<InputEventScreenDrag> copy = _new_copy<InputEventScreenDrag>();
	copy->set_index(index);
	copy->set_pressure(pressure);
	copy->set_pen_inverted(pen_inverted);
	copy->set_tilt(tilt);
	copy->set_position(in_xform.xform(pos + in_local_ofs));
	copy->set_relative(in_xform.basis_xform(relative));
	copy->set_relative_screen_position(screen_relative);
	copy->set_velocity(in_xform.basis_xform(velocity));
	copy->set_screen_velocity(screen_velocity);

	copy->merge_meta_from(this);
	return copy;
}

String InputEventScreenDrag::as_text() const {
	return vformat(RTR("Screen dragged with %s touch points at position (%s) with velocity of (%s)"), itos(index), String(pos), String(velocity));
}

String InputEventScreenDrag::_to_string() {
	return vformat("InputEventScreenDrag: index=%d, position=(%s), relative=(%s), velocity=(%s), pressure=%.2f, tilt=(%s), pen_inverted=(%s)",
			index, String(pos), String(relative), String(velocity), pressure, String(tilt), pen_inverted);
}

bool InputEventScreenDrag::accumulate(const Ref<InputEvent> &in_event) {
	const Ref<InputEventScreenDrag> later = in_event;
	if (later.is_null() || index != later->index) {
		return false;
	}

	// The newest position and velocity win. Distances add up.
	pos = later->pos;
	velocity = later->velocity;
	screen_velocity = later->screen_velocity;
	relative += later->relative;
	screen_relative += later->screen_relative;
	return true;
}

void InputEventScreenDrag::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_index", "index"), &InputEventScreenDrag::set_index);
	ClassRegistry::bind_method(D_METHOD("get_index"), &InputEventScreenDrag::get_index);

	ClassRegistry::bind_method(D_METHOD("set_tilt", "tilt"), &InputEventScreenDrag::set_tilt);
	ClassRegistry::bind_method(D_METHOD("get_tilt"), &InputEventScreenDrag::get_tilt);

	ClassRegistry::bind_method(D_METHOD("set_pressure", "pressure"), &InputEventScreenDrag::set_pressure);
	ClassRegistry::bind_method(D_METHOD("get_pressure"), &InputEventScreenDrag::get_pressure);

	ClassRegistry::bind_method(D_METHOD("set_pen_inverted", "pen_inverted"), &InputEventScreenDrag::set_pen_inverted);
	ClassRegistry::bind_method(D_METHOD("get_pen_inverted"), &InputEventScreenDrag::get_pen_inverted);

	ClassRegistry::bind_method(D_METHOD("set_position", "position"), &InputEventScreenDrag::set_position);
	ClassRegistry::bind_method(D_METHOD("get_position"), &InputEventScreenDrag::get_position);

	ClassRegistry::bind_method(D_METHOD("set_relative", "relative"), &InputEventScreenDrag::set_relative);
	ClassRegistry::bind_method(D_METHOD("get_relative"), &InputEventScreenDrag::get_relative);

	ClassRegistry::bind_method(D_METHOD("set_screen_relative", "relative"), &InputEventScreenDrag::set_relative_screen_position);
	ClassRegistry::bind_method(D_METHOD("get_screen_relative"), &InputEventScreenDrag::get_relative_screen_position);

	ClassRegistry::bind_method(D_METHOD("set_velocity", "velocity"), &InputEventScreenDrag::set_velocity);
	ClassRegistry::bind_method(D_METHOD("get_velocity"), &InputEventScreenDrag::get_velocity);

	ClassRegistry::bind_method(D_METHOD("set_screen_velocity", "velocity"), &InputEventScreenDrag::set_screen_velocity);
	ClassRegistry::bind_method(D_METHOD("get_screen_velocity"), &InputEventScreenDrag::get_screen_velocity);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "index"), "set_index", "get_index");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "tilt"), "set_tilt", "get_tilt");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "pressure"), "set_pressure", "get_pressure");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "pen_inverted"), "set_pen_inverted", "get_pen_inverted");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "position", PROPERTY_HINT_NONE, "suffix:px"), "set_position", "get_position");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "relative", PROPERTY_HINT_NONE, "suffix:px"), "set_relative", "get_relative");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "screen_relative", PROPERTY_HINT_NONE, "suffix:px"), "set_screen_relative", "get_screen_relative");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "velocity", PROPERTY_HINT_NONE, "suffix:px/s"), "set_velocity", "get_velocity");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "screen_velocity", PROPERTY_HINT_NONE, "suffix:px/s"), "set_screen_velocity", "get_screen_velocity");
}
