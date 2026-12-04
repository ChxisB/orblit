/**************************************************************************/
/*  input_event_gesture.cpp                                               */

#include "core/input/input_event.h"
#include "core/math/transform_planar.h"
#include "core/object/class_registry.h"

void InputEventGesture::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_position", "position"), &InputEventGesture::set_position);
	ClassRegistry::bind_method(D_METHOD("get_position"), &InputEventGesture::get_position);

	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "position", PROPERTY_HINT_NONE, "suffix:px"), "set_position", "get_position");
}

RequiredResult<InputEvent> InputEventMagnifyGesture::xformed_by(const Transform2D &in_xform, const Vector2 &in_local_ofs) const {
	Ref<InputEventMagnifyGesture> copy = _new_copy<InputEventMagnifyGesture>();
	copy->set_modifiers_from_event(this);
	copy->set_position(in_xform.xform(get_position() + in_local_ofs));
	copy->set_factor(factor);
	copy->merge_meta_from(this);
	return copy;
}

String InputEventMagnifyGesture::as_text() const {
	return vformat(RTR("Magnify Gesture at (%s) with factor %s"), String(get_position()), rtos(factor));
}

String InputEventMagnifyGesture::_to_string() {
	return vformat("InputEventMagnifyGesture: factor=%.2f, position=(%s)", factor, String(get_position()));
}

void InputEventMagnifyGesture::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_factor", "factor"), &InputEventMagnifyGesture::set_factor);
	ClassRegistry::bind_method(D_METHOD("get_factor"), &InputEventMagnifyGesture::get_factor);

	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "factor"), "set_factor", "get_factor");
}

RequiredResult<InputEvent> InputEventPanGesture::xformed_by(const Transform2D &in_xform, const Vector2 &in_local_ofs) const {
	Ref<InputEventPanGesture> copy = _new_copy<InputEventPanGesture>();
	copy->set_modifiers_from_event(this);
	copy->set_position(in_xform.xform(get_position() + in_local_ofs));
	copy->set_delta(delta);
	copy->merge_meta_from(this);
	return copy;
}

String InputEventPanGesture::as_text() const {
	return vformat(RTR("Pan Gesture at (%s) with delta (%s)"), String(get_position()), String(delta));
}

String InputEventPanGesture::_to_string() {
	return vformat("InputEventPanGesture: delta=(%s), position=(%s)", String(delta), String(get_position()));
}

void InputEventPanGesture::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_delta", "delta"), &InputEventPanGesture::set_delta);
	ClassRegistry::bind_method(D_METHOD("get_delta"), &InputEventPanGesture::get_delta);

	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "delta"), "set_delta", "get_delta");
}
