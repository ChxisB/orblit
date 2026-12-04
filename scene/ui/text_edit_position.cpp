/**************************************************************************/
/*  text_edit_position.cpp                                                */

#include "scene/ui/text_edit.h"

/* Finding the text at a position of the editor. */

// Converts a vertical position into rows from the first visible line, counting the scroll offset.
float TextEdit::_get_scrolled_rows(float in_y, float in_row_height) const {
	float rows = in_y - _get_current_stylebox()->get_margin(SIDE_TOP);
	rows /= in_row_height;
	rows += _get_v_scroll_offset();
	return rows;
}

// Returns the line and wrap index that lie a number of rows after a line, or before it when the rows are negative.
Point2i TextEdit::_get_row_at_offset(int in_from_line, float in_rows) const {
	if (get_line_wrapping_mode() == LineWrappingMode::LINE_WRAPPING_NONE && !_is_hiding_enabled()) {
		const int line = in_from_line + Math::floor(in_rows);
		return Point2i(line, 0);
	}

	// A line can take several rows and a hidden line takes none, so the rows have to be counted.
	const Point2i counted = get_next_visible_line_index_offset_from(in_from_line, first_visible_line_wrap_ofs, in_rows + (1 * SIGN(in_rows)));
	const int distance = counted.x - 1;
	return Point2i(in_rows < 0 ? in_from_line - distance : in_from_line + distance, counted.y);
}

Point2i TextEdit::get_line_column_at_pos(const Point2i &in_pos_arg, bool in_clamp_line, bool in_clamp_column) const {
	const float rows = _get_scrolled_rows(in_pos_arg.y, get_line_height());
	const int first_line = get_first_visible_line();
	const Point2i row = _get_row_at_offset(first_line, rows);
	const int line = CLAMP(row.x, 0, text.size() - 1);

	// The position is below the last row of the text.
	if (rows > get_visible_line_count_in_range(first_line, line)) {
		return in_clamp_line ? Point2i(text[line].length(), line) : Point2i(-1, -1);
	}
	return _find_position_in_row(line, row.y, in_pos_arg.x, in_clamp_column);
}

// Returns the column of a horizontal position within one row of a line, as (column, line).
Point2i TextEdit::_find_position_in_row(int in_line, int in_wrap_index, int in_x, bool in_clamp_column) const {
	const Ref<StyleBox> style = _get_current_stylebox();
	int shaped_x = in_x - (Math::ceil(style->get_margin(SIDE_LEFT)) + gutters_width + gutter_padding);
	shaped_x += first_visible_col;

	const RID shaped_row = text.get_line_data(in_line)->get_line_rid(in_wrap_index);
	const bool rtl = is_layout_rtl();
	const float wrap_indent = _get_wrap_indent_offset(in_line, in_wrap_index, rtl);
	if (rtl) {
		shaped_x = TS->shaped_text_get_size(shaped_row).x - shaped_x + wrap_indent;
	} else {
		shaped_x -= wrap_indent;
	}

	if (!in_clamp_column && (shaped_x < 0 || shaped_x > TS->shaped_text_get_size(shaped_row).x)) {
		return Point2i(-1, -1);
	}

	int column = TS->shaped_text_hit_test_position(shaped_row, shaped_x);
	if (column == -1) {
		return Point2i(-1, -1);
	}
	if (!caret_mid_grapheme_enabled) {
		column = TS->shaped_text_closest_character_pos(shaped_row, column);
	}
	return Point2i(column, in_line);
}

int TextEdit::get_minimap_line_at_pos(const Point2i &in_pos_arg) const {
	const float rows = _get_scrolled_rows(in_pos_arg.y, minimap_char_size.y + minimap_line_spacing);
	const Point2i row = _get_row_at_offset(_get_minimap_first_line(), rows);
	return CLAMP(row.x, 0, text.size() - 1);
}

// The minimap scrolls by itself so that the lines of the editor stay inside its viewport.
// This returns the first line that it shows.
int TextEdit::_get_minimap_first_line() const {
	const int minimap_visible_lines = get_minimap_visible_lines();
	if (v_scroll->get_max() <= minimap_visible_lines) {
		return 0; // Everything fits, so the minimap does not scroll.
	}
	const int line_above_first = get_first_visible_line() - 1;
	if (line_above_first <= 0) {
		return MAX(line_above_first, 0);
	}

	// The viewport takes the rows that are drawn, and the rest of the control height is the range it can move in.
	const int draw_amount = get_visible_line_count() + 2 + get_line_wrap_count(line_above_first + 1);
	const int row_height = (minimap_char_size.y + minimap_line_spacing);
	const int viewport_height = (draw_amount - 1) * row_height;
	const int free_height = _get_control_height() - viewport_height;
	const double scroll_range = v_scroll->get_max() - draw_amount;
	const int viewport_offset_y = std::round(get_scroll_pos_for_line(line_above_first + 1) * free_height) / scroll_range;
	const int rows_before_viewport = viewport_offset_y / row_height;

	int first_line = line_above_first - get_next_visible_line_index_offset_from(line_above_first, 0, -rows_before_viewport).x;
	first_line -= (first_line > 0 && smooth_scroll_enabled ? 1 : 0);
	return MAX(first_line, 0);
}
