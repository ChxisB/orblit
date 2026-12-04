/**************************************************************************/
/*  code_edit_rows.h                                                      */

#pragma once

#include "core/containers/vector.h"
#include "core/input/input_map.h"
#include "core/os/memory.h"
#include "scene/stage/stage.h"
#include "scene/ui/code_edit.h"
#include "tests/display_system_mock.h"
#include "tests/scene/text_edit_checks.h"
#include "tests/test_macros.h"

// Helpers that let a CodeEdit test describe one edit as a table row: the text
// and carets before, the action, and the text and carets after. A runner
// applies every row to the same editor, so a failure names the row.

namespace CodeEditRows {

// One caret. A caret made with `selecting` also selects the span from its
// origin to its position.
struct Caret {
	int line = 0;
	int column = 0;
	bool has_origin = false;
	int origin_line = 0;
	int origin_column = 0;

	static Caret at(int in_line, int in_column) {
		Caret caret;
		caret.line = in_line;
		caret.column = in_column;
		return caret;
	}

	static Caret selecting(int in_origin_line, int in_origin_column, int in_line, int in_column) {
		Caret caret = at(in_line, in_column);
		caret.has_origin = true;
		caret.origin_line = in_origin_line;
		caret.origin_column = in_origin_column;
		return caret;
	}
};

using Carets = Vector<Caret>;

// Replaces all carets with the given ones. The first entry becomes the main
// caret. Every caret is placed before any selection is made, so a selection
// never blocks a later caret from being added.
inline void put_carets(TextEdit *in_edit, const Carets &in_carets) {
	in_edit->remove_secondary_carets();
	in_edit->deselect();
	place_caret(in_edit, in_carets[0].line, in_carets[0].column);
	for (int i = 1; i < in_carets.size(); i++) {
		in_edit->add_caret(in_carets[i].line, in_carets[i].column);
	}
	for (int i = 0; i < in_carets.size(); i++) {
		const Caret &caret = in_carets[i];
		if (caret.has_origin) {
			in_edit->select(caret.origin_line, caret.origin_column, caret.line, caret.column, i);
		}
	}
}

// Every caret must match in position and in selection.
inline void expect_carets(TextEdit *in_edit, const Carets &in_expected) {
	CHECK(in_edit->get_caret_count() == in_expected.size());
	const int checked = MIN(in_edit->get_caret_count(), in_expected.size());
	for (int i = 0; i < checked; i++) {
		INFO("caret index " << i);
		const Caret &expected = in_expected[i];
		CHECK(in_edit->get_caret_line(i) == expected.line);
		CHECK(in_edit->get_caret_column(i) == expected.column);
		CHECK(in_edit->has_selection(i) == expected.has_origin);
		if (expected.has_origin) {
			CHECK(in_edit->get_selection_origin_line(i) == expected.origin_line);
			CHECK(in_edit->get_selection_origin_column(i) == expected.origin_column);
		}
	}
}

inline void expect_state(CodeEdit *in_edit, const String &in_text, const Carets &in_carets) {
	CHECK(in_edit->get_text() == in_text);
	expect_carets(in_edit, in_carets);
}

// Undo must bring back the text and carets from before the edit, and redo
// must bring back the result.
inline void expect_undo_and_redo(CodeEdit *in_edit, const String &in_text_before, const Carets &in_carets_before, const String &in_text_after, const Carets &in_carets_after) {
	in_edit->undo();
	expect_state(in_edit, in_text_before, in_carets_before);
	in_edit->redo();
	expect_state(in_edit, in_text_after, in_carets_after);
}

struct EditRow {
	const char *name;
	String text;
	Carets before;
	String expected_text;
	Carets after;
};

template <typename Action>
void apply_row(CodeEdit *in_edit, const EditRow &in_row, Action in_action) {
	in_edit->set_text(in_row.text);
	put_carets(in_edit, in_row.before);
	in_action(in_edit);
	expect_state(in_edit, in_row.expected_text, in_row.after);
}

template <typename Rows, typename Action>
void run_edit_rows(CodeEdit *in_edit, const Rows &in_rows, Action in_action) {
	for (const EditRow &row : in_rows) {
		INFO(row.name);
		apply_row(in_edit, row, in_action);
	}
}

template <typename Rows, typename Action>
void run_undoable_rows(CodeEdit *in_edit, const Rows &in_rows, Action in_action) {
	for (const EditRow &row : in_rows) {
		INFO(row.name);
		apply_row(in_edit, row, in_action);
		expect_undo_and_redo(in_edit, row.text, row.before, row.expected_text, row.after);
	}
}

// Sends the first key event bound to an input map action to the focused control.
inline void press_action(const char *in_action) {
	SEND_GUI_ACTION(in_action);
}

// Owns one CodeEdit that is attached to the stage and focused, so a test needs
// no cleanup call. Copying or moving would free the editor twice, so all four
// copy and move members are deleted. The constructor and destructor are the
// other two of the five special members.
class StagedCodeEdit {
	CodeEdit *edit = heap_new(CodeEdit);

public:
	StagedCodeEdit() {
		Stage::get_singleton()->get_root()->add_child(edit);
		edit->grab_focus();
	}
	~StagedCodeEdit() { heap_delete(edit); }
	StagedCodeEdit(const StagedCodeEdit &) = delete;
	StagedCodeEdit &operator=(const StagedCodeEdit &) = delete;
	StagedCodeEdit(StagedCodeEdit &&) = delete;
	StagedCodeEdit &operator=(StagedCodeEdit &&) = delete;

	CodeEdit *get() const { return edit; }
};

} // namespace CodeEditRows
