/**************************************************************************/
/*  scroll_bar.cpp                                                        */

#include "scroll_bar.h"

#include "core/object/class_registry.h"
#include "scene/theme/theme_db.h"
#include "systems/display/accessibility_system.h"

namespace scroll_bar_metrics {

// Textures report their width and height separately, and some subclasses
// override only those two, so the bar asks for the one it needs.
int icon_extent(const Ref<Texture2D> &in_icon, Orientation in_orientation) {
	return in_orientation == VERTICAL ? in_icon->get_height() : in_icon->get_width();
}

} // namespace scroll_bar_metrics

ScrollBar::ScrollBar(Orientation in_orientation) :
		orientation(in_orientation) {
	// The bar takes focus only while a screen reader is active.
	set_focus_mode(FOCUS_ACCESSIBILITY);
	set_step(0);
}

Orientation ScrollBar::get_cross_axis() const {
	return orientation == HORIZONTAL ? VERTICAL : HORIZONTAL;
}

// The side of the track that faces the decrement arrow.
Side ScrollBar::get_leading_side() const {
	return orientation == VERTICAL ? SIDE_TOP : SIDE_LEFT;
}

// Space kept free on both sides of the grabber, across the bar. Negative
// theme values count as zero.
ScrollBar::CrossPadding ScrollBar::get_cross_padding() const {
	if (orientation == HORIZONTAL) {
		return { MAX(theme_cache.padding_top, 0), MAX(theme_cache.padding_bottom, 0) };
	}
	return { MAX(theme_cache.padding_left, 0), MAX(theme_cache.padding_right, 0) };
}

// A vector that holds `in_value` on the bar axis and zero across it.
Vector2 ScrollBar::axis_vector(double in_value) const {
	Vector2 result;
	result[orientation] = in_value;
	return result;
}

// Icons larger than the theme's icon_max_size shrink to fit, keeping their
// aspect ratio. The result is rounded to whole pixels.
Size2 ScrollBar::fitted_icon_size(const Ref<Texture2D> &in_icon) const {
	const Size2 natural = in_icon->get_size();
	const int max_extent = theme_cache.icon_max_size;
	const int longest = MAX(natural.width, natural.height);
	if (max_extent <= 0 || longest <= max_extent) {
		return natural.round();
	}

	const double scale = (double)max_extent / longest;
	return Size2((int)(natural.width * scale), (int)(natural.height * scale)).round();
}

double ScrollBar::get_decrement_length() const {
	return fitted_icon_size(theme_cache.decrement_icon)[orientation];
}

double ScrollBar::get_increment_length() const {
	return fitted_icon_size(theme_cache.increment_icon)[orientation];
}

// Classifies a pointer offset measured along the bar from its start.
ScrollBar::HoverPart ScrollBar::get_part_at(double in_offset) const {
	if (in_offset < get_decrement_length()) {
		return HOVER_DECREMENT;
	}
	if (in_offset > get_size()[orientation] - get_increment_length()) {
		return HOVER_INCREMENT;
	}
	return HOVER_TRACK;
}

// Arrow clicks and arrow keys move by the custom step when one is set.
double ScrollBar::get_click_step() const {
	return custom_step >= 0 ? custom_step : get_step();
}

// Converts a pointer offset along the bar into an offset along the track.
double ScrollBar::get_track_offset(double in_bar_offset) const {
	return in_bar_offset - (get_decrement_length() + theme_cache.scroll_style->get_margin(get_leading_side()));
}

double ScrollBar::get_grabber_min_size() const {
	return theme_cache.grabber_style->get_minimum_size()[orientation];
}

// Length of the track that the grabber can travel over: the bar minus the
// arrows, the track style's own margins and the grabber's minimum length.
double ScrollBar::get_area_size() const {
	double area = get_size()[orientation];
	area -= theme_cache.scroll_style->get_minimum_size()[orientation];
	area -= scroll_bar_metrics::icon_extent(theme_cache.increment_icon, orientation);
	area -= scroll_bar_metrics::icon_extent(theme_cache.decrement_icon, orientation);
	area -= get_grabber_min_size();
	return area;
}

// The grabber grows with the share of the range that one page covers.
double ScrollBar::get_grabber_size() const {
	const float range = get_max() - get_min();
	if (range <= 0) {
		return 0;
	}

	const float page = MAX(get_page(), 0.0);
	const double area_size = get_area_size();
	const double grabber_size = page / range * area_size;
	return grabber_size + get_grabber_min_size();
}

double ScrollBar::get_grabber_offset() const {
	return get_area_size() * get_as_ratio();
}

Rect2 ScrollBar::get_grabber_rect(const Size2 &in_decrement_size) const {
	const Orientation cross = get_cross_axis();
	const CrossPadding padding = get_cross_padding();

	Rect2 rect;
	rect.size[orientation] = get_grabber_size();
	rect.size[cross] = get_size()[cross] - padding.before - padding.after;
	rect.position[cross] = padding.before;
	rect.position[orientation] = get_grabber_offset() + in_decrement_size[orientation] + theme_cache.scroll_style->get_margin(get_leading_side());
	return rect;
}

Size2 ScrollBar::get_minimum_size() const {
	const Size2 increment_size = fitted_icon_size(theme_cache.increment_icon);
	const Size2 decrement_size = fitted_icon_size(theme_cache.decrement_icon);
	const Size2 track_minimum = theme_cache.scroll_style->get_minimum_size();
	const Orientation cross = get_cross_axis();
	const CrossPadding padding = get_cross_padding();

	Size2 minimum;
	minimum[cross] = MAX(increment_size[cross], track_minimum[cross]);
	minimum[cross] += padding.before + padding.after;
	minimum[orientation] = increment_size[orientation] + decrement_size[orientation] + track_minimum[orientation];
	minimum[orientation] += get_grabber_min_size();
	return minimum;
}

const Ref<Texture2D> &ScrollBar::get_decrement_icon() const {
	if (decrement_held) {
		return theme_cache.decrement_pressed_icon;
	}
	return hover == HOVER_DECREMENT ? theme_cache.decrement_hl_icon : theme_cache.decrement_icon;
}

const Ref<Texture2D> &ScrollBar::get_increment_icon() const {
	if (increment_held) {
		return theme_cache.increment_pressed_icon;
	}
	return hover == HOVER_INCREMENT ? theme_cache.increment_hl_icon : theme_cache.increment_icon;
}

const Ref<StyleBox> &ScrollBar::get_grabber_style() const {
	if (grabber_drag.active) {
		return theme_cache.grabber_pressed_style;
	}
	return hover == HOVER_TRACK ? theme_cache.grabber_hl_style : theme_cache.grabber_style;
}

// Paints the decrement arrow, the track, the increment arrow and then the
// grabber on top, in that order.
void ScrollBar::draw_bar() {
	const RID item_rid = get_canvas_item();
	const Ref<Texture2D> &decrement = get_decrement_icon();
	const Ref<Texture2D> &increment = get_increment_icon();
	const Size2 decrement_size = fitted_icon_size(decrement);
	const Size2 increment_size = fitted_icon_size(increment);

	decrement->draw_rect(item_rid, Rect2(Point2(), decrement_size));

	Point2 track_start;
	track_start[orientation] = decrement_size[orientation];
	Size2 track_size = get_size();
	track_size[orientation] -= increment_size[orientation] + decrement_size[orientation];
	const Ref<StyleBox> &track_style = has_focus(true) ? theme_cache.scroll_focus_style : theme_cache.scroll_style;
	track_style->draw(item_rid, Rect2(track_start, track_size));

	Point2 increment_start = track_start;
	increment_start[orientation] += track_size[orientation];
	increment->draw_rect(item_rid, Rect2(increment_start, increment_size));

	get_grabber_style()->draw(item_rid, get_grabber_rect(decrement_size));
}

void ScrollBar::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ACCESSIBILITY_UPDATE: {
			const RID element = get_accessibility_element();
			RETURN_IF(element.is_null());

			AccessibilitySystem::get_singleton()->update_set_role(element, AccessibilitySystemEnums::AccessibilityRole::ROLE_SCROLL_BAR);
		} break;

		case NOTIFICATION_DRAW: {
			draw_bar();
		} break;

		case NOTIFICATION_ENTER_STAGE: {
			attach_touch_source();
		} break;

		case NOTIFICATION_EXIT_STAGE: {
			detach_touch_source();
		} break;

		case NOTIFICATION_INTERNAL_FRAME: {
			process_frame();
		} break;

		case NOTIFICATION_VISIBILITY_CHANGED: {
			// A hidden bar gets no release event, so drop any held state here.
			if (!is_visible()) {
				increment_held = false;
				decrement_held = false;
				grabber_drag.active = false;
			}
		} break;

		case NOTIFICATION_MOUSE_EXIT: {
			hover = NO_HOVER;
			queue_redraw();
		} break;
	}
}

void ScrollBar::play_value_sound(bool in_accepted) {
	play_theme_sound(in_accepted ? theme_cache.value_changed_sound : theme_cache.value_change_rejected_sound);
}

void ScrollBar::emit_scrolling_if_moved(double in_previous_value) {
	if (!Math::is_equal_approx(in_previous_value, get_value())) {
		emit_signal(CACHED_NAME("scrolling"));
	}
}

void ScrollBar::scroll(double in_amount) {
	scroll_to(get_value() + in_amount);
}

void ScrollBar::scroll_to(double in_position) {
	const double previous = get_value();
	set_value(in_position);
	emit_scrolling_if_moved(previous);
}

void ScrollBar::set_custom_step(float in_custom_step) {
	custom_step = in_custom_step;
}

float ScrollBar::get_custom_step() const {
	return custom_step;
}

void ScrollBar::set_drag_node_enabled(bool in_enable) {
	touch_source_enabled = in_enable;
}

void ScrollBar::set_smooth_scroll_enabled(bool in_enable) {
	smooth_scroll_enabled = in_enable;
}

bool ScrollBar::is_smooth_scroll_enabled() const {
	return smooth_scroll_enabled;
}

void ScrollBar::register_members() {
	// The order of these calls is the order of the methods in the API dump.
	ClassRegistry::bind_method(D_METHOD("set_custom_step", "step"), &ScrollBar::set_custom_step);
	ClassRegistry::bind_method(D_METHOD("get_custom_step"), &ScrollBar::get_custom_step);

	ADD_SIGNAL(MethodInfo("scrolling"));

	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "custom_step", PROPERTY_HINT_RANGE, "-1,4096,suffix:px"), "set_custom_step", "get_custom_step");

	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_STYLEBOX, ScrollBar, scroll_style, "scroll");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_STYLEBOX, ScrollBar, scroll_focus_style, "scroll_focus");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_STYLEBOX, ScrollBar, grabber_style, "grabber");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_STYLEBOX, ScrollBar, grabber_hl_style, "grabber_highlight");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_STYLEBOX, ScrollBar, grabber_pressed_style, "grabber_pressed");

	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_ICON, ScrollBar, increment_icon, "increment");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_ICON, ScrollBar, increment_hl_icon, "increment_highlight");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_ICON, ScrollBar, increment_pressed_icon, "increment_pressed");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_ICON, ScrollBar, decrement_icon, "decrement");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_ICON, ScrollBar, decrement_hl_icon, "decrement_highlight");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_ICON, ScrollBar, decrement_pressed_icon, "decrement_pressed");

	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, ScrollBar, icon_max_size);

	BIND_THEME_ITEM(Theme::DATA_TYPE_SOUND, ScrollBar, drag_started_sound);
	BIND_THEME_ITEM(Theme::DATA_TYPE_SOUND, ScrollBar, drag_ended_sound);
	BIND_THEME_ITEM(Theme::DATA_TYPE_SOUND, ScrollBar, value_changed_sound);
	BIND_THEME_ITEM(Theme::DATA_TYPE_SOUND, ScrollBar, value_change_rejected_sound);
}

void VScrollBar::register_members() {
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, VScrollBar, padding_left);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, VScrollBar, padding_right);
}

void HScrollBar::register_members() {
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, HScrollBar, padding_top);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, HScrollBar, padding_bottom);
}
