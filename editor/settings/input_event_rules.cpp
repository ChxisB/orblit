/**************************************************************************/
/*  input_event_rules.cpp                                                 */

#include "editor/settings/input_event_rules.h"

#include "editor/settings/event_listener_line_edit.h"

namespace InputEventRules {

int type_of(const Ref<InputEvent> &p_event) {
	const Ref<InputEventKey> key = p_event;
	if (key.is_valid()) {
		return INPUT_KEY;
	}
	const Ref<InputEventMouseButton> mouse = p_event;
	if (mouse.is_valid()) {
		return INPUT_MOUSE_BUTTON;
	}
	const Ref<InputEventJoypadButton> button = p_event;
	if (button.is_valid()) {
		return INPUT_JOY_BUTTON;
	}
	const Ref<InputEventJoypadMotion> motion = p_event;
	return motion.is_valid() ? INPUT_JOY_MOTION : 0;
}

int find_match(const Array &p_events, const Ref<InputEvent> &p_event) {
	for (int i = 0; i < p_events.size(); i++) {
		const Ref<InputEvent> candidate = p_events[i];
		if (candidate.is_valid() && candidate->is_match(p_event)) {
			return i;
		}
	}
	return -1;
}

KeyMode mode_of(const Ref<InputEventKey> &p_key) {
	if (p_key->get_keycode() != Key::NONE) {
		return KEYMODE_KEYCODE;
	}
	if (p_key->get_physical_keycode() != Key::NONE) {
		return KEYMODE_PHY_KEYCODE;
	}
	return p_key->get_key_label() != Key::NONE ? KEYMODE_UNICODE : KEYMODE_NONE;
}

bool has_two_locations(Key p_physical_keycode) {
	return p_physical_keycode == Key::SHIFT || p_physical_keycode == Key::CTRL || p_physical_keycode == Key::ALT || p_physical_keycode == Key::META;
}

void keep_mode_code(const Ref<InputEventKey> &p_key, int p_mode) {
	switch (p_mode) {
		case KEYMODE_KEYCODE: {
			p_key->set_physical_keycode(Key::NONE);
			p_key->set_key_label(Key::NONE);
		} break;
		case KEYMODE_PHY_KEYCODE: {
			p_key->set_keycode(Key::NONE);
			p_key->set_key_label(Key::NONE);
		} break;
		case KEYMODE_UNICODE: {
			p_key->set_physical_keycode(Key::NONE);
			p_key->set_keycode(Key::NONE);
		} break;
	}
}

void take_mode_code(const Ref<InputEventKey> &p_key, const Ref<InputEventKey> &p_source, int p_mode) {
	switch (p_mode) {
		case KEYMODE_KEYCODE: {
			p_key->set_keycode(p_source->get_keycode());
		} break;
		case KEYMODE_PHY_KEYCODE: {
			p_key->set_physical_keycode(p_source->get_physical_keycode());
		} break;
		case KEYMODE_UNICODE: {
			p_key->set_key_label(p_source->get_key_label());
		} break;
	}
	keep_mode_code(p_key, p_mode);
}

void complete_key_codes(const Ref<InputEventKey> &p_key) {
	// A label wins over the other code. Each step reads what the last one wrote.
	if (p_key->get_keycode() == Key::NONE) {
		const Key label = p_key->get_key_label();
		p_key->set_keycode(label != Key::NONE ? fix_keycode((char32_t)label, Key::NONE) : p_key->get_physical_keycode());
	}
	if (p_key->get_physical_keycode() == Key::NONE) {
		const Key label = p_key->get_key_label();
		p_key->set_physical_keycode(label != Key::NONE ? fix_keycode((char32_t)label, Key::NONE) : p_key->get_keycode());
	}
	if (p_key->get_key_label() != Key::NONE) {
		return;
	}
	const Key physical = p_key->get_physical_keycode();
	const Key code = physical != Key::NONE ? physical : p_key->get_keycode();
	if (code != Key::NONE) {
		p_key->set_key_label(fix_key_label((char32_t)code, Key::NONE));
	}
}

void normalize_captured(const Ref<InputEvent> &p_event, int p_mode, int p_location) {
	const Ref<InputEventJoypadMotion> motion = p_event;
	if (motion.is_valid()) {
		// A binding names a direction, not how far the stick went.
		motion->set_axis_value(SIGN(motion->get_axis_value()));
	}

	const Ref<InputEventKey> key = p_event;
	if (key.is_valid()) {
		// Keeps the pressed state out of the saved binding.
		key->set_pressed(false);
		keep_mode_code(key, p_mode);
		if (p_location == (int)KeyLocation::UNSPECIFIED) {
			key->set_location(KeyLocation::UNSPECIFIED);
		}
	}

	const Ref<InputEventWithModifiers> modified = p_event;
	if (modified.is_valid()) {
		modified->set_window_id(0);
	}
}

} // namespace InputEventRules
