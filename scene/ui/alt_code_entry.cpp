/**************************************************************************/
/*  alt_code_entry.cpp                                                    */

#include "alt_code_entry.h"

#include "core/os/keyboard.h"
#include "core/string/alt_codes.h"

namespace {

constexpr uint32_t LAST_CODE_POINT = 0x10ffff;
constexpr uint32_t FIRST_SURROGATE = 0xd800;
constexpr uint32_t LAST_SURROGATE = 0xdfff;
constexpr uint32_t LAST_CODE_PAGE_NUMBER = 0xff;

bool is_between(Key in_key, Key in_first, Key in_last) {
	return in_key >= in_first && in_key <= in_last;
}

// The value of a key that names a digit, or -1. Letters A to F count as 10 to 15 when hex is allowed.
int read_digit(Key in_key, bool in_allow_hex) {
	if (is_between(in_key, Key::KEY_0, Key::KEY_9)) {
		return (int)(in_key - Key::KEY_0);
	}
	if (in_allow_hex && is_between(in_key, Key::A, Key::F)) {
		return (int)(in_key - Key::A) + 10;
	}
	return -1;
}

} // namespace

AltCodeEntry::Start AltCodeEntry::read_start_key(const Ref<InputEventKey> &in_key) {
	const Key keycode = in_key->get_keycode();
	const bool alt_held = in_key->is_alt_pressed();
	if (alt_held && keycode == Key::KP_ADD) {
		return { Kind::UNICODE, Trigger::HOLD_ALT, 0 };
	}
	if (in_key->is_action("ui_unicode_start", true)) {
		return { Kind::UNICODE, Trigger::PRESS_SHORTCUT, 0 };
	}
	// The first digit of an OEM number is the key that starts it.
	if (alt_held && is_between(keycode, Key::KP_1, Key::KP_9)) {
		return { Kind::OEM, Trigger::HOLD_ALT, (uint32_t)(keycode - Key::KP_0) };
	}
	// A Windows number starts with a zero, which adds nothing to the value.
	if (alt_held && keycode == Key::KP_0) {
		return { Kind::WINDOWS, Trigger::HOLD_ALT, 0 };
	}
	return {};
}

// Codes up to 0x31 are never typed. That also drops the printable characters from space to "1".
// Surrogates are not characters on their own.
bool AltCodeEntry::is_typable(uint32_t in_number) {
	return in_number > 0x31 && (in_number < FIRST_SURROGATE || in_number > LAST_SURROGATE);
}

uint32_t AltCodeEntry::get_base() const {
	return kind == Kind::UNICODE ? 16 : 10;
}

// A layout may report a digit as the key code, as the character typed or only as the physical key,
// so all three are read in that order.
int AltCodeEntry::get_digit_value(const Ref<InputEventKey> &in_key) const {
	const bool allow_hex = kind == Kind::UNICODE;
	const Key keycode = in_key->get_keycode();
	if (is_between(keycode, Key::KP_0, Key::KP_9)) {
		return (int)(keycode - Key::KP_0);
	}
	int digit = read_digit(keycode, allow_hex);
	if (digit < 0) {
		digit = read_digit((Key)in_key->get_unicode(), allow_hex);
	}
	if (digit < 0) {
		digit = read_digit(in_key->get_physical_keycode(), false);
	}
	return digit;
}

bool AltCodeEntry::is_start_key(const Ref<InputEventKey> &in_key) const {
	return !is_active() && read_start_key(in_key).kind != Kind::NONE;
}

bool AltCodeEntry::is_update_key(const Ref<InputEventKey> &in_key) const {
	const bool alt_is_the_trigger = in_key->is_alt_pressed() && trigger == Trigger::HOLD_ALT;
	return in_key->is_pressed() && (alt_is_the_trigger || trigger == Trigger::PRESS_SHORTCUT);
}

bool AltCodeEntry::is_submit_key(const Ref<InputEventKey> &in_key) const {
	if (trigger == Trigger::HOLD_ALT) {
		return !in_key->is_pressed() && in_key->get_keycode() == Key::ALT;
	}
	return trigger == Trigger::PRESS_SHORTCUT && (in_key->is_action("ui_text_submit", true) || in_key->is_action("ui_accept", true));
}

bool AltCodeEntry::is_cancel_key(const Ref<InputEventKey> &in_key) const {
	return trigger == Trigger::PRESS_SHORTCUT && in_key->is_action("ui_cancel", true);
}

void AltCodeEntry::begin(const Ref<InputEventKey> &in_key) {
	const Start start = read_start_key(in_key);
	kind = start.kind;
	trigger = start.trigger;
	number = start.first_digit;
}

void AltCodeEntry::add_key(const Ref<InputEventKey> &in_key) {
	const int digit = get_digit_value(in_key);
	if (digit >= 0) {
		number = number * get_base() + (uint32_t)digit;
	}
	if (in_key->get_keycode() == Key::BACKSPACE) {
		number /= get_base();
	}
	number = MIN(number, LAST_CODE_POINT);
}

void AltCodeEntry::end() {
	kind = Kind::NONE;
	trigger = Trigger::NONE;
}

String AltCodeEntry::get_preview() const {
	const char32_t prefix = kind == Kind::UNICODE ? 'u' : (kind == Kind::OEM ? 'o' : 'w');
	if (number == 0) {
		return String::chr(prefix);
	}
	return String::chr(prefix) + String::num_int64(number, get_base(), true);
}

char32_t AltCodeEntry::get_number_as_character() const {
	return is_typable(number) ? (char32_t)number : 0;
}

char32_t AltCodeEntry::get_typed_character() const {
	if (!is_typable(number)) {
		return 0;
	}
	if (number <= LAST_CODE_PAGE_NUMBER && kind == Kind::OEM) {
		return alt_code_oem437[number];
	}
	if (number <= LAST_CODE_PAGE_NUMBER && kind == Kind::WINDOWS) {
		return alt_code_cp1252[number];
	}
	return number;
}
