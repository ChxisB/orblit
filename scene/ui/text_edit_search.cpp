/**************************************************************************/
/*  text_edit_search.cpp                                                  */

#include "scene/ui/text_edit.h"

/* Finding text. */

namespace {

// A key that starts or ends with a word character must not run into the word next to it.
bool is_whole_word_match(const String &in_line, int in_column, const String &in_key) {
	const bool key_starts_with_symbol = is_symbol(in_key[0]);
	const bool key_ends_with_symbol = is_symbol(in_key[in_key.length() - 1]);
	const int after_key = in_column + in_key.length();

	if (!key_starts_with_symbol && in_column > 0 && !is_symbol(in_line[in_column - 1])) {
		return false;
	}
	return key_ends_with_symbol || after_key >= in_line.length() || is_symbol(in_line[after_key]);
}

} // namespace

Point2i TextEdit::search(const String &in_key, uint32_t in_search_flags, int in_from_line, int in_from_column) const {
	if (in_key.is_empty()) {
		return Point2i(-1, -1);
	}
	RETURN_VALUE_IF_BAD_INDEX(in_from_line, text.size(), Point2i(-1, -1));
	RETURN_VALUE_IF_BAD_INDEX(in_from_column, text[in_from_line].length() + 1, Point2i(-1, -1));

	const bool backwards = in_search_flags & SEARCH_BACKWARDS;
	int line = in_from_line;
	int column = in_from_column;
	if (backwards) {
		// A backwards find only accepts columns where the key still fits.
		column = MIN(column, text[in_from_line].length() - in_key.length());
	}

	// The search wraps around the document. The first line is searched twice, because the first time
	// only covers the part after the column, and the second time covers the part before it.
	for (int searched = 0; searched <= text.size(); searched++) {
		const int found = _find_in_line(text[line], in_key, in_search_flags, column);
		if (found != -1) {
			return Point2i(found, line);
		}

		if (backwards) {
			column = -1;
			line = line > 0 ? line - 1 : text.size() - 1;
		} else {
			column = 0;
			line = line + 1 < text.size() ? line + 1 : 0;
		}
	}
	return Point2i(-1, -1);
}

// Returns the column of the first match from a column onwards, or backwards, and -1 when the line has none.
int TextEdit::_find_in_line(const String &in_line, const String &in_key, uint32_t in_search_flags, int in_from_column) const {
	const bool backwards = in_search_flags & SEARCH_BACKWARDS;
	const bool match_case = in_search_flags & SEARCH_MATCH_CASE;
	const bool whole_words = in_search_flags & SEARCH_WHOLE_WORDS;

	int column = in_from_column;
	while (true) {
		if (backwards) {
			column = match_case ? in_line.rfind(in_key, column) : in_line.rfindn(in_key, column);
		} else {
			column = match_case ? in_line.find(in_key, column) : in_line.findn(in_key, column);
		}
		if (column == -1) {
			return -1;
		}
		if (!whole_words || is_whole_word_match(in_line, column, in_key)) {
			return column;
		}

		// Move past the rejected match. A backwards find from column 0 has nowhere left to go,
		// and a negative column would restart from the end of the line.
		if (backwards && column == 0) {
			return -1;
		}
		column += backwards ? -1 : 1;
	}
}

// Returns the column of the first match at or after a column, for drawing the highlights of a word.
int TextEdit::_get_column_pos_of_word(const String &in_key, const String &in_search, uint32_t in_search_flags, int in_from_column) const {
	if (in_key.is_empty() || in_search.is_empty()) {
		return -1;
	}
	// Highlights only look forward, whatever the direction of the search is.
	const uint32_t forward_flags = in_search_flags & ~SEARCH_BACKWARDS;
	const int from_column = (in_from_column < 0 || in_from_column > in_search.length()) ? 0 : in_from_column;
	return _find_in_line(in_search, in_key, forward_flags, from_column);
}

/* Selecting words and their next occurrences. */

void TextEdit::select_word_under_caret(int in_caret) {
	RETURN_IF(in_caret >= (int)carets.size() || in_caret < -1);

	_push_current_op();
	if (!selecting_enabled || _is_text_empty()) {
		return;
	}
	set_selection_mode(SELECTION_MODE_NONE);

	for (int caret = 0; caret < (int)carets.size(); caret++) {
		if (in_caret != -1 && in_caret != caret) {
			continue;
		}

		// Using the shortcut a second time deselects, which also makes it a general "deselect" shortcut.
		if (has_selection(caret)) {
			deselect(caret);
			continue;
		}

		const Vector2i word = _get_word_range_at_caret(caret);
		if (word != Vector2i()) {
			select(get_caret_line(caret), word.x, get_caret_line(caret), word.y, caret);
		}
	}
	merge_overlapping_carets();
}

// Returns the first and last column of the word at a caret, or (0, 0) when the caret is not in a word.
Vector2i TextEdit::_get_word_range_at_caret(int in_caret) const {
	const PackedInt32Array word_breaks = TS->shaped_text_get_word_breaks(text.get_line_data(get_caret_line(in_caret))->get_rid());
	const int column = get_caret_column(in_caret);
	// The breaks come in pairs of a start and an end. A caret on the end of the last word still counts as in it.
	for (int i = 0; i + 1 < word_breaks.size(); i += 2) {
		if (word_breaks[i] <= column && word_breaks[i + 1] >= column) {
			return Vector2i(word_breaks[i], word_breaks[i + 1]);
		}
	}
	return Vector2i();
}

void TextEdit::add_selection_for_next_occurrence() {
	if (!selecting_enabled || !is_multiple_carets_enabled() || _is_text_empty()) {
		return;
	}

	_push_current_op();
	// The last caret is used, so that the search continues after everything that is selected already.
	const int caret = get_caret_count() - 1;
	if (!has_selection(caret)) {
		select_word_under_caret(caret);
		return;
	}

	set_selection_mode(SELECTION_MODE_NONE);
	const Point2i next = _find_next_occurrence(caret, get_selected_text(caret));
	if (next != Point2i(-1, -1)) {
		_add_selection_at_occurrence(caret, next);
	}
}

void TextEdit::skip_selection_for_next_occurrence() {
	if (!selecting_enabled || _is_text_empty()) {
		return;
	}

	set_selection_mode(SELECTION_MODE_NONE);

	// The last caret is used, so that the search continues after everything that is selected already.
	// Without a selection the word under the caret is searched for, which jumps the caret to the next such word.
	const int caret = get_caret_count() - 1;
	const String searched_text = has_selection(caret) ? get_selected_text(caret) : get_word_under_caret(caret);
	const Point2i next = _find_next_occurrence(caret, searched_text);
	if (next.x == -1 || next.y == -1) {
		return;
	}

	_add_selection_at_occurrence(caret, next);

	// The skipped occurrence stops being selected, and its caret moves on to the new one.
	if (has_selection(caret)) {
		select_word_under_caret(caret);
	}
	if (get_caret_count() > 1) {
		remove_caret(caret);
	}
}

Point2i TextEdit::_find_next_occurrence(int in_caret, const String &in_text) const {
	return search(in_text, SEARCH_MATCH_CASE, get_selection_from_line(in_caret), get_selection_from_column(in_caret) + 1);
}

// Adds a caret that selects an occurrence of the text that the given caret selects.
void TextEdit::_add_selection_at_occurrence(int in_caret, const Point2i &in_occurrence) {
	const int selection_length = get_selection_to_column(in_caret) - get_selection_from_column(in_caret);
	const int end_column = in_occurrence.x + selection_length;
	const int added = add_caret(in_occurrence.y, end_column);
	if (added == -1) {
		return;
	}
	select(in_occurrence.y, in_occurrence.x, in_occurrence.y, end_column, added);
	_unhide_carets();
	adjust_viewport_to_caret(added);
	merge_overlapping_carets();
}
