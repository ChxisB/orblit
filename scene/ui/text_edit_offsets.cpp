/**************************************************************************/
/*  text_edit_offsets.cpp                                                 */

#include "scene/ui/text_edit.h"

/* Keeping carets and underlines with their text after an edit. */

namespace {

// An edit turned the text up to one point of the old text into the text up to another point of the new text.
struct TextMove {
	int old_line;
	int old_column;
	int new_line;
	int new_column;

	int height() const { return new_line - old_line; }
	int width() const { return new_column - old_column; }
	bool is_empty() const { return height() == 0 && width() == 0; }

	// A position exactly on the edit point is behind it only when in_include_at is set.
	bool is_behind(int in_line, int in_column, bool in_include_at) const {
		if (in_line != old_line) {
			return in_line > old_line;
		}
		return in_column > old_column || (in_include_at && in_column == old_column);
	}

	// Every position behind the edit point changes its line. Only one that was on the line of the
	// edit point also changes its column, because the other lines keep their text.
	void shift(int &io_line, int &io_column) const {
		io_line += height();
		if (io_line == new_line) {
			io_column += width();
		}
	}
};

} //namespace

void TextEdit::_offset_carets_after(int in_old_line, int in_old_column, int in_new_line, int in_new_column, bool in_include_selection_begin, bool in_include_selection_end) {
	const TextMove move = { in_old_line, in_old_column, in_new_line, in_new_column };
	if (move.is_empty()) {
		return;
	}

	// Carets on the ignore list of a multicaret edit move as well, so that they stay with their text.
	for (int i = 0; i < get_caret_count(); i++) {
		const bool selected = has_selection(i);
		const bool caret_at_end = selected && is_caret_after_selection_origin(i);

		int caret_line = get_caret_line(i);
		int caret_column = get_caret_column(i);
		if (move.is_behind(caret_line, caret_column, caret_at_end ? in_include_selection_end : in_include_selection_begin)) {
			move.shift(caret_line, caret_column);
			if (move.height() != 0) {
				set_caret_line(caret_line, false, true, -1, i);
			}
			set_caret_column(caret_column, false, i);
		}

		if (!selected) {
			continue;
		}

		int origin_line = get_selection_origin_line(i);
		int origin_column = get_selection_origin_column(i);
		if (move.is_behind(origin_line, origin_column, caret_at_end ? in_include_selection_begin : in_include_selection_end)) {
			move.shift(origin_line, origin_column);
			select(origin_line, origin_column, caret_line, caret_column, i);
		}
	}

	// Two selections that only touched each other can overlap now.
	if (!in_include_selection_begin && in_include_selection_end && has_selection()) {
		merge_overlapping_carets();
	}
}

void TextEdit::_offset_underlines_after(int in_old_line, int in_old_column, int in_new_line, int in_new_column) {
	const TextMove move = { in_old_line, in_old_column, in_new_line, in_new_column };
	if (move.is_empty()) {
		return;
	}

	// The end of an underline moves with an insertion only when it lies behind the edit point.
	// A removal takes the end that sits on the edit point as well.
	const bool is_removal = move.height() == 0 ? move.width() < 0 : move.height() < 0;

	for (Underline &underline : underlines) {
		if (move.is_behind(underline.start_line, underline.start_column, true)) {
			move.shift(underline.start_line, underline.start_column);
		}
		if (move.is_behind(underline.end_line, underline.end_column, is_removal)) {
			move.shift(underline.end_line, underline.end_column);
		}
	}
}
