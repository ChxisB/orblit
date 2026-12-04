/**************************************************************************/
/*  test_code_edit_indent.cpp                                             */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_code_edit_indent)

#ifndef ADVANCED_GUI_DISABLED

#include "scene/ui/code_edit.h"
#include "tests/scene/code_edit_rows.h"
#include "tests/scene/text_edit_checks.h"

namespace TestCodeEditIndent {

using namespace CodeEditRows;

// Most rows are written once, with a tab for every indent level. A style turns
// each tab into one indent unit and moves every column that follows a tab, so
// the same row checks tab indentation and space indentation.
struct IndentStyle {
	const char *name;
	bool use_spaces;
	const char *unit;
};

const IndentStyle TAB_STYLE = { "tabs", false, "\t" };
const IndentStyle SPACE_STYLE = { "spaces", true, "    " };
const IndentStyle ALL_STYLES[] = { TAB_STYLE, SPACE_STYLE };

int restyled_column(const String &in_line, int in_column, const IndentStyle &in_style) {
	int tabs_before = 0;
	for (int i = 0; i < in_column; i++) {
		if (in_line[i] == '\t') {
			tabs_before++;
		}
	}
	return in_column + tabs_before * (String(in_style.unit).length() - 1);
}

Carets restyled_carets(const Carets &in_carets, const String &in_text, const IndentStyle &in_style) {
	const Vector<String> lines = in_text.split("\n", true);
	Carets result;
	for (const Caret &caret : in_carets) {
		Caret moved = caret;
		moved.column = restyled_column(lines[caret.line], caret.column, in_style);
		if (caret.has_origin) {
			moved.origin_column = restyled_column(lines[caret.origin_line], caret.origin_column, in_style);
		}
		result.push_back(moved);
	}
	return result;
}

// The text before the edit follows `in_before` and the text after it follows
// `in_after`. They differ when the edit converts one style into the other.
EditRow restyled_row(const EditRow &in_row, const IndentStyle &in_before, const IndentStyle &in_after) {
	EditRow row = in_row;
	row.text = in_row.text.replace("\t", in_before.unit);
	row.before = restyled_carets(in_row.before, in_row.text, in_before);
	row.expected_text = in_row.expected_text.replace("\t", in_after.unit);
	row.after = restyled_carets(in_row.after, in_row.expected_text, in_after);
	return row;
}

template <typename Rows>
Vector<EditRow> restyled_rows(const Rows &in_rows, const IndentStyle &in_before, const IndentStyle &in_after) {
	Vector<EditRow> result;
	for (const EditRow &row : in_rows) {
		result.push_back(restyled_row(row, in_before, in_after));
	}
	return result;
}

void use_style(CodeEdit *in_edit, const IndentStyle &in_style) {
	in_edit->set_indent_size(4);
	in_edit->set_auto_indent_enabled(true);
	in_edit->set_indent_using_spaces(in_style.use_spaces);
}

template <typename Rows, typename Action>
void run_undoable_in_style(CodeEdit *in_edit, const IndentStyle &in_style, const Rows &in_rows, Action in_action) {
	INFO(in_style.name);
	use_style(in_edit, in_style);
	run_undoable_rows(in_edit, restyled_rows(in_rows, in_style, in_style), in_action);
}

template <typename Rows, typename Action>
void run_undoable_in_each_style(CodeEdit *in_edit, const Rows &in_rows, Action in_action) {
	for (const IndentStyle &style : ALL_STYLES) {
		run_undoable_in_style(in_edit, style, in_rows, in_action);
	}
}

// For rows where the edit changes nothing, so there is nothing to undo.
template <typename Rows, typename Action>
void run_unchanged_in_each_style(CodeEdit *in_edit, const Rows &in_rows, Action in_action) {
	for (const IndentStyle &style : ALL_STYLES) {
		INFO(style.name);
		use_style(in_edit, style);
		run_edit_rows(in_edit, restyled_rows(in_rows, style, style), in_action);
	}
}

void indent_at_carets(CodeEdit *in_edit) {
	in_edit->do_indent();
}

void indent_whole_lines(CodeEdit *in_edit) {
	in_edit->indent_lines();
}

void unindent_whole_lines(CodeEdit *in_edit) {
	in_edit->unindent_lines();
}

void backspace(CodeEdit *in_edit) {
	in_edit->backspace();
}

TEST_CASE("[Stage][CodeEdit] indent settings are stored") {
	StagedCodeEdit staged;
	CodeEdit *edit = staged.get();

	edit->set_indent_size(6);
	CHECK(edit->get_indent_size() == 6);
	CHECK(edit->get_tab_size() == 6);

	for (const bool enabled : { false, true }) {
		edit->set_auto_indent_enabled(enabled);
		CHECK(edit->is_auto_indent_enabled() == enabled);
		edit->set_indent_using_spaces(enabled);
		CHECK(edit->is_indent_using_spaces() == enabled);
	}
}

TEST_CASE("[Stage][CodeEdit] an indent size that is not positive is refused") {
	StagedCodeEdit staged;
	CodeEdit *edit = staged.get();
	edit->set_indent_size(3);

	MUTE_ERROR_PRINTING;
	edit->set_indent_size(0);
	edit->set_indent_size(-2);
	UNMUTE_ERROR_PRINTING;

	CHECK(edit->get_indent_size() == 3);
	CHECK(edit->get_tab_size() == 3);
}

TEST_CASE("[Stage][CodeEdit] auto indent prefixes keep only their first character") {
	StagedCodeEdit staged;
	CodeEdit *edit = staged.get();

	const TypedArray<String> given = { "=>", "z", "9" };
	edit->set_auto_indent_prefixes(given);

	const TypedArray<String> stored = edit->get_auto_indent_prefixes();
	CHECK(stored.size() == 3);
	CHECK(stored.has("="));
	CHECK(stored.has("z"));
	CHECK(stored.has("9"));
	CHECK_FALSE(stored.has(">"));
}

struct IndentWidthRow {
	int size;
	const char *spaces;
};

TEST_CASE("[Stage][CodeEdit] the indent size is the width of one level") {
	StagedCodeEdit staged;
	CodeEdit *edit = staged.get();
	const IndentWidthRow rows[] = { { 2, "  " }, { 3, "   " }, { 8, "        " } };

	for (const IndentWidthRow &row : rows) {
		INFO("indent size " << row.size);
		edit->set_indent_size(row.size);

		edit->set_indent_using_spaces(true);
		edit->set_text("");
		edit->do_indent();
		CHECK(edit->get_text() == row.spaces);

		edit->set_indent_using_spaces(false);
		edit->set_text("");
		edit->do_indent();
		CHECK(edit->get_text() == "\t");
	}
}

TEST_CASE("[Stage][CodeEdit] a read only editor ignores every indent command") {
	StagedCodeEdit staged;
	CodeEdit *edit = staged.get();
	edit->set_editable(false);

	for (const IndentStyle &style : ALL_STYLES) {
		INFO(style.name);
		use_style(edit, style);
		const String text = String("\ttest\n    other").replace("\t", style.unit);
		const Carets carets = { Caret::selecting(0, 0, 1, 9) };

		const struct {
			const char *name;
			void (*command)(CodeEdit *);
		} commands[] = {
			{ "do_indent", indent_at_carets },
			{ "indent_lines", indent_whole_lines },
			{ "unindent_lines", unindent_whole_lines },
			{ "backspace", backspace },
			{ "convert_indent", [](CodeEdit *in_edit) { in_edit->convert_indent(); } },
		};
		for (const auto &command : commands) {
			INFO(command.name);
			edit->set_text(text);
			put_carets(edit, restyled_carets(carets, text, style));
			command.command(edit);
			expect_state(edit, text, restyled_carets(carets, text, style));
		}
	}
}

TEST_CASE("[Stage][CodeEdit] indenting without a selection acts at each caret") {
	StagedCodeEdit staged;
	const EditRow rows[] = {
		{ "empty line", "", { Caret::at(0, 0) }, "\t", { Caret::at(0, 1) } },
		{ "end of the text", "test", { Caret::at(0, 4) }, "test\t", { Caret::at(0, 5) } },
	};
	run_undoable_in_each_style(staged.get(), rows, indent_at_carets);
}

TEST_CASE("[Stage][CodeEdit] a tab is inserted where the caret is") {
	StagedCodeEdit staged;
	const EditRow rows[] = {
		{ "inside a word", "test", { Caret::at(0, 2) }, "te\tst", { Caret::at(0, 3) } },
		{ "three carets", "test text", { Caret::at(0, 5), Caret::at(0, 7), Caret::at(0, 2) }, "te\tst \tte\txt", { Caret::at(0, 7), Caret::at(0, 10), Caret::at(0, 3) } },
	};
	run_undoable_in_style(staged.get(), TAB_STYLE, rows, indent_at_carets);
}

TEST_CASE("[Stage][CodeEdit] spaces are inserted up to the next tab stop") {
	StagedCodeEdit staged;
	const EditRow rows[] = {
		{ "inside a word", "test", { Caret::at(0, 2) }, "te  st", { Caret::at(0, 4) } },
		{ "one past a stop", "test x", { Caret::at(0, 5) }, "test    x", { Caret::at(0, 8) } },
		{ "three carets", "test text", { Caret::at(0, 5), Caret::at(0, 7), Caret::at(0, 2) }, "te  st    te  xt", { Caret::at(0, 10), Caret::at(0, 14), Caret::at(0, 4) } },
	};
	run_undoable_in_style(staged.get(), SPACE_STYLE, rows, indent_at_carets);
}

// A selection makes do_indent act on whole lines, so both commands share these
// rows.
const EditRow SELECTION_INDENT_ROWS[] = {
	{ "selection covers the line", "test", { Caret::selecting(0, 0, 0, 4) }, "\ttest", { Caret::selecting(0, 0, 0, 5) } },
	{ "selection made towards the start", "test", { Caret::selecting(0, 4, 0, 0) }, "\ttest", { Caret::selecting(0, 5, 0, 0) } },
	{ "every selected line", "test\ntext", { Caret::selecting(0, 0, 1, 4) }, "\ttest\n\ttext", { Caret::selecting(0, 0, 1, 5) } },
	{ "last line is left alone when the selection ends at column 0", "test\ntext", { Caret::selecting(0, 0, 1, 0) }, "\ttest\ntext", { Caret::selecting(0, 0, 1, 0) } },
	{ "selection starting at the end of the first line", "test\ntext", { Caret::selecting(0, 4, 1, 0) }, "\ttest\ntext", { Caret::selecting(0, 5, 1, 0) } },
	{ "same selection made towards the start", "test\ntext", { Caret::selecting(1, 0, 0, 4) }, "\ttest\ntext", { Caret::selecting(1, 0, 0, 5) } },
	{ "selection moves with the text", "test", { Caret::selecting(0, 1, 0, 2) }, "\ttest", { Caret::selecting(0, 2, 0, 3) } },
	{ "two selections on one line indent it once", "test", { Caret::selecting(0, 1, 0, 2), Caret::selecting(0, 4, 0, 3) }, "\ttest", { Caret::selecting(0, 2, 0, 3), Caret::selecting(0, 5, 0, 4) } },
};

TEST_CASE("[Stage][CodeEdit] indenting a selection indents whole lines") {
	StagedCodeEdit staged;
	run_undoable_in_each_style(staged.get(), SELECTION_INDENT_ROWS, indent_at_carets);
	run_undoable_in_each_style(staged.get(), SELECTION_INDENT_ROWS, indent_whole_lines);
}

TEST_CASE("[Stage][CodeEdit] indent_lines needs no selection") {
	StagedCodeEdit staged;
	const EditRow rows[] = {
		{ "caret at the end", "test", { Caret::at(0, 4) }, "\ttest", { Caret::at(0, 5) } },
		{ "caret inside the line", "test", { Caret::at(0, 2) }, "\ttest", { Caret::at(0, 3) } },
		{ "carets on two lines", "ab\ncd", { Caret::at(0, 1), Caret::at(1, 2) }, "\tab\n\tcd", { Caret::at(0, 2), Caret::at(1, 3) } },
		{ "empty lines stay empty", "ab\n\ncd", { Caret::selecting(0, 0, 2, 2) }, "\tab\n\n\tcd", { Caret::selecting(0, 0, 2, 3) } },
	};
	run_undoable_in_each_style(staged.get(), rows, indent_whole_lines);
}

TEST_CASE("[Stage][CodeEdit] spaces are added only up to the next indent level") {
	StagedCodeEdit staged;
	const EditRow rows[] = {
		{ "one space already there", " test", { Caret::selecting(0, 0, 0, 5) }, "    test", { Caret::selecting(0, 0, 0, 8) } },
		{ "two spaces already there", "  test", { Caret::selecting(0, 0, 0, 6) }, "    test", { Caret::selecting(0, 0, 0, 8) } },
		{ "a whole level already there", "    test", { Caret::selecting(0, 0, 0, 8) }, "        test", { Caret::selecting(0, 0, 0, 12) } },
		{ "five spaces already there", "     test", { Caret::selecting(0, 0, 0, 9) }, "        test", { Caret::selecting(0, 0, 0, 12) } },
	};
	run_undoable_in_style(staged.get(), SPACE_STYLE, rows, indent_whole_lines);
}

TEST_CASE("[Stage][CodeEdit] unindenting removes one level from each line") {
	StagedCodeEdit staged;
	const EditRow rows[] = {
		{ "only an indent", "\t", { Caret::at(0, 0) }, "", { Caret::at(0, 0) } },
		{ "caret after the text", "\ttest", { Caret::at(0, 5) }, "test", { Caret::at(0, 4) } },
		{ "two carets on one line", "\t\ttest", { Caret::at(0, 1), Caret::at(0, 3) }, "\ttest", { Caret::at(0, 0), Caret::at(0, 2) } },
		{ "caret at column 0", "\t\ttest", { Caret::at(0, 0) }, "\ttest", { Caret::at(0, 0) } },
		{ "selection covers the line", "\t\ttest", { Caret::selecting(0, 0, 0, 6) }, "\ttest", { Caret::selecting(0, 0, 0, 5) } },
		{ "selection made towards the start", "\t\ttest", { Caret::selecting(0, 6, 0, 0) }, "\ttest", { Caret::selecting(0, 5, 0, 0) } },
		{ "every selected line", "\t\ttest\n\t\ttext", { Caret::selecting(0, 0, 1, 6) }, "\ttest\n\ttext", { Caret::selecting(0, 0, 1, 5) } },
		{ "last line is left alone when the selection ends at column 0", "\ttest\n\ttext", { Caret::selecting(0, 0, 1, 0) }, "test\n\ttext", { Caret::selecting(0, 0, 1, 0) } },
		{ "same selection made towards the start", "\ttest\n\ttext", { Caret::selecting(1, 0, 0, 0) }, "test\n\ttext", { Caret::selecting(1, 0, 0, 0) } },
		{ "selection starting at the end of the first line", "\ttest\n\ttext", { Caret::selecting(0, 5, 1, 1) }, "test\ntext", { Caret::selecting(0, 4, 1, 0) } },
		{ "selection moves with the text", "\ttest", { Caret::selecting(0, 1, 0, 2) }, "test", { Caret::selecting(0, 0, 0, 1) } },
		{ "a selection of only the indent is dropped", "\ttest", { Caret::selecting(0, 0, 0, 1) }, "test", { Caret::at(0, 0) } },
		{ "two selections on one line unindent it once", "\t\ttest", { Caret::selecting(0, 1, 0, 2), Caret::selecting(0, 4, 0, 3) }, "\ttest", { Caret::selecting(0, 0, 0, 1), Caret::selecting(0, 3, 0, 2) } },
	};
	run_undoable_in_each_style(staged.get(), rows, unindent_whole_lines);
}

TEST_CASE("[Stage][CodeEdit] unindenting a line without indentation changes nothing") {
	StagedCodeEdit staged;
	const EditRow rows[] = {
		{ "plain text", "test", { Caret::at(0, 2) }, "test", { Caret::at(0, 2) } },
		{ "empty line", "", { Caret::at(0, 0) }, "", { Caret::at(0, 0) } },
		{ "indent inside the line", "a\tb", { Caret::at(0, 3) }, "a\tb", { Caret::at(0, 3) } },
	};
	run_unchanged_in_each_style(staged.get(), rows, unindent_whole_lines);
}

TEST_CASE("[Stage][CodeEdit] spaces are removed back to the previous indent level") {
	StagedCodeEdit staged;
	const EditRow rows[] = {
		{ "seven spaces", "       test", { Caret::at(0, 0) }, "    test", { Caret::at(0, 0) } },
		{ "six spaces", "      test", { Caret::at(0, 0) }, "    test", { Caret::at(0, 0) } },
		{ "five spaces", "     test", { Caret::at(0, 0) }, "    test", { Caret::at(0, 0) } },
		{ "three spaces", "   test", { Caret::at(0, 0) }, "test", { Caret::at(0, 0) } },
		{ "one space", " test", { Caret::at(0, 0) }, "test", { Caret::at(0, 0) } },
		{ "selection inside the removed spaces", "        test", { Caret::selecting(0, 1, 0, 2), Caret::selecting(0, 12, 0, 10) }, "    test", { Caret::at(0, 0), Caret::selecting(0, 8, 0, 6) } },
	};
	run_undoable_in_style(staged.get(), SPACE_STYLE, rows, unindent_whole_lines);
}

TEST_CASE("[Stage][CodeEdit] backspace removes one indent level") {
	StagedCodeEdit staged;
	const EditRow rows[] = {
		{ "an indent alone", "\t", { Caret::at(0, 1) }, "", { Caret::at(0, 0) } },
		{ "the deepest level", "\t\t", { Caret::at(0, 2) }, "\t", { Caret::at(0, 1) } },
		{ "a letter after the indent", "\ta", { Caret::at(0, 2) }, "\t", { Caret::at(0, 1) } },
	};
	run_undoable_in_each_style(staged.get(), rows, backspace);
}

struct KeyRow {
	const char *action;
	EditRow row;
};

TEST_CASE("[Stage][CodeEdit] the indent and dedent actions") {
	StagedCodeEdit staged;
	CodeEdit *edit = staged.get();
	const KeyRow rows[] = {
		{ "ui_text_indent", { "first press", "", { Caret::at(0, 0) }, "\t", { Caret::at(0, 1) } } },
		{ "ui_text_indent", { "second press", "\t", { Caret::at(0, 1) }, "\t\t", { Caret::at(0, 2) } } },
		{ "ui_text_dedent", { "one level", "\t\ttest", { Caret::at(0, 0) }, "\ttest", { Caret::at(0, 0) } } },
	};

	for (const IndentStyle &style : ALL_STYLES) {
		INFO(style.name);
		use_style(edit, style);
		for (const KeyRow &key_row : rows) {
			INFO(key_row.action << ": " << key_row.row.name);
			const EditRow row = restyled_row(key_row.row, style, style);
			apply_row(edit, row, [&](CodeEdit *) { press_action(key_row.action); });
			expect_undo_and_redo(edit, row.text, row.before, row.expected_text, row.after);
		}
	}
}

enum class Delimiter {
	NO_DELIMITER,
	HASH_COMMENT,
	HASH_STRING,
};

struct NewlineRow {
	const char *action;
	Delimiter delimiter;
	EditRow row;
};

void add_delimiter(CodeEdit *in_edit, Delimiter in_delimiter) {
	if (in_delimiter == Delimiter::HASH_COMMENT) {
		in_edit->add_comment_delimiter("#", "");
	} else if (in_delimiter == Delimiter::HASH_STRING) {
		in_edit->add_string_delimiter("#", "");
	}
}

void remove_delimiter(CodeEdit *in_edit, Delimiter in_delimiter) {
	if (in_delimiter == Delimiter::HASH_COMMENT) {
		in_edit->remove_comment_delimiter("#");
	} else if (in_delimiter == Delimiter::HASH_STRING) {
		in_edit->remove_string_delimiter("#");
	}
}

// The action says where the new line goes: `ui_text_newline` splits the line at
// the caret, `ui_text_newline_blank` adds a line below, and
// `ui_text_newline_above` adds one above.
const NewlineRow NEWLINE_ROWS[] = {
	{ "ui_text_newline", Delimiter::NO_DELIMITER, { "a colon opens a level", "test:", { Caret::at(0, 5) }, "test:\n\t", { Caret::at(1, 1) } } },
	{ "ui_text_newline_blank", Delimiter::NO_DELIMITER, { "a colon opens a level below", "test:", { Caret::at(0, 5) }, "test:\n\t", { Caret::at(1, 1) } } },
	{ "ui_text_newline_above", Delimiter::NO_DELIMITER, { "a new line above is not indented", "test:", { Caret::at(0, 5) }, "\ntest:", { Caret::at(0, 0) } } },
	{ "ui_text_newline", Delimiter::NO_DELIMITER, { "blanks after the colon are fine", "test:  ", { Caret::at(0, 7) }, "test:  \n\t", { Caret::at(1, 1) } } },
	{ "ui_text_newline", Delimiter::HASH_COMMENT, { "a comment after the colon is fine", "test: # comment", { Caret::at(0, 15) }, "test: # comment\n\t", { Caret::at(1, 1) } } },
	{ "ui_text_newline", Delimiter::HASH_STRING, { "a string after the colon is not", "test: # string", { Caret::at(0, 14) }, "test: # string\n", { Caret::at(1, 0) } } },
	{ "ui_text_newline", Delimiter::HASH_COMMENT, { "code before a comment stops the indent", "test := 0 # comment", { Caret::at(0, 19) }, "test := 0 # comment\n", { Caret::at(1, 0) } } },
	{ "ui_text_newline", Delimiter::NO_DELIMITER, { "code after the colon stops the indent", "test := 0", { Caret::at(0, 9) }, "test := 0\n", { Caret::at(1, 0) } } },
	{ "ui_text_newline", Delimiter::HASH_COMMENT, { "a colon inside the comment does not count", "test:test#:", { Caret::at(0, 11) }, "test:test#:\n", { Caret::at(1, 0) } } },
	{ "ui_text_newline", Delimiter::NO_DELIMITER, { "the current indent is kept", "\ttest", { Caret::at(0, 3) }, "\tte\n\tst", { Caret::at(1, 1) } } },
	{ "ui_text_newline_blank", Delimiter::NO_DELIMITER, { "the current indent is kept below", "\ttest", { Caret::at(0, 3) }, "\ttest\n\t", { Caret::at(1, 1) } } },
	{ "ui_text_newline_above", Delimiter::NO_DELIMITER, { "the current indent is kept above", "\ttest", { Caret::at(0, 3) }, "\t\n\ttest", { Caret::at(0, 1) } } },
	{ "ui_text_newline", Delimiter::NO_DELIMITER, { "a colon adds a level to the current one", "\ttest:", { Caret::at(0, 6) }, "\ttest:\n\t\t", { Caret::at(1, 2) } } },
	{ "ui_text_newline_blank", Delimiter::NO_DELIMITER, { "a colon at the end counts when the caret is inside the line", "\ttest:", { Caret::at(0, 3) }, "\ttest:\n\t\t", { Caret::at(1, 2) } } },
	{ "ui_text_newline", Delimiter::NO_DELIMITER, { "a new line between a brace pair puts the closing brace below", "test{}", { Caret::at(0, 5) }, "test{\n\t\n}", { Caret::at(1, 1) } } },
	{ "ui_text_newline_above", Delimiter::NO_DELIMITER, { "a brace pair is left alone going above", "test{}", { Caret::at(0, 5) }, "\ntest{}", { Caret::at(0, 0) } } },
	{ "ui_text_newline_blank", Delimiter::NO_DELIMITER, { "a brace pair is left alone going below", "test{}", { Caret::at(0, 5) }, "test{}\n", { Caret::at(1, 0) } } },
};

TEST_CASE("[Stage][CodeEdit] a new line takes the indentation of the line it comes from") {
	StagedCodeEdit staged;
	CodeEdit *edit = staged.get();

	for (const IndentStyle &style : ALL_STYLES) {
		INFO(style.name);
		use_style(edit, style);
		for (const NewlineRow &newline_row : NEWLINE_ROWS) {
			INFO(newline_row.action << ": " << newline_row.row.name);
			const EditRow row = restyled_row(newline_row.row, style, style);
			add_delimiter(edit, newline_row.delimiter);
			apply_row(edit, row, [&](CodeEdit *) { press_action(newline_row.action); });
			expect_undo_and_redo(edit, row.text, row.before, row.expected_text, row.after);
			remove_delimiter(edit, newline_row.delimiter);
		}
	}
}

TEST_CASE("[Stage][CodeEdit] with auto indent off a new line only copies the indent") {
	StagedCodeEdit staged;
	const EditRow rows[] = {
		{ "a colon opens nothing", "test:", { Caret::at(0, 5) }, "test:\n", { Caret::at(1, 0) } },
		{ "the current indent is kept", "\ttest", { Caret::at(0, 3) }, "\tte\n\tst", { Caret::at(1, 1) } },
	};
	for (const IndentStyle &style : ALL_STYLES) {
		INFO(style.name);
		CodeEdit *edit = staged.get();
		use_style(edit, style);
		edit->set_auto_indent_enabled(false);
		run_edit_rows(edit, restyled_rows(rows, style, style), [](CodeEdit *) { press_action("ui_text_newline"); });
	}
}

TEST_CASE("[Stage][CodeEdit] only the configured prefixes open a level") {
	StagedCodeEdit staged;
	CodeEdit *edit = staged.get();
	use_style(edit, TAB_STYLE);
	// A braced list with one string would pick the copy constructor, so push it.
	TypedArray<String> prefixes;
	prefixes.push_back(";");
	edit->set_auto_indent_prefixes(prefixes);

	const EditRow rows[] = {
		{ "configured prefix", "test;", { Caret::at(0, 5) }, "test;\n\t", { Caret::at(1, 1) } },
		{ "default prefix that was replaced", "test:", { Caret::at(0, 5) }, "test:\n", { Caret::at(1, 0) } },
	};
	run_edit_rows(edit, restyled_rows(rows, TAB_STYLE, TAB_STYLE), [](CodeEdit *) { press_action("ui_text_newline"); });
}

// Rows are written in the style the text has before the conversion.
const EditRow CONVERT_ROWS[] = {
	{ "only line", "\t\ttest", { Caret::selecting(0, 3, 0, 2) }, "\t\ttest", { Caret::selecting(0, 3, 0, 2) } },
	{ "first line", "\t\ttest\n", { Caret::selecting(0, 2, 0, 3) }, "\t\ttest\n", { Caret::selecting(0, 2, 0, 3) } },
	{ "middle line", "\n\t\ttest\n", { Caret::selecting(1, 2, 1, 3) }, "\n\t\ttest\n", { Caret::selecting(1, 2, 1, 3) } },
	{ "last line", "\n\t\ttest", { Caret::selecting(1, 2, 1, 3) }, "\n\t\ttest", { Caret::selecting(1, 2, 1, 3) } },
};

TEST_CASE("[Stage][CodeEdit] converting indentation to another style") {
	StagedCodeEdit staged;
	CodeEdit *edit = staged.get();

	struct Conversion {
		IndentStyle from;
		IndentStyle to;
	};
	const Conversion conversions[] = { { SPACE_STYLE, TAB_STYLE }, { TAB_STYLE, SPACE_STYLE } };
	for (const Conversion &conversion : conversions) {
		INFO("from " << conversion.from.name << " to " << conversion.to.name);
		use_style(edit, conversion.to);
		run_undoable_rows(edit, restyled_rows(CONVERT_ROWS, conversion.from, conversion.to), [](CodeEdit *in_edit) { in_edit->convert_indent(); });
	}
}

TEST_CASE("[Stage][CodeEdit] converting indentation can be limited to a range of lines") {
	StagedCodeEdit staged;
	CodeEdit *edit = staged.get();

	for (const IndentStyle &to : ALL_STYLES) {
		const IndentStyle &from = to.use_spaces ? TAB_STYLE : SPACE_STYLE;
		INFO("to " << to.name);
		use_style(edit, to);
		edit->set_text(String("\ttest\n\t\ttest\n").replace("\t", from.unit));
		edit->convert_indent(1, 1);
		CHECK(edit->get_line(0) == String(from.unit) + "test");
		CHECK(edit->get_line(1) == String(to.unit) + to.unit + "test");
	}
}

TEST_CASE("[Stage][CodeEdit] converting indentation leaves multi line strings alone") {
	StagedCodeEdit staged;
	CodeEdit *edit = staged.get();
	const String text = "\"\"\"\n\ttest\n\t\ttest\n\"\"\"";

	for (const IndentStyle &style : ALL_STYLES) {
		INFO(style.name);
		const IndentStyle &other = style.use_spaces ? TAB_STYLE : SPACE_STYLE;
		use_style(edit, style);
		const String inside = text.replace("\t", other.unit);
		edit->set_text(inside);
		edit->convert_indent();
		CHECK(edit->get_text() == inside);
	}
}

TEST_CASE("[Stage][CodeEdit] converting indentation outside the text is refused") {
	StagedCodeEdit staged;
	CodeEdit *edit = staged.get();
	use_style(edit, SPACE_STYLE);
	edit->set_text("\ta\n\tb\n\tc");

	const Vector2i ranges[] = { { 0, 4 }, { 4, 5 }, { 4, 1 }, { 2, 1 } };
	MUTE_ERROR_PRINTING;
	for (const Vector2i &range : ranges) {
		INFO("lines " << range.x << " to " << range.y);
		edit->convert_indent(range.x, range.y);
		CHECK(edit->get_text() == "\ta\n\tb\n\tc");
	}
	UNMUTE_ERROR_PRINTING;
}

} // namespace TestCodeEditIndent

#endif // ADVANCED_GUI_DISABLED
