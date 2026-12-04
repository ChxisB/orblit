/**************************************************************************/
/*  text_edit_lines.cpp                                                   */

#include "scene/ui/text_edit.h"

/* Counting lines and rows between two places of the text. */

// A hidden line takes no row, and a wrapped line takes one row for each of its parts.
int TextEdit::_get_row_count_of_line(int in_line) const {
	return _is_line_hidden(in_line) ? 0 : 1 + get_line_wrap_count(in_line);
}

int TextEdit::get_next_visible_line_offset_from(int in_line_from, int in_visible_amount) const {
	RETURN_VALUE_IF_BAD_INDEX(in_line_from, text.size(), Math::abs(in_visible_amount));

	const int wanted = Math::abs(in_visible_amount);
	if (!_is_hiding_enabled()) {
		return wanted;
	}

	// The walk goes down for a positive amount and up for a negative one.
	const int step = in_visible_amount >= 0 ? 1 : -1;
	int is_shown = 0;
	int walked = 0;
	for (int line = in_line_from; line >= 0 && line < text.size(); line += step) {
		walked++;
		if (!_is_line_hidden(line)) {
			is_shown++;
		}
		if (is_shown >= wanted) {
			break;
		}
	}
	return walked;
}

int TextEdit::get_last_unhidden_line() const {
	int line = text.size() - 1;
	while (_is_hiding_enabled() && line > 0 && _is_line_hidden(line)) {
		line--;
	}
	return line;
}

// x is the number of lines walked, and y is the wrap index of the row that the walk ends on.
Point2i TextEdit::get_next_visible_line_index_offset_from(int in_line_from, int in_wrap_index_from, int in_visible_amount) const {
	RETURN_VALUE_IF_BAD_INDEX(in_line_from, text.size(), Point2i(Math::abs(in_visible_amount), 0));

	if (!_is_hiding_enabled() && get_line_wrapping_mode() == LineWrappingMode::LINE_WRAPPING_NONE) {
		return Point2i(Math::abs(in_visible_amount), 0);
	}
	if (in_visible_amount == 0) {
		return Point2i(0, 0);
	}
	if (in_visible_amount > 0) {
		return _walk_rows_down(in_line_from, in_wrap_index_from, in_visible_amount);
	}
	return _walk_rows_up(in_line_from, in_wrap_index_from, -in_visible_amount);
}

Point2i TextEdit::_walk_rows_down(int in_line_from, int in_wrap_index_from, int in_rows) const {
	// The rows of the starting line that lie above the starting row do not count.
	int rows_seen = -in_wrap_index_from;
	int lines_walked = 0;
	int line = in_line_from;
	for (; line < text.size(); line++) {
		lines_walked++;
		rows_seen += _get_row_count_of_line(line);
		if (rows_seen >= in_rows) {
			break;
		}
	}
	int wrap_index = get_line_wrap_count(MIN(line, text.size() - 1)) - MAX(0, rows_seen - in_rows);

	// When the text ends on hidden lines, the walk could not reach the rows asked for. It ends on the last
	// row that exists instead. Line 0 is never hidden, so there is one.
	const int last_line = in_line_from + lines_walked - 1;
	if (_is_line_hidden(last_line)) {
		const Point2i last_row_back = get_next_visible_line_index_offset_from(last_line, 0, -1);
		lines_walked -= last_row_back.x - 1;
		wrap_index = last_row_back.y;
	}
	return Point2i(lines_walked, MAX(wrap_index, 0));
}

Point2i TextEdit::_walk_rows_up(int in_line_from, int in_wrap_index_from, int in_rows) const {
	// The rows of the starting line that lie below the starting row do not count.
	int rows_seen = -(get_line_wrap_count(in_line_from) - in_wrap_index_from);
	int lines_walked = 0;
	for (int line = in_line_from; line >= 0; line--) {
		lines_walked++;
		rows_seen += _get_row_count_of_line(line);
		if (rows_seen >= in_rows) {
			break;
		}
	}
	return Point2i(lines_walked, MAX(0, rows_seen - in_rows));
}

/* Where a place of the text is on screen. */

Rect2i TextEdit::get_rect_at_line_column(int in_line, int in_column) const {
	const Rect2i not_shown = Rect2i(-1, -1, 0, 0);
	RETURN_VALUE_IF_BAD_INDEX(in_line, text.size(), not_shown);
	RETURN_VALUE_IF(in_column < 0, not_shown);
	RETURN_VALUE_IF(in_column > text[in_line].length(), not_shown);

	if (_is_text_empty()) {
		return Rect2i();
	}

	// Only the lines in the viewing area are in the cache.
	if (!line_drawing_cache.has(in_line)) {
		return not_shown;
	}
	const LineDrawingCache &cache_entry = line_drawing_cache[in_line];

	const int wrap_index = get_line_wrap_index_at_column(in_line, in_column);
	if (wrap_index >= cache_entry.first_visible_chars.size()) {
		// The line wraps beyond the viewing area.
		return not_shown;
	}
	if (in_column < cache_entry.first_visible_chars[wrap_index] || in_column > cache_entry.last_visible_chars[wrap_index]) {
		// The character is outside of the viewing area.
		return not_shown;
	}

	const float wrap_indent = _get_wrap_indent_offset(in_line, wrap_index, is_layout_rtl());
	const RID row_rid = text.get_line_data(in_line)->get_line_rid(wrap_index);
	const Vector2 column_span = TS->shaped_text_get_grapheme_bounds(row_rid, in_column);

	// Each step is cut to whole pixels, as the position is.
	Point2i position;
	position.x = get_total_gutter_width() + get_line_start_margin() + wrap_indent - get_h_scroll();
	position.x += column_span.x;
	position.y = cache_entry.y_offset + get_line_height() * wrap_index;

	Point2i size;
	size.x = column_span.y - column_span.x;
	size.y = get_line_height();
	return Rect2i(position, size);
}

// A handle sits at the edge of the selection that the text flows towards. That is the left edge of the character at
// the start, and the right edge of the one before the end, except at the first column of a line.
Vector<Point2i> TextEdit::_get_selection_handles_pos(int in_caret) const {
	const auto handle_at = [&](int in_line, int in_column) {
		const Rect2i rect = get_rect_at_line_column(in_line, in_column);
		Point2i handle = rect.position;
		if (handle.x != -1 && !_is_first_column(in_line, in_column)) {
			handle.x += rect.size.x;
		}
		return handle;
	};

	Vector<Point2i> handles;
	handles.push_back(handle_at(get_selection_from_line(in_caret), get_selection_from_column(in_caret)));
	handles.push_back(handle_at(get_selection_to_line(in_caret), get_selection_to_column(in_caret)));
	return handles;
}
