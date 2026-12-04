/**************************************************************************/
/*  scroll_container.cpp                                                  */

#include "scroll_container.h"

#include "core/config/project_settings.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "scene/stage/viewport.h"
#include "scene/theme/theme_db.h"
#include "scene/ui/panel_container.h"
#include "scene/ui/texture_rect.h"

namespace scroll_container_layout {

// Whether a bar takes room from the other axis, judged from the full
// container size. A reserved bar counts even when nothing overflows, so the
// minimum size does not change when it appears.
bool reserves_bar(ScrollContainer::ScrollMode in_mode, real_t in_content, real_t in_frame) {
	switch (in_mode) {
		case ScrollContainer::SCROLL_MODE_SHOW_ALWAYS:
		case ScrollContainer::SCROLL_MODE_RESERVE:
			return true;
		case ScrollContainer::SCROLL_MODE_AUTO:
		case ScrollContainer::SCROLL_MODE_MAXIMIZE_FIRST:
			return in_content > in_frame;
		default:
			return false;
	}
}

// Whether a bar is visible, judged from the window inside the margins. A
// reserved bar stays hidden until the content overflows.
bool shows_bar(ScrollContainer::ScrollMode in_mode, real_t in_content, real_t in_window) {
	switch (in_mode) {
		case ScrollContainer::SCROLL_MODE_SHOW_ALWAYS:
			return true;
		case ScrollContainer::SCROLL_MODE_AUTO:
		case ScrollContainer::SCROLL_MODE_RESERVE:
		case ScrollContainer::SCROLL_MODE_MAXIMIZE_FIRST:
			return in_content > in_window;
		default:
			return false;
	}
}

TextureRect *make_hint() {
	TextureRect *hint = heap_new(TextureRect);
	hint->set_expand_mode(TextureRect::EXPAND_IGNORE_SIZE);
	hint->set_mouse_filter(Control::MOUSE_FILTER_IGNORE);
	hint->set_use_parent_material(true);
	hint->hide();
	return hint;
}

} // namespace scroll_container_layout

void ScrollContainer::pin_edges(Control &in_control, const EdgePins &in_pins) {
	// Each call can push the opposite anchor, so the order is part of the result.
	in_control.set_anchor_and_offset(SIDE_LEFT, in_pins.left.anchor, in_pins.left.offset);
	in_control.set_anchor_and_offset(SIDE_RIGHT, in_pins.right.anchor, in_pins.right.offset);
	in_control.set_anchor_and_offset(SIDE_TOP, in_pins.top.anchor, in_pins.top.offset);
	in_control.set_anchor_and_offset(SIDE_BOTTOM, in_pins.bottom.anchor, in_pins.bottom.offset);
}

ScrollBar *ScrollContainer::get_bar(int in_axis) const {
	return in_axis == AXIS_X ? static_cast<ScrollBar *>(h_bar) : static_cast<ScrollBar *>(v_bar);
}

bool ScrollContainer::is_axis_enabled(int in_axis) const {
	return axis_modes[in_axis] != SCROLL_MODE_DISABLED;
}

// A bar can be moved out of the container, so having one is not enough.
bool ScrollContainer::owns_bar(int in_axis) const {
	const ScrollBar *bar = get_bar(in_axis);
	return bar && bar->get_parent() == this;
}

bool ScrollContainer::is_bar_in_use(int in_axis) const {
	return owns_bar(in_axis) && get_bar(in_axis)->is_visible();
}

// How much room a bar takes from the other axis: its own thickness and the gap
// between it and the content.
real_t ScrollContainer::get_bar_thickness(int in_axis) const {
	const int gap = in_axis == AXIS_X ? theme_cache.scrollbar_v_separation : theme_cache.scrollbar_h_separation;
	return get_bar(in_axis)->get_minimum_size()[1 - in_axis] + gap;
}

// The room taken from the content window by one bar. A theme margin that
// pushes the bar inward can take more than the bar itself.
int ScrollContainer::get_bar_room(int in_axis, const FrameMargins &in_frame) const {
	int room = int(get_bar_thickness(in_axis));
	const int bar_margin = in_axis == AXIS_X ? theme_cache.scrollbar_margin_bottom : theme_cache.scrollbar_margin_right;
	const real_t frame_edge = in_axis == AXIS_X ? in_frame.bottom : in_frame.right;

	if (bar_margin >= 0) {
		const int needed = bar_margin + room;
		if (needed > frame_edge) {
			room = int(needed - frame_edge);
		}
	}
	return room;
}

bool ScrollContainer::is_built_in_part(const Control *in_child) const {
	return in_child == h_bar || in_child == v_bar || in_child == focus_frame || in_child == start_hint || in_child == end_hint;
}

// The container's own bars, hints and focus frame are children too. Only the
// others hold content.
LocalVector<Control *> ScrollContainer::get_content_children(SortableVisibilityMode in_mode) const {
	LocalVector<Control *> content;
	for (Control *child : get_sortable_children(in_mode)) {
		if (!is_built_in_part(child)) {
			content.push_back(child);
		}
	}
	return content;
}

ScrollContainer::FrameMargins ScrollContainer::get_frame_margins() const {
	const Ref<StyleBox> &panel = theme_cache.panel_style;
	FrameMargins frame;
	frame.left = panel->get_margin(SIDE_LEFT);
	frame.top = panel->get_margin(SIDE_TOP);
	frame.right = panel->get_margin(SIDE_RIGHT);
	frame.bottom = panel->get_margin(SIDE_BOTTOM);

	if (focus_border_enabled) {
		// The border only grows a side whose panel margin is too small to hold it.
		const Ref<StyleBox> &border = theme_cache.focus_style;
		frame.left = MAX(frame.left, border->get_margin(SIDE_LEFT));
		frame.top = MAX(frame.top, border->get_margin(SIDE_TOP));
		frame.right = MAX(frame.right, border->get_margin(SIDE_RIGHT));
		frame.bottom = MAX(frame.bottom, border->get_margin(SIDE_BOTTOM));
	}
	return frame;
}

// The part of the container where content shows, excluding the bars. Revealing
// a control aims at this rectangle so the bars never hide it.
Rect2 ScrollContainer::get_local_visible_rect() const {
	const float side_margin = v_bar->is_visible() ? v_bar->get_size().x : 0.0f;
	const float bottom_margin = h_bar->is_visible() ? h_bar->get_size().y : 0.0f;

	const Point2 origin = Point2(is_layout_rtl() ? side_margin : 0.0f, 0.0f);
	const Size2 size = Size2(get_size().x - side_margin, get_size().y - bottom_margin);
	return Rect2(origin, size);
}

Size2 ScrollContainer::find_largest_child(Size2 (Control::*in_measure_child)() const) const {
	Size2 largest;
	for (Control *child : get_content_children(SortableVisibilityMode::VISIBLE)) {
		const Size2 measured = (child->*in_measure_child)();
		largest = largest.max(Size2(get_claimed_extent(*child, measured, AXIS_X), get_claimed_extent(*child, measured, AXIS_Y)));
	}
	return largest;
}

// Both size queries share this walk. It also refreshes scroll_extent, which the
// bars and hints read later, so it must run before they do.
Size2 ScrollContainer::measure(Size2 (Control::*in_measure_child)() const) const {
	scroll_extent = find_largest_child(in_measure_child);
	const Size2 frame_size = get_size();

	Size2 min_size;
	for (int axis = AXIS_X; axis <= AXIS_Y; axis++) {
		const ScrollMode mode = axis_modes[axis];
		if (mode != SCROLL_MODE_DISABLED && mode != SCROLL_MODE_MAXIMIZE_FIRST) {
			continue; // A scrolling axis can shrink to nothing.
		}

		min_size[axis] = scroll_extent[axis];
		if (mode == SCROLL_MODE_MAXIMIZE_FIRST) {
			const float max_extent = get_combined_maximum_size()[axis];
			min_size[axis] = max_extent >= 0 ? MIN(scroll_extent[axis], max_extent) : scroll_extent[axis];
		}

		const int cross = 1 - axis;
		if (scroll_container_layout::reserves_bar(axis_modes[cross], scroll_extent[cross], frame_size[cross]) && owns_bar(cross)) {
			min_size[axis] += get_bar_thickness(cross);
		}
	}

	const FrameMargins frame = get_frame_margins();
	min_size += frame.leading() + frame.trailing();
	return min_size;
}

Size2 ScrollContainer::get_minimum_size() const {
	return measure(&Control::get_bound_minimum_size);
}

Size2 ScrollContainer::get_desired_size() const {
	return measure(&Control::get_bound_desired_size);
}

Size2 ScrollContainer::get_inner_combined_maximum_size() const {
	Size2 max_size = Container::get_inner_combined_maximum_size();

	if (theme_cache.panel_style.is_valid()) {
		max_size -= theme_cache.panel_style->get_minimum_size();
	}

	// The constructor adds its bars one at a time, so either may not exist yet.
	for (int axis = AXIS_X; axis <= AXIS_Y; axis++) {
		if (get_bar(axis) && (is_bar_in_use(axis) || axis_modes[axis] == SCROLL_MODE_RESERVE)) {
			max_size[1 - axis] -= get_bar_thickness(axis);
		}
	}
	return max_size;
}

Rect2 ScrollContainer::get_child_rect(Control &in_child, const Size2 &in_room, const Point2 &in_origin) const {
	const Size2 min_size = in_child.get_combined_minimum_size();
	const Size2 max_size = in_child.get_combined_maximum_size();
	Rect2 rect = Rect2(-Size2(get_h_scroll(), get_v_scroll()), min_size);

	for (int axis = AXIS_X; axis <= AXIS_Y; axis++) {
		const BitField<SizeFlags> flags = axis == AXIS_X ? in_child.get_h_size_flags() : in_child.get_v_size_flags();
		if (!flags.has_flag(SIZE_EXPAND)) {
			continue;
		}

		rect.size[axis] = MAX(in_room[axis], min_size[axis]);
		if (max_size[axis] >= 0) {
			rect.size[axis] = MIN(rect.size[axis], max_size[axis]);
		}
	}

	rect.position += in_origin;
	rect.position = rect.position.floor();
	return rect;
}

void ScrollContainer::lay_out_content() {
	refresh_scroll_bars();
	refresh_scroll_hints();

	const FrameMargins frame = get_frame_margins();
	Size2 room = get_size();
	room -= frame.leading() + frame.trailing();
	Point2 origin = frame.leading();

	if (is_bar_in_use(AXIS_X) || axis_modes[AXIS_X] == SCROLL_MODE_RESERVE) {
		room.height -= get_bar_room(AXIS_X, frame);
	}
	if (is_bar_in_use(AXIS_Y) || axis_modes[AXIS_Y] == SCROLL_MODE_RESERVE) {
		const int width = get_bar_room(AXIS_Y, frame);
		room.width -= width;
		if (is_layout_rtl()) {
			origin.x += width; // The vertical bar sits on the left.
		}
	}

	for (Control *child : get_content_children(SortableVisibilityMode::VISIBLE_IN_TREE)) {
		fit_child_in_rect(child, get_child_rect(*child, room, origin));
	}

	if (focus_border_enabled) {
		focus_frame->set_position(Vector2(0, 0));
		focus_frame->set_size(get_size());
	}

	update_maximum_size();
	queue_redraw();
}

void ScrollContainer::refresh_scroll_bars() {
	const FrameMargins frame = get_frame_margins();
	Size2 host_window = get_size();
	host_window -= frame.leading() + frame.trailing();

	const Size2 bar_min_sizes[2] = { h_bar->get_bound_minimum_size(), v_bar->get_bound_minimum_size() };

	for (int axis = AXIS_X; axis <= AXIS_Y; axis++) {
		get_bar(axis)->set_visible(scroll_container_layout::shows_bar(axis_modes[axis], scroll_extent[axis], host_window[axis]));
	}

	for (int axis = AXIS_X; axis <= AXIS_Y; axis++) {
		// A visible bar on the other axis covers part of this axis.
		const int cross = 1 - axis;
		const real_t covered = is_bar_in_use(cross) ? bar_min_sizes[cross][axis] : 0;

		ScrollBar *bar = get_bar(axis);
		bar->set_max(scroll_extent[axis]);
		bar->set_page(is_bar_in_use(cross) ? host_window[axis] - covered : host_window[axis]);
	}

	// The bars are placed after this pass so the two of them do not overlap.
	bar_placement_pending = true;
	member_callable(this, &ScrollContainer::place_scroll_bars).call_deferred();
}

void ScrollContainer::place_scroll_bars() {
	if (!bar_placement_pending) {
		return;
	}

	const FrameMargins frame = get_frame_margins();
	const Size2 h_min = h_bar->is_visible() ? h_bar->get_bound_minimum_size() : Size2();
	const Size2 v_min = v_bar->is_visible() ? v_bar->get_bound_minimum_size() : Size2();
	const bool rtl = is_layout_rtl();

	// A theme margin below zero means "follow the frame".
	const int left = theme_cache.scrollbar_margin_left < 0 ? int(rtl ? frame.right : frame.left) : theme_cache.scrollbar_margin_left;
	const int right = theme_cache.scrollbar_margin_right < 0 ? int(rtl ? frame.left : frame.right) : theme_cache.scrollbar_margin_right;
	const int top = theme_cache.scrollbar_margin_top < 0 ? int(frame.top) : theme_cache.scrollbar_margin_top;
	// The bottom margin follows the panel only. A focus border does not lift the bar.
	const int bottom = theme_cache.scrollbar_margin_bottom < 0 ? int(theme_cache.panel_style->get_margin(SIDE_BOTTOM)) : theme_cache.scrollbar_margin_bottom;

	pin_edges(*h_bar, { EdgePin(ANCHOR_BEGIN, left), EdgePin(ANCHOR_END, -right - v_min.width), EdgePin(ANCHOR_END, -h_min.height - bottom), EdgePin(ANCHOR_END, -bottom) });
	pin_edges(*v_bar, { EdgePin(ANCHOR_END, -v_min.width - right), EdgePin(ANCHOR_END, -right), EdgePin(ANCHOR_BEGIN, top), EdgePin(ANCHOR_END, -h_min.height - bottom) });

	bar_placement_pending = false;
}

void ScrollContainer::queue_bar_placement() {
	bar_placement_pending = true;
	member_callable(this, is_ready() ? &ScrollContainer::lay_out_content : &ScrollContainer::place_scroll_bars).call_deferred();
}

void ScrollContainer::on_scroll_value_changed(float) {
	queue_sort();
}

void ScrollContainer::adopt_bar(ScrollBar *in_bar, const char *in_name) {
	in_bar->set_name(in_name);
	in_bar->set_use_parent_material(true);
	add_child(in_bar, false, INTERNAL_MODE_BACK);
	in_bar->connect(SCENE_NAME(value_changed), member_callable(this, &ScrollContainer::on_scroll_value_changed));
	in_bar->set_focus_mode(FOCUS_NONE);
}

bool ScrollContainer::is_focus_inside() const {
	const Control *focus_owner = get_viewport() ? get_viewport()->gui_get_focus_owner() : nullptr;
	return has_focus(true) || (focus_owner && focus_owner->has_focus(true) && is_ancestor_of(focus_owner));
}

void ScrollContainer::on_gui_focus_changed(Control *in_control) {
	if (follow_focus && is_ancestor_of(in_control)) {
		revealing_for_focus = true;
		ensure_control_visible(in_control);
		revealing_for_focus = false;
	}

	if (focus_border_enabled && focus_border_shown != is_focus_inside()) {
		queue_redraw();
	}
}

void ScrollContainer::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ACCESSIBILITY_UPDATE: {
			publish_accessibility();
		} break;

		case NOTIFICATION_THEME_CHANGED: {
			refresh_scroll_hints();
			queue_bar_placement();
			edge_scroll_border = get_theme_constant(CACHED_NAME("scroll_border"), CACHED_NAME("Tree"));
			edge_scroll_speed = get_theme_constant(CACHED_NAME("scroll_speed"), CACHED_NAME("Tree"));
			focus_frame->add_theme_style_override("panel", theme_cache.focus_style);
		} break;

		case NOTIFICATION_LAYOUT_DIRECTION_CHANGED:
		case NOTIFICATION_TRANSLATION_CHANGED: {
			queue_bar_placement();
		} break;

		case NOTIFICATION_START: {
			Viewport *viewport = get_viewport();
			RETURN_IF_NULL(viewport);
			viewport->connect("gui_focus_changed", member_callable(this, &ScrollContainer::on_gui_focus_changed));
			lay_out_content();
		} break;

		case NOTIFICATION_SORT_CHILDREN: {
			lay_out_content();
		} break;

		case NOTIFICATION_DRAW: {
			draw_style_box(theme_cache.panel_style, Rect2(Vector2(), get_size()));
			focus_border_shown = focus_border_enabled && is_focus_inside();
			focus_frame->set_visible(focus_border_shown);
		} break;

		case NOTIFICATION_DRAG_BEGIN: {
			on_drag_started();
		} break;

		case NOTIFICATION_DRAG_END: {
			set_internal_frame_enabled(false);
		} break;

		case NOTIFICATION_INTERNAL_FRAME: {
			scroll_near_edge();
			advance_touch_drag();
		} break;
	}
}

void ScrollContainer::set_h_scroll(int in_pos_arg) {
	move_bar_to(AXIS_X, in_pos_arg);
}

int ScrollContainer::get_h_scroll() const {
	return int(h_bar->get_value());
}

void ScrollContainer::set_v_scroll(int in_pos_arg) {
	move_bar_to(AXIS_Y, in_pos_arg);
}

int ScrollContainer::get_v_scroll() const {
	return int(v_bar->get_value());
}

// Moving the content by code ends any finger drag in progress.
void ScrollContainer::move_bar_to(int in_axis, int in_value) {
	get_bar(in_axis)->set_value(in_value);
	cancel_touch_drag();
}

void ScrollContainer::set_horizontal_custom_step(float in_custom_step) {
	h_bar->set_custom_step(in_custom_step);
}

float ScrollContainer::get_horizontal_custom_step() const {
	return h_bar->get_custom_step();
}

void ScrollContainer::set_vertical_custom_step(float in_custom_step) {
	v_bar->set_custom_step(in_custom_step);
}

float ScrollContainer::get_vertical_custom_step() const {
	return v_bar->get_custom_step();
}

void ScrollContainer::set_scroll_mode(int in_axis, ScrollMode in_mode) {
	if (axis_modes[in_axis] == in_mode) {
		return;
	}

	axis_modes[in_axis] = in_mode;
	update_minimum_size();
	queue_sort();
}

void ScrollContainer::set_horizontal_scroll_mode(ScrollMode in_mode) {
	set_scroll_mode(AXIS_X, in_mode);
}

ScrollContainer::ScrollMode ScrollContainer::get_horizontal_scroll_mode() const {
	return axis_modes[AXIS_X];
}

void ScrollContainer::set_vertical_scroll_mode(ScrollMode in_mode) {
	set_scroll_mode(AXIS_Y, in_mode);
}

ScrollContainer::ScrollMode ScrollContainer::get_vertical_scroll_mode() const {
	return axis_modes[AXIS_Y];
}

void ScrollContainer::set_scroll_horizontal_by_default(bool in_enable) {
	scroll_horizontal_by_default = in_enable;
}

bool ScrollContainer::is_scroll_horizontal_by_default() const {
	return scroll_horizontal_by_default;
}

void ScrollContainer::set_deadzone(int in_deadzone) {
	drag_deadzone = in_deadzone;
}

int ScrollContainer::get_deadzone() const {
	return drag_deadzone;
}

void ScrollContainer::set_scroll_hint_mode(ScrollHintMode in_mode) {
	if (scroll_hint_mode == in_mode) {
		return;
	}

	scroll_hint_mode = in_mode;
	refresh_scroll_hints();
}

ScrollContainer::ScrollHintMode ScrollContainer::get_scroll_hint_mode() const {
	return scroll_hint_mode;
}

void ScrollContainer::set_tile_scroll_hint(bool in_enable) {
	if (tile_scroll_hint == in_enable) {
		return;
	}

	const TextureRect::StretchMode stretch = in_enable ? TextureRect::STRETCH_TILE : TextureRect::STRETCH_SCALE;
	start_hint->set_stretch_mode(stretch);
	end_hint->set_stretch_mode(stretch);

	tile_scroll_hint = in_enable;
}

bool ScrollContainer::is_scroll_hint_tiled() {
	return tile_scroll_hint;
}

bool ScrollContainer::is_following_focus() const {
	return follow_focus;
}

void ScrollContainer::set_follow_focus(bool in_follow) {
	follow_focus = in_follow;
}

void ScrollContainer::set_scroll_on_drag_hover(bool in_scroll) {
	edge_scroll_enabled = in_scroll;
}

HScrollBar *ScrollContainer::get_h_scroll_bar() {
	return h_bar;
}

VScrollBar *ScrollContainer::get_v_scroll_bar() {
	return v_bar;
}

PackedStringArray ScrollContainer::get_configuration_warnings() const {
	PackedStringArray warnings = Container::get_configuration_warnings();

	if (get_content_children(SortableVisibilityMode::VISIBLE).size() != 1) {
		warnings.push_back(RTR("ScrollContainer is intended to work with a single child control.\nUse a container as child (VBox, HBox, etc.), or a Control and set the custom minimum size manually."));
	}
	return warnings;
}

void ScrollContainer::set_draw_focus_border(bool in_draw) {
	if (focus_border_enabled == in_draw) {
		return;
	}

	focus_border_enabled = in_draw;
	if (is_ready()) {
		lay_out_content();
	}
}

bool ScrollContainer::get_draw_focus_border() {
	return focus_border_enabled;
}

void ScrollContainer::register_members() {
	// The order of these calls is the order of the methods in the API dump.
	ClassRegistry::bind_method(D_METHOD("set_h_scroll", "value"), &ScrollContainer::set_h_scroll);
	ClassRegistry::bind_method(D_METHOD("get_h_scroll"), &ScrollContainer::get_h_scroll);

	ClassRegistry::bind_method(D_METHOD("set_v_scroll", "value"), &ScrollContainer::set_v_scroll);
	ClassRegistry::bind_method(D_METHOD("get_v_scroll"), &ScrollContainer::get_v_scroll);

	ClassRegistry::bind_method(D_METHOD("set_horizontal_custom_step", "value"), &ScrollContainer::set_horizontal_custom_step);
	ClassRegistry::bind_method(D_METHOD("get_horizontal_custom_step"), &ScrollContainer::get_horizontal_custom_step);

	ClassRegistry::bind_method(D_METHOD("set_vertical_custom_step", "value"), &ScrollContainer::set_vertical_custom_step);
	ClassRegistry::bind_method(D_METHOD("get_vertical_custom_step"), &ScrollContainer::get_vertical_custom_step);

	ClassRegistry::bind_method(D_METHOD("set_horizontal_scroll_mode", "enable"), &ScrollContainer::set_horizontal_scroll_mode);
	ClassRegistry::bind_method(D_METHOD("get_horizontal_scroll_mode"), &ScrollContainer::get_horizontal_scroll_mode);

	ClassRegistry::bind_method(D_METHOD("set_vertical_scroll_mode", "enable"), &ScrollContainer::set_vertical_scroll_mode);
	ClassRegistry::bind_method(D_METHOD("get_vertical_scroll_mode"), &ScrollContainer::get_vertical_scroll_mode);

	ClassRegistry::bind_method(D_METHOD("set_scroll_horizontal_by_default", "enable"), &ScrollContainer::set_scroll_horizontal_by_default);
	ClassRegistry::bind_method(D_METHOD("is_scroll_horizontal_by_default"), &ScrollContainer::is_scroll_horizontal_by_default);

	ClassRegistry::bind_method(D_METHOD("set_deadzone", "deadzone"), &ScrollContainer::set_deadzone);
	ClassRegistry::bind_method(D_METHOD("get_deadzone"), &ScrollContainer::get_deadzone);

	ClassRegistry::bind_method(D_METHOD("set_scroll_hint_mode", "scroll_hint_mode"), &ScrollContainer::set_scroll_hint_mode);
	ClassRegistry::bind_method(D_METHOD("get_scroll_hint_mode"), &ScrollContainer::get_scroll_hint_mode);

	ClassRegistry::bind_method(D_METHOD("set_tile_scroll_hint", "tile_scroll_hint"), &ScrollContainer::set_tile_scroll_hint);
	ClassRegistry::bind_method(D_METHOD("is_scroll_hint_tiled"), &ScrollContainer::is_scroll_hint_tiled);

	ClassRegistry::bind_method(D_METHOD("set_follow_focus", "enabled"), &ScrollContainer::set_follow_focus);
	ClassRegistry::bind_method(D_METHOD("is_following_focus"), &ScrollContainer::is_following_focus);

	ClassRegistry::bind_method(D_METHOD("get_h_scroll_bar"), &ScrollContainer::get_h_scroll_bar);
	ClassRegistry::bind_method(D_METHOD("get_v_scroll_bar"), &ScrollContainer::get_v_scroll_bar);
	ClassRegistry::bind_method(D_METHOD("ensure_control_visible", "control"), &ScrollContainer::ensure_control_visible);

	ClassRegistry::bind_method(D_METHOD("set_draw_focus_border", "draw"), &ScrollContainer::set_draw_focus_border);
	ClassRegistry::bind_method(D_METHOD("get_draw_focus_border"), &ScrollContainer::get_draw_focus_border);

	ADD_SIGNAL(MethodInfo("scroll_started"));
	ADD_SIGNAL(MethodInfo("scroll_ended"));

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "follow_focus"), "set_follow_focus", "is_following_focus");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "draw_focus_border"), "set_draw_focus_border", "get_draw_focus_border");

	ADD_GROUP("Scrollbar", "");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "scroll_horizontal", PROPERTY_HINT_NONE, "suffix:px"), "set_h_scroll", "get_h_scroll");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "scroll_vertical", PROPERTY_HINT_NONE, "suffix:px"), "set_v_scroll", "get_v_scroll");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "scroll_horizontal_custom_step", PROPERTY_HINT_RANGE, "-1,4096,suffix:px"), "set_horizontal_custom_step", "get_horizontal_custom_step");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "scroll_vertical_custom_step", PROPERTY_HINT_RANGE, "-1,4096,suffix:px"), "set_vertical_custom_step", "get_vertical_custom_step");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "horizontal_scroll_mode", PROPERTY_HINT_ENUM, "Disabled,Auto,Always Show,Never Show,Reserve,Maximize First"), "set_horizontal_scroll_mode", "get_horizontal_scroll_mode");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "vertical_scroll_mode", PROPERTY_HINT_ENUM, "Disabled,Auto,Always Show,Never Show,Reserve,Maximize First"), "set_vertical_scroll_mode", "get_vertical_scroll_mode");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "scroll_horizontal_by_default"), "set_scroll_horizontal_by_default", "is_scroll_horizontal_by_default");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "scroll_deadzone"), "set_deadzone", "get_deadzone");

	ADD_GROUP("Scroll Hint", "");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "scroll_hint_mode", PROPERTY_HINT_ENUM, "Disabled,All,Top and Left,Bottom and Right,Top and Bottom,Left and Right,Top,Bottom,Left,Right"), "set_scroll_hint_mode", "get_scroll_hint_mode");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "tile_scroll_hint"), "set_tile_scroll_hint", "is_scroll_hint_tiled");

	BIND_ENUM_VALUE(SCROLL_MODE_DISABLED);
	BIND_ENUM_VALUE(SCROLL_MODE_AUTO);
	BIND_ENUM_VALUE(SCROLL_MODE_SHOW_ALWAYS);
	BIND_ENUM_VALUE(SCROLL_MODE_SHOW_NEVER);
	BIND_ENUM_VALUE(SCROLL_MODE_RESERVE);
	BIND_ENUM_VALUE(SCROLL_MODE_MAXIMIZE_FIRST);

	BIND_ENUM_VALUE(SCROLL_HINT_MODE_DISABLED);
	BIND_ENUM_VALUE(SCROLL_HINT_MODE_ALL);
	BIND_ENUM_VALUE(SCROLL_HINT_MODE_TOP_AND_LEFT);
	BIND_ENUM_VALUE(SCROLL_HINT_MODE_BOTTOM_AND_RIGHT);
	BIND_ENUM_VALUE(SCROLL_HINT_MODE_TOP_AND_BOTTOM);
	BIND_ENUM_VALUE(SCROLL_HINT_MODE_LEFT_AND_RIGHT);
	BIND_ENUM_VALUE(SCROLL_HINT_MODE_TOP);
	BIND_ENUM_VALUE(SCROLL_HINT_MODE_BOTTOM);
	BIND_ENUM_VALUE(SCROLL_HINT_MODE_LEFT);
	BIND_ENUM_VALUE(SCROLL_HINT_MODE_RIGHT);

	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, ScrollContainer, scrollbar_margin_left);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, ScrollContainer, scrollbar_margin_top);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, ScrollContainer, scrollbar_margin_right);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, ScrollContainer, scrollbar_margin_bottom);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, ScrollContainer, scrollbar_h_separation);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, ScrollContainer, scrollbar_v_separation);

	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_STYLEBOX, ScrollContainer, panel_style, "panel");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_STYLEBOX, ScrollContainer, focus_style, "focus");

	BIND_THEME_ITEM(Theme::DATA_TYPE_ICON, ScrollContainer, scroll_hint_vertical);
	BIND_THEME_ITEM(Theme::DATA_TYPE_ICON, ScrollContainer, scroll_hint_horizontal);

	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, ScrollContainer, scroll_hint_vertical_color);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, ScrollContainer, scroll_hint_horizontal_color);

	DEFINE_PROJECT_SETTING("gui/common/default_scroll_deadzone", 0);
}

ScrollContainer::ScrollContainer() {
	start_hint = scroll_container_layout::make_hint();
	add_child(start_hint, false, INTERNAL_MODE_BACK);

	end_hint = scroll_container_layout::make_hint();
	add_child(end_hint, false, INTERNAL_MODE_BACK);

	h_bar = heap_new(HScrollBar);
	adopt_bar(h_bar, "_h_scroll");

	v_bar = heap_new(VScrollBar);
	adopt_bar(v_bar, "_v_scroll");

	// The focus border is a child panel and not drawn by this control. Content and border would
	// otherwise share this canvas item and the content would cover the border. Drawing without
	// clipping would reach over other canvas items instead.
	focus_frame = heap_new(PanelContainer);
	focus_frame->set_name("_focus");
	focus_frame->set_mouse_filter(MOUSE_FILTER_IGNORE);
	focus_frame->set_focus_mode(FOCUS_NONE);
	focus_frame->set_visible(focus_border_enabled);
	add_child(focus_frame, false, INTERNAL_MODE_BACK);

	drag_deadzone = GET_PROJECT_SETTING_CACHED(int, "gui/common/default_scroll_deadzone");

	set_clip_contents(true);
	set_propagate_maximum_size(false);
}
