/**************************************************************************/
/*  test_code_edit_defaults.cpp                                           */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_code_edit_defaults)

#ifndef ADVANCED_GUI_DISABLED

#include "core/variant/typed_array.h"
#include "scene/stage/timer.h"
#include "scene/ui/code_edit.h"
#include "tests/scene/code_edit_rows.h"

// A new CodeEdit is ready for script code without any setup. These tests pin
// what it starts with: three hidden gutters, the quote pairs and delimiters of
// most languages, the indent prefixes, and the signals it listens to itself.

namespace TestCodeEditDefaults {

using namespace CodeEditRows;

struct GutterRow {
	const char *name;
	bool overwritable;
};

const GutterRow DEFAULT_GUTTERS[] = {
	{ "main_gutter", true },
	{ "line_numbers", false },
	{ "fold_gutter", false },
};

TEST_CASE("[Stage][CodeEdit] a new editor has three hidden custom gutters") {
	StagedCodeEdit staged;
	CodeEdit *edit = staged.get();

	REQUIRE(edit->get_gutter_count() == 3);
	for (int i = 0; i < 3; i++) {
		INFO("gutter " << DEFAULT_GUTTERS[i].name);
		CHECK(edit->get_gutter_name(i) == DEFAULT_GUTTERS[i].name);
		CHECK_FALSE(edit->is_gutter_drawn(i));
		CHECK(edit->is_gutter_overwritable(i) == DEFAULT_GUTTERS[i].overwritable);
		CHECK((edit->get_gutter_type(i) == TextEdit::GUTTER_TYPE_CUSTOM));
	}
}

TEST_CASE("[Stage][CodeEdit] a new editor completes the usual brace pairs") {
	StagedCodeEdit staged;
	const Dictionary pairs = staged.get()->get_auto_brace_completion_pairs();

	CHECK(pairs.size() == 5);
	CHECK(pairs["("] == ")");
	CHECK(pairs["{"] == "}");
	CHECK(pairs["["] == "]");
	CHECK(pairs["\""] == "\"");
	CHECK(pairs["'"] == "'");
}

TEST_CASE("[Stage][CodeEdit] a new editor knows single and double quoted strings") {
	StagedCodeEdit staged;
	CodeEdit *edit = staged.get();

	const TypedArray<String> delimiters = edit->get_string_delimiters();
	CHECK(delimiters.size() == 2);
	CHECK(delimiters.has("\" \""));
	CHECK(delimiters.has("' '"));

	// Neither string is line only, so a quote left open runs on to the next line.
	edit->set_text("\"a\nb\"\n'c\nd'");
	CHECK(edit->is_in_string(1, 0) != -1);
	CHECK(edit->is_in_string(3, 0) != -1);
	CHECK(edit->is_in_string(1, 0) != edit->is_in_string(3, 0));
}

TEST_CASE("[Stage][CodeEdit] a new editor indents after four characters") {
	StagedCodeEdit staged;
	const TypedArray<String> prefixes = staged.get()->get_auto_indent_prefixes();

	CHECK(prefixes.size() == 4);
	for (const char *prefix : { ":", "{", "[", "(" }) {
		INFO("prefix: " << prefix);
		CHECK(prefixes.has(prefix));
	}
}

TEST_CASE("[Stage][CodeEdit] a new editor reads left to right") {
	StagedCodeEdit staged;
	CodeEdit *edit = staged.get();

	CHECK((edit->get_layout_direction() == Control::LAYOUT_DIRECTION_LTR));
	CHECK((edit->get_text_direction() == Control::TEXT_DIRECTION_LTR));
}

// The base editor owns more internal timers, so the symbol timer is the one
// that waits half a second and fires once.
Timer *find_symbol_timer(CodeEdit *in_edit, int *out_count) {
	Timer *found = nullptr;
	*out_count = 0;
	for (int i = 0; i < in_edit->get_child_count(true); i++) {
		Timer *timer = Object::cast_to<Timer>(in_edit->get_child(i, true));
		if (timer == nullptr || !timer->is_one_shot() || timer->get_wait_time() != doctest::Approx(0.5)) {
			continue;
		}
		found = timer;
		(*out_count)++;
	}
	return found;
}

TEST_CASE("[Stage][CodeEdit] a new editor owns a half second one shot symbol timer") {
	StagedCodeEdit staged;

	int symbol_timers = 0;
	Timer *timer = find_symbol_timer(staged.get(), &symbol_timers);
	REQUIRE(symbol_timers == 1);
	CHECK(timer->is_internal());
	CHECK(timer->has_connections("timeout"));
}

TEST_CASE("[Stage][CodeEdit] the mouse leaving the editor stops the symbol timer") {
	StagedCodeEdit staged;
	CodeEdit *edit = staged.get();

	int symbol_timers = 0;
	Timer *timer = find_symbol_timer(edit, &symbol_timers);
	REQUIRE(timer != nullptr);
	timer->start();
	REQUIRE_FALSE(timer->is_stopped());

	edit->notification(Control::NOTIFICATION_MOUSE_EXIT);
	CHECK(timer->is_stopped());
}

struct ListenedSignal {
	const char *name;
	bool is_user_signal;
};

const ListenedSignal LISTENED_SIGNALS[] = {
	{ "lines_edited_from", false },
	{ "text_set", false },
	{ "caret_changed", false },
	{ "text_changed", false },
	{ "gutter_clicked", false },
	{ "gutter_added", false },
	{ "gutter_removed", false },
};

TEST_CASE("[Stage][CodeEdit] a new editor listens to its own signals") {
	StagedCodeEdit staged;
	CodeEdit *edit = staged.get();

	for (const ListenedSignal &listened : LISTENED_SIGNALS) {
		INFO("signal: " << listened.name);
		List<Object::Connection> connections;
		edit->get_signal_connection_list(listened.name, &connections);

		bool listens_to_itself = false;
		for (const Object::Connection &connection : connections) {
			listens_to_itself = listens_to_itself || connection.callable.get_object() == edit;
		}
		CHECK(listens_to_itself);
	}
}

TEST_CASE("[Stage][CodeEdit] a new editor offers the fold update signal") {
	StagedCodeEdit staged;
	CHECK(staged.get()->has_signal("_fold_line_updated"));
}

TEST_CASE("[Stage][CodeEdit] adding a gutter keeps the three default ones in place") {
	StagedCodeEdit staged;
	CodeEdit *edit = staged.get();

	edit->add_gutter();
	REQUIRE(edit->get_gutter_count() == 4);
	for (int i = 0; i < 3; i++) {
		CHECK(edit->get_gutter_name(i) == DEFAULT_GUTTERS[i].name);
	}

	edit->set_line_as_breakpoint(0, true);
	edit->set_draw_breakpoints_gutter(true);
	CHECK(edit->is_line_breakpointed(0));
}

// The editor finds its gutters by name, so a gutter put in front of them must
// not change which one a setting switches on.
TEST_CASE("[Stage][CodeEdit] settings still reach their gutter after one is inserted in front") {
	StagedCodeEdit staged;
	CodeEdit *edit = staged.get();

	edit->add_gutter(0);
	edit->set_draw_breakpoints_gutter(true);
	edit->set_draw_line_numbers(true);
	edit->set_draw_fold_gutter(true);

	REQUIRE(edit->get_gutter_count() == 4);
	for (int i = 1; i < 4; i++) {
		INFO("gutter " << DEFAULT_GUTTERS[i - 1].name);
		CHECK(edit->get_gutter_name(i) == DEFAULT_GUTTERS[i - 1].name);
		CHECK(edit->is_gutter_drawn(i));
	}
}

// The gutters are sized from the font, so a theme change is what gives them
// their first real width.
TEST_CASE("[Stage][CodeEdit] the gutters take their width from the font") {
	StagedCodeEdit staged;
	CodeEdit *edit = staged.get();

	const int line_height = edit->get_line_height();
	REQUIRE(line_height > 0);
	CHECK(edit->get_gutter_width(0) == line_height);
	CHECK(edit->get_gutter_width(2) == int(line_height / 1.2));

	Ref<Font> font = edit->get_theme_font("font", "CodeEdit");
	const int font_size = edit->get_theme_font_size("font_size", "CodeEdit");
	REQUIRE(font.is_valid());
	// Until the text changes the number gutter is sized for one digit and one
	// character of padding, whatever the minimum number of digits is.
	const float digit_width = font->get_char_size('0', font_size).width;
	CHECK(edit->get_gutter_width(1) == int(2 * digit_width));
}

TEST_CASE("[Stage][CodeEdit] the line number gutter follows the number of digits") {
	StagedCodeEdit staged;
	CodeEdit *edit = staged.get();
	edit->set_line_numbers_min_digits(1);

	edit->set_text(String("a\n").repeat(8) + "a");
	REQUIRE(edit->get_line_count() == 9);
	const int nine_lines_width = edit->get_gutter_width(1);

	edit->insert_text("\n", 8, 0);
	deliver_messages();
	REQUIRE(edit->get_line_count() == 10);
	CHECK(edit->get_gutter_width(1) > nine_lines_width);

	edit->remove_text(8, 0, 9, 0);
	deliver_messages();
	CHECK(edit->get_gutter_width(1) == nine_lines_width);
}

} // namespace TestCodeEditDefaults

#endif // ADVANCED_GUI_DISABLED
