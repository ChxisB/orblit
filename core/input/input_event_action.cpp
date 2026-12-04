/**************************************************************************/
/*  input_event_action.cpp                                                */

#include "core/input/input_event.h"
#include "core/input/input_map.h"
#include "core/input/shortcut.h"
#include "core/object/class_registry.h"

bool InputEventAction::is_match(const Ref<InputEvent> &in_event, bool in_exact_match) const {
	return in_event.is_valid() && in_event->is_action(action, in_exact_match);
}

bool InputEventAction::action_match(const Ref<InputEvent> &in_event, bool in_exact_match, float in_deadzone, bool *out_pressed, float *out_strength, float *out_raw_strength) const {
	const Ref<InputEventAction> other = in_event;
	if (other.is_null() || action != other->action) {
		return false;
	}
	_write_button_match(other->is_pressed(), out_pressed, out_strength, out_raw_strength);
	return true;
}

String InputEventAction::as_text() const {
	// An action reads as its first binding.
	const List<Ref<InputEvent>> *bindings = InputMap::get_singleton()->action_get_events(action);
	if (bindings) {
		for (const Ref<InputEvent> &binding : *bindings) {
			if (binding.is_valid()) {
				return binding->as_text();
			}
		}
	}
	return String();
}

String InputEventAction::_to_string() {
	return vformat("InputEventAction: action=\"%s\", pressed=%s", action, _bool_text(is_pressed()));
}

void InputEventAction::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_action", "action"), &InputEventAction::set_action);
	ClassRegistry::bind_method(D_METHOD("get_action"), &InputEventAction::get_action);

	ClassRegistry::bind_method(D_METHOD("set_pressed", "pressed"), &InputEventAction::set_pressed);

	ClassRegistry::bind_method(D_METHOD("set_strength", "strength"), &InputEventAction::set_strength);
	ClassRegistry::bind_method(D_METHOD("get_strength"), &InputEventAction::get_strength);

	ClassRegistry::bind_method(D_METHOD("set_event_index", "index"), &InputEventAction::set_event_index);
	ClassRegistry::bind_method(D_METHOD("get_event_index"), &InputEventAction::get_event_index);

	ADD_PROPERTY(PropertyInfo(Variant::STRING_NAME, "action", PROPERTY_HINT_INPUT_NAME, "show_builtin,loose_mode"), "set_action", "get_action");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "pressed"), "set_pressed", "is_pressed");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "strength", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_strength", "get_strength");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "event_index", PROPERTY_HINT_RANGE, "-1,31,1"), "set_event_index", "get_event_index"); // The max value equals to Input::MAX_EVENT - 1.
}

void InputEventShortcut::set_shortcut(Ref<Shortcut> in_shortcut) {
	shortcut = in_shortcut;
	emit_changed();
}

Ref<Shortcut> InputEventShortcut::get_shortcut() {
	return shortcut;
}

void InputEventShortcut::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_shortcut", "shortcut"), &InputEventShortcut::set_shortcut);
	ClassRegistry::bind_method(D_METHOD("get_shortcut"), &InputEventShortcut::get_shortcut);

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "shortcut", PROPERTY_HINT_RESOURCE_TYPE, Shortcut::get_static_class_name(), PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_EDITOR_INSTANTIATE_OBJECT), "set_shortcut", "get_shortcut");
}

String InputEventShortcut::as_text() const {
	RETURN_VALUE_IF(shortcut.is_null(), "None");

	return vformat(RTR("Input Event with Shortcut=%s"), shortcut->get_as_text());
}

String InputEventShortcut::_to_string() {
	RETURN_VALUE_IF(shortcut.is_null(), "None");

	return vformat("InputEventShortcut: shortcut=%s", shortcut->get_as_text());
}

InputEventShortcut::InputEventShortcut() {
	pressed = true;
}
