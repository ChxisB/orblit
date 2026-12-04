/**************************************************************************/
/*  text_edit_scrolling.cpp                                               */

#include "scene/ui/text_edit.h"

/* Scrolling by a distance. */

void TextEdit::_stop_scrolling() {
	scrolling = false;
	minimap_clicked = false;
}

// A scroll against the direction of a smooth scroll in progress drops that scroll first.
void TextEdit::_stop_scrolling_if_reversed(real_t in_direction) {
	if (scrolling && smooth_scroll_enabled && SIGN(target_v_scroll - v_scroll->get_value()) != SIGN(in_direction)) {
		_stop_scrolling();
	}
}

// A smooth scroll that is still moving adds to its own target. Otherwise the target starts at the view.
void TextEdit::_scroll_up(real_t in_delta, bool in_animate) {
	_stop_scrolling_if_reversed(-in_delta);
	target_v_scroll = scrolling ? target_v_scroll - in_delta : get_v_scroll() - in_delta;
	if (smooth_scroll_enabled) {
		target_v_scroll = MAX(target_v_scroll, 0);
	}
	_move_to_scroll_target(in_animate);
}

void TextEdit::_scroll_down(real_t in_delta, bool in_animate) {
	_stop_scrolling_if_reversed(in_delta);
	target_v_scroll = scrolling ? target_v_scroll + in_delta : get_v_scroll() + in_delta;
	if (smooth_scroll_enabled) {
		target_v_scroll = MIN(target_v_scroll, v_scroll->get_max() - v_scroll->get_page());
	}
	_move_to_scroll_target(in_animate);
}

void TextEdit::_move_to_scroll_target(bool in_animate) {
	if (!smooth_scroll_enabled) {
		set_v_scroll(target_v_scroll);
		return;
	}
	// A short way is taken at once. A long one is walked a frame at a time.
	if (!in_animate || Math::abs(target_v_scroll - v_scroll->get_value()) < 1.0) {
		v_scroll->set_value(target_v_scroll);
		queue_accessibility_update();
	} else {
		scrolling = true;
		set_internal_frame_enabled(true);
	}
}

/* Scrolling by one line. */

void TextEdit::_scroll_lines_up() {
	_stop_scrolling();
	set_v_scroll(get_v_scroll() - 1);
	_pull_carets_up_into_view();
	merge_overlapping_carets();
	_selection_mode_update();
}

void TextEdit::_scroll_lines_down() {
	_stop_scrolling();
	set_v_scroll(get_v_scroll() + 1);
	_pull_carets_down_into_view();
	merge_overlapping_carets();
	_selection_mode_update();
}

// Carets without a selection follow the view: one that is left below the last full row moves up to it.
void TextEdit::_pull_carets_up_into_view() {
	const int last_line = get_last_full_visible_line();
	const int last_wrap = get_last_full_visible_line_wrap_index();
	for (int i = 0; i < (int)carets.size(); i++) {
		const bool below_view = get_caret_line(i) > last_line || (get_caret_line(i) == last_line && get_caret_wrap_index(i) > last_wrap);
		if (!has_selection(i) && below_view) {
			set_caret_line(last_line, false, false, last_wrap, i);
		}
	}
}

// A caret that is left above the first row moves down to it.
void TextEdit::_pull_carets_down_into_view() {
	const int first_line = get_first_visible_line();
	for (int i = 0; i < (int)carets.size(); i++) {
		const bool above_view = get_caret_line(i) < first_line || (get_caret_line(i) == first_line && get_caret_wrap_index(i) < first_visible_line_wrap_ofs);
		if (!has_selection(i) && above_view) {
			set_caret_line(first_line, false, false, first_visible_line_wrap_ofs, i);
		}
	}
}

/* Keeping the caret in view. */

void TextEdit::adjust_viewport_to_caret(int in_caret) {
	RETURN_IF_BAD_INDEX(in_caret, (int)carets.size());

	const int line = get_caret_line(in_caret);
	const int wrap = get_caret_wrap_index(in_caret);
	const int last_line = get_last_full_visible_line();
	const bool above_view = line < get_first_visible_line() || (line == get_first_visible_line() && wrap < first_visible_line_wrap_ofs);
	const bool below_view = line > last_line || (line == last_line && wrap > get_last_full_visible_line_wrap_index());

	if (above_view) {
		set_line_as_first_visible(line, wrap);
	} else if (below_view) {
		set_line_as_last_visible(line, wrap);
	}

	_adjust_viewport_to_caret_horizontally(in_caret, false);
}

// The width that is left for text after the frame, the gutters, the minimap and a visible scrollbar.
int TextEdit::_get_text_area_width() const {
	int width = get_size().width - _get_current_stylebox()->get_minimum_size().width - gutters_width - gutter_padding;
	if (draw_minimap) {
		width -= minimap_width;
	}
	if (v_scroll->is_visible_in_stage()) {
		width -= v_scroll->get_bound_minimum_size().width;
	}
	return width;
}

// The horizontal range that the caret takes on screen. The range is wide for a selection on one line and for
// the composition text of an input method.
TextEdit::CaretExtent TextEdit::_get_caret_extent(int in_caret, bool in_maximize_selection) const {
	const int line = get_caret_line(in_caret);
	const auto offset_of = [&](int in_column) {
		return _get_column_x_offset_for_line(in_column, line, in_column);
	};

	if (has_ime_text()) {
		const int composition_start = get_caret_column(in_caret) + ime_selection.x;
		const int composition_end = get_caret_column(in_caret) + (ime_selection.y > 0 ? ime_selection.x + ime_selection.y : ime_text.length());
		return { offset_of(composition_start), offset_of(composition_end), false };
	}
	if (in_maximize_selection && has_selection(in_caret) && get_selection_from_line(in_caret) == get_selection_to_line(in_caret)) {
		// The direction of the main caret decides, whichever caret is shown.
		return { offset_of(get_selection_from_column(in_caret)), offset_of(get_selection_to_column(in_caret)), is_caret_after_selection_origin() };
	}
	const int caret_offset = offset_of(get_caret_column(in_caret));
	return { caret_offset, caret_offset, true };
}

void TextEdit::_adjust_viewport_to_caret_horizontally(int in_caret, bool in_maximize_selection) {
	if (get_line_wrapping_mode() != LineWrappingMode::LINE_WRAPPING_NONE) {
		first_visible_col = 0;
		h_scroll->set_value(first_visible_col);
		return;
	}

	// A little room at the edge keeps the caret from touching it.
	const int visible_width = _get_text_area_width() - 20;
	if (visible_width <= 0) {
		// The control has no size yet.
		return;
	}

	CaretExtent extent = _get_caret_extent(in_caret, in_maximize_selection);
	if (extent.start > extent.end) {
		// Right to left text runs the other way.
		SWAP(extent.start, extent.end);
		extent.prioritize_end = !extent.prioritize_end;
	}

	// The side that matters is applied last, so that it wins when the extent is wider than the view.
	const auto show_end = [&]() {
		if (extent.end > first_visible_col + visible_width) {
			first_visible_col = extent.end - visible_width + 1;
		}
	};
	if (!extent.prioritize_end) {
		show_end();
	}
	if (extent.start < first_visible_col) {
		first_visible_col = extent.start;
	}
	if (extent.prioritize_end) {
		show_end();
	}

	h_scroll->set_value(first_visible_col);
}

/* Line wrapping. */

namespace {

BitField<TextSystem::LineBreakFlag> get_autowrap_flags(TextSystem::AutowrapMode in_mode) {
	switch (in_mode) {
		case TextSystem::AUTOWRAP_WORD_SMART:
			return TextSystem::BREAK_WORD_BOUND | TextSystem::BREAK_ADAPTIVE | TextSystem::BREAK_MANDATORY;
		case TextSystem::AUTOWRAP_WORD:
			return TextSystem::BREAK_WORD_BOUND | TextSystem::BREAK_MANDATORY;
		case TextSystem::AUTOWRAP_ARBITRARY:
			return TextSystem::BREAK_GRAPHEME_BOUND | TextSystem::BREAK_MANDATORY;
		case TextSystem::AUTOWRAP_OFF:
			break;
	}
	return TextSystem::BREAK_MANDATORY;
}

} //namespace

// Shapes every line again for the wrap width, or for no width when lines do not wrap.
void TextEdit::_apply_wrap_width() {
	if (line_wrapping_mode) {
		text.set_brk_flags(get_autowrap_flags(autowrap_mode));
		text.set_width(wrap_at_column);
	} else if (text.get_width() != -1) {
		text.set_width(-1);
	} else {
		return;
	}
	text.invalidate_all_lines();
	_update_placeholder();
}

void TextEdit::_update_wrap_at_column(bool in_force) {
	// The wrap column leaves a little room at the edge, as the caret needs some.
	const int new_wrap_at = _get_text_area_width() - theme_cache.wrap_offset;
	if (wrap_at_column != new_wrap_at || in_force) {
		wrap_at_column = new_wrap_at;
		_apply_wrap_width();
	}

	// The first visible row must exist at the new width.
	const int first_line = get_first_visible_line();
	first_visible_line_wrap_ofs = is_line_wrapped(first_line) ? MIN(first_visible_line_wrap_ofs, get_line_wrap_count(first_line)) : 0;
	set_line_as_first_visible(first_visible_line, first_visible_line_wrap_ofs);
	queue_accessibility_update();
}

/* Minimap. */

int TextEdit::_get_minimap_right_edge() const {
	return get_size().width - Math::floor(_get_current_stylebox()->get_margin(SIDE_RIGHT));
}

void TextEdit::_update_minimap_hover() {
	const Point2 mouse = get_local_mouse_pos();
	const int right_edge = _get_minimap_right_edge();

	// The hover is on a row of the minimap that the text view shows right now.
	bool hovering_visible_row = false;
	if (mouse.x > right_edge - minimap_width && mouse.x < right_edge) {
		const int row = get_minimap_line_at_pos(mouse);
		hovering_visible_row = row >= get_first_visible_line() && row <= get_last_full_visible_line();
	}

	// Only a change of the hover needs a redraw.
	if (hovering_visible_row != hovering_minimap) {
		hovering_minimap = hovering_visible_row;
		queue_redraw();
	}
}

void TextEdit::_update_minimap_click() {
	const Point2 mouse = get_local_mouse_pos();
	const int right_edge = _get_minimap_right_edge();
	if (!dragging_minimap && (mouse.x < right_edge - minimap_width || mouse.x > right_edge)) {
		minimap_clicked = false;
		return;
	}
	minimap_clicked = true;
	dragging_minimap = true;

	const int row = get_minimap_line_at_pos(mouse);
	const bool row_in_view = row >= get_first_visible_line() && (row < get_last_full_visible_line() || row >= text.size() - 1);
	if (row_in_view) {
		// A press inside the shown rows starts a drag of the view.
		minimap_scroll_ratio = v_scroll->get_as_ratio();
		minimap_scroll_click_pos = mouse.y;
		can_drag_minimap = true;
		return;
	}

	// A press elsewhere scrolls so that the pressed row is in the middle.
	const Point2i half_screen_up = get_next_visible_line_index_offset_from(row, 0, -get_visible_line_count() / 2);
	const int first_line = MAX(0, row - half_screen_up.x + 1);
	const double distance = get_scroll_pos_for_line(first_line, half_screen_up.y) - get_v_scroll();
	if (distance < 0) {
		_scroll_up(-distance, true);
	} else {
		_scroll_down(distance, true);
	}
}

void TextEdit::_update_minimap_drag() {
	if (!can_drag_minimap) {
		return;
	}

	// The minimap is no taller than its rows, so a short document drags over a shorter distance.
	const int rows_height = v_scroll->get_max() * (minimap_char_size.y + minimap_line_spacing);
	const int drag_height = MIN(_get_control_height(), rows_height);

	const double moved = (get_local_mouse_pos().y - minimap_scroll_click_pos) / drag_height;
	v_scroll->set_as_ratio(minimap_scroll_ratio + moved);
}
