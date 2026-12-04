/**************************************************************************/
/*  shortcut.cpp                                                          */

#include "shortcut.h"

#include "core/object/class_registry.h"

void Shortcut::set_events(const Array &in_events) {
	for (int i = 0; i < in_events.size(); i++) {
		Ref<InputEventShortcut> ies = in_events[i];
		RETURN_IF_MSG(ies.is_valid(), "Cannot set a shortcut event to an instance of InputEventShortcut.");
	}

	events = in_events;
	emit_changed();
}

void Shortcut::set_events_list(const List<Ref<InputEvent>> *in_events) {
	events.clear();

	for (const Ref<InputEvent> &ie : *in_events) {
		events.push_back(ie);
	}
}

Array Shortcut::get_events() const {
	return events;
}

bool Shortcut::matches_event(const Ref<InputEvent> &in_event) const {
	Ref<InputEventShortcut> ies = in_event;
	if (ies.is_valid()) {
		if (ies->get_shortcut().ptr() == this) {
			return true;
		}
	}

	for (int i = 0; i < events.size(); i++) {
		Ref<InputEvent> ie = events[i];
		bool valid = ie.is_valid() && ie->is_match(in_event);

		// Stop on first valid event - don't need to check further.
		if (valid) {
			return true;
		}
	}

	return false;
}

String Shortcut::get_as_text() const {
	for (int i = 0; i < events.size(); i++) {
		Ref<InputEvent> ie = events[i];
		// Return first shortcut which is valid
		if (ie.is_valid()) {
			return ie->as_text();
		}
	}

	return "None";
}

Ref<Shortcut> Shortcut::make_from_action(const StringName &in_action_arg) {
	Ref<InputEventAction> event;
	event.instantiate();
	event->set_action(in_action_arg);

	Ref<Shortcut> shortcut;
	shortcut.instantiate();
	shortcut->set_events({ event });
	return shortcut;
}

bool Shortcut::has_valid_event() const {
	// Tests if there is ANY input event which is valid.
	for (int i = 0; i < events.size(); i++) {
		Ref<InputEvent> ie = events[i];
		if (ie.is_valid()) {
			return true;
		}
	}

	return false;
}

void Shortcut::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_events", "events"), &Shortcut::set_events);
	ClassRegistry::bind_method(D_METHOD("get_events"), &Shortcut::get_events);

	ClassRegistry::bind_method(D_METHOD("has_valid_event"), &Shortcut::has_valid_event);

	ClassRegistry::bind_method(D_METHOD("matches_event", "event"), &Shortcut::matches_event);
	ClassRegistry::bind_method(D_METHOD("get_as_text"), &Shortcut::get_as_text);

	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "events", PROPERTY_HINT_ARRAY_TYPE, MAKE_RESOURCE_TYPE_HINT("InputEvent,-InputEventShortcut")), "set_events", "get_events");
}

bool Shortcut::is_event_array_equal(const Array &in_event_array1, const Array &in_event_array2) {
	if (in_event_array1.size() != in_event_array2.size()) {
		return false;
	}

	bool is_same = true;
	for (int i = 0; i < in_event_array1.size(); i++) {
		Ref<InputEvent> ie_1 = in_event_array1[i];
		Ref<InputEvent> ie_2 = in_event_array2[i];

		is_same = ie_1->is_match(ie_2);

		// Break on the first that doesn't match - don't need to check further.
		if (!is_same) {
			break;
		}
	}

	return is_same;
}
