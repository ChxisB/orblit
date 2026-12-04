/**************************************************************************/
/*  test_alt_code_entry.cpp                                               */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_alt_code_entry)

#ifndef ADVANCED_GUI_DISABLED

#include "core/input/input_map.h"
#include "scene/ui/alt_code_entry.h"

namespace TestAltCodeEntry {

Ref<InputEventKey> make_key(Key in_keycode, bool in_pressed = true, bool in_alt = false) {
	Ref<InputEventKey> key = InputEventKey::create_reference(in_keycode);
	key->set_pressed(in_pressed);
	key->set_alt_pressed(in_alt);
	return key;
}

// Starts an entry with Alt held and the given numpad key.
AltCodeEntry start_holding_alt(Key in_start_key) {
	AltCodeEntry entry;
	entry.begin(make_key(in_start_key, true, true));
	return entry;
}

void type_keys(AltCodeEntry &in_entry, std::initializer_list<Key> in_keys) {
	for (const Key keycode : in_keys) {
		Ref<InputEventKey> key = make_key(keycode, true, true);
		REQUIRE(in_entry.is_update_key(key));
		in_entry.add_key(key);
	}
}

TEST_CASE("[Stage][AltCodeEntry] Alt with a numpad key starts an entry of the matching kind") {
	AltCodeEntry entry;
	CHECK(!entry.is_active());

	CHECK(entry.is_start_key(make_key(Key::KP_ADD, true, true)));
	CHECK(entry.is_start_key(make_key(Key::KP_5, true, true)));
	CHECK(entry.is_start_key(make_key(Key::KP_0, true, true)));
	CHECK(!entry.is_start_key(make_key(Key::KP_ADD)));
	CHECK(!entry.is_start_key(make_key(Key::KP_5)));
	CHECK(!entry.is_start_key(make_key(Key::A, true, true)));

	CHECK(start_holding_alt(Key::KP_ADD).get_preview() == "u");
	CHECK(start_holding_alt(Key::KP_5).get_preview() == "o5");
	CHECK(start_holding_alt(Key::KP_0).get_preview() == "w");
	CHECK(start_holding_alt(Key::KP_ADD).is_active());
}

TEST_CASE("[Stage][AltCodeEntry] a running entry does not start again") {
	AltCodeEntry entry = start_holding_alt(Key::KP_ADD);
	CHECK(!entry.is_start_key(make_key(Key::KP_ADD, true, true)));

	entry.end();
	CHECK(!entry.is_active());
	CHECK(entry.is_start_key(make_key(Key::KP_ADD, true, true)));
}

TEST_CASE("[Stage][AltCodeEntry] unicode numbers take hex digits") {
	AltCodeEntry entry = start_holding_alt(Key::KP_ADD);
	type_keys(entry, { Key::KEY_2, Key::KEY_0, Key::A, Key::C });
	CHECK(entry.get_preview() == "u20AC");
	CHECK(entry.get_typed_character() == 0x20ac);
}

TEST_CASE("[Stage][AltCodeEntry] decimal numbers ignore letters") {
	AltCodeEntry entry = start_holding_alt(Key::KP_1);
	type_keys(entry, { Key::KP_2, Key::A, Key::KP_8 });
	CHECK(entry.get_preview() == "o128");
}

TEST_CASE("[Stage][AltCodeEntry] a digit can arrive as the typed character or the physical key") {
	AltCodeEntry entry = start_holding_alt(Key::KP_ADD);

	Ref<InputEventKey> typed = make_key(Key::NONE, true, true);
	typed->set_unicode('7');
	entry.add_key(typed);
	CHECK(entry.get_preview() == "u7");

	Ref<InputEventKey> physical = make_key(Key::NONE, true, true);
	physical->set_physical_keycode(Key::KEY_3);
	entry.add_key(physical);
	CHECK(entry.get_preview() == "u73");
}

TEST_CASE("[Stage][AltCodeEntry] backspace drops the last digit") {
	AltCodeEntry entry = start_holding_alt(Key::KP_ADD);
	type_keys(entry, { Key::KEY_4, Key::KEY_1 });
	type_keys(entry, { Key::BACKSPACE });
	CHECK(entry.get_preview() == "u4");

	type_keys(entry, { Key::BACKSPACE });
	CHECK(entry.get_preview() == "u");
}

TEST_CASE("[Stage][AltCodeEntry] the number stops at the last code point") {
	AltCodeEntry entry = start_holding_alt(Key::KP_ADD);
	type_keys(entry, { Key::F, Key::F, Key::F, Key::F, Key::F, Key::F, Key::F });
	CHECK(entry.get_preview() == "u10FFFF");
	CHECK(entry.get_typed_character() == 0x10ffff);
}

TEST_CASE("[Stage][AltCodeEntry] the kind decides which character a number types") {
	AltCodeEntry oem = start_holding_alt(Key::KP_1);
	type_keys(oem, { Key::KP_2, Key::KP_8 });
	CHECK(oem.get_typed_character() == 0x00c7);
	CHECK(oem.get_number_as_character() == 128);

	AltCodeEntry windows = start_holding_alt(Key::KP_0);
	type_keys(windows, { Key::KP_1, Key::KP_2, Key::KP_8 });
	CHECK(windows.get_typed_character() == 0x20ac);

	// Past the code page tables a decimal number is a code point.
	type_keys(windows, { Key::KP_0 });
	CHECK(windows.get_typed_character() == 1280);
}

// A unicode entry that already holds the given hex digits.
AltCodeEntry unicode_entry_with(std::initializer_list<Key> in_digits) {
	AltCodeEntry entry = start_holding_alt(Key::KP_ADD);
	type_keys(entry, in_digits);
	return entry;
}

TEST_CASE("[Stage][AltCodeEntry] control codes and surrogates are not typed") {
	// Codes up to 0x31 are dropped, 0x32 is the first one typed.
	CHECK(unicode_entry_with({ Key::KEY_3, Key::KEY_1 }).get_typed_character() == 0);
	CHECK(unicode_entry_with({ Key::KEY_3, Key::KEY_2 }).get_typed_character() == 0x32);

	CHECK(unicode_entry_with({ Key::D, Key::KEY_8, Key::KEY_0, Key::KEY_0 }).get_typed_character() == 0);
	CHECK(unicode_entry_with({ Key::D, Key::F, Key::F, Key::F }).get_typed_character() == 0);
	CHECK(unicode_entry_with({ Key::D, Key::F, Key::F, Key::F }).get_number_as_character() == 0);
	CHECK(unicode_entry_with({ Key::E, Key::KEY_0, Key::KEY_0, Key::KEY_0 }).get_typed_character() == 0xe000);
}

TEST_CASE("[Stage][AltCodeEntry] releasing Alt submits a held entry") {
	AltCodeEntry entry = start_holding_alt(Key::KP_ADD);
	CHECK(entry.is_submit_key(make_key(Key::ALT, false)));
	CHECK(!entry.is_submit_key(make_key(Key::ALT, true)));
	CHECK(!entry.is_submit_key(make_key(Key::ENTER, false)));
	CHECK(!entry.is_cancel_key(make_key(Key::ESCAPE, false)));
}

TEST_CASE("[Stage][AltCodeEntry] the start shortcut makes an entry that submit or cancel ends") {
	Ref<InputEventKey> start_shortcut = InputMap::get_singleton()->action_get_events("ui_unicode_start")->front()->get()->duplicate();
	AltCodeEntry entry;
	REQUIRE(entry.is_start_key(start_shortcut));
	entry.begin(start_shortcut);
	CHECK(entry.is_active());
	CHECK(entry.get_preview() == "u");

	// Any pressed key goes to the entry, with no Alt needed.
	CHECK(entry.is_update_key(make_key(Key::KEY_4)));
	CHECK(!entry.is_update_key(make_key(Key::KEY_4, false)));

	CHECK(entry.is_submit_key(make_key(Key::ENTER, false)));
	CHECK(!entry.is_submit_key(make_key(Key::ALT, false)));
	CHECK(entry.is_cancel_key(make_key(Key::ESCAPE, false)));
	CHECK(!entry.is_cancel_key(make_key(Key::ENTER, false)));
}

TEST_CASE("[Stage][AltCodeEntry] an idle entry answers no to every question") {
	AltCodeEntry entry;
	Ref<InputEventKey> key = make_key(Key::ENTER, false, true);
	CHECK(!entry.is_update_key(key));
	CHECK(!entry.is_submit_key(key));
	CHECK(!entry.is_cancel_key(key));
}

} // namespace TestAltCodeEntry

#endif // ADVANCED_GUI_DISABLED
