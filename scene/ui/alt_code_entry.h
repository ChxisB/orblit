/**************************************************************************/
/*  alt_code_entry.h                                                      */

#pragma once

#include "core/input/input_event.h"
#include "core/string/ustring.h"

// Collects the digits of a character typed by number, the way Windows does with
// Alt and the numpad. Text fields share it so they follow one set of rules.
//
// There are three kinds of number. Unicode numbers are hexadecimal. OEM and
// Windows numbers are decimal and go through a code page table, so 128 gives a
// different character in each.
//
// A field asks each is_*_key question in turn and acts on the first that holds:
//   is_start_key, then begin
//   is_update_key, then add_key
//   is_submit_key, then get_typed_character and end
//   is_cancel_key, then end
class AltCodeEntry final {
public:
	// Whether an entry is under way. Starting is only allowed while it is not.
	bool is_active() const { return trigger != Trigger::NONE; }

	bool is_start_key(const Ref<InputEventKey> &in_key) const;
	bool is_update_key(const Ref<InputEventKey> &in_key) const;
	bool is_submit_key(const Ref<InputEventKey> &in_key) const;
	bool is_cancel_key(const Ref<InputEventKey> &in_key) const;

	// Starts an entry. Call it only when is_start_key is true.
	void begin(const Ref<InputEventKey> &in_key);
	// Applies a digit or a backspace. Call it only when is_update_key is true.
	void add_key(const Ref<InputEventKey> &in_key);
	// Leaves entry mode. The number stays readable, but get_typed_character
	// needs the kind, so read the result first.
	void end();

	// The text a field shows while the number is being typed, such as "u20AC".
	String get_preview() const;
	// The character to type for the number, or 0 when it is not one to type.
	char32_t get_typed_character() const;
	// The number itself as a character, whatever the kind, or 0 when it is not one to type.
	char32_t get_number_as_character() const;

private:
	enum class Kind {
		NONE,
		UNICODE,
		OEM,
		WINDOWS,
	};

	// What ends the entry: releasing Alt, or pressing a submit key.
	enum class Trigger {
		NONE,
		HOLD_ALT,
		PRESS_SHORTCUT,
	};

	struct Start {
		Kind kind = Kind::NONE;
		Trigger trigger = Trigger::NONE;
		uint32_t first_digit = 0;
	};

	static Start read_start_key(const Ref<InputEventKey> &in_key);
	static bool is_typable(uint32_t in_number);

	uint32_t get_base() const;
	int get_digit_value(const Ref<InputEventKey> &in_key) const;

	Kind kind = Kind::NONE;
	Trigger trigger = Trigger::NONE;
	uint32_t number = 0;
};
