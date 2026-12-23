/**************************************************************************/
/*  tab_bar_draw.cpp                                                      */

#include "scene/ui/tab_bar.h"

namespace tab_bar_draw {

// A zero-alpha override means the tab falls back to the theme color.
inline Color override_or_default(const Color &in_override, const Color &in_default) {
	return in_override.a > 0 ? in_override : in_default;
}

// Top edge that centers an item of `in_height` inside a tab's content box.
inline float centered_y(const Rect2 &in_content, float in_height) {
	return in_content.position.y + (in_content.size.y - in_height) / 2;
}

// Moves the draw cursor past an item. Right-to-left bars draw toward smaller x.
inline float advance(float in_x, float in_width, float in_gap, bool in_rtl) {
	return in_rtl ? in_x - in_width - in_gap : in_x + in_width + in_gap;
}

} // namespace tab_bar_draw

TabBar::DrawMode TabBar::_get_style_mode(int in_tab) const {
	if (tabs[in_tab].disabled) {
		return DRAW_DISABLED;
	}
	if (in_tab == current_tab) {
		return DRAW_PRESSED;
	}
	return in_tab == hovered_tab ? DRAW_HOVER : DRAW_NORMAL;
}

TabBar::DrawMode TabBar::_get_color_mode(int in_tab) const {
	// A disabled current tab keeps the disabled frame but reads as selected.
	return in_tab == current_tab ? DRAW_PRESSED : _get_style_mode(in_tab);
}

Ref<StyleBox> TabBar::_get_style(DrawMode in_mode) const {
	switch (in_mode) {
		case DRAW_DISABLED:
			return theme_cache.tab_disabled_style;
		case DRAW_PRESSED:
			return theme_cache.tab_selected_style;
		case DRAW_HOVER:
			return theme_cache.tab_hovered_style;
		default:
			return theme_cache.tab_unselected_style;
	}
}

Color TabBar::_get_font_color(int in_tab, DrawMode in_mode) const {
	Color theme_color;
	switch (in_mode) {
		case DRAW_DISABLED:
			theme_color = theme_cache.font_disabled_color;
			break;
		case DRAW_PRESSED:
			theme_color = theme_cache.font_selected_color;
			break;
		case DRAW_HOVER:
			theme_color = theme_cache.font_hovered_color;
			break;
		default:
			theme_color = theme_cache.font_unselected_color;
			break;
	}
	return tab_bar_draw::override_or_default(tabs[in_tab].font_color_overrides[in_mode], theme_color);
}

Color TabBar::_get_icon_color(DrawMode in_mode) const {
	switch (in_mode) {
		case DRAW_DISABLED:
			return theme_cache.icon_disabled_color;
		case DRAW_PRESSED:
			return theme_cache.icon_selected_color;
		case DRAW_HOVER:
			return theme_cache.icon_hovered_color;
		default:
			return theme_cache.icon_unselected_color;
	}
}

void TabBar::_draw_tab_frame(const Ref<StyleBox> &in_style, const Rect2 &in_rect, bool in_focused) {
	const RID canvas = get_canvas_item();

	// Flipped frames are drawn upside down so a bottom tab strip can reuse top-edge styles.
	if (tab_style_v_flip) {
		draw_set_transform(Point2(0.0, in_style->get_draw_rect(in_rect).size.y), 0.0, Size2(1.0, -1.0));
	}
	in_style->draw(canvas, in_rect);
	if (tab_style_v_flip) {
		draw_set_transform(Point2(), 0.0, Size2(1.0, 1.0));
	}
	if (in_focused) {
		theme_cache.tab_focus_style->draw(canvas, in_rect);
	}
}

float TabBar::_draw_tab_icon(int in_tab, float in_x, const Rect2 &in_content, const Color &in_color) {
	const Size2 icon_size = _get_icon_size(in_tab);
	const bool rtl = is_layout_rtl();
	const Point2 icon_pos = Point2i(rtl ? in_x - icon_size.width : in_x, tab_bar_draw::centered_y(in_content, icon_size.height));

	tabs[in_tab].icon->draw_rect(get_canvas_item(), Rect2(icon_pos, icon_size), false, in_color);
	return tab_bar_draw::advance(in_x, icon_size.width, theme_cache.h_separation, rtl);
}

float TabBar::_draw_tab_title(int in_tab, float in_x, const Rect2 &in_content, const Color &in_color) {
	const Tab &tab = tabs[in_tab];
	const bool rtl = is_layout_rtl();
	const Point2i text_pos = Point2i(rtl ? in_x - tab.text_width : in_x, tab_bar_draw::centered_y(in_content, tab.shaped_text->get_size().y));

	if (theme_cache.outline_size > 0 && theme_cache.font_outline_color.a > 0) {
		tab.shaped_text->draw_outline(get_canvas_item(), text_pos, theme_cache.outline_size, theme_cache.font_outline_color);
	}
	tab.shaped_text->draw(get_canvas_item(), text_pos, in_color);
	return tab_bar_draw::advance(in_x, tab.text_width, theme_cache.h_separation, rtl);
}

Rect2 TabBar::_place_button(const Ref<Texture2D> &in_icon, float in_x, const Rect2 &in_content) const {
	Rect2 rect;
	rect.size = theme_cache.button_hl_style->get_minimum_size() + in_icon->get_size();
	rect.position.x = is_layout_rtl() ? in_x - rect.size.width : in_x;
	rect.position.y = tab_bar_draw::centered_y(in_content, rect.size.y);
	return rect;
}

void TabBar::_draw_tab_button(const Ref<Texture2D> &in_icon, const Rect2 &in_rect, bool in_hovered, bool in_pressed) {
	const RID canvas = get_canvas_item();
	const Ref<StyleBox> &frame = theme_cache.button_hl_style;

	if (in_hovered) {
		const Ref<StyleBox> &hover_box = in_pressed ? theme_cache.button_pressed_style : frame;
		hover_box->draw(canvas, in_rect);
	}
	in_icon->draw(canvas, Point2i(in_rect.position.x + frame->get_margin(SIDE_LEFT), in_rect.position.y + frame->get_margin(SIDE_TOP)));
}

void TabBar::_draw_tab(int in_tab, float in_x, bool in_focused) {
	// Taken once so later element writes never reallocate under this reference.
	Tab &tab = tabs.write[in_tab];
	const DrawMode color_mode = _get_color_mode(in_tab);
	const Ref<StyleBox> style = _get_style(_get_style_mode(in_tab));
	const bool rtl = is_layout_rtl();

	const Rect2 tab_rect(in_x, 0, tab.width, get_size().height);
	_draw_tab_frame(style, tab_rect, in_focused);

	// The content box excludes the frame margins. Its height uses the whole-pixel
	// minimum size, the same figure the minimum size of the bar is built from.
	const Size2i style_min = style->get_minimum_size();
	const Rect2 content(0, style->get_margin(SIDE_TOP), 0, tab_rect.size.y - style_min.y);

	float x = in_x;
	x += rtl ? tab.width - style->get_margin(SIDE_LEFT) : style->get_margin(SIDE_LEFT);

	if (tab.icon.is_valid()) {
		x = _draw_tab_icon(in_tab, x, content, _get_icon_color(color_mode));
	}
	if (!tab.text.is_empty()) {
		x = _draw_tab_title(in_tab, x, content, _get_font_color(in_tab, color_mode));
	}

	// Button rectangles are kept for hit testing.
	if (tab.right_button.is_valid()) {
		tab.right_button_rect = _place_button(tab.right_button, x, content);
		_draw_tab_button(tab.right_button, tab.right_button_rect, right_button_hover == in_tab, right_button_pressed);
		x = rtl ? tab.right_button_rect.position.x : tab.right_button_rect.position.x + tab.right_button_rect.size.width;
	} else {
		tab.right_button_rect = Rect2();
	}

	if (_shows_close_button(in_tab)) {
		tab.close_button_rect = _place_button(theme_cache.close_icon, x, content);
		_draw_tab_button(theme_cache.close_icon, tab.close_button_rect, !tab.disabled && close_button_hover == in_tab, close_button_pressed);
	} else {
		tab.close_button_rect = Rect2();
	}
}

void TabBar::_draw_scroll_arrow(const Ref<Texture2D> &in_texture, float in_x, bool in_enabled) {
	const int top = (get_size().height - theme_cache.increment_icon->get_size().height) / 2;
	draw_texture(in_texture, Point2(in_x, top), in_enabled ? Color(1, 1, 1) : Color(1, 1, 1, 0.5));
}

void TabBar::_draw_scroll_buttons() {
	// A highlight shows only while its arrow can still scroll.
	const bool can_scroll_back = first_drawn_tab > 0;
	const bool can_scroll_forward = tabs_clipped_at_end;
	const bool back_highlighted = can_scroll_back && highlighted_arrow == ScrollArrow::TOWARD_START;
	const bool forward_highlighted = can_scroll_forward && highlighted_arrow == ScrollArrow::TOWARD_END;

	const Ref<Texture2D> &decrement = theme_cache.decrement_icon;
	const Ref<Texture2D> &increment = theme_cache.increment_icon;

	if (is_layout_rtl()) {
		// The arrows swap sides and icons, so the decrement icon points toward the last tab.
		_draw_scroll_arrow(forward_highlighted ? theme_cache.decrement_hl_icon : decrement, 0, can_scroll_forward);
		_draw_scroll_arrow(back_highlighted ? theme_cache.increment_hl_icon : increment, increment->get_size().width, can_scroll_back);
		return;
	}

	const int arrows_left = _get_room_beside_buttons();
	_draw_scroll_arrow(back_highlighted ? theme_cache.decrement_hl_icon : decrement, arrows_left, can_scroll_back);
	_draw_scroll_arrow(forward_highlighted ? theme_cache.increment_hl_icon : increment, arrows_left + decrement->get_size().width, can_scroll_forward);
}

Rect2 TabBar::_get_drawn_tabs_rect() const {
	Rect2 rect;
	for (int i = first_drawn_tab; i <= last_drawn_tab; i++) {
		if (!tabs[i].hidden) {
			rect = rect.has_area() ? rect.merge(get_tab_rect(i)) : get_tab_rect(i);
		}
	}
	return rect;
}

void TabBar::_draw_tabs() {
	if (!tabs.is_empty()) {
		const Rect2 group = _get_drawn_tabs_rect();
		if (group.has_area()) {
			theme_cache.tab_group_style->draw(get_canvas_item(), group);
		}
		// Back to front. The current tab is drawn last so it overlaps its neighbors.
		for (int i = first_drawn_tab; i <= last_drawn_tab; i++) {
			if (i != current_tab && !tabs[i].hidden) {
				_draw_tab(i, get_tab_rect(i).position.x, false);
			}
		}
		if (current_tab >= first_drawn_tab && current_tab <= last_drawn_tab && !tabs[current_tab].hidden) {
			_draw_tab(current_tab, get_tab_rect(current_tab).position.x, has_focus(true));
		}
		if (scroll_buttons_shown) {
			_draw_scroll_buttons();
		}
	}

	if (valid_drag_over) {
		_draw_tab_drop(get_canvas_item());
	}
}
