/**************************************************************************/
/*  text_edit_draw.cpp                                                    */

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/string/char_utils.h"
#include "scene/resources/text_line.h"
#include "scene/ui/text_edit.h"
#include "systems/rendering/rendering_system.h"
#include "systems/rendering/rendering_system_enums.h"

namespace {

char32_t closing_bracket_of(char32_t in_char) {
	switch (in_char) {
		case '[':
			return ']';
		case '{':
			return '}';
		case '(':
			return ')';
		default:
			return 0;
	}
}

char32_t opening_bracket_of(char32_t in_char) {
	switch (in_char) {
		case ']':
			return '[';
		case '}':
			return '{';
		case ')':
			return '(';
		default:
			return 0;
	}
}

bool is_quote(char32_t in_char) {
	return in_char == '"' || in_char == '\'';
}

// A character is escaped when an odd number of backslashes comes right before it.
bool is_escaped_by_backslash(const String &in_text, int in_index) {
	int backslashes = 0;
	while (in_index - 1 - backslashes >= 0 && in_text[in_index - 1 - backslashes] == '\\') {
		backslashes++;
	}
	return backslashes % 2 == 1;
}

// Returns the index of the quote that closes the string opened at `in_quote_index`.
// An unterminated string ends at the length of the text.
int skip_string_forward(const String &in_text, int in_quote_index) {
	const char32_t quote = in_text[in_quote_index];
	const int length = in_text.length();
	int index = in_quote_index + 1;
	while (index < length && in_text[index] != quote) {
		index += in_text[index] == '\\' ? 2 : 1;
	}
	return MIN(index, length);
}

// Returns the index of the quote that opens the string closed at `in_quote_index`, or -1.
int skip_string_backward(const String &in_text, int in_quote_index) {
	const char32_t quote = in_text[in_quote_index];
	for (int index = in_quote_index - 1; index >= 0; index--) {
		if (in_text[index] == quote && !is_escaped_by_backslash(in_text, index)) {
			return index;
		}
	}
	return -1;
}

} // namespace

struct TextEdit::DrawFrame {
	Size2 size;
	bool rtl = false;
	Ref<StyleBox> style;

	// Horizontal limits of the text area in pixels.
	int left_margin = 0;
	int text_begin_x = 0;
	int text_end_x = 0;

	// Vertical limits of the text area in pixels.
	int top_limit_y = 0;
	int bottom_limit_y = 0;
	int row_height = 0;

	// The line before the first drawn one, and how many rows the loops may draw.
	int first_line = 0;
	int row_count = 0;

	int caret_width = 1;
	float space_width = 0.0;
	bool placeholder = false;

	// The selected text of the first caret, and whether other copies of it are marked.
	String marked_text;
	bool mark_occurrences = false;

	// The line and wrap index each caret sits on.
	LocalVector<Pair<int, int>> caret_rows;
	LocalVector<BraceMatchingData> brace_matches;

	bool caret_on_row(int in_caret, int in_line, int in_wrap_index) const {
		return caret_rows[in_caret].first == in_line && caret_rows[in_caret].second == in_wrap_index;
	}

	bool shows(const Rect2 &in_rect) const {
		return in_rect.position.x + in_rect.size.x > text_begin_x && in_rect.position.x <= text_end_x;
	}

	Rect2 trimmed(Rect2 in_rect) const {
		if (in_rect.position.x < text_begin_x) {
			in_rect.size.x -= (text_begin_x - in_rect.position.x);
			in_rect.position.x = text_begin_x;
		}
		if (in_rect.position.x + in_rect.size.x > text_end_x) {
			in_rect.size.x = text_end_x - in_rect.position.x;
		}
		// A text area narrower than its gutters has no room, and a negative width would draw mirrored.
		in_rect.size.x = MAX(in_rect.size.x, 0.0f);
		return in_rect;
	}
};

struct TextEdit::MinimapView {
	int visible_lines = 0;
	int line_height = 0;
	int tab_size = 0;
	int line_before_first = 0;
	int row_count = 0;
	int viewport_y = 0;
	int viewport_height = 0;
};

struct TextEdit::MinimapRow {
	int line = 0;
	int wrap_index = 0;
	bool has_highlighting = false;

	// The color the row starts with, and the color of the last run drawn.
	Color color;
	Color background;
	int last_wrap_column = 0;
	String text;
	int y = 0;
	int indent_px = 0;
};

struct TextEdit::MinimapRun {
	int characters = 0;
	bool whitespace = false;
	bool tab = false;
	Color color;
};

/* Brace matching. */

Point2i TextEdit::_find_closing_bracket(int in_line, int in_column) const {
	const char32_t open = text[in_line][in_column];
	const char32_t close = closing_bracket_of(open);
	int depth = 1;
	for (int line = in_line; line < text.size(); line++) {
		const String &row = text[line];
		const int first_column = line == in_line ? in_column + 1 : 0;
		for (int column = first_column; column < row.length(); column++) {
			const char32_t current = row[column];
			if (is_quote(current)) {
				column = skip_string_forward(row, column);
				continue;
			}
			depth += current == open ? 1 : 0;
			depth -= current == close ? 1 : 0;
			if (depth == 0) {
				return Point2i(line, column);
			}
		}
	}
	return Point2i(-1, -1);
}

Point2i TextEdit::_find_opening_bracket(int in_line, int in_column) const {
	const char32_t close = text[in_line][in_column];
	const char32_t open = opening_bracket_of(close);
	int depth = 1;
	for (int line = in_line; line >= 0; line--) {
		const String &row = text[line];
		const int last_column = line == in_line ? in_column - 1 : row.length() - 1;
		for (int column = last_column; column >= 0; column--) {
			const char32_t current = row[column];
			if (is_quote(current)) {
				column = skip_string_backward(row, column);
				continue;
			}
			depth += current == close ? 1 : 0;
			depth -= current == open ? 1 : 0;
			if (depth == 0) {
				return Point2i(line, column);
			}
		}
	}
	return Point2i(-1, -1);
}

TextEdit::BraceMatchingData TextEdit::_find_brace_match_at(int in_line, int in_column) const {
	BraceMatchingData match;
	const String &row = text[in_line];

	if (in_column < row.length() && closing_bracket_of(row[in_column]) != 0) {
		const Point2i found = _find_closing_bracket(in_line, in_column);
		match.open_match_line = found.x;
		match.open_match_column = found.y;
		match.open_matching = found.x != -1;
		match.open_mismatch = found.x == -1;
	}
	if (in_column > 0 && opening_bracket_of(row[in_column - 1]) != 0) {
		const Point2i found = _find_opening_bracket(in_line, in_column - 1);
		match.close_match_line = found.x;
		match.close_match_column = found.y;
		match.close_matching = found.x != -1;
		match.close_mismatch = found.x == -1;
	}
	return match;
}

LocalVector<TextEdit::BraceMatchingData> TextEdit::_find_brace_matches() const {
	LocalVector<BraceMatchingData> matches;
	if (!highlight_matching_braces_enabled) {
		return matches;
	}
	matches.resize(get_caret_count());
	for (int caret = 0; caret < get_caret_count(); caret++) {
		matches[caret] = _find_brace_match_at(get_caret_line(caret), get_caret_column(caret));
	}
	return matches;
}

/* Frame set up. */

void TextEdit::_update_draw_caret() {
	const bool owns_focus = has_focus() || (menu && menu->has_focus());
	if (!owns_focus || !window_has_focus) {
		draw_caret = false;
	}
	if (!editable) {
		draw_caret = is_drawing_caret_when_editable_disabled();
	}
}

void TextEdit::_reset_text_item() {
	RenderingSystem *rendering = RS::get_singleton();
	rendering->canvas_item_clear(text_ci);
	rendering->canvas_item_set_custom_rect(text_ci, !is_visibility_clip_disabled(), Rect2(Point2(0, 0), get_size()));
	rendering->canvas_item_set_clip(text_ci, true);
	rendering->canvas_item_set_visibility_layer(text_ci, get_visibility_layer());
	rendering->canvas_item_set_default_texture_filter(text_ci, RenderingSystemEnums::CanvasItemTextureFilter(get_texture_filter_in_tree()));
}

void TextEdit::_prepare_draw() {
	if (first_draw) {
		// The size may not be final yet, so an earlier attempt to show the caret can have failed.
		adjust_viewport_to_caret();
		first_draw = false;
	}

	_get_current_stylebox()->draw(get_canvas_item(), Rect2(Point2(), get_size()));

	// In the editor, point the highlighter back at this editor if another one has taken it over.
	if (Engine::get_singleton()->is_editor_hint() && syntax_highlighter.is_valid() && syntax_highlighter->get_text_edit() != this) {
		syntax_highlighter->set_text_edit(this);
	}

	_update_draw_caret();
	_update_scrollbars();
	_reset_text_item();

	if (has_focus(Engine::get_singleton()->is_editor_hint() || GET_PROJECT_SETTING_CACHED(int, "gui/common/show_focus_state_on_pointer_event") != 1)) {
		theme_cache.style_focus->draw(get_canvas_item(), Rect2(Point2(), get_size()));
	}

	for (Caret &caret : carets) {
		caret.visible = false;
	}
}

TextEdit::DrawFrame TextEdit::_make_draw_frame() {
	DrawFrame frame;
	frame.size = get_size();
	frame.rtl = is_layout_rtl();
	frame.style = _get_current_stylebox();

	frame.left_margin = Math::ceil(frame.style->get_margin(SIDE_LEFT));
	frame.text_begin_x = frame.left_margin + gutters_width + gutter_padding;
	frame.text_end_x = frame.size.width - Math::floor(frame.style->get_margin(SIDE_RIGHT));
	if (draw_minimap) {
		frame.text_end_x -= minimap_width;
	}
	frame.top_limit_y = frame.style->get_margin(SIDE_TOP);
	frame.bottom_limit_y = frame.size.height - frame.style->get_margin(SIDE_BOTTOM);

	frame.placeholder = _using_placeholder();
	frame.row_height = frame.placeholder ? placeholder_line_height + theme_cache.line_spacing : get_line_height();
	frame.first_line = get_first_visible_line() - 1;
	frame.row_count = get_visible_line_count() + 2;
	frame.row_count += frame.placeholder ? placeholder_wrapped_rows.size() - 1 : get_line_wrap_count(frame.first_line + 1);

	// The caret stays visible at theme scales below 1.0 when it is one pixel wide.
	frame.caret_width = theme_cache.caret_width * MAX(1, theme_cache.base_scale);
	frame.space_width = theme_cache.font->get_char_size(' ', theme_cache.font_size).width;

	frame.marked_text = get_selected_text(0);
	frame.mark_occurrences = !frame.marked_text.strip_edges().is_empty();

	frame.caret_rows.resize(carets.size());
	for (int caret = 0; caret < (int)carets.size(); caret++) {
		frame.caret_rows[caret] = Pair<int, int>(get_caret_line(caret), get_caret_wrap_index(caret));
	}
	frame.brace_matches = _find_brace_matches();
	return frame;
}

void TextEdit::_draw_text_edit() {
	_prepare_draw();
	const DrawFrame frame = _make_draw_frame();

	if (draw_minimap) {
		_draw_minimap(frame);
	}
	_draw_guidelines();
	_draw_text_rows(frame);
	_draw_selection_handles();

	if (has_focus()) {
		_update_ime_window_position();
	}
}

void TextEdit::_draw_selection_handles() {
	if (!show_selection_handle || !selection_handle_enabled) {
		return;
	}
	for (int caret = 0; caret < get_caret_count(); caret++) {
		if (!has_selection(caret)) {
			continue;
		}
		const Vector<Point2i> handles = _get_selection_handles_pos(caret);
		if (handles[0].x != -1) {
			_draw_selection_handle(handles[0]);
		}
		if (handles[1].x != -1) {
			_draw_selection_handle(handles[1]);
		}
	}
}

/* Shared helpers. */

int TextEdit::_skip_hidden_lines(int in_line) const {
	while (in_line >= 0 && in_line < text.size() && _is_line_hidden(in_line)) {
		in_line++;
	}
	return in_line;
}

const Pair<int64_t, Color> *TextEdit::_find_syntax_entry(int in_line, int64_t in_column) const {
	const LocalVector<Pair<int64_t, Color>> *entries = syntax_highlighting_cache.getptr(in_line);
	if (entries == nullptr) {
		return nullptr;
	}
	// Entries are sorted by column. The last one at or before the column sets its color.
	const Pair<int64_t, Color> *found = nullptr;
	for (const Pair<int64_t, Color> &entry : *entries) {
		if (in_column < entry.first) {
			break;
		}
		found = &entry;
	}
	return found;
}

void TextEdit::_fill_rect(const Rect2 &in_rect, const Color &in_color) const {
	RS::get_singleton()->canvas_item_add_rect(text_ci, in_rect, in_color);
}

/* Minimap. */

TextEdit::MinimapView TextEdit::_make_minimap_view(const DrawFrame &in_frame) const {
	MinimapView view;
	view.visible_lines = get_minimap_visible_lines();
	view.line_height = (minimap_char_size.y + minimap_line_spacing);
	view.tab_size = text.get_tab_size();

	// The thumb shows the part of the text that the main view displays.
	const bool fits_in_view = v_scroll->get_max() <= view.visible_lines;
	view.viewport_height = (in_frame.row_count - 1) * view.line_height;
	const int free_height = _get_control_height() - view.viewport_height;
	const double scroll_range = fits_in_view ? (view.visible_lines - in_frame.row_count) : (v_scroll->get_max() - in_frame.row_count);
	view.viewport_y = std::round(get_scroll_pos_for_line(in_frame.first_line + 1) * free_height) / scroll_range;

	// The minimap scrolls with the thumb, so it starts some lines above the first visible one.
	const int lines_before = std::round(view.viewport_y / view.line_height);
	int line_before_first = fits_in_view ? -1 : in_frame.first_line;
	if (line_before_first >= 0) {
		line_before_first -= get_next_visible_line_index_offset_from(in_frame.first_line, 0, -lines_before).x;
		line_before_first -= (line_before_first > 0 && smooth_scroll_enabled ? 1 : 0);
	}
	view.line_before_first = line_before_first;
	view.row_count = view.visible_lines + get_line_wrap_count(line_before_first + 1);
	return view;
}

Rect2 TextEdit::_get_minimap_band(const DrawFrame &in_frame, int in_y, int in_height) const {
	const float x = in_frame.rtl ? in_frame.size.width - (in_frame.text_end_x + 2) - minimap_width : in_frame.text_end_x + 2;
	return Rect2(x, in_y, minimap_width, in_height);
}

Color TextEdit::_get_minimap_viewport_color() const {
	Color color = theme_cache.caret_color;
	if (dragging_minimap) {
		color.a = 0.25;
	} else if (hovering_minimap) {
		color.a = 0.175;
	} else {
		color.a = 0.1;
	}
	return color;
}

Color TextEdit::_get_minimap_color_at(const MinimapRow &in_row, int in_index) const {
	if (!in_row.has_highlighting) {
		return in_row.color;
	}
	const Pair<int64_t, Color> *entry = _find_syntax_entry(in_row.line, in_row.last_wrap_column + in_index);
	if (entry == nullptr) {
		return in_row.color;
	}
	Color color = entry->second;
	if (!editable) {
		color.a = theme_cache.font_readonly_color.a;
	}
	color.a *= 0.6;
	return color;
}

float TextEdit::_get_minimap_wrap_indent(int in_line, int &out_first_indent_row) const {
	out_first_indent_row = 0;
	if (!text.is_indent_wrapped_lines()) {
		return 0.0;
	}
	const float indent = _get_wrapped_indent_level(in_line, out_first_indent_row);
	return MIN(indent, (minimap_width / minimap_char_size.x) * 0.6);
}

TextEdit::MinimapRun TextEdit::_scan_minimap_run(const DrawFrame &in_frame, const MinimapRow &in_row, int in_start, int in_x) const {
	MinimapRun run;
	run.color = _get_minimap_color_at(in_row, in_start);
	const int length = in_row.text.length();
	for (; in_start + run.characters < length; run.characters++) {
		const int index = in_start + run.characters;
		if (_get_minimap_color_at(in_row, index) != run.color) {
			break;
		}
		run.whitespace = is_whitespace(in_row.text[index]);
		if (run.whitespace) {
			run.tab = in_row.text[index] == '\t';
			break;
		}
		if (in_x + minimap_char_size.x * run.characters >= in_frame.text_end_x + minimap_width) {
			break;
		}
	}
	return run;
}

void TextEdit::_draw_minimap_runs(const DrawFrame &in_frame, const MinimapView &in_view, MinimapRow &io_row) {
	int tab_alignment = 0;
	int x = in_frame.text_end_x + 2 + io_row.indent_px;
	for (int start = 0; start < io_row.text.length(); start++) {
		const MinimapRun run = _scan_minimap_run(in_frame, io_row, start, x);
		io_row.color = run.color;
		if (!run.whitespace && run.characters == 0) {
			break;
		}
		if (run.characters > 0) {
			const float width = minimap_char_size.x * run.characters;
			const float left = in_frame.rtl ? in_frame.size.width - x - width : x;
			_fill_rect(Rect2(Point2(left, io_row.y), Point2(width, minimap_char_size.y)), run.color);
		}

		start += run.characters - 1;
		x += minimap_char_size.x * run.characters;
		tab_alignment += run.characters;
		if (run.whitespace) {
			if (run.tab) {
				tab_alignment %= in_view.tab_size;
				x += minimap_char_size.x * (in_view.tab_size - tab_alignment);
				tab_alignment = 0;
			} else {
				x += minimap_char_size.x;
				tab_alignment += 1;
			}
			start += 1;
		}
		if (x >= in_frame.text_end_x + minimap_width) {
			break;
		}
	}
}

void TextEdit::_draw_minimap_row_background(const DrawFrame &in_frame, const MinimapRow &in_row) const {
	const Rect2 band = _get_minimap_band(in_frame, in_row.y, 2);
	if (highlight_current_line && in_frame.caret_rows.has(Pair<int, int>(in_row.line, in_row.wrap_index))) {
		_fill_rect(band, theme_cache.current_line_color);
	} else if (in_row.background.a > 0) {
		_fill_rect(band, in_row.background);
	}
}

void TextEdit::_draw_minimap_line(const DrawFrame &in_frame, const MinimapView &in_view, int in_line, int &io_row) {
	MinimapRow row;
	row.line = in_line;
	row.has_highlighting = _update_line_syntax_highlighting(in_line);
	row.color = editable ? theme_cache.font_color : theme_cache.font_readonly_color;

	// Any background that is not fully transparent black is drawn fully opaque.
	row.background = text.get_line_background_color(in_line);
	row.background.a = 1.0 * (row.background != Color(0, 0, 0, 0));

	const Vector<String> wrapped_rows = get_line_wrapped_text(in_line);
	int first_indent_row = 0;
	const float wrap_indent = _get_minimap_wrap_indent(in_line, first_indent_row);

	const int wrap_count = get_line_wrap_count(in_line);
	for (int wrap_index = 0; wrap_index <= wrap_count; wrap_index++) {
		if (wrap_index != 0) {
			io_row++;
			if (io_row >= in_view.row_count) {
				break;
			}
			row.last_wrap_column += wrapped_rows[wrap_index - 1].length();
		}
		row.wrap_index = wrap_index;
		row.text = wrapped_rows[wrap_index];
		row.y = in_view.line_height * io_row;
		row.indent_px = wrap_index > first_indent_row ? wrap_indent : 0.0;
		if (row.indent_px >= wrap_at_column) {
			row.indent_px = 0;
		}
		row.indent_px = minimap_char_size.x * row.indent_px;

		_draw_minimap_row_background(in_frame, row);
		_draw_minimap_runs(in_frame, in_view, row);
	}
}

void TextEdit::_draw_minimap(const DrawFrame &in_frame) {
	const MinimapView view = _make_minimap_view(in_frame);

	// The minimap starts below the top margin, as `get_minimap_line_at_pos` expects.
	RS::get_singleton()->canvas_item_add_set_transform(text_ci, Transform2D(0, Point2(0, in_frame.style->get_margin(SIDE_TOP))));
	_fill_rect(_get_minimap_band(in_frame, view.viewport_y, view.viewport_height), _get_minimap_viewport_color());

	int line = view.line_before_first;
	for (int row = 0; row < view.row_count; row++) {
		line = _skip_hidden_lines(line + 1);
		if (line < 0 || line >= text.size()) {
			break;
		}
		_draw_minimap_line(in_frame, view, line, row);
	}
	RS::get_singleton()->canvas_item_add_set_transform(text_ci, Transform2D());
}

namespace {

bool has_grapheme_flag(const Glyph &in_glyph, int in_flag) {
	return (in_glyph.flags & in_flag) == in_flag;
}

// The icon keeps its aspect ratio and sits in the middle of the cell, which is padded by a sixth on each side.
Rect2 fit_icon_in_cell(Rect2 in_cell, int in_icon_width, int in_icon_height) {
	const int horizontal_padding = in_cell.size.x / 6;
	const int vertical_padding = in_cell.size.y / 6;
	in_cell.position += Point2(horizontal_padding, vertical_padding);
	in_cell.size -= Point2(horizontal_padding, vertical_padding) * 2;

	const float icon_ratio = (float)in_icon_width / (float)in_icon_height;
	const float cell_ratio = in_cell.size.x / in_cell.size.y;
	if (cell_ratio > icon_ratio) {
		const float width = Math::floor(in_cell.size.y * icon_ratio);
		in_cell.position.x += (in_cell.size.x - width) / 2;
		in_cell.size.x = width;
	} else {
		const float height = Math::floor(in_cell.size.x / icon_ratio);
		in_cell.position.y += (in_cell.size.y - height) / 2;
		in_cell.size.y = height;
	}
	return in_cell;
}

// A zigzag under the rectangle that starts in its middle and swings between its bottom and top
// every half a character. The last point lands exactly on the right edge of the rectangle.
// Points outside `[in_min_x, in_max_x]` are left out.
PackedVector2Array make_squiggle(const Rect2 &in_area, float in_char_width, float in_min_x, float in_max_x) {
	PackedVector2Array points;
	if (in_char_width <= 0) {
		// The zigzag would never advance.
		return points;
	}
	const float top_y = in_area.position.y;
	const float center_y = in_area.position.y + (in_area.size.y / 2.0);
	const float bottom_y = in_area.position.y + in_area.size.y;
	const float end_x = in_area.position.x + in_area.size.x;

	float x = in_area.position.x;
	bool on_top = false;
	if (x >= in_min_x && x <= in_max_x) {
		points.append(Vector2(x, center_y));
		x += in_char_width * 0.25;
	}
	while (x < end_x) {
		if (x >= in_min_x && x <= in_max_x) {
			points.append(Vector2(x, on_top ? top_y : bottom_y));
		}
		x += in_char_width * 0.5;
		on_top = !on_top;
	}
	if (x >= in_min_x && x <= in_max_x && !points.is_empty()) {
		const Vector2 previous = points.get(points.size() - 1);
		const float ratio = (end_x - previous.x) / (x - previous.x);
		points.append(Vector2(end_x, Math::lerp(previous.y, real_t(on_top ? top_y : bottom_y), real_t(ratio))));
	}
	return points;
}

// A small bar beside a caret that shows which way the text continues.
Rect2 make_direction_marker(const Rect2 &in_caret, float in_y, TextSystem::Direction in_direction, int in_caret_width) {
	const float shift = in_direction == TextSystem::DIRECTION_LTR ? 0.5 : -3;
	return Rect2(in_caret.position.x + shift * in_caret_width, in_y, 3 * in_caret_width, in_caret_width);
}

} // namespace

// The part of a selection that lies on one line, as columns of that line.
struct TextEdit::SelectionSpan {
	int caret = 0;
	int from = 0;
	int to = 0;
};

// A glyph about to be drawn. The color can change on the way, for example for a bracket mismatch.
struct TextEdit::GlyphDraw {
	const Glyph &glyph;
	float x = 0.0;
	Color color;
};

// Everything the rows of one text line share.
struct TextEdit::LineDraw {
	int line = 0;
	int wrap_count = 0;
	bool has_highlighting = false;

	// The color of the last syntax entry used. Glyphs come in visual order, which in mixed
	// direction text is not column order, so a glyph before the first entry keeps this color.
	Color color;

	Ref<TextParagraph> paragraph;
	Vector<String> rows;
	int first_indent_row = 0;
	float indent_offset = 0.0;
	LineDrawingCache cache;
};

// Everything the drawing steps need to know about one wrapped row of a line.
struct TextEdit::RowDraw {
	int wrap_index = 0;
	String text;
	bool clipped = false;

	// The top of the row, and the baseline the glyphs sit on.
	int top_y = 0;
	int baseline_y = 0;
	int char_margin = 0;

	RID rid;
	Vector2i range;
	float text_height = 0.0;
	float ascent = 0.0;
	float descent = 0.0;

	const Glyph *glyphs = nullptr;
	int glyph_count = 0;

	// How far the glyphs drawn so far reach into the row, and the range of columns that were visible.
	float pen_x = 0.0;
	int first_visible_char = 0;
	int last_visible_char = 0;

	LocalVector<Dictionary> objects;
	LocalVector<SelectionSpan> selections;
	// One bracket underline to draw on a row. A mismatch also recolors the glyph.
	struct BraceMark {
		int column = 0;
		bool mismatch = false;
	};
	LocalVector<BraceMark> brace_marks;

	// Whether a glyph that starts `in_pen_x` pixels into the row lies completely inside the text area.
	bool fits_glyph(const DrawFrame &in_frame, float in_pen_x, float in_advance) const {
		return (in_pen_x + char_margin) >= in_frame.text_begin_x && (in_pen_x + in_advance + char_margin) <= in_frame.text_end_x;
	}

	// The offset from the baseline that centers an icon of the given height on the row.
	int icon_offset_y(int in_icon_height) const {
		return (text_height - in_icon_height) / 2 - ascent;
	}
};

/* Rows. */

bool TextEdit::_has_text_outline() const {
	return theme_cache.outline_size > 0 && theme_cache.outline_color.a > 0;
}

void TextEdit::_draw_text_rows(const DrawFrame &in_frame) {
	line_drawing_cache.clear();

	int line = in_frame.first_line;
	for (int row = 0; row < in_frame.row_count; row++) {
		line = _skip_hidden_lines(line + 1);
		if (line < 0 || line >= text.size()) {
			continue;
		}

		LineDraw line_draw = _make_line_draw(in_frame, line);
		_draw_line_rows(in_frame, line_draw, row);
		if (!in_frame.placeholder) {
			line_drawing_cache[line] = line_draw.cache;
		}
	}
}

TextEdit::LineDraw TextEdit::_make_line_draw(const DrawFrame &in_frame, int in_line) {
	LineDraw draw;
	draw.line = in_line;
	draw.has_highlighting = _update_line_syntax_highlighting(in_line);

	if (in_frame.placeholder) {
		draw.color = theme_cache.font_placeholder_color;
		draw.paragraph = placeholder_data_buf;
		draw.rows = placeholder_wrapped_rows;
		draw.wrap_count = placeholder_wrapped_rows.size() - 1;
	} else {
		draw.color = editable ? theme_cache.font_color : theme_cache.font_readonly_color;
		draw.paragraph = text.get_line_data(in_line);
		draw.rows = get_line_wrapped_text(in_line);
		draw.wrap_count = get_line_wrap_count(in_line);
	}

	if (text.is_indent_wrapped_lines()) {
		_get_wrapped_indent_level(in_line, draw.first_indent_row);
		draw.indent_offset = MIN(text.get_indent_offset(in_line, in_frame.rtl), wrap_at_column * 0.6);
	}
	return draw;
}

int TextEdit::_get_row_top_y(const DrawFrame &in_frame, int in_row) const {
	int y = in_frame.style->get_margin(SIDE_TOP);
	y += in_row * in_frame.row_height;

	// The first row can be scrolled up by whole rows of a wrapped line, and by a fraction while scrolling smoothly.
	y -= first_visible_line_wrap_ofs * in_frame.row_height;
	y -= (int)Math::round(_get_v_scroll_offset() * in_frame.row_height);
	return y;
}

void TextEdit::_draw_line_rows(const DrawFrame &in_frame, LineDraw &io_line, int &io_row) {
	for (int wrap_index = 0; wrap_index <= io_line.wrap_count; wrap_index++) {
		if (wrap_index != 0) {
			io_row++;
			if (io_row >= in_frame.row_count) {
				break;
			}
		}

		const int top_y = _get_row_top_y(in_frame, io_row);
		if (top_y > in_frame.bottom_limit_y) {
			// This row and every row after it lie below the text area.
			io_row = in_frame.row_count;
			break;
		}

		RowDraw row = _make_row_draw(in_frame, io_line, wrap_index, top_y);
		_draw_row(in_frame, io_line, row);
	}
}

TextEdit::RowDraw TextEdit::_make_row_draw(const DrawFrame &in_frame, const LineDraw &in_line, int in_wrap_index, int in_top_y) const {
	RowDraw row;
	row.wrap_index = in_wrap_index;
	row.text = in_line.rows[in_wrap_index];
	row.top_y = in_top_y;

	// A row above the text area is not drawn, but its colors still have to be tracked for the rows below.
	row.clipped = in_top_y + in_frame.row_height < in_frame.top_limit_y;

	row.rid = in_line.paragraph->get_line_rid(in_wrap_index);
	row.range = TS->shaped_text_get_range(row.rid);
	row.text_height = TS->shaped_text_get_size(row.rid).y;
	row.ascent = in_line.paragraph->get_line_ascent(in_wrap_index);
	row.descent = in_line.paragraph->get_line_descent(in_wrap_index);
	row.glyphs = TS->shaped_text_get_glyphs(row.rid);
	row.glyph_count = TS->shaped_text_get_glyph_count(row.rid);
	row.first_visible_char = row.range.y;
	row.last_visible_char = row.range.x;

	const float wrap_indent = in_wrap_index > in_line.first_indent_row ? in_line.indent_offset : 0.0;
	row.char_margin = in_frame.text_begin_x - first_visible_col;
	if (in_frame.rtl) {
		row.char_margin = in_frame.size.width - row.char_margin - TS->shaped_text_get_size(row.rid).x - wrap_indent;
	} else {
		row.char_margin += wrap_indent;
	}

	// Rows are laid out in their full height. The text is centered in it, and the baseline is below the ascent.
	row.baseline_y = in_top_y;
	row.baseline_y += (in_frame.row_height - row.text_height) / 2;
	row.baseline_y += row.ascent;

	if (inline_object_drawer.is_valid()) {
		for (const Variant &object : in_line.paragraph->get_line_objects(in_wrap_index)) {
			row.objects.push_back(object);
		}
	}
	for (int caret = 0; caret < get_caret_count(); caret++) {
		if (_selection_covers_line(caret, in_line.line)) {
			row.selections.push_back(_get_selection_span(caret, in_line.line, row.range));
		}
	}
	_collect_brace_marks(in_frame, in_line.line, row);
	return row;
}

void TextEdit::_draw_row(const DrawFrame &in_frame, LineDraw &io_line, RowDraw &io_row) {
	_draw_row_backgrounds(in_frame, io_line.line, io_row);
	if (io_row.wrap_index == 0) {
		// Gutters and the line position belong to the first row of a line.
		io_line.cache.y_offset = io_row.top_y;
		_draw_row_gutters(in_frame, io_line.line, io_row);
	}
	_draw_row_selections(in_frame, io_line, io_row);
	_draw_row_word_highlights(in_frame, io_row);
	_draw_row_glyphs(in_frame, io_line, io_row);
	_draw_row_underlines(in_frame, io_line.line, io_row);

	io_line.cache.first_visible_chars.push_back(io_row.first_visible_char);
	io_line.cache.last_visible_chars.push_back(io_row.last_visible_char);

	_draw_folded_line_marker(in_frame, io_line, io_row);
	_draw_row_carets(in_frame, io_line, io_row);
}

/* Backgrounds and gutters. */

void TextEdit::_draw_row_backgrounds(const DrawFrame &in_frame, int in_line, const RowDraw &in_row) const {
	const Color line_background = text.get_line_background_color(in_line);
	if (line_background.a > 0.0) {
		const float left = in_frame.rtl ? in_frame.size.width - in_frame.text_end_x : in_frame.text_begin_x;
		_fill_rect(Rect2(left, in_row.top_y, in_frame.text_end_x - in_frame.text_begin_x, in_frame.row_height), line_background);
	}

	if (highlight_current_line && in_frame.caret_rows.has(Pair<int, int>(in_line, in_row.wrap_index))) {
		const float left = in_frame.rtl ? in_frame.size.width - in_frame.text_end_x : 0;
		_fill_rect(Rect2(left, in_row.top_y, in_frame.text_end_x, in_frame.row_height), theme_cache.current_line_color);
	}
}

void TextEdit::_draw_row_gutters(const DrawFrame &in_frame, int in_line, const RowDraw &in_row) const {
	int gutter_x = in_frame.left_margin;
	for (int index = 0; index < (int)gutters.size(); index++) {
		const GutterInfo &gutter = gutters[index];
		if (!gutter.draw || gutter.width <= 0) {
			continue;
		}

		const Rect2i cell = Rect2i(Point2i(gutter_x, in_row.top_y), Size2i(gutter.width, in_frame.row_height));
		switch (gutter.type) {
			case GUTTER_TYPE_STRING:
				_draw_gutter_text(in_line, index, cell);
				break;
			case GUTTER_TYPE_ICON:
				_draw_gutter_icon(in_frame, in_line, index, cell);
				break;
			case GUTTER_TYPE_CUSTOM:
				_draw_gutter_custom(in_frame, in_line, index, cell);
				break;
		}
		gutter_x += gutter.width;
	}
}

void TextEdit::_draw_gutter_text(int in_line, int in_gutter, const Rect2i &in_cell) const {
	const String &gutter_text = get_line_gutter_text(in_line, in_gutter);
	if (gutter_text.is_empty()) {
		return;
	}

	Ref<TextLine> text_line;
	text_line.instantiate();
	text_line->add_string(gutter_text, theme_cache.font, theme_cache.font_size, _get_locale());

	const int y = in_cell.position.y + (in_cell.size.y - text_line->get_size().y) / 2;
	const Point2 origin = Point2(in_cell.position.x, y);
	if (_has_text_outline()) {
		text_line->draw_outline(text_ci, origin, theme_cache.outline_size, theme_cache.outline_color);
	}
	text_line->draw(text_ci, origin, get_line_gutter_item_color(in_line, in_gutter));
}

void TextEdit::_draw_gutter_icon(const DrawFrame &in_frame, int in_line, int in_gutter, const Rect2i &in_cell) const {
	const Ref<Texture2D> icon = get_line_gutter_icon(in_line, in_gutter);
	if (icon.is_null()) {
		return;
	}

	Rect2 rect = fit_icon_in_cell(Rect2(in_cell), icon->get_width(), icon->get_height());
	if (in_frame.rtl) {
		rect.position.x = in_frame.size.width - rect.position.x - rect.size.x;
	}
	icon->draw_rect(text_ci, rect, false, get_line_gutter_item_color(in_line, in_gutter));
}

void TextEdit::_draw_gutter_custom(const DrawFrame &in_frame, int in_line, int in_gutter, const Rect2i &in_cell) const {
	const Callable &callback = gutters[in_gutter].custom_draw_callback;
	if (!callback.is_valid()) {
		return;
	}

	Rect2i cell = in_cell;
	if (in_frame.rtl) {
		cell.position.x = in_frame.size.width - cell.position.x - cell.size.x;
	}
	callback.call(in_line, in_gutter, Rect2(cell));
}

/* Selections and highlighted words. */

bool TextEdit::_selection_covers_line(int in_caret, int in_line) const {
	return has_selection(in_caret) && in_line >= get_selection_from_line(in_caret) && in_line <= get_selection_to_line(in_caret);
}

TextEdit::SelectionSpan TextEdit::_get_selection_span(int in_caret, int in_line, const Vector2i &in_row_range) const {
	// A selection that goes past this line covers all of its text on the line.
	SelectionSpan span;
	span.caret = in_caret;
	span.from = in_line > get_selection_from_line(in_caret) ? in_row_range.x : get_selection_from_column(in_caret);
	span.to = in_line < get_selection_to_line(in_caret) ? in_row_range.y : get_selection_to_column(in_caret);
	return span;
}

Vector<Vector2> TextEdit::_get_selection_pieces(const DrawFrame &in_frame, const LineDraw &in_line, const RowDraw &in_row, const SelectionSpan &in_span) const {
	Vector<Vector2> pieces = TS->shaped_text_get_selection(in_row.rid, in_span.from, in_span.to);

	// The line break of a selection that goes on to the next line is shown as one extra space.
	const bool at_line_end = in_row.wrap_index == in_line.wrap_count && in_line.line < get_selection_to_line(in_span.caret);
	if (at_line_end && in_frame.rtl) {
		pieces.push_back(Vector2(-in_frame.space_width, 0));
	} else if (at_line_end) {
		const float line_end = TS->shaped_text_get_size(in_row.rid).width;
		pieces.push_back(Vector2(line_end, line_end + in_frame.space_width));
	}

	for (const Dictionary &object : in_row.objects) {
		const int column = object["column"];
		if (column >= in_span.from && column < in_span.to) {
			const Rect2 object_rect = TS->shaped_text_get_object_rect(in_row.rid, object);
			pieces.push_back(Vector2(object_rect.position.x, object_rect.position.x + object_rect.size.x));
		}
	}
	return pieces;
}

void TextEdit::_draw_row_selections(const DrawFrame &in_frame, const LineDraw &in_line, const RowDraw &in_row) const {
	if (in_row.clipped) {
		return;
	}
	for (const SelectionSpan &span : in_row.selections) {
		const Vector<Vector2> pieces = _get_selection_pieces(in_frame, in_line, in_row, span);
		for (const Vector2 &piece : pieces) {
			const float left = Math::ceil(piece.x);
			const Rect2 rect = Rect2(left + in_row.char_margin, in_row.top_y, Math::ceil(piece.y) - left, in_frame.row_height);
			if (in_frame.shows(rect)) {
				_fill_rect(in_frame.trimmed(rect), theme_cache.selection_color);
			}
		}
	}
}

Vector<Rect2> TextEdit::_find_word_rects(const DrawFrame &in_frame, const RowDraw &in_row, const String &in_word, uint32_t in_flags) const {
	Vector<Rect2> rects;
	const int length = in_word.length();
	for (int column = _get_column_pos_of_word(in_word, in_row.text, in_flags, 0); column != -1; column = _get_column_pos_of_word(in_word, in_row.text, in_flags, column + length)) {
		const int start = column + in_row.range.x;
		const Vector<Vector2> pieces = TS->shaped_text_get_selection(in_row.rid, start, start + length);
		for (const Vector2 &piece : pieces) {
			const Rect2 rect = Rect2(piece.x + in_row.char_margin, in_row.top_y, piece.y - piece.x, in_frame.row_height);
			if (in_frame.shows(rect)) {
				rects.push_back(in_frame.trimmed(rect));
			}
		}
	}
	return rects;
}

void TextEdit::_draw_row_word_highlights(const DrawFrame &in_frame, const RowDraw &in_row) const {
	if (in_row.clipped) {
		return;
	}

	if (!search_text.is_empty()) {
		for (const Rect2 &rect : _find_word_rects(in_frame, in_row, search_text, search_flags)) {
			_fill_rect(rect, theme_cache.search_result_color);
			_draw_rect_unfilled(text_ci, rect, theme_cache.search_result_border_color);
		}
	}

	if (highlight_all_occurrences && in_frame.mark_occurrences) {
		for (const Rect2 &rect : _find_word_rects(in_frame, in_row, in_frame.marked_text, SEARCH_MATCH_CASE | SEARCH_WHOLE_WORDS)) {
			_fill_rect(rect, theme_cache.word_highlighted_color);
		}
	}
	_draw_symbol_lookup_underline(in_frame, in_row);
}

void TextEdit::_draw_symbol_lookup_underline(const DrawFrame &in_frame, const RowDraw &in_row) const {
	if (lookup_symbol_word.is_empty()) {
		return;
	}
	const char32_t first = lookup_symbol_word[0];
	if (!is_unicode_identifier_start(first) && first != '.') {
		return;
	}

	const Color color = editable ? theme_cache.font_color : theme_cache.font_readonly_color;
	const float underline_y = std::ceil(TS->shaped_text_get_ascent(in_row.rid)) + std::ceil(theme_cache.font->get_underline_position(theme_cache.font_size));
	const float thickness = MAX(1, theme_cache.font->get_underline_thickness(theme_cache.font_size));
	for (Rect2 rect : _find_word_rects(in_frame, in_row, lookup_symbol_word, SEARCH_MATCH_CASE | SEARCH_WHOLE_WORDS)) {
		rect.position.y = in_row.top_y + (theme_cache.line_spacing / 2);
		rect.position.y += underline_y;
		rect.size.y = thickness;
		_fill_rect(rect, color);
	}
}

/* Glyphs. */

void TextEdit::_collect_brace_marks(const DrawFrame &in_frame, int in_line, RowDraw &io_row) const {
	for (int caret = 0; caret < (int)in_frame.brace_matches.size(); caret++) {
		const BraceMatchingData &match = in_frame.brace_matches[caret];
		const int caret_column = get_caret_column(caret);
		const bool caret_on_row = in_frame.caret_on_row(caret, in_line, io_row.wrap_index);

		// The bracket next to the caret is marked, and so is the bracket it pairs with.
		if (match.open_match_line == in_line) {
			io_row.brace_marks.push_back({ match.open_match_column, false });
		}
		if (caret_on_row && (match.open_matching || match.open_mismatch)) {
			io_row.brace_marks.push_back({ caret_column, match.open_mismatch });
		}
		if (match.close_match_line == in_line) {
			io_row.brace_marks.push_back({ match.close_match_column, false });
		}
		if (caret_on_row && (match.close_matching || match.close_mismatch)) {
			io_row.brace_marks.push_back({ caret_column - 1, match.close_mismatch });
		}
	}
}

void TextEdit::_draw_row_glyphs(const DrawFrame &in_frame, LineDraw &io_line, RowDraw &io_row) {
	if (_has_text_outline()) {
		_draw_glyph_outlines(in_frame, io_row);
	}
	_draw_inline_objects(in_frame, io_row);

	io_row.pen_x = 0;
	for (int index = 0; index < io_row.glyph_count; index++) {
		const Glyph &glyph = io_row.glyphs[index];
		_update_syntax_color(io_line, glyph);

		GlyphDraw glyph_draw = { glyph, io_row.pen_x + io_row.char_margin, _get_glyph_color(io_line, io_row, glyph) };
		if (glyph_draw.x >= in_frame.text_begin_x) {
			_draw_brace_underlines(io_row, glyph_draw);
			_draw_whitespace_mark(io_row, glyph_draw);
		}
		_draw_glyph_repeats(in_frame, io_row, glyph_draw);

		if (io_row.pen_x + io_row.char_margin >= in_frame.text_end_x) {
			break;
		}
	}
}

void TextEdit::_draw_glyph_outlines(const DrawFrame &in_frame, const RowDraw &in_row) const {
	float pen_x = 0;
	for (int index = 0; index < in_row.glyph_count; index++) {
		const Glyph &glyph = in_row.glyphs[index];
		for (int repeat = 0; repeat < glyph.repeat; repeat++) {
			if (in_row.fits_glyph(in_frame, pen_x, glyph.advance) && glyph.font_rid.is_valid()) {
				const Vector2 origin = Vector2(in_row.char_margin + pen_x + glyph.x_off, in_row.baseline_y + glyph.y_off);
				TS->font_draw_glyph_outline(glyph.font_rid, text_ci, glyph.font_size, theme_cache.outline_size, origin, glyph.index, theme_cache.outline_color);
			}
			pen_x += glyph.advance;
		}
		if (pen_x + in_row.char_margin >= in_frame.text_end_x) {
			break;
		}
	}
}

void TextEdit::_draw_inline_objects(const DrawFrame &in_frame, const RowDraw &in_row) const {
	if (in_row.clipped) {
		return;
	}
	for (const Dictionary &object : in_row.objects) {
		Rect2 rect = TS->shaped_text_get_object_rect(in_row.rid, object);
		rect.position += Vector2(in_row.char_margin, in_row.baseline_y);
		if (rect.position.x >= in_frame.text_begin_x && rect.position.x + rect.size.x <= in_frame.text_end_x) {
			inline_object_drawer.call(object, rect);
		}
	}
}

void TextEdit::_update_syntax_color(LineDraw &io_line, const Glyph &in_glyph) const {
	if (!io_line.has_highlighting) {
		return;
	}
	const Pair<int64_t, Color> *entry = _find_syntax_entry(io_line.line, in_glyph.start);
	if (entry == nullptr) {
		return;
	}
	io_line.color = entry->second;
	if (!editable && io_line.color.a > theme_cache.font_readonly_color.a) {
		io_line.color.a = theme_cache.font_readonly_color.a;
	}
}

Color TextEdit::_get_glyph_color(const LineDraw &in_line, const RowDraw &in_row, const Glyph &in_glyph) const {
	if (use_selected_font_color) {
		for (const SelectionSpan &span : in_row.selections) {
			if (in_glyph.start >= span.from && in_glyph.end <= span.to) {
				return theme_cache.font_selected_color;
			}
		}
	}
	return in_line.color;
}

void TextEdit::_draw_brace_underlines(const RowDraw &in_row, GlyphDraw &io_glyph) const {
	for (const RowDraw::BraceMark &mark : in_row.brace_marks) {
		if (mark.column != io_glyph.glyph.start) {
			continue;
		}
		if (mark.mismatch) {
			// The glyph itself takes the mismatch color too.
			io_glyph.color = _get_brace_mismatch_color();
		}
		const float y = in_row.baseline_y + theme_cache.font->get_underline_position(theme_cache.font_size);
		const float thickness = MAX(theme_cache.font->get_underline_thickness(theme_cache.font_size) * theme_cache.base_scale, 1);
		_fill_rect(Rect2(io_glyph.x, y, io_glyph.glyph.advance * io_glyph.glyph.repeat, thickness), io_glyph.color);
	}
}

void TextEdit::_draw_whitespace_mark(const RowDraw &in_row, const GlyphDraw &in_glyph) const {
	const Glyph &glyph = in_glyph.glyph;
	if (draw_tabs && has_grapheme_flag(glyph, TextSystem::GRAPHEME_IS_TAB)) {
		const int y_offset = in_row.icon_offset_y(theme_cache.tab_icon->get_height());
		theme_cache.tab_icon->draw(text_ci, Point2(in_glyph.x, in_row.baseline_y + y_offset), in_glyph.color);
	} else if (draw_spaces && has_grapheme_flag(glyph, TextSystem::GRAPHEME_IS_SPACE) && !has_grapheme_flag(glyph, TextSystem::GRAPHEME_IS_VIRTUAL)) {
		const int y_offset = in_row.icon_offset_y(theme_cache.space_icon->get_height());
		const int x_offset = (glyph.advance * glyph.repeat - theme_cache.space_icon->get_width()) / 2;
		theme_cache.space_icon->draw(text_ci, Point2(in_glyph.x + x_offset, in_row.baseline_y + y_offset), in_glyph.color);
	}
}

void TextEdit::_draw_glyph_repeats(const DrawFrame &in_frame, RowDraw &io_row, const GlyphDraw &in_glyph) {
	const Glyph &glyph = in_glyph.glyph;
	bool drawn = false;
	for (int repeat = 0; repeat < glyph.repeat; repeat++) {
		if (!io_row.clipped && io_row.fits_glyph(in_frame, io_row.pen_x, glyph.advance)) {
			drawn = _draw_glyph_at(io_row, in_glyph) || drawn;
		}
		io_row.pen_x += glyph.advance;
	}
	if (drawn) {
		io_row.first_visible_char = MIN(io_row.first_visible_char, glyph.start);
		io_row.last_visible_char = MAX(io_row.last_visible_char, glyph.end);
	}
}

bool TextEdit::_draw_glyph_at(const RowDraw &in_row, const GlyphDraw &in_glyph) const {
	const Glyph &glyph = in_glyph.glyph;
	const Vector2 origin = Vector2(in_row.char_margin + in_row.pen_x + glyph.x_off, in_row.baseline_y + glyph.y_off);
	if (glyph.font_rid.is_valid()) {
		TS->font_draw_glyph(glyph.font_rid, text_ci, glyph.font_size, origin, glyph.index, in_glyph.color);
		return true;
	}
	if (has_grapheme_flag(glyph, TextSystem::GRAPHEME_IS_VIRTUAL) || has_grapheme_flag(glyph, TextSystem::GRAPHEME_IS_EMBEDDED_OBJECT)) {
		return false;
	}
	// A character the font lacks is shown as a box with its code point in hexadecimal.
	TS->draw_hex_code_box(text_ci, glyph.font_size, origin, glyph.index, in_glyph.color);
	return true;
}

/* Underlines and fold markers. */

Rect2 TextEdit::_get_underline_area(int in_line, const RowDraw &in_row, const Underline &in_underline) const {
	const int start_column = in_line != in_underline.start_line ? 0 : in_underline.start_column;
	const int end_column = in_line != in_underline.end_line ? in_row.last_visible_char : in_underline.end_column;
	const Vector<Vector2> pieces = TS->shaped_text_get_selection(in_row.rid, start_column, end_column);

	Rect2 area;
	for (int index = 0; index < pieces.size(); index++) {
		const Vector2 &piece = pieces[index];
		const Rect2 rect = Rect2(
				piece.x + in_row.char_margin,
				in_row.baseline_y + theme_cache.font->get_underline_position(theme_cache.font_size),
				piece.y - piece.x,
				theme_cache.font_size * 0.1);
		area = index == 0 ? rect : area.merge(rect);
	}

	// The squiggle moves up when it would reach below the bottom of the row.
	const float row_bottom_y = in_row.baseline_y + in_row.descent + theme_cache.line_spacing / 2.0f;
	area.position.y -= MAX(area.get_end().y - row_bottom_y, 0.0f);
	return area;
}

void TextEdit::_draw_row_underlines(const DrawFrame &in_frame, int in_line, const RowDraw &in_row) const {
	for (const Underline &underline : underlines) {
		if (!underline.contains_line(in_line)) {
			continue;
		}
		const Rect2 area = _get_underline_area(in_line, in_row, underline);
		const PackedVector2Array points = make_squiggle(area, in_frame.space_width, in_frame.text_begin_x, in_frame.text_end_x);
		if (points.size() < 2) {
			continue;
		}

		PackedColorArray colors;
		colors.append(underline.color);
		RS::get_singleton()->canvas_item_add_polyline(text_ci, points, colors, MAX(theme_cache.font->get_underline_thickness(theme_cache.font_size), 1), true);
	}
}

void TextEdit::_draw_folded_line_marker(const DrawFrame &in_frame, const LineDraw &in_line, const RowDraw &in_row) const {
	const bool last_row = in_row.wrap_index == in_line.wrap_count;
	if (!last_row || in_line.line >= text.size() - 1 || !_is_line_hidden(in_line.line + 1)) {
		return;
	}
	const Ref<Texture2D> icon = _get_folded_eol_icon();
	if (icon.is_null()) {
		// A plain TextEdit has no folded icon, so a hidden line below it draws no marker.
		return;
	}

	const int x = in_row.pen_x + in_row.char_margin + (icon->get_width() / 2);
	if (x < in_frame.text_begin_x || x >= in_frame.text_end_x) {
		return;
	}
	Color color = _get_code_folding_color();
	color.a = 1;
	icon->draw(text_ci, Point2(x, in_row.baseline_y + in_row.icon_offset_y(icon->get_height())), color);
}

/* Carets. */

void TextEdit::_draw_row_carets(const DrawFrame &in_frame, const LineDraw &in_line, const RowDraw &in_row) {
	if (in_row.clipped) {
		return;
	}
	for (int caret = 0; caret < (int)carets.size(); caret++) {
		if (!in_frame.caret_on_row(caret, in_line.line, in_row.wrap_index)) {
			continue;
		}
		carets[caret].draw_pos.y = in_row.baseline_y + in_row.descent;

		// A selection inside the composed text of an input method takes the place of the caret.
		if (ime_text.is_empty() || ime_selection.y == 0) {
			_draw_text_caret(in_frame, in_row, caret);
		}
		if (!ime_text.is_empty()) {
			_draw_ime_marks(in_frame, in_row, caret);
		}
	}
}

CaretInfo TextEdit::_get_caret_info(const DrawFrame &in_frame, const RowDraw &in_row, int in_caret) const {
	if (!in_row.text.is_empty() || !ime_text.is_empty()) {
		const int column = ime_text.is_empty() ? get_caret_column(in_caret) : get_caret_column(in_caret) + ime_selection.x;
		return TS->shaped_text_get_carets(in_row.rid, column);
	}

	// An empty row has no glyphs to take a caret from, so one is placed at its start.
	// Both caret drawers set the width themselves, so only the height and position matter here.
	CaretInfo info;
	const int height = theme_cache.font->get_height(theme_cache.font_size);
	const Size2 size = Size2(in_frame.caret_width, height);
	if (in_frame.rtl) {
		info.l_dir = TextSystem::DIRECTION_RTL;
		info.l_caret = Rect2(Vector2(TS->shaped_text_get_size(in_row.rid).x, -height / 2), size);
	} else {
		info.l_dir = TextSystem::DIRECTION_LTR;
		info.l_caret = Rect2(Vector2(in_row.pen_x, -height / 2), size);
	}
	return info;
}

void TextEdit::_draw_text_caret(const DrawFrame &in_frame, const RowDraw &in_row, int in_caret) {
	const CaretInfo info = _get_caret_info(in_frame, in_row, in_caret);

	// The leading caret is the one that follows the input direction. A position with only a trailing caret uses that one.
	const bool follows_input = info.l_caret != Rect2() && (info.l_dir == TextSystem::DIRECTION_AUTO || info.l_dir == (TextSystem::Direction)input_direction);
	const Rect2 &anchor = (follows_input || info.t_caret == Rect2()) ? info.l_caret : info.t_caret;
	carets[in_caret].draw_pos.x = in_row.char_margin + anchor.position.x;

	const float x = carets[in_caret].draw_pos.x;
	if (x < in_frame.text_begin_x || x > in_frame.text_end_x) {
		return;
	}
	carets[in_caret].visible = true;
	if (!draw_caret && !drag_caret_force_displayed) {
		return;
	}

	if (caret_type == CaretType::CARET_TYPE_BLOCK || overtype_mode) {
		_draw_block_caret(in_frame, in_row, info);
	} else {
		_draw_line_caret(in_frame, in_row, info);
	}
}

void TextEdit::_draw_block_caret_rect(const Rect2 &in_rect) const {
	// An overtype caret is a solid bar. A block caret is an outline so the character under it stays readable.
	if (overtype_mode) {
		_fill_rect(in_rect, theme_cache.caret_color);
	} else {
		_draw_rect_unfilled(text_ci, in_rect, theme_cache.caret_color);
	}
}

void TextEdit::_draw_block_caret(const DrawFrame &in_frame, const RowDraw &in_row, CaretInfo in_info) const {
	if (in_info.t_caret == Rect2()) {
		_draw_end_of_line_caret(in_frame, in_row, in_info.l_caret, in_info.l_dir);
		return;
	}

	const int width = in_frame.caret_width;
	const Vector2 offset = Vector2(in_row.char_margin, in_row.baseline_y);
	Rect2 trailing = in_info.t_caret;
	if (overtype_mode) {
		trailing.position.y = TS->shaped_text_get_descent(in_row.rid);
		trailing.size.y = width;
	} else {
		trailing.position.y = -TS->shaped_text_get_ascent(in_row.rid);
		trailing.size.y = theme_cache.font->get_height(theme_cache.font_size);
	}
	trailing.position += offset;
	_draw_block_caret_rect(trailing);

	if (in_info.l_caret == Rect2() || in_info.l_dir == in_info.t_dir) {
		return;
	}
	// The text changes direction here, so the leading part is drawn as a thin bar with a direction marker.
	Rect2 leading = in_info.l_caret;
	leading.position += offset;
	leading.size.x = width;
	_fill_rect(leading, theme_cache.caret_color);
	_fill_rect(make_direction_marker(leading, leading.position.y + leading.size.y - width, in_info.l_dir, width), theme_cache.caret_color);
}

void TextEdit::_draw_end_of_line_caret(const DrawFrame &in_frame, const RowDraw &in_row, Rect2 in_caret, TextSystem::Direction in_direction) const {
	const int width = in_frame.caret_width;
	if (in_row.glyph_count > 0) {
		// Fit the caret to the real height of the row.
		if (overtype_mode) {
			in_caret.position.y = TS->shaped_text_get_descent(in_row.rid);
			in_caret.size.y = width;
		} else {
			in_caret.position.y = -TS->shaped_text_get_ascent(in_row.rid);
			in_caret.size.y = theme_cache.font->get_height(theme_cache.font_size);
		}
	} else if (overtype_mode) {
		in_caret.position.y += in_caret.size.y;
		in_caret.size.y = width;
	}

	// After the last character the caret is as wide as an "m". Before it, it is a short stub.
	if (Math::ceil(in_caret.position.x) >= TS->shaped_text_get_size(in_row.rid).x) {
		in_caret.size.x = theme_cache.font->get_char_size('m', theme_cache.font_size).x;
	} else {
		in_caret.size.x = 3 * width;
	}
	in_caret.position += Vector2(in_row.char_margin, in_row.baseline_y);
	if (in_direction == TextSystem::DIRECTION_RTL) {
		in_caret.position.x -= in_caret.size.x;
	}
	_draw_block_caret_rect(in_caret);
}

void TextEdit::_draw_line_caret(const DrawFrame &in_frame, const RowDraw &in_row, CaretInfo in_info) const {
	const int width = in_frame.caret_width;
	const Vector2 offset = Vector2(in_row.char_margin, in_row.baseline_y);
	const Color &color = theme_cache.caret_color;
	Rect2 &leading = in_info.l_caret;
	Rect2 &trailing = in_info.t_caret;

	if (leading != Rect2() && in_info.l_dir == TextSystem::DIRECTION_AUTO) {
		// A caret inside a grapheme has no direction. A bar over its top marks it.
		Rect2 marker = Rect2(leading.position.x - 2.5 * width, leading.position.y, 6 * width, width);
		marker.position += offset;
		_fill_rect(marker, color);
	} else if (leading != Rect2() && trailing != Rect2() && in_info.l_dir != in_info.t_dir) {
		// The text changes direction here, so each part of the split caret gets a direction marker.
		Rect2 leading_marker = make_direction_marker(leading, leading.position.y + leading.size.y - width, in_info.l_dir, width);
		leading_marker.position += offset;
		_fill_rect(leading_marker, color);

		Rect2 trailing_marker = make_direction_marker(trailing, trailing.position.y, in_info.t_dir, width);
		trailing_marker.position += offset;
		_fill_rect(trailing_marker, color);
	}

	leading.position += offset;
	leading.size.x = width;
	_fill_rect(leading, color);

	// The trailing part is drawn even when its rectangle is empty.
	trailing.position += offset;
	trailing.size.x = width;
	_fill_rect(trailing, color);
}

Vector<Rect2> TextEdit::_get_ime_rects(const DrawFrame &in_frame, const RowDraw &in_row, int in_from, int in_to) const {
	Vector<Rect2> rects;
	const Vector<Vector2> pieces = TS->shaped_text_get_selection(in_row.rid, in_from, in_to);
	for (const Vector2 &piece : pieces) {
		const Rect2 rect = Rect2(piece.x + in_row.char_margin, in_row.baseline_y, piece.y - piece.x, in_row.text_height);
		if (in_frame.shows(rect)) {
			rects.push_back(in_frame.trimmed(rect));
		}
	}
	return rects;
}

void TextEdit::_draw_ime_bars(const Vector<Rect2> &in_rects, int in_caret, float in_thickness) {
	for (Rect2 rect : in_rects) {
		rect.size.y = in_thickness;
		_fill_rect(rect, theme_cache.caret_color);
		// The input method window follows the last bar.
		carets[in_caret].draw_pos.x = rect.position.x;
	}
}

void TextEdit::_draw_ime_marks(const DrawFrame &in_frame, const RowDraw &in_row, int in_caret) {
	const int caret_column = get_caret_column(in_caret);

	// The composed text is underlined with a thin bar.
	_draw_ime_bars(_get_ime_rects(in_frame, in_row, caret_column, caret_column + ime_text.length()), in_caret, in_frame.caret_width);

	// The part of it that is being converted gets a thicker bar of its own.
	if (ime_selection.y > 0) {
		const float from = caret_column + ime_selection.x;
		_draw_ime_bars(_get_ime_rects(in_frame, in_row, (int)from, (int)(from + ime_selection.y)), in_caret, in_frame.caret_width * 3);
	}
}
