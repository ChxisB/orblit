/**************************************************************************/
/*  test_code_edit_text.cpp                                               */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_code_edit_text)

#ifndef ADVANCED_GUI_DISABLED

#include "scene/ui/code_edit.h"
#include "tests/display_system_mock.h"
#include "tests/scene/code_edit_rows.h"
#include "tests/scene/message_delivery.h"
#include "tests/scene/text_edit_checks.h"

namespace TestCodeEditText {

using namespace CodeEditRows;

DisplaySystemMock *get_clipboard() {
	return (DisplaySystemMock *)DisplaySystem::get_singleton();
}

// Rows for the line move tests all start from the same six lines.
const char *const MOVE_TEXT = "test\nlines\nto\n\nmove\naround";

void move_lines_up(CodeEdit *in_edit) {
	in_edit->move_lines_up();
}

void move_lines_down(CodeEdit *in_edit) {
	in_edit->move_lines_down();
}

void delete_lines(CodeEdit *in_edit) {
	in_edit->delete_lines();
}

void duplicate_selection(CodeEdit *in_edit) {
	in_edit->duplicate_selection();
}

void duplicate_lines(CodeEdit *in_edit) {
	in_edit->duplicate_lines();
}

void backspace(CodeEdit *in_edit) {
	in_edit->backspace();
}

TEST_CASE("[Stage][CodeEdit] backspace removes a selection or one character") {
	StagedCodeEdit staged;
	const EditRow rows[] = {
		{ "selection from the start", "test backspace", { Caret::selecting(0, 0, 0, 5) }, "backspace", { Caret::at(0, 0) } },
		{ "selection made towards the start", "test backspace", { Caret::selecting(0, 5, 0, 0) }, "backspace", { Caret::at(0, 0) } },
		{ "first column joins the previous line", "line 1\nline 2", { Caret::at(1, 0) }, "line 1line 2", { Caret::at(0, 6) } },
		{ "three carets", "line 1\nline 2", { Caret::at(1, 2), Caret::at(1, 0), Caret::at(1, 5) }, "line 1lne2", { Caret::at(0, 7), Caret::at(0, 6), Caret::at(0, 9) } },
		{ "carets that end up together merge", "line 1\nline 2", { Caret::at(1, 2), Caret::at(1, 1) }, "line 1\nne 2", { Caret::at(1, 0) } },
		{ "everything selected", "line 1\nline 2\nline 3", { Caret::selecting(0, 0, 2, 6) }, "", { Caret::at(0, 0) } },
		{ "start of the text", "line 1\nline 2\nline 3", { Caret::at(0, 0) }, "line 1\nline 2\nline 3", { Caret::at(0, 0) } },
	};
	run_edit_rows(staged.get(), rows, backspace);
}

TEST_CASE("[Stage][CodeEdit] backspace unfolds the previous line only from the first column") {
	StagedCodeEdit staged;
	CodeEdit *edit = staged.get();
	edit->set_line_folding_enabled(true);

	struct FoldRow {
		const char *name;
		int caret_column;
		bool folded_after;
	};
	const FoldRow rows[] = {
		{ "first column", 0, false },
		{ "inside the line", 4, true },
	};
	for (const FoldRow &row : rows) {
		INFO(row.name);
		edit->set_text("line 1\n\tline 2\nline 3");
		place_caret(edit, 2, row.caret_column);
		edit->fold_line(0);
		edit->backspace();
		CHECK(edit->is_line_folded(0) == row.folded_after);
	}
}

struct CutRow {
	const char *name;
	String text;
	Carets before;
	String clipboard;
	String expected_text;
	Carets after;
};

TEST_CASE("[Stage][CodeEdit] cut") {
	StagedCodeEdit staged;
	CodeEdit *edit = staged.get();
	edit->set_line_folding_enabled(true);

	const CutRow rows[] = {
		{ "line without a selection", "this is\nsome\n", { Caret::at(0, 6) }, "this is\n", "some\n", { Caret::at(0, 3) } },
		{ "selection only", "this is\nsome\n", { Caret::selecting(0, 5, 0, 7) }, "is", "this \nsome\n", { Caret::at(0, 5) } },
		{ "carets on one line cut it once", "this is\nsome\n", { Caret::at(0, 3), Caret::at(0, 2), Caret::at(0, 4), Caret::at(2, 0) }, "this is\n\n", "some", { Caret::at(0, 2), Caret::at(0, 3), Caret::at(0, 4) } },
		{ "only line", "some", { Caret::at(0, 2) }, "some\n", "", { Caret::at(0, 0) } },
		{ "empty line", "", { Caret::at(0, 0) }, "\n", "", { Caret::at(0, 0) } },
		{ "several lines in text order", "this is\nsome\ntext to\nbe\n\ncut", { Caret::at(2, 7), Caret::at(3, 0), Caret::at(0, 2) }, "this is\ntext to\nbe\n", "some\n\ncut", { Caret::at(1, 0), Caret::at(0, 2) } },
		{ "several selections in text order, plain carets ignored", "this is\nsome\ntext to\nbe\n\ncut", { Caret::selecting(1, 0, 1, 2), Caret::selecting(3, 0, 4, 0), Caret::selecting(0, 5, 0, 3), Caret::at(2, 0) }, "s \nso\nbe\n", "thiis\nme\ntext to\n\ncut", { Caret::at(1, 0), Caret::at(3, 0), Caret::at(0, 3), Caret::at(2, 0) } },
	};
	for (const CutRow &row : rows) {
		INFO(row.name);
		get_clipboard()->clipboard_set("stale");
		edit->set_text(row.text);
		put_carets(edit, row.before);
		edit->cut();
		CHECK(get_clipboard()->clipboard_get() == row.clipboard);
		expect_state(edit, row.expected_text, row.after);
	}
}

TEST_CASE("[Stage][CodeEdit] cut can be undone and redone") {
	StagedCodeEdit staged;
	CodeEdit *edit = staged.get();
	edit->set_text("this is\nsome\n");
	place_caret(edit, 0, 6);
	edit->cut();

	edit->undo();
	CHECK(get_clipboard()->clipboard_get() == "this is\n");
	expect_state(edit, "this is\nsome\n", { Caret::at(0, 6) });

	edit->redo();
	CHECK(get_clipboard()->clipboard_get() == "this is\n");
	expect_state(edit, "some\n", { Caret::at(0, 3) });
}

TEST_CASE("[Stage][CodeEdit] cut unfolds the cut line") {
	StagedCodeEdit staged;
	CodeEdit *edit = staged.get();
	edit->set_line_folding_enabled(true);
	edit->set_text("this is\n\tsome\n");
	edit->fold_line(0);
	CHECK(edit->is_line_folded(0));

	edit->cut();
	CHECK_FALSE(edit->is_line_folded(0));
	CHECK(get_clipboard()->clipboard_get() == "this is\n");
	expect_state(edit, "\tsome\n", { Caret::at(0, 0) });
}

TEST_CASE("[Stage][CodeEdit] cut action is handled") {
	StagedCodeEdit staged;
	CodeEdit *edit = staged.get();
	edit->set_text("this is\nsome\n");
	put_carets(edit, { Caret::selecting(0, 5, 0, 7) });

	press_action("ui_cut");
	EXPECT_INPUT_HANDLED(edit);
	CHECK(get_clipboard()->clipboard_get() == "is");
	expect_state(edit, "this \nsome\n", { Caret::at(0, 5) });
}

TEST_CASE("[Stage][CodeEdit] cut keeps the text when the editor is read-only") {
	StagedCodeEdit staged;
	CodeEdit *edit = staged.get();
	edit->set_text("this is\nsome\n");
	place_caret(edit, 0, 5);
	edit->set_editable(false);

	edit->cut();
	CHECK(get_clipboard()->clipboard_get() == "this is\n");
	expect_state(edit, "this is\nsome\n", { Caret::at(0, 5) });
}

TEST_CASE("[Stage][CodeEdit] cut without a selection can be turned off") {
	StagedCodeEdit staged;
	CodeEdit *edit = staged.get();
	edit->set_empty_selection_clipboard_enabled(false);
	get_clipboard()->clipboard_set("");
	edit->set_text("this is\nsome\n");
	place_caret(edit, 0, 6);
	deliver_messages();
	WATCH_TEXT_SIGNALS(edit);
	DROP_SIGNALS(SIGNAL_TEXT_SET | SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);

	edit->cut();
	deliver_messages();
	CHECK(get_clipboard()->clipboard_get() == "");
	expect_state(edit, "this is\nsome\n", { Caret::at(0, 6) });
	EXPECT_SILENT(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);
	UNWATCH_TEXT_SIGNALS(edit);
}

TEST_CASE("[Stage][CodeEdit] new line splits the line and replaces a selection") {
	StagedCodeEdit staged;
	const EditRow rows[] = {
		{ "at the end", "test new line", { Caret::at(0, 13) }, "test new line\n", { Caret::at(1, 0) } },
		{ "in the middle", "test new line", { Caret::at(0, 5) }, "test \nnew line", { Caret::at(1, 0) } },
		{ "over a selection", "test new line", { Caret::selecting(0, 0, 0, 5) }, "\nnew line", { Caret::at(1, 0) } },
		{ "two carets", "test new line", { Caret::at(0, 5), Caret::at(0, 8) }, "test \nnew\n line", { Caret::at(1, 0), Caret::at(2, 0) } },
	};
	run_edit_rows(staged.get(), rows, [](CodeEdit *) { press_action("ui_text_newline"); });
}

TEST_CASE("[Stage][CodeEdit] blank new line opens a line below and keeps the text") {
	StagedCodeEdit staged;
	const EditRow rows[] = {
		{ "at the end", "test new line", { Caret::at(0, 13) }, "test new line\n", { Caret::at(1, 0) } },
		{ "in the middle", "test new line", { Caret::at(0, 5) }, "test new line\n", { Caret::at(1, 0) } },
		{ "with a selection", "test new line", { Caret::selecting(0, 0, 0, 5) }, "test new line\n", { Caret::at(1, 0) } },
		{ "two carets", "test new line", { Caret::at(0, 5), Caret::at(0, 8) }, "test new line\n\n", { Caret::at(2, 0), Caret::at(1, 0) } },
	};
	run_edit_rows(staged.get(), rows, [](CodeEdit *) { press_action("ui_text_newline_blank"); });
}

TEST_CASE("[Stage][CodeEdit] new line above opens a line above and keeps the text") {
	StagedCodeEdit staged;
	const EditRow rows[] = {
		{ "at the end", "test new line", { Caret::at(0, 13) }, "\ntest new line", { Caret::at(0, 0) } },
		{ "in the middle", "test new line", { Caret::at(0, 5) }, "\ntest new line", { Caret::at(0, 0) } },
		{ "with a selection", "test new line", { Caret::selecting(0, 0, 0, 5) }, "\ntest new line", { Caret::at(0, 0) } },
		{ "two carets", "test new line", { Caret::at(0, 5), Caret::at(0, 8) }, "\n\ntest new line", { Caret::at(0, 0), Caret::at(1, 0) } },
	};
	run_edit_rows(staged.get(), rows, [](CodeEdit *) { press_action("ui_text_newline_above"); });
}

TEST_CASE("[Stage][CodeEdit] move lines up") {
	StagedCodeEdit staged;
	const EditRow rows[] = {
		{ "one line", MOVE_TEXT, { Caret::at(2, 1) }, "test\nto\nlines\n\nmove\naround", { Caret::at(1, 1) } },
		{ "empty line", MOVE_TEXT, { Caret::at(3, 0) }, "test\nlines\n\nto\nmove\naround", { Caret::at(2, 0) } },
		{ "selection into the last line", MOVE_TEXT, { Caret::selecting(4, 0, 5, 1) }, "test\nlines\nto\nmove\naround\n", { Caret::selecting(3, 0, 4, 1) } },
		{ "selection ending in column zero skips that line", MOVE_TEXT, { Caret::selecting(4, 0, 5, 0) }, "test\nlines\nto\nmove\n\naround", { Caret::selecting(3, 0, 4, 0) } },
		{ "selection made towards the start", MOVE_TEXT, { Caret::selecting(5, 2, 4, 1) }, "test\nlines\nto\nmove\naround\n", { Caret::selecting(4, 2, 3, 1) } },
		{ "selection and carets on the same lines", MOVE_TEXT, { Caret::selecting(5, 2, 5, 4), Caret::at(4, 0), Caret::at(4, 4) }, "test\nlines\nto\nmove\naround\n", { Caret::selecting(4, 2, 4, 4), Caret::at(3, 0), Caret::at(3, 4) } },
		{ "two separate selections", MOVE_TEXT, { Caret::selecting(2, 2, 1, 4), Caret::selecting(5, 0, 5, 1) }, "lines\nto\ntest\n\naround\nmove", { Caret::selecting(1, 2, 0, 4), Caret::selecting(4, 0, 4, 1) } },
		{ "adjacent selections", MOVE_TEXT, { Caret::selecting(1, 2, 2, 0), Caret::selecting(2, 2, 3, 0) }, "lines\nto\ntest\n\nmove\naround", { Caret::selecting(0, 2, 1, 0), Caret::selecting(1, 2, 2, 0) } },
	};
	run_undoable_rows(staged.get(), rows, move_lines_up);
}

TEST_CASE("[Stage][CodeEdit] move lines up stops at the first line") {
	StagedCodeEdit staged;
	const EditRow rows[] = {
		{ "caret", MOVE_TEXT, { Caret::at(0, 1) }, MOVE_TEXT, { Caret::at(0, 1) } },
		{ "selection touching the first line", MOVE_TEXT, { Caret::selecting(0, 0, 1, 0) }, MOVE_TEXT, { Caret::selecting(0, 0, 1, 0) } },
	};
	run_edit_rows(staged.get(), rows, move_lines_up);
}

TEST_CASE("[Stage][CodeEdit] move lines up unfolds the moved line") {
	StagedCodeEdit staged;
	CodeEdit *edit = staged.get();
	edit->set_line_folding_enabled(true);
	edit->set_text("test\n\tline1 test\n\t\tline 2\ntest2");
	place_caret(edit, 3, 0);
	edit->fold_line(0);

	edit->move_lines_up();
	CHECK_FALSE(edit->is_line_folded(0));
	expect_state(edit, "test\n\tline1 test\ntest2\n\t\tline 2", { Caret::at(2, 0) });
}

TEST_CASE("[Stage][CodeEdit] move lines down") {
	StagedCodeEdit staged;
	const EditRow rows[] = {
		{ "one line", MOVE_TEXT, { Caret::at(1, 1) }, "test\nto\nlines\n\nmove\naround", { Caret::at(2, 1) } },
		{ "empty line", MOVE_TEXT, { Caret::at(3, 0) }, "test\nlines\nto\nmove\n\naround", { Caret::at(4, 0) } },
		{ "selection", MOVE_TEXT, { Caret::selecting(1, 0, 2, 1) }, "test\n\nlines\nto\nmove\naround", { Caret::selecting(2, 0, 3, 1) } },
		{ "selection ending in column zero skips that line", MOVE_TEXT, { Caret::selecting(1, 0, 2, 0) }, "test\nto\nlines\n\nmove\naround", { Caret::selecting(2, 0, 3, 0) } },
		{ "selection made towards the start", MOVE_TEXT, { Caret::selecting(2, 2, 1, 1) }, "test\n\nlines\nto\nmove\naround", { Caret::selecting(3, 2, 2, 1) } },
		{ "selection and carets on the first lines", MOVE_TEXT, { Caret::selecting(1, 2, 1, 4), Caret::at(0, 0), Caret::at(0, 1) }, "to\ntest\nlines\n\nmove\naround", { Caret::selecting(2, 2, 2, 4), Caret::at(1, 0), Caret::at(1, 1) } },
		{ "two separate selections", MOVE_TEXT, { Caret::selecting(0, 2, 1, 4), Caret::selecting(4, 0, 4, 2) }, "to\ntest\nlines\n\naround\nmove", { Caret::selecting(1, 2, 2, 4), Caret::selecting(5, 0, 5, 2) } },
		{ "adjacent selections", MOVE_TEXT, { Caret::selecting(1, 2, 2, 0), Caret::selecting(2, 2, 3, 0) }, "test\n\nlines\nto\nmove\naround", { Caret::selecting(2, 2, 3, 0), Caret::selecting(3, 2, 4, 0) } },
		{ "selections with a gap", MOVE_TEXT, { Caret::selecting(0, 2, 1, 0), Caret::selecting(2, 0, 3, 0) }, "lines\ntest\n\nto\nmove\naround", { Caret::selecting(1, 2, 2, 0), Caret::selecting(3, 0, 4, 0) } },
	};
	run_undoable_rows(staged.get(), rows, move_lines_down);
}

TEST_CASE("[Stage][CodeEdit] move lines down stops at the last line") {
	StagedCodeEdit staged;
	const EditRow rows[] = {
		{ "caret", MOVE_TEXT, { Caret::at(5, 1) }, MOVE_TEXT, { Caret::at(5, 1) } },
		{ "selection touching the last line", MOVE_TEXT, { Caret::selecting(4, 0, 5, 0) }, MOVE_TEXT, { Caret::selecting(4, 0, 5, 0) } },
	};
	run_edit_rows(staged.get(), rows, move_lines_down);
}

TEST_CASE("[Stage][CodeEdit] move lines down unfolds the moved line") {
	StagedCodeEdit staged;
	CodeEdit *edit = staged.get();
	edit->set_line_folding_enabled(true);
	edit->set_text("test\ntest2\n\tline1 test\n\t\tline 2\ntest2");
	place_caret(edit, 0, 0);
	edit->fold_line(1);
	CHECK(edit->is_line_folded(1));

	edit->move_lines_down();
	CHECK_FALSE(edit->is_line_folded(0));
	CHECK_FALSE(edit->is_line_folded(1));
	expect_state(edit, "test2\ntest\n\tline1 test\n\t\tline 2\ntest2", { Caret::at(1, 0) });
}

TEST_CASE("[Stage][CodeEdit] delete lines") {
	StagedCodeEdit staged;
	const char *const delete_text = "test\nlines\nto\n\ndelete";
	const EditRow rows[] = {
		{ "one line", delete_text, { Caret::at(1, 1) }, "test\nto\n\ndelete", { Caret::at(1, 1) } },
		{ "empty line", "test\nto\n\ndelete", { Caret::at(2, 0) }, "test\nto\ndelete", { Caret::at(2, 0) } },
		{ "carets on one line", "test\nto\ndelete", { Caret::at(0, 0), Caret::at(0, 1), Caret::at(0, 4) }, "to\ndelete", { Caret::at(0, 0), Caret::at(0, 1), Caret::at(0, 2) } },
		{ "selection over several lines", delete_text, { Caret::selecting(0, 1, 2, 1) }, "\ndelete", { Caret::at(0, 0) } },
		{ "selection ending in column zero skips that line", delete_text, { Caret::selecting(0, 1, 1, 0) }, "lines\nto\n\ndelete", { Caret::at(0, 0) } },
		{ "carets on separate lines", delete_text, { Caret::at(0, 2), Caret::at(1, 0), Caret::at(4, 5) }, "to\n", { Caret::at(0, 0), Caret::at(1, 0) } },
		{ "two selections", delete_text, { Caret::selecting(0, 1, 1, 1), Caret::selecting(4, 5, 4, 0) }, "to\n", { Caret::at(0, 1), Caret::at(1, 0) } },
		{ "only line", "test", { Caret::at(0, 4) }, "", { Caret::at(0, 0) } },
	};
	run_undoable_rows(staged.get(), rows, delete_lines);
}

TEST_CASE("[Stage][CodeEdit] duplicate selection") {
	StagedCodeEdit staged;
	const char *const duplicate_text = "test\nlines\nto\n\nduplicate";
	const EditRow rows[] = {
		{ "selection over two lines", duplicate_text, { Caret::selecting(0, 1, 1, 2) }, "test\nliest\nlines\nto\n\nduplicate", { Caret::selecting(1, 2, 2, 2) } },
		{ "selection made towards the start", duplicate_text, { Caret::selecting(1, 1, 0, 2) }, "test\nlst\nlines\nto\n\nduplicate", { Caret::selecting(2, 1, 1, 1) } },
		{ "caret copies the line", duplicate_text, { Caret::at(1, 2) }, "test\nlines\nlines\nto\n\nduplicate", { Caret::at(2, 2) } },
		{ "carets copy their lines", duplicate_text, { Caret::at(1, 2), Caret::at(4, 0), Caret::at(0, 4) }, "test\ntest\nlines\nlines\nto\n\nduplicate\nduplicate", { Caret::at(3, 2), Caret::at(7, 0), Caret::at(1, 4) } },
		{ "four selections", duplicate_text, { Caret::selecting(2, 0, 2, 1), Caret::selecting(3, 0, 4, 4), Caret::selecting(0, 1, 0, 0), Caret::selecting(0, 2, 0, 4) }, "ttestst\nlines\ntto\n\ndupl\nduplicate", { Caret::selecting(2, 1, 2, 2), Caret::selecting(4, 4, 5, 4), Caret::selecting(0, 2, 0, 1), Caret::selecting(0, 5, 0, 7) } },
		{ "adjacent selections", duplicate_text, { Caret::selecting(1, 0, 1, 1), Caret::selecting(1, 1, 1, 4) }, "test\nllineines\nto\n\nduplicate", { Caret::selecting(1, 1, 1, 2), Caret::selecting(1, 5, 1, 8) } },
		{ "selections and a caret on one line", "test duplicate", { Caret::selecting(0, 14, 0, 13), Caret::at(0, 8), Caret::selecting(0, 2, 0, 4) }, "test duplicate\ntestst duplicatee", { Caret::selecting(1, 17, 1, 16), Caret::at(1, 10), Caret::selecting(1, 4, 1, 6) } },
	};
	run_undoable_rows(staged.get(), rows, duplicate_selection);
}

// Eleven lines of script. The duplicate lines rows build their text from
// these, so each row lists which lines it expects and in which order.
const char *const SAMPLE_LINES[] = {
	"class_name Walker",
	"",
	"func advance(dt):",
	"\tvar speed := base * 2.0",
	"\tvar step := speed * dt",
	"\tvar total := step + bias",
	"\twhile total > limit:",
	"\t\tapply(total, step)",
	"\tvar rest = total - limit",
	"\treturn finish(rest)",
	"",
};

String sample_text(std::initializer_list<int> in_line_indices) {
	String text;
	bool first_line = true;
	for (int index : in_line_indices) {
		if (!first_line) {
			text += "\n";
		}
		text += SAMPLE_LINES[index];
		first_line = false;
	}
	return text;
}

TEST_CASE("[Stage][CodeEdit] duplicate lines") {
	StagedCodeEdit staged;
	const String sample = sample_text({ 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10 });
	const EditRow rows[] = {
		{ "caret", sample, { Caret::at(0, 0) }, sample_text({ 0, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10 }), { Caret::at(1, 0) } },
		{ "selection over three lines", sample, { Caret::selecting(4, 8, 6, 15) }, sample_text({ 0, 1, 2, 3, 4, 5, 6, 4, 5, 6, 7, 8, 9, 10 }), { Caret::selecting(7, 8, 9, 15) } },
		{ "selection made towards the start", sample, { Caret::selecting(6, 15, 4, 8) }, sample_text({ 0, 1, 2, 3, 4, 5, 6, 4, 5, 6, 7, 8, 9, 10 }), { Caret::selecting(9, 15, 7, 8) } },
		{ "carets on three lines", sample, { Caret::at(3, 1), Caret::at(5, 1), Caret::at(5, 5), Caret::at(4, 2) }, sample_text({ 0, 1, 2, 3, 3, 4, 4, 5, 5, 6, 7, 8, 9, 10 }), { Caret::at(4, 1), Caret::at(8, 1), Caret::at(8, 5), Caret::at(6, 2) } },
		{ "four selections", sample, { Caret::selecting(0, 0, 2, 5), Caret::selecting(3, 0, 4, 2), Caret::selecting(7, 1, 6, 0), Caret::selecting(7, 3, 7, 8) }, sample_text({ 0, 1, 2, 0, 1, 2, 3, 4, 3, 4, 5, 6, 7, 6, 7, 8, 9, 10 }), { Caret::selecting(3, 0, 5, 5), Caret::selecting(8, 0, 9, 2), Caret::selecting(14, 1, 13, 0), Caret::selecting(14, 3, 14, 8) } },
	};
	run_undoable_rows(staged.get(), rows, duplicate_lines);
}

} // namespace TestCodeEditText

#endif // ADVANCED_GUI_DISABLED
