/**************************************************************************/
/*  tab_bar_layout.cpp                                                    */

#include "scene/theme/theme_db.h"
#include "scene/ui/tab_bar.h"

#include <cfloat> // FLT_MAX

namespace tab_bar_layout {
// Tab pieces are separated by `h_separation`, so every non-empty tab ends
// with one gap too many. Both size queries drop it again.
inline bool ends_with_spare_gap(float in_content_width, float in_style_width) {
	return in_content_width > in_style_width;
}
} // namespace tab_bar_layout

bool TabBar::_shows_close_button(int in_tab) const {
	return close_policy == CLOSE_BUTTON_SHOW_ALWAYS || (close_policy == CLOSE_BUTTON_SHOW_ACTIVE_ONLY && in_tab == current_tab);
}

int TabBar::_get_scroll_buttons_width() const {
	return theme_cache.increment_icon->get_width() + theme_cache.decrement_icon->get_width();
}

int TabBar::_get_room_beside_buttons() const {
	// Narrowed to int on purpose: layout works in whole pixels.
	return get_size().width - theme_cache.increment_icon->get_width() - theme_cache.decrement_icon->get_width();
}

Size2 TabBar::_get_icon_size(int in_tab) const {
	RETURN_VALUE_IF_BAD_INDEX(in_tab, tabs.size(), Size2());
	const Tab &tab = tabs[in_tab];
	Size2 icon_size = tab.icon->get_size();

	// The theme cap and the per-tab cap both apply. The smaller one wins.
	int width_cap = theme_cache.icon_max_width > 0 ? theme_cache.icon_max_width : 0;
	const bool tab_cap_is_tighter = width_cap == 0 || tab.icon_max_width < width_cap;
	if (tab.icon_max_width > 0 && tab_cap_is_tighter) {
		width_cap = tab.icon_max_width;
	}

	if (width_cap > 0 && icon_size.width > width_cap) {
		icon_size.height = icon_size.height * width_cap / icon_size.width;
		icon_size.width = width_cap;
	}
	return icon_size;
}

int TabBar::_get_natural_tab_width(int in_tab) const {
	RETURN_VALUE_IF_BAD_INDEX(in_tab, tabs.size(), 0);
	const Tab &tab = tabs[in_tab];

	// The width must not depend on whether the mouse is over the tab. A tab
	// that grew on hover could slide out from under the pointer, lose hover,
	// shrink, and repeat forever. So the wider of the two resting styles is used.
	Ref<StyleBox> style;
	if (tab.disabled) {
		style = theme_cache.tab_disabled_style;
	} else if (current_tab == in_tab) {
		style = theme_cache.tab_selected_style;
	} else if (theme_cache.tab_hovered_style->get_minimum_size().width > theme_cache.tab_unselected_style->get_minimum_size().width) {
		style = theme_cache.tab_hovered_style;
	} else {
		style = theme_cache.tab_unselected_style;
	}

	const float style_width = style->get_minimum_size().width;
	const int gap = theme_cache.h_separation;
	const Ref<StyleBox> &button_style = theme_cache.button_hl_style;
	const bool close_shown = _shows_close_button(in_tab);

	// Whole pixels, truncated after every step, to match how tabs are drawn.
	int width = style_width;
	if (tab.icon.is_valid()) {
		width += _get_icon_size(in_tab).width + gap;
	}
	if (!tab.text.is_empty()) {
		width += tab.text_width + gap;
	}
	if (tab.right_button.is_valid()) {
		if (close_shown) {
			width += button_style->get_minimum_size().width + tab.right_button->get_width();
		} else {
			width += button_style->get_margin(SIDE_LEFT) + tab.right_button->get_width() + gap;
		}
	}
	if (close_shown) {
		width += button_style->get_margin(SIDE_LEFT) + theme_cache.close_icon->get_width() + gap;
	}

	if (tab_bar_layout::ends_with_spare_gap(width, style_width)) {
		width -= gap;
	}
	return width;
}

void TabBar::_add_tab_content_size(int in_tab, const Ref<StyleBox> &in_style, int in_vertical_margin, Size2 &io_size) const {
	const Tab &tab = tabs[in_tab];
	const int gap = theme_cache.h_separation;
	const Ref<StyleBox> &button_style = theme_cache.button_hl_style;
	const bool close_shown = _shows_close_button(in_tab);

	// Kept in floating point and in this order. The caller derives each tab's
	// width from the running total, so a different order can move a pixel.
	io_size.width += in_style->get_minimum_size().width;

	if (tab.icon.is_valid()) {
		const Size2 icon_size = _get_icon_size(in_tab);
		io_size.height = MAX(io_size.height, icon_size.height + in_vertical_margin);
		io_size.width += icon_size.width + gap;
	}

	if (!tab.text.is_empty()) {
		io_size.width += tab.text_width + gap;
	}
	// An empty title still reserves one line of height.
	io_size.height = MAX(io_size.height, tab.shaped_text->get_size().y + in_vertical_margin);

	if (tab.right_button.is_valid()) {
		if (close_shown) {
			io_size.width += button_style->get_minimum_size().width + tab.right_button->get_width();
		} else {
			io_size.width += button_style->get_margin(SIDE_LEFT) + tab.right_button->get_width() + gap;
		}
		io_size.height = MAX(io_size.height, tab.right_button->get_height() + in_vertical_margin);
	}

	if (close_shown) {
		io_size.width += button_style->get_margin(SIDE_LEFT) + theme_cache.close_icon->get_width() + gap;
		io_size.height = MAX(io_size.height, theme_cache.close_icon->get_height() + in_vertical_margin);
	}
}

Size2 TabBar::get_minimum_size() const {
	if (tabs.is_empty()) {
		return Size2();
	}

	// Every style can be the one drawn, so the tallest sets the height of all.
	const int vertical_margin = MAX(MAX(MAX(theme_cache.tab_unselected_style->get_minimum_size().height, theme_cache.tab_hovered_style->get_minimum_size().height), theme_cache.tab_selected_style->get_minimum_size().height), theme_cache.tab_disabled_style->get_minimum_size().height);

	Size2 size;
	int widest_tab = 0;
	int visible_count = 0;
	for (int i = 0; i < tabs.size(); i++) {
		if (tabs[i].hidden) {
			continue;
		}
		visible_count++;

		const int start_x = size.width;
		const Ref<StyleBox> style = _get_style(_get_style_mode(i));
		_add_tab_content_size(i, style, vertical_margin, size);

		if (tab_bar_layout::ends_with_spare_gap(size.width - start_x, style->get_minimum_size().width)) {
			size.width -= theme_cache.h_separation;
		}
		if (i < tabs.size() - 1) {
			size.width += theme_cache.tab_separation;
		}
		if (size.width - start_x > widest_tab) {
			widest_tab = size.width - start_x;
		}
	}

	if (tab_sizing == TAB_SIZING_UNIFORM && visible_count > 0) {
		const int separations = (visible_count - 1) * theme_cache.tab_separation;
		size.width = (widest_tab * visible_count) + separations;
	}

	if (clip_tabs) {
		// A clipped bar scrolls, so it only needs room for one tab and the arrows.
		const int arrows_width = tabs.size() > 1 ? _get_scroll_buttons_width() : 0;
		size.width = widest_tab + arrows_width;
	}

	const Size2 combined_max = get_combined_maximum_size();
	if (combined_max.width >= 0) {
		size.width = MIN(size.width, int(combined_max.width));
	}
	return size;
}

int TabBar::_fit_span_beside_buttons(int in_room) const {
	int span = 0;
	int next_span = 0;
	for (int i = first_drawn_tab; i < tabs.size(); i++) {
		if (tabs[i].hidden) {
			continue;
		}
		next_span = span + tabs[i].width;
		if (i > first_drawn_tab) {
			next_span += theme_cache.tab_separation;
		}
		if (next_span > in_room) {
			break;
		}
		span = next_span;
	}
	// The two are equal only when every tab after the scroll position fit.
	if (next_span != span) {
		return span;
	}

	// The spare room goes to tabs before the scroll position. Otherwise a
	// scrolled bar would report a small size.
	for (int i = first_drawn_tab - 1; i >= 0; i--) {
		if (tabs[i].hidden) {
			continue;
		}
		next_span = span + tabs[i].width + theme_cache.tab_separation;
		if (next_span > in_room) {
			break;
		}
		span = next_span;
	}
	return span;
}

Size2 TabBar::get_desired_size() const {
	if (!clip_tabs || tabs.is_empty()) {
		return Size2();
	}
	const Size2 combined_max = get_combined_maximum_size();
	if (combined_max.width < 0) {
		return Size2();
	}

	const int arrows_width = tabs.size() > 1 ? _get_scroll_buttons_width() : 0;
	const int limit = int(combined_max.width);

	int all_tabs_span = 0;
	bool overflows = false;
	for (int i = 0; i < tabs.size(); i++) {
		if (tabs[i].hidden) {
			continue;
		}
		int next_span = all_tabs_span + tabs[i].width;
		if (i > 0) {
			next_span += theme_cache.tab_separation;
		}
		if (next_span > limit) {
			overflows = true;
			break;
		}
		all_tabs_span = next_span;
	}

	const int desired = overflows ? _fit_span_beside_buttons(limit - arrows_width) + arrows_width : all_tabs_span;
	return Size2(MIN(desired, limit), 0);
}

TabBar::WidthBudget TabBar::_measure_width_budget() const {
	const Size2 combined_max = get_combined_maximum_size();
	const int buttons_width = _get_scroll_buttons_width();

	const int cap_from_parent = combined_max.width >= 0 ? int(combined_max.width) - buttons_width : INT_MAX;

	WidthBudget budget;
	budget.per_tab_max = max_tab_width > 0 ? MIN(max_tab_width, cap_from_parent) : cap_from_parent;
	budget.without_buttons = combined_max.width > 0 ? MIN(combined_max.width, get_size().width) : get_size().width;
	budget.with_buttons = budget.without_buttons - buttons_width;
	return budget;
}

void TabBar::_measure_natural_widths() {
	for (int i = 0; i < tabs.size(); i++) {
		Tab &tab = tabs.write[i];
		// A previous truncation narrowed the buffer. Measure the full text again.
		tab.shaped_text->set_width(-1);
		tab.text_width = Math::ceil(tab.shaped_text->get_size().x);
		tab.width = _get_natural_tab_width(i);
	}
}

TabBar::WidthTotals TabBar::_total_visible_widths() const {
	WidthTotals totals;
	for (const Tab &tab : tabs) {
		if (tab.hidden) {
			continue;
		}
		totals.sum += tab.width;
		totals.widest = MAX(totals.widest, tab.width);
		totals.visible_count++;
	}
	return totals;
}

int TabBar::_sum_scaled_widths(float in_ratio) const {
	int sum = 0;
	for (const Tab &tab : tabs) {
		if (!tab.hidden) {
			sum += (int)(tab.width * in_ratio);
		}
	}
	return sum;
}

TabBar::StretchPlan TabBar::_plan_stretch(const WidthTotals &in_totals, int in_room) const {
	StretchPlan plan;
	if (in_totals.visible_count == 0 || tab_sizing == TAB_SIZING_FIT_CONTENT) {
		return plan;
	}

	const int separations = MAX(0, in_totals.visible_count - 1) * theme_cache.tab_separation;
	const int available = in_room - separations;

	if (tab_sizing == TAB_SIZING_UNIFORM) {
		plan.uniform_width = in_totals.widest;
	} else if (tab_sizing == TAB_SIZING_EXPAND) {
		const int equal_share = available / in_totals.visible_count;
		// An equal share narrower than the widest tab would squeeze it, so keep content widths.
		if (equal_share >= in_totals.widest) {
			plan.stretches = true;
			plan.uniform_width = equal_share;
			plan.spare_pixels = available % in_totals.visible_count;
		}
	} else if (tab_sizing == TAB_SIZING_JUSTIFY && in_totals.sum <= available) {
		plan.stretches = true;
		plan.justify_ratio = (float)available / (float)in_totals.sum;
		// Scaling rounds each width down. The lost pixels are handed out one per tab.
		plan.spare_pixels = available - _sum_scaled_widths(plan.justify_ratio);
	}
	return plan;
}

int TabBar::_stretched_width(int in_natural, const StretchPlan &in_plan) const {
	switch (tab_sizing) {
		case TAB_SIZING_UNIFORM:
			return in_plan.uniform_width;
		case TAB_SIZING_EXPAND:
			return in_plan.stretches ? in_plan.uniform_width : in_natural;
		case TAB_SIZING_JUSTIFY:
			return in_plan.stretches ? (int)(in_natural * in_plan.justify_ratio) : in_natural;
		default:
			return in_natural;
	}
}

void TabBar::_fit_text_to_cap(Tab &io_tab, int in_natural_width, int in_cap) {
	int width_without_text = in_natural_width;
	if (!io_tab.text.is_empty()) {
		width_without_text -= io_tab.text_width;
	}
	const int capped_total = MAX(width_without_text, in_cap);

	// Always keep one pixel of text so the buffer stays shapeable.
	io_tab.text_width = MAX(capped_total - width_without_text, 1);
	io_tab.shaped_text->set_width(io_tab.text_width);
	io_tab.width = width_without_text + io_tab.text_width;
}

void TabBar::_apply_final_widths(const StretchPlan &in_plan, int in_per_tab_max) {
	int visible_index = 0;
	for (int i = 0; i < tabs.size(); i++) {
		Tab &tab = tabs.write[i];
		const int natural_width = tab.width;
		int final_width = natural_width;

		if (!tab.hidden) {
			final_width = _stretched_width(natural_width, in_plan);
			if (in_plan.stretches) {
				if (visible_index < in_plan.spare_pixels) {
					final_width++;
				}
				visible_index++;
			}
		}

		tab.width = final_width;
		tab.accessibility_stale = true;

		tab.truncated = in_per_tab_max > 0 && in_per_tab_max < INT_MAX && tab.width > in_per_tab_max;
		if (tab.truncated) {
			_fit_text_to_cap(tab, natural_width, in_per_tab_max);
		}
	}
}

void TabBar::_drop_tabs_until_buttons_fit(int &io_span, const WidthBudget &in_budget) {
	while (io_span > in_budget.with_buttons && last_drawn_tab > first_drawn_tab) {
		Tab &tab = tabs.write[last_drawn_tab];
		tab.x_offset = 0;
		if (!tab.hidden) {
			io_span -= tab.width;
			io_span -= theme_cache.tab_separation;
		}
		last_drawn_tab--;
	}
}

int TabBar::_place_tabs(const WidthBudget &in_budget) {
	int span = 0;
	last_drawn_tab = tabs.size() - 1;

	for (int i = 0; i < tabs.size(); i++) {
		Tab &tab = tabs.write[i];
		if (i < first_drawn_tab || i > last_drawn_tab) {
			tab.x_offset = 0;
			continue;
		}

		tab.x_offset = span;
		if (tab.hidden) {
			continue;
		}
		span += tab.width;

		const bool past_edge = span > in_budget.without_buttons || (first_drawn_tab > 0 && span > in_budget.with_buttons);
		if (clip_tabs && i > first_drawn_tab && past_edge) {
			// This tab does not fit. Take it out, then take out more tabs until
			// the scroll arrows fit as well.
			tab.x_offset = 0;
			span -= tab.width;
			span -= theme_cache.tab_separation;
			last_drawn_tab = i - 1;
			_drop_tabs_until_buttons_fit(span, in_budget);
		} else if (i < tabs.size() - 1) {
			span += theme_cache.tab_separation;
		}
	}
	return span;
}

void TabBar::_align_tabs(int in_span, const WidthBudget &in_budget) {
	if (tab_alignment == ALIGNMENT_LEFT) {
		return;
	}

	const int room = scroll_buttons_shown ? in_budget.with_buttons : in_budget.without_buttons;
	int x = tab_alignment == ALIGNMENT_CENTER ? (room - in_span) / 2 : room - in_span;

	for (int i = first_drawn_tab; i <= last_drawn_tab; i++) {
		Tab &tab = tabs.write[i];
		if (tab.hidden) {
			continue;
		}
		tab.x_offset = x;
		x += tab.width;
		x += theme_cache.tab_separation;
	}
}

void TabBar::_layout_tabs() {
	if (tabs.is_empty()) {
		scroll_buttons_shown = false;
		return;
	}

	const WidthBudget budget = _measure_width_budget();
	_measure_natural_widths();
	_apply_final_widths(_plan_stretch(_total_visible_widths(), budget.without_buttons), budget.per_tab_max);

	const int span = _place_tabs(budget);
	tabs_clipped_at_end = last_drawn_tab < tabs.size() - 1;
	scroll_buttons_shown = first_drawn_tab > 0 || tabs_clipped_at_end;
	_align_tabs(span, budget);
}

void TabBar::_relayout() {
	_layout_tabs();
	// With no tabs there is nothing to hover.
	if (!tabs.is_empty()) {
		_refresh_hover();
	}
}

void TabBar::_change_hovered_tab(int in_tab) {
	hovered_tab = in_tab;
	if (hovered_tab != -1) {
		if (hovered_tab != current_tab && !is_tab_disabled(hovered_tab)) {
			play_theme_sound(theme_cache.hover_sound);
		}
		emit_signal(CACHED_NAME("tab_hovered"), hovered_tab);
	}
	// The hovered style can change a tab's size, so lay out again.
	_relayout();
	queue_redraw();
}

void TabBar::_clear_button_hover() {
	const bool was_hovering = right_button_hover != -1 || close_button_hover != -1;
	right_button_hover = -1;
	close_button_hover = -1;
	if (was_hovering) {
		queue_redraw();
	}
}

void TabBar::_refresh_hover() {
	if (!is_inside_stage()) {
		return;
	}
	RETURN_IF(tabs.is_empty());

	const Point2 mouse = get_local_mouse_position();
	int tab_under_mouse = -1;
	bool over_button = false;

	for (int i = first_drawn_tab; i <= last_drawn_tab; i++) {
		const Tab &tab = tabs[i];
		if (tab.hidden) {
			continue;
		}
		// The last tab whose rectangle holds the pointer wins.
		if (get_tab_rect(i).has_point(mouse)) {
			tab_under_mouse = i;
		}

		if (tab.right_button_rect.has_point(mouse)) {
			right_button_hover = i;
			close_button_hover = -1;
			over_button = true;
		} else if (!tab.disabled && tab.close_button_rect.has_point(mouse)) {
			close_button_hover = i;
			right_button_hover = -1;
			over_button = true;
		}
		if (over_button) {
			queue_redraw();
			break;
		}
	}

	if (hovered_tab != tab_under_mouse) {
		_change_hovered_tab(tab_under_mouse);
	}
	if (!over_button) {
		_clear_button_hover();
	}
}

void TabBar::_trim_excess_scroll() {
	if (!is_inside_stage() || !scroll_buttons_shown) {
		return;
	}

	const int room_with_buttons = _get_room_beside_buttons();
	const int room_without_buttons = get_size().width;
	int first_if_buttons = first_drawn_tab;
	int first_if_no_buttons = first_drawn_tab;

	// Walk backwards and see how many earlier tabs still fit next to the drawn ones.
	const Tab &last = tabs[last_drawn_tab];
	int span = last.x_offset + last.width - tabs[first_drawn_tab].x_offset;
	for (int i = first_drawn_tab - 1; i >= 0; i--) {
		if (!tabs[i].hidden) {
			span += tabs[i].width;
		}

		if (span < room_with_buttons) {
			first_if_buttons--;
			first_if_no_buttons--;
		} else if (span < room_without_buttons) {
			first_if_no_buttons--;
		} else {
			break;
		}
	}

	// Scrolled all the way back means no arrows, so the wider room applies.
	const int new_first = first_if_no_buttons == 0 ? 0 : first_if_buttons;
	if (new_first != first_drawn_tab) {
		first_drawn_tab = new_first;
		_relayout();
		queue_redraw();
	}
}

void TabBar::_scroll_forward_to_show(int in_tab) {
	const int room = _get_room_beside_buttons();

	int span = tabs[last_drawn_tab].x_offset - tabs[first_drawn_tab].x_offset;
	for (int i = last_drawn_tab; i <= in_tab; i++) {
		if (!tabs[i].hidden) {
			span += tabs[i].width;
		}
	}

	// A hidden tab is skipped without moving the scroll position.
	for (int i = first_drawn_tab; i < in_tab; i++) {
		if (tabs[i].hidden) {
			continue;
		}
		if (span <= room) {
			break;
		}
		span -= tabs[i].width;
		first_drawn_tab++;
	}
}

void TabBar::ensure_tab_visible(int in_tab) {
	if (in_tab == -1 || !is_inside_stage() || !scroll_buttons_shown) {
		return;
	}
	RETURN_IF_BAD_INDEX(in_tab, tabs.size());

	const bool already_drawn = in_tab >= first_drawn_tab && in_tab <= last_drawn_tab;
	if (tabs[in_tab].hidden || already_drawn) {
		return;
	}

	const int previous_first = first_drawn_tab;
	if (in_tab < first_drawn_tab) {
		first_drawn_tab = in_tab;
	} else {
		_scroll_forward_to_show(in_tab);
	}

	if (first_drawn_tab != previous_first) {
		_relayout();
		queue_redraw();
	}
}

void TabBar::set_tab_offset(int in_offset) {
	RETURN_IF_BAD_INDEX(in_offset, tabs.size());
	first_drawn_tab = in_offset;
	_relayout();
	queue_accessibility_update();
	queue_redraw();
}

int TabBar::get_tab_offset() const {
	return first_drawn_tab;
}

bool TabBar::get_offset_buttons_visible() const {
	return scroll_buttons_shown;
}

Rect2 TabBar::get_tab_rect(int in_tab) const {
	// Negative indexes count from the end.
	if (in_tab < 0) {
		in_tab += tabs.size();
	}
	RETURN_VALUE_IF_BAD_INDEX(in_tab, tabs.size(), Rect2());

	const Tab &tab = tabs[in_tab];
	const float left = is_layout_rtl() ? get_size().width - tab.x_offset - tab.width : tab.x_offset;
	return Rect2(left, 0, tab.width, get_size().height);
}

int TabBar::get_tab_idx_at_point(const Point2 &in_point) const {
	if (tabs.is_empty()) {
		return -1;
	}

	int found = -1;
	for (int i = first_drawn_tab; i <= last_drawn_tab; i++) {
		if (!tabs[i].hidden && get_tab_rect(i).has_point(in_point)) {
			found = i;
		}
	}
	return found;
}

int TabBar::get_closest_tab_idx_to_point(const Point2 &in_point) const {
	if (tabs.is_empty()) {
		return -1;
	}

	int closest = get_tab_idx_at_point(in_point);
	if (closest != -1) {
		return closest;
	}

	// The bar is horizontal, so only the x distance to each tab's center counts.
	float closest_distance = FLT_MAX;
	for (int i = first_drawn_tab; i <= last_drawn_tab; i++) {
		if (tabs[i].hidden) {
			continue;
		}
		const float distance = Math::abs(get_tab_rect(i).get_center().x - in_point.x);
		if (distance < closest_distance) {
			closest_distance = distance;
			closest = i;
		}
	}
	return closest;
}
