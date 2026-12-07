/**************************************************************************/
/*  test_keyboard.cpp                                                     */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_keyboard)

#include "core/os/keyboard.h"

namespace TestKeyboard {

TEST_CASE("[Keyboard] A listed key name finds the key it is listed for") {
	const int count = keycode_get_count();
	CHECK(count > 150);

	for (int i = 0; i < count; i++) {
		const String name = keycode_get_name_by_index(i);

		// A name listed twice finds its first row, so only the first row is checked.
		bool listed_before = false;
		for (int earlier = 0; earlier < i; earlier++) {
			listed_before = listed_before || name == keycode_get_name_by_index(earlier);
		}
		if (!listed_before) {
			CHECK(find_keycode(name) == (Key)keycode_get_value_by_index(i));
		}
	}
}

TEST_CASE("[Keyboard] Names are found without regard to case and with modifiers in any order") {
	CHECK(find_keycode("escape") == Key::ESCAPE);
	CHECK(find_keycode("F5") == Key::F5);

	// The Alt key is called Option on macOS, so the tests ask the table for the name.
	const String alt = find_keycode_name(Key::ALT);
	const Key alt_shift_a = Key::A | KeyModifierMask::ALT | KeyModifierMask::SHIFT;
	CHECK(find_keycode(alt + "+Shift+A") == alt_shift_a);
	CHECK(find_keycode("shift+" + alt.to_lower() + "+a") == alt_shift_a);
	CHECK(find_keycode("") == Key::NONE);
}

TEST_CASE("[Keyboard] Text lists modifiers in a fixed order before the key") {
	CHECK(keycode_get_string(Key::ESCAPE) == "Escape");
	CHECK(keycode_get_string(Key::A | KeyModifierMask::SHIFT | KeyModifierMask::ALT) == String(find_keycode_name(Key::ALT)) + "+Shift+A");
	CHECK(keycode_get_string(Key::F5 | KeyModifierMask::CTRL | KeyModifierMask::SHIFT) == "Ctrl+Shift+F5");
}

TEST_CASE("[Keyboard] Letters, digits and the keypad type a character and function keys do not") {
	CHECK(keycode_has_unicode(Key::A));
	CHECK(keycode_has_unicode(Key::SPACE));
	CHECK(keycode_has_unicode(Key::KP_5));
	CHECK_FALSE(keycode_has_unicode(Key::ESCAPE));
	CHECK_FALSE(keycode_has_unicode(Key::ENTER));
	CHECK_FALSE(keycode_has_unicode(Key::F5));
	CHECK_FALSE(keycode_has_unicode(Key::LEFT));
}

} // namespace TestKeyboard
