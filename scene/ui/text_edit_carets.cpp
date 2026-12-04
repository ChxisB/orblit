/**************************************************************************/
/*  text_edit_carets.cpp                                                  */

#include "core/string/string_builder.h"
#include "scene/ui/text_edit.h"

/* Adding a caret above or below every caret. */

void TextEdit::add_caret_at_carets(bool in_below) {
	if (!multi_carets_enabled) {
		return;
	}

	set_selection_mode(SELECTION_MODE_NONE);
	begin_multicaret_edit();

	// The new caret that went furthest in the direction of travel is scrolled into view at the end.
	int view_caret = -1;
	int view_line = in_below ? -1 : INT_MAX;
	int caret_count = get_caret_count();
	for (int i = 0; i < caret_count; i++) {
		const CaretStance stance = _get_caret_stance(i);
		if (!_can_add_caret_beside(stance, in_below)) {
			continue;
		}

		const int added = _add_caret_beside(i, stance, in_below);
		RETURN_IF_MSG(added < 0, "Failed to add a caret.");

		const int added_line = get_caret_line(added);
		if (in_below ? added_line > view_line : added_line < view_line) {
			view_line = added_line;
			view_caret = added;
		}
		if (stance.selected) {
			_restore_selection_beside(i, added);
		}
		if (_would_merge_with_main_caret(added)) {
			// Every caret after the new one moves up one place, including the one that is next to be copied.
			_make_main_caret(added);
			i++;
			caret_count++;
		}
	}

	if (view_caret >= 0 && view_caret < get_caret_count()) {
		adjust_viewport_to_caret(view_caret);
	}

	merge_overlapping_carets();
	end_multicaret_edit();
}

TextEdit::CaretStance TextEdit::_get_caret_stance(int in_caret) const {
	CaretStance stance;
	stance.caret = Vector2i(get_caret_line(in_caret), get_caret_column(in_caret));
	stance.origin = Vector2i(get_selection_origin_line(in_caret), get_selection_origin_column(in_caret));
	stance.caret_wrap = get_caret_wrap_index(in_caret);
	// A caret whose last fit differs from its origin's was moved vertically with shift held, so it counts as selected.
	stance.selected = has_selection(in_caret) || carets[in_caret].last_fit_x != carets[in_caret].selection.origin_last_fit_x;
	stance.origin_wrap = stance.selected ? get_line_wrap_index_at_column(stance.origin.x, stance.origin.y) : -1;
	return stance;
}

bool TextEdit::_can_add_caret_beside(const CaretStance &in_stance, bool in_below) const {
	if (!in_below) {
		const bool at_top = in_stance.caret.x == 0 && (in_stance.caret_wrap == 0 || in_stance.origin_wrap == 0);
		return !at_top;
	}
	const int last_line = text.size() - 1;
	const int last_wrap = get_line_wrap_count(last_line);
	const bool at_bottom = in_stance.caret.x == last_line && (in_stance.caret_wrap == last_wrap || in_stance.origin_wrap == last_wrap);
	return !at_bottom;
}

// Returns the visible row above a row, as (line, wrap index).
Vector2i TextEdit::_get_row_above(int in_line, int in_wrap) const {
	if (in_wrap > 0) {
		return Vector2i(in_line, in_wrap - 1);
	}
	const int line = in_line - get_next_visible_line_offset_from(in_line - 1, -1);
	return Vector2i(line, get_line_wrap_count(line));
}

// Returns the visible row below a row, as (line, wrap index).
Vector2i TextEdit::_get_row_below(int in_line, int in_wrap) const {
	if (in_wrap < get_line_wrap_count(in_line)) {
		return Vector2i(in_line, in_wrap + 1);
	}
	const int line = in_line + get_next_visible_line_offset_from(CLAMP(in_line + 1, 0, text.size() - 1), 1);
	return Vector2i(line, 0);
}

int TextEdit::_add_caret_beside(int in_source, const CaretStance &in_stance, bool in_below) {
	const int added = add_caret(in_stance.caret.x, in_stance.caret.y);
	if (added < 0) {
		return added;
	}
	set_selection_origin_line(in_stance.origin.x, true, -1, added);
	set_selection_origin_column(in_stance.origin.y, added);
	_copy_last_fit(in_source, added);

	const Vector2i caret_row = in_below ? _get_row_below(in_stance.caret.x, in_stance.caret_wrap) : _get_row_above(in_stance.caret.x, in_stance.caret_wrap);
	set_caret_line(caret_row.x, false, false, caret_row.y, added);
	if (!in_stance.selected) {
		return added;
	}

	Vector2i origin_row;
	if (in_below) {
		origin_row = _get_row_below(in_stance.origin.x, in_stance.origin_wrap);
	} else {
		origin_row = _get_row_above(in_stance.origin.x, in_stance.origin_wrap);
		// Moving up inside a wrapped line gives the origin the caret's line number.
		if (in_stance.origin_wrap > 0) {
			origin_row.x = in_stance.caret.x;
		}
	}
	set_selection_origin_line(origin_row.x, false, origin_row.y, added);
	return added;
}

void TextEdit::_copy_last_fit(int in_from_caret, int in_to_caret) {
	carets[in_to_caret].last_fit_x = carets[in_from_caret].last_fit_x;
	carets[in_to_caret].selection.origin_last_fit_x = carets[in_from_caret].selection.origin_last_fit_x;
}

// Makes the selection of a copied caret active again after the copy was moved.
void TextEdit::_restore_selection_beside(int in_source, int in_added) {
	select(get_selection_origin_line(in_added), get_selection_origin_column(in_added), get_caret_line(in_added), get_caret_column(in_added), in_added);
	_copy_last_fit(in_source, in_added);
}

bool TextEdit::_would_merge_with_main_caret(int in_caret) const {
	const bool include_edges = !has_selection(0) || !has_selection(in_caret);
	return _selection_contains(0, get_caret_line(in_caret), get_caret_column(in_caret), include_edges, false) || _selection_contains(in_caret, get_caret_line(0), get_caret_column(0), include_edges, false);
}

// Moves a caret to the front so that it stays the main caret after the merge.
void TextEdit::_make_main_caret(int in_caret) {
	const Caret moved = carets[in_caret];
	carets.remove_at(in_caret);
	carets.insert(0, moved);
}

/* Collapsing carets into one position. */

void TextEdit::collapse_carets(int in_from_line, int in_from_column, int in_to_line, int in_to_column, bool in_inclusive) {
	CollapseArea area;
	area.destination.x = CLAMP(in_from_line, 0, text.size() - 1);
	area.destination.y = CLAMP(in_from_column, 0, text[area.destination.x].length());
	area.start = Vector2i(in_from_line, in_from_column);
	area.end = Vector2i(in_to_line, in_to_column);
	if (area.end < area.start) {
		SWAP(area.start, area.end);
	}
	area.inclusive = in_inclusive;

	bool any_collapsed = false;
	// Carets that are ignored during a multicaret edit are included, so that all of them move together.
	for (int i = 0; i < get_caret_count(); i++) {
		if (_collapse_caret(i, area)) {
			any_collapsed = true;
		} else if (!in_inclusive && _is_caret_at(i, area.destination)) {
			// A caret already on the destination still needs a merge, even though it was not moved.
			any_collapsed = true;
		}
	}
	if (any_collapsed) {
		merge_overlapping_carets();
	}
}

// Moves the parts of a caret that lie inside the area to the destination. Returns true if any part moved.
bool TextEdit::_collapse_caret(int in_caret, const CollapseArea &in_area) {
	const bool caret_inside = _is_in_collapse_area(get_caret_line(in_caret), get_caret_column(in_caret), in_area);
	if (!has_selection(in_caret)) {
		if (!caret_inside) {
			return false;
		}
		_place_caret(in_caret, in_area.destination);
		_ignore_caret_while_editing(in_caret);
		return true;
	}

	const bool origin_inside = _is_in_collapse_area(get_selection_origin_line(in_caret), get_selection_origin_column(in_caret), in_area);
	if (caret_inside && origin_inside) {
		// The whole selection was inside, so nothing stays selected.
		deselect(in_caret);
		_place_caret(in_caret, in_area.destination);
		_ignore_caret_while_editing(in_caret);
		return true;
	}
	if (caret_inside) {
		_place_caret(in_caret, in_area.destination);
		return true;
	}
	if (origin_inside) {
		set_selection_origin_line(in_area.destination.x, true, -1, in_caret);
		set_selection_origin_column(in_area.destination.y, in_caret);
		return true;
	}
	return false;
}

bool TextEdit::_is_in_collapse_area(int in_line, int in_column, const CollapseArea &in_area) const {
	return _is_line_col_in_range(in_line, in_column, in_area.start.x, in_area.start.y, in_area.end.x, in_area.end.y, in_area.inclusive);
}

bool TextEdit::_is_caret_at(int in_caret, const Vector2i &in_position) const {
	const bool caret_there = get_caret_line(in_caret) == in_position.x && get_caret_column(in_caret) == in_position.y;
	const bool origin_there = get_selection_origin_line(in_caret) == in_position.x && get_selection_origin_column(in_caret) == in_position.y;
	return caret_there || origin_there;
}

void TextEdit::_place_caret(int in_caret, const Vector2i &in_position) {
	set_caret_line(in_position.x, false, true, -1, in_caret);
	set_caret_column(in_position.y, false, in_caret);
}

void TextEdit::_ignore_caret_while_editing(int in_caret) {
	if (is_in_mulitcaret_edit() && get_caret_count() > 1) {
		multicaret_edit_ignore_carets.insert(in_caret);
	}
}

/* Merging carets that touch or overlap. */

void TextEdit::merge_overlapping_carets() {
	if (is_in_mulitcaret_edit()) {
		// The merge runs when the multicaret edit ends.
		multicaret_edit_merge_queued = true;
		return;
	}

	multicaret_edit_merge_queued = false;
	multicaret_edit_ignore_carets.clear();

	if (get_caret_count() == 1) {
		return;
	}

	// Only carets that are next to each other in reading order can overlap.
	Vector<int> reading_order = get_sorted_carets(true);
	int position = 0;
	while (position + 1 < reading_order.size()) {
		const int first = reading_order[position];
		const int second = reading_order[position + 1];
		if (!_carets_overlap(first, second)) {
			position++;
			continue;
		}

		// The newest caret is kept because a click and drag may still be moving it.
		const int survivor = MAX(first, second);
		const int absorbed = MIN(first, second);
		_absorb_caret(survivor, absorbed);

		// Carets after the removed one moved down by one place. The same position is checked again,
		// because the survivor may also touch the caret after it.
		reading_order.erase(absorbed);
		for (int i = 0; i < reading_order.size(); i++) {
			if (reading_order[i] > absorbed) {
				reading_order.write[i] -= 1;
			}
		}
	}
}

Vector2i TextEdit::_get_selection_start(int in_caret) const {
	return Vector2i(get_selection_from_line(in_caret), get_selection_from_column(in_caret));
}

Vector2i TextEdit::_get_selection_end(int in_caret) const {
	return Vector2i(get_selection_to_line(in_caret), get_selection_to_column(in_caret));
}

bool TextEdit::_carets_overlap(int in_first, int in_second) const {
	const Vector2i first_end = _get_selection_end(in_first);
	const Vector2i second_start = _get_selection_start(in_second);
	if (has_selection(in_first) && has_selection(in_second)) {
		// Two selections must share some text.
		return second_start < first_end;
	}
	// A caret without a selection also merges when it only touches the other one.
	return second_start <= first_end;
}

void TextEdit::_absorb_caret(int in_survivor, int in_absorbed) {
	if (_get_selection_start(in_survivor) != _get_selection_start(in_absorbed) || _get_selection_end(in_survivor) != _get_selection_end(in_absorbed)) {
		_join_selections(in_survivor, in_absorbed);
	}
	if (in_survivor == 0) {
		adjust_viewport_to_caret(in_survivor);
	}
	remove_caret(in_absorbed);
}

// Selects everything that either caret selects, in the direction of the caret that keeps it.
void TextEdit::_join_selections(int in_survivor, int in_absorbed) {
	const Vector2i survivor_start = _get_selection_start(in_survivor);
	const Vector2i absorbed_start = _get_selection_start(in_absorbed);
	const Vector2i survivor_end = _get_selection_end(in_survivor);
	const Vector2i absorbed_end = _get_selection_end(in_absorbed);
	const Vector2i from = absorbed_start < survivor_start ? absorbed_start : survivor_start;
	const Vector2i to = survivor_end < absorbed_end ? absorbed_end : survivor_end;

	int direction_source = in_survivor;
	if (has_selection(in_survivor) && has_selection(in_absorbed)) {
		direction_source = in_absorbed == get_caret_count() - 1 ? in_absorbed : in_survivor;
	} else if (has_selection(in_absorbed)) {
		direction_source = in_absorbed;
	}

	if (is_caret_after_selection_origin(direction_source)) {
		select(from.x, from.y, to.x, to.y, in_survivor);
	} else {
		select(to.x, to.y, from.x, from.y, in_survivor);
	}
}

/* Carets in document order. */

namespace {

struct SelectionStart {
	int line;
	int column;
	int caret;
};

struct SelectionStartOrder {
	bool operator()(const SelectionStart &in_first, const SelectionStart &in_second) const {
		if (in_first.line != in_second.line) {
			return in_first.line < in_second.line;
		}
		return in_first.column < in_second.column;
	}
};

} //namespace

Vector<int> TextEdit::get_sorted_carets(bool in_include_ignored_carets) const {
	LocalVector<SelectionStart> starts;
	starts.reserve(get_caret_count());
	for (int i = 0; i < get_caret_count(); i++) {
		if (in_include_ignored_carets || !multicaret_edit_ignore_caret(i)) {
			starts.push_back({ get_selection_from_line(i), get_selection_from_column(i), i });
		}
	}
	// The sort is not stable, so carets that start at the same place can come out in either order.
	starts.sort_custom<SelectionStartOrder>();

	Vector<int> sorted;
	for (const SelectionStart &start : starts) {
		sorted.push_back(start.caret);
	}
	return sorted;
}

String TextEdit::_get_selection_text(int in_caret) const {
	return _base_get_text(get_selection_from_line(in_caret), get_selection_from_column(in_caret), get_selection_to_line(in_caret), get_selection_to_column(in_caret));
}

String TextEdit::get_selected_text(int in_caret) {
	RETURN_VALUE_IF(in_caret >= (int)carets.size() || in_caret < -1, "");

	if (in_caret >= 0) {
		return has_selection(in_caret) ? _get_selection_text(in_caret) : String();
	}

	// The selections of all carets are joined in document order, one to a line.
	StringBuilder joined;
	for (const int caret : get_sorted_carets()) {
		if (!has_selection(caret)) {
			continue;
		}
		if (joined.get_string_length() != 0) {
			joined += "\n";
		}
		joined += _get_selection_text(caret);
	}
	return joined.as_string();
}

// A caret on the edge between two words touches both of them.
Vector<String> TextEdit::_get_words_touching_caret(int in_caret) const {
	const int line = get_caret_line(in_caret);
	const int column = get_caret_column(in_caret);
	const PackedInt32Array breaks = TS->shaped_text_get_word_breaks(text.get_line_data(line)->get_rid());

	Vector<String> words;
	for (int i = 0; i < breaks.size(); i += 2) {
		if (breaks[i] <= column && column <= breaks[i + 1]) {
			words.push_back(text[line].substr(breaks[i], breaks[i + 1] - breaks[i]));
		}
	}
	return words;
}

String TextEdit::get_word_under_caret(int in_caret) const {
	RETURN_VALUE_IF(in_caret >= (int)carets.size() || in_caret < -1, "");

	const bool all_carets = in_caret == -1;
	StringBuilder joined;
	for (int caret = 0; caret < (int)carets.size(); caret++) {
		if (!all_carets && caret != in_caret) {
			continue;
		}
		// Every word is followed by a line break, except after the last caret.
		const bool break_after_word = all_carets && caret != (int)carets.size() - 1;
		for (const String &word : _get_words_touching_caret(caret)) {
			joined += word;
			if (break_after_word) {
				joined += "\n";
			}
		}
	}
	return joined.as_string();
}

Vector<Point2i> TextEdit::get_line_ranges_from_carets(bool in_only_selections, bool in_merge_adjacent) const {
	// Each range runs from its first line (x) to its last line (y).
	Vector<Point2i> ranges;
	for (const int caret : get_sorted_carets()) {
		const bool selected = has_selection(caret);
		if (in_only_selections && !selected) {
			continue;
		}

		const int first_line = get_selection_from_line(caret);
		int last_line = get_selection_to_line(caret);
		// A selection that ends at the start of a line does not take that line.
		if (selected && get_selection_to_column(caret) == 0) {
			last_line--;
		}

		const bool continues_last_range = !ranges.is_empty() && (first_line == ranges[ranges.size() - 1].y || (in_merge_adjacent && first_line - 1 == ranges[ranges.size() - 1].y));
		if (continues_last_range) {
			ranges.write[ranges.size() - 1].y = last_line;
		} else {
			ranges.push_back(Point2i(first_line, last_line));
		}
	}
	return ranges;
}
