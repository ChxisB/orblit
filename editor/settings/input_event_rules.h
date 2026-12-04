/**************************************************************************/
/*  input_event_rules.h                                                   */

#pragma once

#include "core/input/input_event.h"
#include "core/variant/array.h"

// What the input event dialog does to events, apart from its widgets.
namespace InputEventRules {

// Which of its three codes identifies a bound key.
enum KeyMode {
	KEYMODE_NONE = -1,
	KEYMODE_KEYCODE,
	KEYMODE_PHY_KEYCODE,
	KEYMODE_UNICODE,
};

// Returns an InputType bit, or 0 for an event that cannot be bound.
[[nodiscard]] int type_of(const Ref<InputEvent> &p_event);
// Returns the position of the first event that matches, or -1.
[[nodiscard]] int find_match(const Array &p_events, const Ref<InputEvent> &p_event);

[[nodiscard]] KeyMode mode_of(const Ref<InputEventKey> &p_key);
// True for keys that exist on both sides of a keyboard.
[[nodiscard]] bool has_two_locations(Key p_physical_keycode);
// Clears the codes the mode does not use.
void keep_mode_code(const Ref<InputEventKey> &p_key, int p_mode);
// Switches the key to the mode, reading its code from the source.
void take_mode_code(const Ref<InputEventKey> &p_key, const Ref<InputEventKey> &p_source, int p_mode);
// Fills missing codes from the others, so every mode has something to offer.
void complete_key_codes(const Ref<InputEventKey> &p_key);
// Strips from a pressed event what a binding does not keep.
void normalize_captured(const Ref<InputEvent> &p_event, int p_mode, int p_location);

} // namespace InputEventRules
