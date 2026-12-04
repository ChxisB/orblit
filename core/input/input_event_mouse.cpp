/**************************************************************************/
/*  input_event_mouse.cpp                                                 */

#include "core/input/input_event.h"
#include "core/math/transform_planar.h"
#include "core/object/class_registry.h"

static const char *_mouse_button_descriptions[9] = {
	TTRC("Left Mouse Button"),
	TTRC("Right Mouse Button"),
	TTRC("Middle Mouse Button"),
	TTRC("Mouse Wheel Up"),
	TTRC("Mouse Wheel Down"),
	TTRC("Mouse Wheel Left"),
	TTRC("Mouse Wheel Right"),
	TTRC("Mouse Thumb Button 1"),
	TTRC("Mouse Thumb Button 2")
};

const char *InputEventMouse::_button_description(MouseButton in_button) {
	// MouseButton counts from 1.
	const int64_t slot = (int64_t)in_button - 1;
	const bool named = slot >= 0 && slot < (int64_t)std_size(_mouse_button_descriptions);
	return named ? _mouse_button_descriptions[slot] : nullptr;
}

void InputEventMouse::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_button_mask", "button_mask"), &InputEventMouse::set_button_mask);
	ClassRegistry::bind_method(D_METHOD("get_button_mask"), &InputEventMouse::get_button_mask);

	ClassRegistry::bind_method(D_METHOD("set_position", "position"), &InputEventMouse::set_position);
	ClassRegistry::bind_method(D_METHOD("get_position"), &InputEventMouse::get_position);

	ClassRegistry::bind_method(D_METHOD("set_global_position", "global_position"), &InputEventMouse::set_global_position);
	ClassRegistry::bind_method(D_METHOD("get_global_position"), &InputEventMouse::get_global_position);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "button_mask"), "set_button_mask", "get_button_mask");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "position", PROPERTY_HINT_NONE, "suffix:px"), "set_position", "get_position");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "global_position", PROPERTY_HINT_NONE, "suffix:px"), "set_global_position", "get_global_position");
}

InputEventMouse::InputEventMouse() {
	set_device(DEVICE_ID_MOUSE);
}

RequiredResult<InputEvent> InputEventMouseButton::xformed_by(const Transform2D &in_xform, const Vector2 &in_local_ofs) const {
	Ref<InputEventMouseButton> copy = _new_copy<InputEventMouseButton>();
	copy->set_origin_from(this);
	copy->set_modifiers_from_event(this);

	copy->set_position(in_xform.xform(get_position() + in_local_ofs));
	copy->set_global_position(get_global_position());

	copy->set_button_mask(get_button_mask());
	copy->set_pressed(pressed);
	copy->set_canceled(canceled);
	copy->set_double_click(double_click);
	copy->set_factor(factor);
	copy->set_button_index(button_index);

	copy->merge_meta_from(this);
	return copy;
}

bool InputEventMouseButton::action_match(const Ref<InputEvent> &in_event, bool in_exact_match, float in_deadzone, bool *out_pressed, float *out_strength, float *out_raw_strength) const {
	const Ref<InputEventMouseButton> click = in_event;
	if (click.is_null() || button_index != click->button_index || !_accepts_modifiers(**click, in_exact_match)) {
		return false;
	}
	_write_button_match(click->is_pressed(), out_pressed, out_strength, out_raw_strength);
	return true;
}

bool InputEventMouseButton::is_match(const Ref<InputEvent> &in_event, bool in_exact_match) const {
	const Ref<InputEventMouseButton> click = in_event;
	if (click.is_null() || button_index != click->button_index) {
		return false;
	}
	return !in_exact_match || get_modifiers_mask() == click->get_modifiers_mask();
}

String InputEventMouseButton::as_text() const {
	const String held = InputEventWithModifiers::as_text();
	String text = held.is_empty() ? String() : held + "+";

	const char *description = _button_description(button_index);
	text += description ? RTR(description) : RTR("Button") + " #" + itos((int64_t)button_index);

	if (double_click) {
		text += " (" + RTR("Double Click") + ")";
	}
	return text;
}

String InputEventMouseButton::_to_string() {
	const String held = InputEventWithModifiers::as_text();
	// vformat takes at most five substitutions, so the line is built in two parts.
	const String head = vformat("button_index=%s, mods=%s", button_index, held.is_empty() ? String("none") : held);
	return vformat("InputEventMouseButton: %s, pressed=%s, canceled=%s, position=(%s), button_mask=%d, double_click=%s",
			head, _bool_text(is_pressed()), _bool_text(is_canceled()), String(get_position()), get_button_mask(), _bool_text(double_click));
}

void InputEventMouseButton::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_factor", "factor"), &InputEventMouseButton::set_factor);
	ClassRegistry::bind_method(D_METHOD("get_factor"), &InputEventMouseButton::get_factor);

	ClassRegistry::bind_method(D_METHOD("set_button_index", "button_index"), &InputEventMouseButton::set_button_index);
	ClassRegistry::bind_method(D_METHOD("get_button_index"), &InputEventMouseButton::get_button_index);

	ClassRegistry::bind_method(D_METHOD("set_pressed", "pressed"), &InputEventMouseButton::set_pressed);
	ClassRegistry::bind_method(D_METHOD("set_canceled", "canceled"), &InputEventMouseButton::set_canceled);

	ClassRegistry::bind_method(D_METHOD("set_double_click", "double_click"), &InputEventMouseButton::set_double_click);
	ClassRegistry::bind_method(D_METHOD("is_double_click"), &InputEventMouseButton::is_double_click);

	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "factor"), "set_factor", "get_factor");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "button_index"), "set_button_index", "get_button_index");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "canceled"), "set_canceled", "is_canceled");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "pressed"), "set_pressed", "is_pressed");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "double_click"), "set_double_click", "is_double_click");
}

RequiredResult<InputEvent> InputEventMouseMotion::xformed_by(const Transform2D &in_xform, const Vector2 &in_local_ofs) const {
	Ref<InputEventMouseMotion> copy = _new_copy<InputEventMouseMotion>();
	copy->set_modifiers_from_event(this);

	copy->set_position(in_xform.xform(get_position() + in_local_ofs));
	copy->set_pressure(pressure);
	copy->set_pen_inverted(pen_inverted);
	copy->set_tilt(tilt);
	copy->set_global_position(get_global_position());

	copy->set_button_mask(get_button_mask());
	copy->set_relative(in_xform.basis_xform(relative));
	copy->set_relative_screen_position(screen_relative);
	copy->set_velocity(in_xform.basis_xform(velocity));
	copy->set_screen_velocity(screen_velocity);

	copy->merge_meta_from(this);
	return copy;
}

String InputEventMouseMotion::as_text() const {
	return vformat(RTR("Mouse motion at position (%s) with velocity (%s)"), String(get_position()), String(velocity));
}

String InputEventMouseMotion::_to_string() {
	const BitField<MouseButtonMask> held = get_button_mask();
	String held_text = itos((int64_t)held);
	for (const MouseButton button : { MouseButton::LEFT, MouseButton::MIDDLE, MouseButton::RIGHT, MouseButton::MB_XBUTTON1, MouseButton::MB_XBUTTON2 }) {
		if (held.has_flag(mouse_button_to_mask(button))) {
			held_text += vformat(" (%s)", RTR(_button_description(button)));
		}
	}

	// vformat takes at most five substitutions, so the line is built in two parts.
	const String head = vformat("button_mask=%s, position=(%s), relative=(%s)", held_text, String(get_position()), String(relative));
	return vformat("InputEventMouseMotion: %s, velocity=(%s), pressure=%.2f, tilt=(%s), pen_inverted=(%s)", head, String(velocity), pressure, String(tilt), pen_inverted);
}

bool InputEventMouseMotion::_can_absorb(const InputEventMouseMotion &in_motion) const {
	const bool same_state = get_window_id() == in_motion.get_window_id() &&
			is_canceled() == in_motion.is_canceled() &&
			is_pressed() == in_motion.is_pressed() &&
			get_button_mask() == in_motion.get_button_mask();
	return same_state &&
			is_shift_pressed() == in_motion.is_shift_pressed() &&
			is_ctrl_pressed() == in_motion.is_ctrl_pressed() &&
			is_alt_pressed() == in_motion.is_alt_pressed() &&
			is_meta_pressed() == in_motion.is_meta_pressed();
}

bool InputEventMouseMotion::accumulate(const Ref<InputEvent> &in_event) {
	const Ref<InputEventMouseMotion> later = in_event;
	if (later.is_null() || !_can_absorb(**later)) {
		return false;
	}

	// The newest position and velocity win. Distances add up.
	set_position(later->get_position());
	set_global_position(later->get_global_position());
	velocity = later->velocity;
	screen_velocity = later->screen_velocity;
	relative += later->relative;
	screen_relative += later->screen_relative;
	return true;
}

void InputEventMouseMotion::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_tilt", "tilt"), &InputEventMouseMotion::set_tilt);
	ClassRegistry::bind_method(D_METHOD("get_tilt"), &InputEventMouseMotion::get_tilt);

	ClassRegistry::bind_method(D_METHOD("set_pressure", "pressure"), &InputEventMouseMotion::set_pressure);
	ClassRegistry::bind_method(D_METHOD("get_pressure"), &InputEventMouseMotion::get_pressure);

	ClassRegistry::bind_method(D_METHOD("set_pen_inverted", "pen_inverted"), &InputEventMouseMotion::set_pen_inverted);
	ClassRegistry::bind_method(D_METHOD("get_pen_inverted"), &InputEventMouseMotion::get_pen_inverted);

	ClassRegistry::bind_method(D_METHOD("set_relative", "relative"), &InputEventMouseMotion::set_relative);
	ClassRegistry::bind_method(D_METHOD("get_relative"), &InputEventMouseMotion::get_relative);

	ClassRegistry::bind_method(D_METHOD("set_screen_relative", "relative"), &InputEventMouseMotion::set_relative_screen_position);
	ClassRegistry::bind_method(D_METHOD("get_screen_relative"), &InputEventMouseMotion::get_relative_screen_position);

	ClassRegistry::bind_method(D_METHOD("set_velocity", "velocity"), &InputEventMouseMotion::set_velocity);
	ClassRegistry::bind_method(D_METHOD("get_velocity"), &InputEventMouseMotion::get_velocity);

	ClassRegistry::bind_method(D_METHOD("set_screen_velocity", "velocity"), &InputEventMouseMotion::set_screen_velocity);
	ClassRegistry::bind_method(D_METHOD("get_screen_velocity"), &InputEventMouseMotion::get_screen_velocity);

	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "tilt"), "set_tilt", "get_tilt");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "pressure"), "set_pressure", "get_pressure");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "pen_inverted"), "set_pen_inverted", "get_pen_inverted");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "relative", PROPERTY_HINT_NONE, "suffix:px"), "set_relative", "get_relative");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "screen_relative", PROPERTY_HINT_NONE, "suffix:px"), "set_screen_relative", "get_screen_relative");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "velocity", PROPERTY_HINT_NONE, "suffix:px/s"), "set_velocity", "get_velocity");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "screen_velocity", PROPERTY_HINT_NONE, "suffix:px/s"), "set_screen_velocity", "get_screen_velocity");
}
