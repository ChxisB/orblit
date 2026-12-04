/**************************************************************************/
/*  line_edit_layout.cpp                                                  */

#include "scene/ui/line_edit.h"
#include "systems/text/text_system.h"

/* The icon at the right edge. */

bool LineEdit::_is_showing_placeholder() const {
	return text.is_empty() && ime_text.is_empty();
}

bool LineEdit::_is_clear_button_shown() const {
	return !_is_showing_placeholder() && is_editable() && clear_button_enabled;
}

// The clear button takes the place of the user's icon while it shows. A missing clear icon still
// counts as an icon, so the text keeps its margin.
bool LineEdit::_has_edge_icon() const {
	return right_icon.is_valid() || _is_clear_button_shown();
}

Ref<Texture2D> LineEdit::_get_edge_icon() const {
	return _is_clear_button_shown() ? theme_cache.clear_icon : right_icon;
}

Point2 LineEdit::_get_edge_icon_size() const {
	return _get_right_icon_size(_get_edge_icon());
}

Point2 LineEdit::_get_right_icon_size(Ref<Texture2D> in_right_icon) const {
	if (in_right_icon.is_null()) {
		return Size2();
	}

	switch (icon_expand_mode) {
		case EXPAND_MODE_FIT_TO_TEXT: {
			const real_t height = theme_cache.font->get_height(theme_cache.font_size);
			return Size2(height, height);
		}
		case EXPAND_MODE_FIT_TO_LINE_EDIT: {
			const Size2 icon_size = in_right_icon->get_size();
			const Size2 field_size = get_size();
			float width = icon_size.width * field_size.height / icon_size.height;
			float height = field_size.height;
			if (width > field_size.width) {
				width = field_size.width;
				height = icon_size.height * width / icon_size.width;
			}
			return Size2(width, height) * right_icon_scale;
		}
		case EXPAND_MODE_ORIGINAL_SIZE:
		default:
			return in_right_icon->get_size();
	}
}

/* Where the text starts and where the caret is. */

// `in_room_after_text` is the width that is left between the end of the text and the right margin.
// It is passed in because drawing rounds it up to whole pixels and hit testing does not.
int LineEdit::_get_text_start_x(const Ref<StyleBox> &in_style, float in_room_after_text) const {
	const bool rtl = is_layout_rtl();
	const float text_width = TS->shaped_text_get_size(text_rid).x;
	const Size2 size = get_size();

	int start_x = 0;
	if (alignment == HORIZONTAL_ALIGNMENT_CENTER) {
		if (!Math::is_zero_approx(scroll_offset)) {
			start_x = in_style->get_margin(SIDE_LEFT);
		} else {
			const int total_margin = in_style->get_margin(SIDE_LEFT) + in_style->get_margin(SIDE_RIGHT);
			const int centered = int((size.width - total_margin - text_width)) / 2;
			start_x = in_style->get_margin(SIDE_LEFT) + MAX(0, centered);
		}
	} else {
		// Left and fill start at the left margin and right ends at the right margin. A right to left layout swaps them.
		const bool starts_at_left_margin = (alignment == HORIZONTAL_ALIGNMENT_RIGHT) == rtl;
		if (starts_at_left_margin) {
			start_x = in_style->get_margin(SIDE_LEFT);
		} else {
			start_x = MAX(in_style->get_margin(SIDE_LEFT), int(in_room_after_text));
		}
	}

	if (!_has_edge_icon()) {
		return start_x;
	}

	const Point2 icon_size = _get_edge_icon_size();
	if (alignment == HORIZONTAL_ALIGNMENT_CENTER) {
		if (Math::is_zero_approx(scroll_offset)) {
			const int total_margin = in_style->get_margin(SIDE_LEFT) + in_style->get_margin(SIDE_RIGHT);
			const int centered = int(size.width - total_margin - text_width - icon_size.width) / 2;
			start_x = in_style->get_margin(SIDE_LEFT) + MAX(0, centered);
		}
		if (rtl) {
			start_x += icon_size.width;
		}
	} else if (rtl) {
		start_x = MAX(in_style->get_margin(SIDE_LEFT) + icon_size.width, start_x);
	} else {
		start_x = MAX(in_style->get_margin(SIDE_LEFT), start_x - icon_size.width - in_style->get_margin(SIDE_RIGHT));
	}
	return start_x;
}

int LineEdit::_get_caret_text_start_x() const {
	const Ref<StyleBox> &style = theme_cache.normal;
	const float text_width = TS->shaped_text_get_size(text_rid).x;
	return _get_text_start_x(style, get_size().width - style->get_margin(SIDE_RIGHT) - text_width);
}

// A caret that splits in two, one per text direction, shows the one that matches the typing direction.
float LineEdit::_get_caret_edge_x(const CaretInfo &in_caret) const {
	const bool leading_matches_input = in_caret.l_caret != Rect2() && (in_caret.l_dir == TextSystem::DIRECTION_AUTO || in_caret.l_dir == (TextSystem::Direction)input_direction);
	const bool uses_leading = leading_matches_input || in_caret.t_caret == Rect2();
	return uses_leading ? in_caret.l_caret.position.x : in_caret.t_caret.position.x;
}

void LineEdit::set_caret_at_pixel_pos(int in_x_arg) {
	int column = std::ceil(TS->shaped_text_hit_test_position(text_rid, in_x_arg - _get_caret_text_start_x() - scroll_offset));
	if (column == -1) {
		return;
	}
	if (!caret_mid_grapheme_enabled) {
		column = TS->shaped_text_closest_character_pos(text_rid, column);
	}
	set_caret_column(column);
}

// The x of the caret, in the control. While the IME composes text, the y of the result is the end of
// the range, so that the whole range can be kept in view.
Vector2 LineEdit::get_caret_pixel_pos() const {
	const int start_x = _get_caret_text_start_x();
	const bool composing = !ime_text.is_empty();

	const int range_start = composing && ime_selection.x != 0 ? caret_column + ime_selection.x : caret_column;
	Vector2 pixel_pos;
	pixel_pos.x = start_x + _get_caret_edge_x(TS->shaped_text_get_carets(text_rid, range_start)) + scroll_offset;
	if (!composing) {
		pixel_pos.y = pixel_pos.x;
		return pixel_pos;
	}

	const int range_end = ime_selection.y != 0 ? caret_column + ime_selection.x + ime_selection.y : caret_column + ime_text.size();
	pixel_pos.y = start_x + _get_caret_edge_x(TS->shaped_text_get_carets(text_rid, range_end)) + scroll_offset;
	return pixel_pos;
}

// Where a popup that belongs to the caret opens: at the caret, on the bottom edge of the text line.
Point2 LineEdit::_get_caret_popup_anchor() const {
	return Point2(get_caret_pixel_pos().x, (get_size().y + theme_cache.font->get_height(theme_cache.font_size)) / 2);
}

void LineEdit::set_caret_column(int in_column) {
	caret_column = CLAMP(in_column, 0, (int)text.length());

	queue_accessibility_update();

	if (!is_inside_stage()) {
		scroll_offset = 0.0;
		return;
	}

	_scroll_to_show_caret();

	queue_accessibility_update();
	queue_redraw();
}

void LineEdit::_scroll_to_show_caret() {
	const float text_width = TS->shaped_text_get_size(text_rid).x;
	const int start_x = _get_caret_text_start_x();

	int end_x = get_size().width - theme_cache.normal->get_margin(SIDE_RIGHT);
	if (_has_edge_icon() && !is_layout_rtl()) {
		end_x -= _get_edge_icon_size().width;
	}

	// An IME range has two ends, and both have to fit.
	const Vector2 caret_range = get_caret_pixel_pos();
	const float leftmost = MIN(caret_range.x, caret_range.y);
	const float rightmost = MAX(caret_range.x, caret_range.y);
	if (leftmost <= start_x) {
		scroll_offset += start_x - leftmost;
	} else if (rightmost >= end_x) {
		scroll_offset += end_x - rightmost;
	}

	// Show as much of the text as fits.
	if (text_width + scroll_offset + start_x < end_x) {
		scroll_offset = end_x - start_x - text_width;
	}

	scroll_offset = MIN(0, scroll_offset);
}

/* Size. */

void LineEdit::_fit_to_width() {
	if (alignment != HORIZONTAL_ALIGNMENT_FILL) {
		return;
	}

	const Ref<StyleBox> &style = theme_cache.normal;
	int text_area_width = get_size().width - style->get_margin(SIDE_RIGHT) - style->get_margin(SIDE_LEFT);
	if (_has_edge_icon()) {
		text_area_width -= _get_edge_icon_size().width;
	}
	TS->shaped_text_fit_to_width(text_rid, MAX(text_area_width, full_width));
}

Size2 LineEdit::get_minimum_size() const {
	const Ref<Font> &font = theme_cache.font;
	const int font_size = theme_cache.font_size;

	Size2 content_size;

	// W is wider than M in most fonts. Measuring M could hide the last digit of a float in a SpinBox.
	const float widest_character = font->get_char_size('W', font_size).x;
	content_size.width = theme_cache.minimum_character_width * widest_character;

	if (expand_to_text_length) {
		// Leave room for the caret when it sits at the end.
		content_size.width = MAX(content_size.width, full_width + theme_cache.caret_width);
	}

	content_size.height = MAX(TS->shaped_text_get_size(text_rid).y, font->get_height(font_size));

	// A fitted icon follows the height of the field, so only the other modes can make it taller.
	int icon_max_width = 0;
	const auto take_icon_size = [&](const Ref<Texture2D> &in_icon) {
		const Point2 icon_size = _get_right_icon_size(in_icon);
		if (icon_expand_mode != EXPAND_MODE_FIT_TO_LINE_EDIT) {
			content_size.height = MAX(content_size.height, icon_size.height);
		}
		icon_max_width = MAX(icon_max_width, icon_size.width);
	};
	if (right_icon.is_valid()) {
		take_icon_size(right_icon);
	}
	if (clear_button_enabled) {
		take_icon_size(theme_cache.clear_icon);
	}
	content_size.width += icon_max_width;

	const Size2 style_size = theme_cache.normal->get_minimum_size().max(theme_cache.read_only->get_minimum_size());
	return style_size + content_size;
}
