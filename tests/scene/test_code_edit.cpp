/**************************************************************************/
/*  test_code_edit.cpp                                                    */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_code_edit)

#ifndef ADVANCED_GUI_DISABLED

#include "core/variant/typed_array.h"
#include "scene/ui/code_edit.h"
#include "systems/text/text_system.h"
#include "tests/display_system_mock.h"
#include "tests/scene/code_edit_rows.h"
#include "tests/scene/message_delivery.h"
#include "tests/signal_watcher.h"

// Folding, delimiters, indentation, completion and text editing have their own
// files: test_code_edit_folding.cpp, test_code_edit_delimiters.cpp,
// test_code_edit_indent.cpp, test_code_edit_completion.cpp and
// test_code_edit_text.cpp. This file covers the gutter, symbol lookup and
// line length guidelines.

namespace TestCodeEdit {

using namespace CodeEditRows;

using Lines = Vector<int>;

Lines to_lines(const PackedInt32Array &in_array) {
	Lines result;
	for (int line : in_array) {
		result.push_back(line);
	}
	return result;
}

struct FlagKind {
	const char *name;
	void (CodeEdit::*set)(bool);
	bool (CodeEdit::*get)() const;
};

const FlagKind GUTTER_FLAGS[] = {
	{ "breakpoints gutter", &CodeEdit::set_draw_breakpoints_gutter, &CodeEdit::is_drawing_breakpoints_gutter },
	{ "bookmarks gutter", &CodeEdit::set_draw_bookmarks_gutter, &CodeEdit::is_drawing_bookmarks_gutter },
	{ "executing lines gutter", &CodeEdit::set_draw_executing_lines_gutter, &CodeEdit::is_drawing_executing_lines_gutter },
	{ "line numbers", &CodeEdit::set_draw_line_numbers, &CodeEdit::is_draw_line_numbers_enabled },
	{ "zero padded line numbers", &CodeEdit::set_line_numbers_zero_padded, &CodeEdit::is_line_numbers_zero_padded },
	{ "fold gutter", &CodeEdit::set_draw_fold_gutter, &CodeEdit::is_drawing_fold_gutter },
};

TEST_CASE("[Stage][CodeEdit] every gutter setting can be switched on and off") {
	StagedCodeEdit staged;
	CodeEdit *edit = staged.get();

	for (const FlagKind &flag : GUTTER_FLAGS) {
		INFO("flag: " << flag.name);
		for (bool value : { false, true, true, false, false }) {
			(edit->*flag.set)(value);
			CHECK((edit->*flag.get)() == value);
		}
	}
}

TEST_CASE("[Stage][CodeEdit] a gutter setting does not change the others") {
	StagedCodeEdit staged;
	CodeEdit *edit = staged.get();

	for (const FlagKind &flag : GUTTER_FLAGS) {
		(edit->*flag.set)(false);
	}
	for (const FlagKind &changed : GUTTER_FLAGS) {
		INFO("flag: " << changed.name);
		(edit->*changed.set)(true);
		for (const FlagKind &other : GUTTER_FLAGS) {
			CHECK((edit->*other.get)() == (&other == &changed));
		}
		(edit->*changed.set)(false);
	}
}

// Breakpoints, bookmarks and executing lines share one gutter and follow the
// text in the same way, so one set of tests runs against all three.
struct MarkerKind {
	const char *name;
	void (CodeEdit::*mark_line)(int, bool);
	bool (CodeEdit::*is_marked)(int) const;
	PackedInt32Array (CodeEdit::*get_marked)() const;
	void (CodeEdit::*clear_marked)();
};

const MarkerKind MARKER_KINDS[] = {
	{ "breakpoint", &CodeEdit::set_line_as_breakpoint, &CodeEdit::is_line_breakpointed, &CodeEdit::get_breakpointed_lines, &CodeEdit::clear_breakpointed_lines },
	{ "bookmark", &CodeEdit::set_line_as_bookmarked, &CodeEdit::is_line_bookmarked, &CodeEdit::get_bookmarked_lines, &CodeEdit::clear_bookmarked_lines },
	{ "executing line", &CodeEdit::set_line_as_executing, &CodeEdit::is_line_executing, &CodeEdit::get_executing_lines, &CodeEdit::clear_executing_lines },
};

Lines marked_lines(const CodeEdit *in_edit, const MarkerKind &in_kind) {
	return to_lines((in_edit->*in_kind.get_marked)());
}

void mark_lines(CodeEdit *in_edit, const MarkerKind &in_kind, const Lines &in_lines) {
	for (int line : in_lines) {
		(in_edit->*in_kind.mark_line)(line, true);
	}
}

TEST_CASE("[Stage][CodeEdit] a line can be marked and unmarked") {
	StagedCodeEdit staged;
	CodeEdit *edit = staged.get();

	for (const MarkerKind &kind : MARKER_KINDS) {
		INFO("marker: " << kind.name);
		edit->set_text("one\ntwo");
		CHECK(marked_lines(edit, kind).is_empty());

		(edit->*kind.mark_line)(0, true);
		CHECK((edit->*kind.is_marked)(0));
		CHECK_FALSE((edit->*kind.is_marked)(1));
		CHECK(marked_lines(edit, kind) == Lines{ 0 });

		(edit->*kind.mark_line)(1, true);
		CHECK(marked_lines(edit, kind) == Lines({ 0, 1 }));

		(edit->*kind.mark_line)(0, false);
		CHECK_FALSE((edit->*kind.is_marked)(0));
		CHECK(marked_lines(edit, kind) == Lines{ 1 });

		(edit->*kind.clear_marked)();
		CHECK(marked_lines(edit, kind).is_empty());
		(edit->*kind.clear_marked)();
		CHECK(marked_lines(edit, kind).is_empty());
	}
}

TEST_CASE("[Stage][CodeEdit] a line outside the text cannot be marked") {
	StagedCodeEdit staged;
	CodeEdit *edit = staged.get();

	for (const MarkerKind &kind : MARKER_KINDS) {
		INFO("marker: " << kind.name);
		edit->set_text("one line");
		MUTE_ERROR_PRINTING
		for (int line : { -1, 1 }) {
			INFO("line " << line);
			(edit->*kind.mark_line)(line, true);
			CHECK_FALSE((edit->*kind.is_marked)(line));
		}
		UNMUTE_ERROR_PRINTING
		CHECK(marked_lines(edit, kind).is_empty());
	}
}

TEST_CASE("[Stage][CodeEdit] the three markers of a line are independent") {
	StagedCodeEdit staged;
	CodeEdit *edit = staged.get();
	edit->set_text("one line");

	for (const MarkerKind &kind : MARKER_KINDS) {
		mark_lines(edit, kind, { 0 });
	}
	for (const MarkerKind &removed : MARKER_KINDS) {
		INFO("removed: " << removed.name);
		(edit->*removed.mark_line)(0, false);
		for (const MarkerKind &other : MARKER_KINDS) {
			CHECK((edit->*other.is_marked)(0) == (&other != &removed));
		}
		(edit->*removed.mark_line)(0, true);
	}
}

// One edit applied to a text with marked lines, and the lines that stay marked.
struct MarkerRow {
	const char *name;
	String text;
	Lines marked;
	Caret caret;
	void (*action)(CodeEdit *);
	Lines expected;
};

void replace_text_with_nothing(CodeEdit *in_edit) {
	in_edit->set_text("");
}
void clear_all_text(CodeEdit *in_edit) {
	in_edit->clear();
}
void delete_the_selection(CodeEdit *in_edit) {
	in_edit->delete_selection();
}
void insert_eleven_new_lines(CodeEdit *in_edit) {
	in_edit->insert_text_at_caret(String("\n").repeat(11));
}
void press_newline(CodeEdit *) {
	press_action("ui_text_newline");
}
void press_blank_newline(CodeEdit *) {
	press_action("ui_text_newline_blank");
}
void press_newline_above(CodeEdit *) {
	press_action("ui_text_newline_above");
}
void press_backspace(CodeEdit *) {
	press_action("ui_text_backspace");
}
void press_delete(CodeEdit *) {
	press_action("ui_text_delete");
}

const String NINE_NEW_LINES = String("\n").repeat(9);

const MarkerRow MARKER_ROWS[] = {
	{ "set_text keeps a marker on a line that still exists", "test\nline", { 0 }, Caret::at(0, 0), replace_text_with_nothing, { 0 } },
	{ "set_text drops a marker on a line that is gone", "test\nline", { 1 }, Caret::at(0, 0), replace_text_with_nothing, {} },
	{ "clear drops a marker on the first line", "test\nline", { 0 }, Caret::at(0, 0), clear_all_text, {} },
	{ "clear drops a marker on a later line", "test\nline", { 1 }, Caret::at(0, 0), clear_all_text, {} },

	{ "a new line moves the marker of an empty line", "", { 0 }, Caret::at(0, 0), press_newline, { 1 } },
	{ "a blank new line moves the marker of an empty line", "\n", { 1 }, Caret::at(1, 0), press_blank_newline, { 2 } },
	{ "a new line above moves the marker of an empty line", "\n\n", { 2 }, Caret::at(2, 0), press_newline_above, { 3 } },
	{ "a new line keeps the marker of a line with text", "text", { 0 }, Caret::at(0, 4), press_newline, { 0 } },
	{ "a blank new line keeps the marker of a line with text", "text", { 0 }, Caret::at(0, 4), press_blank_newline, { 0 } },
	{ "a new line above moves the marker of a line with text", "text", { 0 }, Caret::at(0, 4), press_newline_above, { 1 } },

	{ "backspace from a later line keeps the marker", "\n\n", { 1 }, Caret::at(2, 0), press_backspace, { 1 } },
	{ "backspace at the start of the marked line drops it", "\n", { 1 }, Caret::at(1, 0), press_backspace, {} },
	{ "backspace above the marker moves it up", "\n\n", { 2 }, Caret::at(1, 0), press_backspace, { 1 } },
	{ "delete from the line before keeps the marker", "\n\n", { 1 }, Caret::at(1, 0), press_delete, { 1 } },
	{ "delete at the end of the line before the marker drops it", "\n", { 1 }, Caret::at(0, 0), press_delete, {} },
	{ "delete above the marker moves it up", "\n\n", { 2 }, Caret::at(0, 0), press_delete, { 1 } },

	{ "deleting a selection drops the markers inside it", "\n\n", { 1 }, Caret::selecting(0, 0, 2, 0), delete_the_selection, {} },
	{ "replacing a selection with fewer lines moves the marker up", NINE_NEW_LINES, { 9 }, Caret::selecting(0, 0, 6, 0), press_newline, { 4 } },
	{ "replacing a selection with more lines moves the marker down", NINE_NEW_LINES, { 9 }, Caret::selecting(0, 0, 6, 0), insert_eleven_new_lines, { 14 } },
};

void set_up_marker_row(CodeEdit *in_edit, const MarkerKind &in_kind, const MarkerRow &in_row) {
	in_edit->set_text(in_row.text);
	(in_edit->*in_kind.clear_marked)();
	mark_lines(in_edit, in_kind, in_row.marked);
	put_carets(in_edit, { in_row.caret });
}

TEST_CASE("[Stage][CodeEdit] markers follow the lines they are on") {
	StagedCodeEdit staged;
	CodeEdit *edit = staged.get();

	for (const MarkerKind &kind : MARKER_KINDS) {
		for (const MarkerRow &row : MARKER_ROWS) {
			INFO("marker: " << kind.name << ", row: " << row.name);
			set_up_marker_row(edit, kind, row);
			row.action(edit);
			deliver_messages();
			CHECK(marked_lines(edit, kind) == row.expected);
		}
	}
}

TEST_CASE("[Stage][CodeEdit] undo does not bring a removed marker back") {
	StagedCodeEdit staged;
	CodeEdit *edit = staged.get();

	for (const MarkerKind &kind : MARKER_KINDS) {
		INFO("marker: " << kind.name);
		edit->set_text("\n\n");
		mark_lines(edit, kind, { 1 });
		edit->select(0, 0, 2, 0);
		edit->delete_selection();
		deliver_messages();
		CHECK(marked_lines(edit, kind).is_empty());

		edit->undo();
		CHECK(edit->get_text() == "\n\n");
		CHECK(marked_lines(edit, kind).is_empty());
	}
}

// A breakpoint announces every line it is set on or taken off, including the
// two lines of a marker that moves.
struct ToggleRow {
	const char *name;
	String text;
	Lines marked;
	Caret caret;
	void (*action)(CodeEdit *);
	Lines toggled;
};

void set_first_breakpoint(CodeEdit *in_edit) {
	in_edit->set_line_as_breakpoint(0, true);
}
void remove_first_breakpoint(CodeEdit *in_edit) {
	in_edit->set_line_as_breakpoint(0, false);
}
void clear_breakpoints(CodeEdit *in_edit) {
	in_edit->clear_breakpointed_lines();
}

void set_breakpoint_outside_the_text(CodeEdit *in_edit) {
	MUTE_ERROR_PRINTING
	in_edit->set_line_as_breakpoint(-1, true);
	in_edit->set_line_as_breakpoint(in_edit->get_line_count(), true);
	UNMUTE_ERROR_PRINTING
}

const ToggleRow TOGGLE_ROWS[] = {
	{ "setting a breakpoint", "one line", {}, Caret::at(0, 0), set_first_breakpoint, { 0 } },
	{ "removing a breakpoint", "one line", { 0 }, Caret::at(0, 0), remove_first_breakpoint, { 0 } },
	{ "clearing breakpoints", "one\ntwo", { 0 }, Caret::at(0, 0), clear_breakpoints, { 0 } },
	{ "clearing when there are none", "one\ntwo", {}, Caret::at(0, 0), clear_breakpoints, {} },
	{ "a line outside the text", "one line", {}, Caret::at(0, 0), set_breakpoint_outside_the_text, {} },

	{ "set_text drops the breakpoint of a line that is gone", "test\nline", { 1 }, Caret::at(0, 0), replace_text_with_nothing, { 1 } },
	{ "set_text keeps the breakpoint of a line that is left", "test\nline", { 0 }, Caret::at(0, 0), replace_text_with_nothing, {} },
	{ "clear drops the breakpoint", "test\nline", { 0 }, Caret::at(0, 0), clear_all_text, { 0 } },

	{ "a new line moves the breakpoint of an empty line", "", { 0 }, Caret::at(0, 0), press_newline, { 0, 1 } },
	{ "a new line above moves the breakpoint of an empty line", "\n\n", { 2 }, Caret::at(2, 0), press_newline_above, { 2, 3 } },
	{ "a new line keeps the breakpoint of a line with text", "text", { 0 }, Caret::at(0, 4), press_newline, {} },
	{ "a new line above moves the breakpoint of a line with text", "text", { 0 }, Caret::at(0, 4), press_newline_above, { 0, 1 } },

	{ "backspace at the start of the marked line", "\n", { 1 }, Caret::at(1, 0), press_backspace, { 1 } },
	{ "backspace above the breakpoint", "\n\n", { 2 }, Caret::at(1, 0), press_backspace, { 2, 1 } },
	{ "delete above the breakpoint", "\n\n", { 2 }, Caret::at(0, 0), press_delete, { 2, 1 } },
	{ "deleting a selection", "\n\n", { 1 }, Caret::selecting(0, 0, 2, 0), delete_the_selection, { 1 } },
	{ "replacing a selection with fewer lines", NINE_NEW_LINES, { 9 }, Caret::selecting(0, 0, 6, 0), press_newline, { 9, 4 } },
	{ "replacing a selection with more lines", NINE_NEW_LINES, { 9 }, Caret::selecting(0, 0, 6, 0), insert_eleven_new_lines, { 9, 14 } },
};

Array toggle_arguments(const Lines &in_lines) {
	Array result;
	for (int line : in_lines) {
		Array arguments;
		arguments.push_back(line);
		result.push_back(arguments);
	}
	return result;
}

TEST_CASE("[Stage][CodeEdit] a breakpoint announces each line it changes") {
	StagedCodeEdit staged;
	CodeEdit *edit = staged.get();
	SIGNAL_WATCH(edit, "breakpoint_toggled");

	const MarkerKind &breakpoints = MARKER_KINDS[0];
	for (const ToggleRow &row : TOGGLE_ROWS) {
		INFO("row: " << row.name);
		set_up_marker_row(edit, breakpoints, { row.name, row.text, row.marked, row.caret, row.action, {} });
		SIGNAL_DISCARD("breakpoint_toggled");

		row.action(edit);
		deliver_messages();
		if (row.toggled.is_empty()) {
			SIGNAL_CHECK_FALSE("breakpoint_toggled");
		} else {
			SIGNAL_CHECK("breakpoint_toggled", toggle_arguments(row.toggled));
		}
	}

	SIGNAL_UNWATCH(edit, "breakpoint_toggled");
}

TEST_CASE("[Stage][CodeEdit] undo announces no breakpoint") {
	StagedCodeEdit staged;
	CodeEdit *edit = staged.get();
	SIGNAL_WATCH(edit, "breakpoint_toggled");

	edit->set_text("\n\n");
	edit->set_line_as_breakpoint(1, true);
	edit->select(0, 0, 2, 0);
	edit->delete_selection();
	deliver_messages();
	SIGNAL_DISCARD("breakpoint_toggled");

	edit->undo();
	SIGNAL_CHECK_FALSE("breakpoint_toggled");

	SIGNAL_UNWATCH(edit, "breakpoint_toggled");
}

// The editor only looks at lines from the first edit downwards. A mark that is
// missing above it was not touched by the edit.
TEST_CASE("[Stage][CodeEdit] a breakpoint above an edit is not announced") {
	StagedCodeEdit staged;
	CodeEdit *edit = staged.get();
	SIGNAL_WATCH(edit, "breakpoint_toggled");

	edit->set_text("one\ntwo\nthree\nfour\nfive");
	edit->set_line_as_breakpoint(0, true);
	edit->set_line_gutter_metadata(0, 0, 0);
	deliver_messages();
	SIGNAL_DISCARD("breakpoint_toggled");

	edit->insert_text("\n", 3, 0);
	deliver_messages();
	SIGNAL_CHECK_FALSE("breakpoint_toggled");

	SIGNAL_UNWATCH(edit, "breakpoint_toggled");
}

// Both edits happen before the change is reported, so the check has to start
// at the first edit and not at the last one.
TEST_CASE("[Stage][CodeEdit] two edits in a row are checked from the first one") {
	StagedCodeEdit staged;
	CodeEdit *edit = staged.get();
	SIGNAL_WATCH(edit, "breakpoint_toggled");

	edit->set_text("one\ntwo\nthree\nfour\nfive\nsix");
	edit->set_line_as_breakpoint(2, true);
	deliver_messages();
	SIGNAL_DISCARD("breakpoint_toggled");

	edit->remove_text(1, 0, 3, 0);
	edit->insert_text("\n", 3, 0);
	deliver_messages();
	SIGNAL_CHECK("breakpoint_toggled", toggle_arguments({ 2 }));

	SIGNAL_UNWATCH(edit, "breakpoint_toggled");
}

#ifdef MACOS_ENABLED
constexpr Key LOOKUP_MODIFIER = Key::META;
#else
constexpr Key LOOKUP_MODIFIER = Key::CTRL;
#endif

// The lookup needs a real font and layout to turn the mouse position into a word.
bool can_place_the_mouse_on_text() {
	return TS->has_feature(TextSystem::FEATURE_FONT_DYNAMIC) && TS->has_feature(TextSystem::FEATURE_SIMPLE_LAYOUT);
}

void hover_over_the_word_some(CodeEdit *in_edit) {
	in_edit->set_size(Size2(100, 100));
	in_edit->set_text("this is some text");

	Point2 mouse_position = in_edit->get_caret_draw_pos();
	mouse_position.x += 60;
	SEND_GUI_MOUSE_MOTION_EVENT(mouse_position, MouseButtonMask::NONE, Key::NONE);
}

TEST_CASE("[Stage][CodeEdit] symbol lookup on click can be switched on and off") {
	StagedCodeEdit staged;
	CodeEdit *edit = staged.get();

	edit->set_symbol_lookup_on_click_enabled(true);
	CHECK(edit->is_symbol_lookup_on_click_enabled());
	edit->set_symbol_lookup_on_click_enabled(false);
	CHECK_FALSE(edit->is_symbol_lookup_on_click_enabled());
}

TEST_CASE("[Stage][CodeEdit] holding the modifier over a word asks if it is a symbol") {
	if (!can_place_the_mouse_on_text()) {
		return;
	}
	StagedCodeEdit staged;
	CodeEdit *edit = staged.get();
	edit->set_symbol_lookup_on_click_enabled(true);
	hover_over_the_word_some(edit);
	CHECK(edit->get_text_for_symbol_lookup() == "this is s" + String::chr(0xFFFF) + "ome text");

	SIGNAL_WATCH(edit, "symbol_validate");
	SEND_GUI_KEY_EVENT(LOOKUP_MODIFIER);
	// A braced list with one array in it would copy that array, so the
	// emission is built by hand.
	Array arguments;
	arguments.push_back("some");
	Array emissions;
	emissions.push_back(arguments);
	SIGNAL_CHECK("symbol_validate", emissions);
	SIGNAL_UNWATCH(edit, "symbol_validate");
}

TEST_CASE("[Stage][CodeEdit] a disabled symbol lookup asks nothing") {
	if (!can_place_the_mouse_on_text()) {
		return;
	}
	StagedCodeEdit staged;
	CodeEdit *edit = staged.get();
	edit->set_symbol_lookup_on_click_enabled(false);
	hover_over_the_word_some(edit);

	SIGNAL_WATCH(edit, "symbol_validate");
	SEND_GUI_KEY_EVENT(LOOKUP_MODIFIER);
	SIGNAL_CHECK_FALSE("symbol_validate");
	SIGNAL_UNWATCH(edit, "symbol_validate");
}

const Lines GUIDELINE_ROWS[] = {
	{},
	{ 80 },
	{ 80, 120 },
	{ 120, 80 },
	{ 100, 100, 40 },
};

TEST_CASE("[Stage][CodeEdit] line length guidelines keep their order") {
	StagedCodeEdit staged;
	CodeEdit *edit = staged.get();
	CHECK(edit->get_line_length_guidelines().is_empty());

	for (const Lines &row : GUIDELINE_ROWS) {
		TypedArray<int> guidelines;
		for (int column : row) {
			guidelines.push_back(column);
		}
		edit->set_line_length_guidelines(guidelines);

		const TypedArray<int> stored = edit->get_line_length_guidelines();
		INFO("guidelines " << row.size());
		CHECK(stored.size() == row.size());
		for (int i = 0; i < MIN(stored.size(), row.size()); i++) {
			CHECK(int(stored[i]) == row[i]);
		}
	}
}

} // namespace TestCodeEdit

#endif // ADVANCED_GUI_DISABLED
