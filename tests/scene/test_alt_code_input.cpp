/**************************************************************************/
/*  test_alt_code_input.cpp                                               */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_alt_code_input)

#ifndef ADVANCED_GUI_DISABLED

#include "core/input/input_map.h"
#include "scene/stage/stage.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/text_edit.h"
#include "tests/display_system_mock.h"

namespace TestAltCodeInput {

// Sends the key that starts "hold Alt and type the number" entry in the given mode.
#define START_HOLDING_ALT(m_start_key) SEND_GUI_KEY_EVENT((m_start_key) | KeyModifierMask::ALT)
#define TYPE_WHILE_HOLDING_ALT(m_key) SEND_GUI_KEY_EVENT((m_key) | KeyModifierMask::ALT)
#define RELEASE_ALT() SEND_GUI_KEY_UP_EVENT(Key::ALT)

// Both editors take the same entry keys, so each case runs once per editor type.
template <typename EditType>
EditType *make_focused_editor() {
	EditType *edit = heap_new(EditType);
	Stage::get_singleton()->get_root()->add_child(edit);
	edit->grab_focus();
	return edit;
}

template <typename EditType>
void check_unicode_hex_while_holding_alt() {
	EditType *edit = make_focused_editor<EditType>();

	START_HOLDING_ALT(Key::KP_ADD);
	CHECK(edit->has_ime_text());
	TYPE_WHILE_HOLDING_ALT(Key::KEY_4);
	TYPE_WHILE_HOLDING_ALT(Key::KEY_1);
	CHECK(edit->has_ime_text());
	RELEASE_ALT();

	CHECK(!edit->has_ime_text());
	CHECK(edit->get_text() == "A");
	heap_delete(edit);
}

template <typename EditType>
void check_oem_code_while_holding_alt() {
	EditType *edit = make_focused_editor<EditType>();

	// 128 is a box-drawing or accented letter in code page 437 and the euro sign in Windows-1252.
	START_HOLDING_ALT(Key::KP_1);
	TYPE_WHILE_HOLDING_ALT(Key::KP_2);
	TYPE_WHILE_HOLDING_ALT(Key::KP_8);
	RELEASE_ALT();

	CHECK(edit->get_text() == String::chr(0x00c7));
	heap_delete(edit);
}

template <typename EditType>
void check_windows_code_while_holding_alt() {
	EditType *edit = make_focused_editor<EditType>();

	START_HOLDING_ALT(Key::KP_0);
	TYPE_WHILE_HOLDING_ALT(Key::KP_1);
	TYPE_WHILE_HOLDING_ALT(Key::KP_2);
	TYPE_WHILE_HOLDING_ALT(Key::KP_8);
	RELEASE_ALT();

	CHECK(edit->get_text() == String::chr(0x20ac));
	heap_delete(edit);
}

template <typename EditType>
void check_pressed_start_accepts_hex_letters() {
	EditType *edit = make_focused_editor<EditType>();

	SEND_GUI_ACTION("ui_unicode_start");
	CHECK(edit->has_ime_text());
	SEND_GUI_KEY_EVENT(Key::KEY_2);
	SEND_GUI_KEY_EVENT(Key::KEY_0);
	SEND_GUI_KEY_EVENT(Key::A);
	SEND_GUI_KEY_EVENT(Key::C);
	SEND_GUI_KEY_UP_EVENT(Key::ENTER);

	CHECK(!edit->has_ime_text());
	CHECK(edit->get_text() == String::chr(0x20ac));
	heap_delete(edit);
}

template <typename EditType>
void check_backspace_drops_the_last_digit() {
	EditType *edit = make_focused_editor<EditType>();

	SEND_GUI_ACTION("ui_unicode_start");
	SEND_GUI_KEY_EVENT(Key::KEY_4);
	SEND_GUI_KEY_EVENT(Key::KEY_1);
	SEND_GUI_KEY_EVENT(Key::BACKSPACE);
	// 0x4 is a control character, so nothing is typed.
	SEND_GUI_KEY_UP_EVENT(Key::ENTER);

	CHECK(!edit->has_ime_text());
	CHECK(edit->get_text() == "");
	heap_delete(edit);
}

template <typename EditType>
void check_escape_cancels_pressed_entry() {
	EditType *edit = make_focused_editor<EditType>();

	SEND_GUI_ACTION("ui_unicode_start");
	SEND_GUI_KEY_EVENT(Key::KEY_4);
	SEND_GUI_KEY_EVENT(Key::KEY_1);
	SEND_GUI_KEY_UP_EVENT(Key::ESCAPE);

	CHECK(!edit->has_ime_text());
	CHECK(edit->get_text() == "");
	heap_delete(edit);
}

template <typename EditType>
void check_surrogates_are_not_typed() {
	EditType *edit = make_focused_editor<EditType>();

	SEND_GUI_ACTION("ui_unicode_start");
	SEND_GUI_KEY_EVENT(Key::D);
	SEND_GUI_KEY_EVENT(Key::KEY_8);
	SEND_GUI_KEY_EVENT(Key::KEY_0);
	SEND_GUI_KEY_EVENT(Key::KEY_0);
	SEND_GUI_KEY_UP_EVENT(Key::ENTER);

	CHECK(!edit->has_ime_text());
	CHECK(edit->get_text() == "");
	heap_delete(edit);
}

template <typename EditType>
void check_apply_ime_types_the_number_as_is() {
	EditType *edit = make_focused_editor<EditType>();

	// The OEM table would give U+00E1 for 160. Applying the entry early types the number itself.
	START_HOLDING_ALT(Key::KP_1);
	TYPE_WHILE_HOLDING_ALT(Key::KP_6);
	TYPE_WHILE_HOLDING_ALT(Key::KP_0);
	edit->apply_ime();

	CHECK(!edit->has_ime_text());
	CHECK(edit->get_text() == String::chr(0x00a0));
	heap_delete(edit);
}

template <typename EditType>
void check_cancel_ime_drops_the_entry() {
	EditType *edit = make_focused_editor<EditType>();

	SEND_GUI_ACTION("ui_unicode_start");
	SEND_GUI_KEY_EVENT(Key::KEY_4);
	SEND_GUI_KEY_EVENT(Key::KEY_1);
	edit->cancel_ime();
	// With the entry dropped, the next digit types a digit.
	SEND_GUI_KEY_EVENT(Key::KEY_7);

	CHECK(!edit->has_ime_text());
	CHECK(edit->get_text() == "7");
	heap_delete(edit);
}

template <typename EditType>
void check_hex_entry_stops_at_the_last_code_point() {
	EditType *edit = make_focused_editor<EditType>();

	SEND_GUI_ACTION("ui_unicode_start");
	for (int i = 0; i < 8; i++) {
		SEND_GUI_KEY_EVENT(Key::F);
	}
	// Eight hex digits are more than a code point holds, so the entry stops at U+10FFFF.
	SEND_GUI_KEY_UP_EVENT(Key::ENTER);

	CHECK(edit->get_text() == String::chr(0x10ffff));
	heap_delete(edit);
}

TEST_CASE("[Stage][TextEdit] alt code entry") {
	check_unicode_hex_while_holding_alt<TextEdit>();
	check_oem_code_while_holding_alt<TextEdit>();
	check_windows_code_while_holding_alt<TextEdit>();
	check_pressed_start_accepts_hex_letters<TextEdit>();
	check_backspace_drops_the_last_digit<TextEdit>();
	check_escape_cancels_pressed_entry<TextEdit>();
	check_surrogates_are_not_typed<TextEdit>();
	check_apply_ime_types_the_number_as_is<TextEdit>();
	check_cancel_ime_drops_the_entry<TextEdit>();
	check_hex_entry_stops_at_the_last_code_point<TextEdit>();
}

TEST_CASE("[Stage][LineEdit] alt code entry") {
	check_unicode_hex_while_holding_alt<LineEdit>();
	check_oem_code_while_holding_alt<LineEdit>();
	check_windows_code_while_holding_alt<LineEdit>();
	check_pressed_start_accepts_hex_letters<LineEdit>();
	check_backspace_drops_the_last_digit<LineEdit>();
	check_escape_cancels_pressed_entry<LineEdit>();
	check_surrogates_are_not_typed<LineEdit>();
	check_apply_ime_types_the_number_as_is<LineEdit>();
	check_cancel_ime_drops_the_entry<LineEdit>();
	check_hex_entry_stops_at_the_last_code_point<LineEdit>();
}

TEST_CASE("[Stage][TextEdit] a started alt entry replaces the selection") {
	TextEdit *edit = make_focused_editor<TextEdit>();
	edit->set_text("abc");
	edit->select_all();

	START_HOLDING_ALT(Key::KP_ADD);

	CHECK(edit->get_text() == "");
	RELEASE_ALT();
	heap_delete(edit);
}

TEST_CASE("[Stage][LineEdit] a started alt entry replaces the selection") {
	LineEdit *edit = make_focused_editor<LineEdit>();
	edit->set_text("abc");
	edit->select_all();

	START_HOLDING_ALT(Key::KP_ADD);

	CHECK(edit->get_text() == "");
	RELEASE_ALT();
	heap_delete(edit);
}

TEST_CASE("[Stage][TextEdit] a read-only editor ignores alt entry") {
	TextEdit *edit = make_focused_editor<TextEdit>();
	edit->set_editable(false);

	START_HOLDING_ALT(Key::KP_ADD);

	CHECK(!edit->has_ime_text());
	heap_delete(edit);
}

#undef START_HOLDING_ALT
#undef TYPE_WHILE_HOLDING_ALT
#undef RELEASE_ALT

} // namespace TestAltCodeInput

#endif // ADVANCED_GUI_DISABLED
