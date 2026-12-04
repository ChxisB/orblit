/**************************************************************************/
/*  scroll_container_input.cpp                                            */

#include "core/input/input_event.h"
#include "core/math/math_funcs.h"
#include "core/object/callable_mp.h"
#include "scene/stage/viewport.h"
#include "scene/ui/scroll_container.h"
#include "systems/display/accessibility_system.h"

namespace scroll_container_input {

// A wheel button names an axis and a direction along it.
struct WheelStep {
	int axis;
	double direction;
};

// A button that is not a wheel button gets direction 0.
WheelStep decode_wheel(MouseButton in_button) {
	switch (in_button) {
		case MouseButton::WHEEL_UP:
			return { Vector2::AXIS_Y, -1 };
		case MouseButton::WHEEL_DOWN:
			return { Vector2::AXIS_Y, 1 };
		case MouseButton::WHEEL_LEFT:
			return { Vector2::AXIS_X, -1 };
		case MouseButton::WHEEL_RIGHT:
			return { Vector2::AXIS_X, 1 };
		default:
			return { Vector2::AXIS_Y, 0 };
	}
}

// How far the pointer is inside the border zone at one end of an axis.
// Negative near the start, positive near the end, zero anywhere else.
real_t edge_push(real_t in_pos, real_t in_extent, int in_border) {
	const real_t from_start = Math::abs(in_pos);
	const real_t from_end = Math::abs(in_pos - in_extent);
	if (from_start < from_end && from_start < in_border) {
		return in_pos - in_border;
	}
	if (from_end < in_border) {
		return in_pos - (in_extent - in_border);
	}
	return 0;
}

// Clamps a position to [0, in_limit]. Returns true when it had to move it.
bool pin_to_range(real_t &r_pos, double in_limit) {
	bool pinned = false;
	if (r_pos < 0) {
		r_pos = 0;
		pinned = true;
	}
	if (r_pos > in_limit) {
		r_pos = in_limit;
		pinned = true;
	}
	return pinned;
}

// Slows a coasting speed by a fixed deceleration. Returns true once the
// speed has run out.
bool brake(real_t &r_speed, double in_delta) {
	const float sign = r_speed < 0 ? -1 : 1;
	float magnitude = Math::abs(r_speed);
	magnitude -= 1000 * in_delta;
	r_speed = sign * magnitude;
	return magnitude < 0;
}

} // namespace scroll_container_input

void ScrollContainer::gui_input(const Ref<InputEvent> &in_gui_input) {
	RETURN_IF(in_gui_input.is_null());

	const BarValues before = read_bar_values();
	// Events that the engine emulated from another input kind are skipped.
	// The original event does the scrolling.
	const bool is_original = in_gui_input->get_device() != InputEvent::DEVICE_ID_EMULATION;

	Ref<InputEventMouseButton> mouse_button = in_gui_input;
	if (mouse_button.is_valid() && is_original) {
		if (mouse_button->is_pressed()) {
			scroll_with_wheel(mouse_button);
			accept_if_moved(before);
		}
		return;
	}

	Ref<InputEventScreenTouch> touch = in_gui_input;
	if (touch.is_valid() && is_original) {
		handle_touch(touch, before);
		return;
	}

	Ref<InputEventScreenDrag> drag = in_gui_input;
	if (drag.is_valid() && is_original) {
		follow_finger(drag);
		accept_if_moved(before);
		return;
	}

	Ref<InputEventPanGesture> pan = in_gui_input;
	if (pan.is_valid()) {
		pan_with_gesture(pan);
		accept_if_moved(before);
	}
}

ScrollContainer::BarValues ScrollContainer::read_bar_values() const {
	return { h_bar->get_value(), v_bar->get_value() };
}

// Accepting the event stops it from also reaching a parent that scrolls.
void ScrollContainer::accept_if_moved(const BarValues &in_before) {
	if (v_bar->get_value() != in_before.v || h_bar->get_value() != in_before.h) {
		accept_event();
	}
}

// A wheel button scrolls the axis it is named for. Shift, or the
// horizontal-by-default setting, sends it to the other axis. So does a bar
// that its mode would normally show but that is hidden for lack of content.
void ScrollContainer::scroll_with_wheel(const Ref<InputEventMouseButton> &in_event) {
	const scroll_container_input::WheelStep wheel = scroll_container_input::decode_wheel(in_event->get_button_index());
	RETURN_IF(wheel.direction == 0);

	const int other = 1 - wheel.axis;
	const bool swap_axes = scroll_horizontal_by_default != in_event->is_shift_pressed();
	const bool bar_hidden = !get_bar(wheel.axis)->is_visible() && axis_modes[wheel.axis] != SCROLL_MODE_SHOW_NEVER;

	int axis = wheel.axis;
	if ((is_axis_enabled(other) && swap_axes) || bar_hidden) {
		axis = other;
	} else if (!is_axis_enabled(wheel.axis)) {
		return;
	}

	ScrollBar *bar = get_bar(axis);
	bar->scroll(wheel.direction * bar->get_page() / ScrollBar::PAGE_DIVISOR * in_event->get_factor());
}

void ScrollContainer::handle_touch(const Ref<InputEventScreenTouch> &in_event, const BarValues &in_before) {
	if (in_event->is_pressed()) {
		if (touch_drag.active) {
			cancel_touch_drag();
		}
		touch_drag.begin(Vector2(in_before.h, in_before.v));
		set_internal_frame_enabled(true);
		return;
	}

	if (!touch_drag.active) {
		return;
	}
	// Lifting the finger while it is moving hands the speed over to coasting.
	if (in_event->is_canceled() || touch_drag.speed == Vector2()) {
		cancel_touch_drag();
	} else {
		touch_drag.coasting = true;
	}
}

bool ScrollContainer::has_left_deadzone() const {
	const bool moved_x = is_axis_enabled(AXIS_X) && Math::abs(touch_drag.travelled.x) > drag_deadzone;
	const bool moved_y = is_axis_enabled(AXIS_Y) && Math::abs(touch_drag.travelled.y) > drag_deadzone;
	return moved_x || moved_y;
}

void ScrollContainer::follow_finger(const Ref<InputEventScreenDrag> &in_event) {
	if (!touch_drag.active || touch_drag.coasting) {
		return;
	}

	const Vector2 motion = in_event->get_relative();
	touch_drag.travelled -= motion;
	if (!touch_drag.past_deadzone && !has_left_deadzone()) {
		return;
	}

	if (!touch_drag.past_deadzone) {
		propagate_notification(NOTIFICATION_SCROLL_BEGIN);
		emit_signal(CACHED_NAME("scroll_started"));
		touch_drag.past_deadzone = true;
		// Counting from here keeps the content from jumping by the deadzone.
		touch_drag.travelled = -motion;
	}

	const Vector2 target = touch_drag.start_scroll + touch_drag.travelled;
	for (int axis = AXIS_X; axis <= AXIS_Y; axis++) {
		if (is_axis_enabled(axis)) {
			get_bar(axis)->scroll_to(target[axis]);
		} else {
			touch_drag.travelled[axis] = 0;
		}
	}
	touch_drag.idle_time = 0;
}

void ScrollContainer::pan_with_gesture(const Ref<InputEventPanGesture> &in_event) {
	const Vector2 delta = in_event->get_delta();
	if (is_axis_enabled(AXIS_X)) {
		h_bar->scroll(delta.x);
	}
	if (is_axis_enabled(AXIS_Y)) {
		v_bar->scroll(delta.y);
	}
}

// The drag state is cleared before the end signal goes out, so a handler
// that moves the content again does not end the same drag twice.
void ScrollContainer::cancel_touch_drag() {
	set_internal_frame_enabled(false);
	const bool was_scrolling = touch_drag.past_deadzone;
	touch_drag = TouchDrag();

	if (was_scrolling) {
		emit_signal(CACHED_NAME("scroll_ended"));
		propagate_notification(NOTIFICATION_SCROLL_END);
	}
}

// Needs the per-frame notification to watch the pointer near the edges.
void ScrollContainer::on_drag_started() {
	if (!edge_scroll_enabled || !is_visible_in_stage()) {
		return;
	}
	// A dragged tab never scrolls the container.
	const Dictionary drag_data = get_viewport()->gui_get_drag_data();
	if (drag_data.get("type", "").operator String() != "tab") {
		set_internal_frame_enabled(true);
	}
}

// While something is dragged over the border of the container, the content
// scrolls toward that border.
void ScrollContainer::scroll_near_edge() {
	if (!edge_scroll_enabled || !get_viewport()->gui_is_dragging()) {
		return;
	}

	const Point2 pointer = get_viewport()->get_mouse_position() - get_global_position();
	const Rect2 zone = Rect2(Point2(), get_transform().get_scale() * get_size()).grow(edge_scroll_border);
	if (!zone.has_point(pointer)) {
		return;
	}

	Point2 shift(scroll_container_input::edge_push(pointer.x, get_size().width, edge_scroll_border),
			scroll_container_input::edge_push(pointer.y, get_size().height, edge_scroll_border));
	shift *= edge_scroll_speed * get_frame_delta();
	shift += Point2(get_h_scroll(), get_v_scroll());
	h_bar->set_value(shift.x);
	v_bar->set_value(shift.y);
}

void ScrollContainer::advance_touch_drag() {
	if (!touch_drag.active) {
		return;
	}
	if (touch_drag.coasting) {
		coast();
	} else {
		sample_finger_speed();
	}
}

// Measures the finger speed that coasting will start from. A new sample is
// taken at the first frame and again after the finger has rested briefly.
void ScrollContainer::sample_finger_speed() {
	if (touch_drag.idle_time == 0 || touch_drag.idle_time > 0.1) {
		const Vector2 moved = touch_drag.travelled - touch_drag.sampled_travel;
		touch_drag.sampled_travel = touch_drag.travelled;
		touch_drag.speed = moved / get_frame_delta();
	}
	touch_drag.idle_time += get_frame_delta();
}

// Keeps moving at the release speed, slowing down each frame. The drag ends
// when both axes have stopped, either at an end of the content or by speed.
void ScrollContainer::coast() {
	Vector2 pos = Vector2(h_bar->get_value(), v_bar->get_value());
	pos += touch_drag.speed * get_frame_delta();

	bool h_stopped = scroll_container_input::pin_to_range(pos.x, h_bar->get_max() - h_bar->get_page());
	bool v_stopped = scroll_container_input::pin_to_range(pos.y, v_bar->get_max() - v_bar->get_page());

	if (is_axis_enabled(AXIS_X)) {
		h_bar->scroll_to(pos.x);
	}
	if (is_axis_enabled(AXIS_Y)) {
		v_bar->scroll_to(pos.y);
	}

	h_stopped = scroll_container_input::brake(touch_drag.speed.x, get_frame_delta()) || h_stopped;
	v_stopped = scroll_container_input::brake(touch_drag.speed.y, get_frame_delta()) || v_stopped;
	if (h_stopped && v_stopped) {
		cancel_touch_drag();
	}
}

void ScrollContainer::publish_accessibility() {
	const RID element = get_accessibility_element();
	RETURN_IF(element.is_null());

	using Action = AccessibilitySystemEnums::AccessibilityAction;
	using Role = AccessibilitySystemEnums::AccessibilityRole;
	struct ActionBinding {
		Action action;
		Callable handler;
	};
	const ActionBinding bindings[] = {
		{ Action::ACTION_SCROLL_DOWN, member_callable(this, &ScrollContainer::on_accessibility_scroll_down) },
		{ Action::ACTION_SCROLL_LEFT, member_callable(this, &ScrollContainer::on_accessibility_scroll_left) },
		{ Action::ACTION_SCROLL_RIGHT, member_callable(this, &ScrollContainer::on_accessibility_scroll_right) },
		{ Action::ACTION_SCROLL_UP, member_callable(this, &ScrollContainer::on_accessibility_scroll_up) },
		{ Action::ACTION_SET_SCROLL_OFFSET, member_callable(this, &ScrollContainer::on_accessibility_set_offset) },
	};

	AccessibilitySystem *accessibility = AccessibilitySystem::get_singleton();
	accessibility->update_set_role(element, is_accessibility_region() ? Role::ROLE_REGION : Role::ROLE_SCROLL_VIEW);
	for (const ActionBinding &binding : bindings) {
		accessibility->update_add_action(element, binding.action, binding.handler);
	}
}

// A scroll unit of one item moves by an eighth of a page, the same step as a
// wheel notch. Any other unit moves by a whole page.
void ScrollContainer::scroll_for_accessibility(int in_axis, double in_direction, const Variant &in_unit) {
	ScrollBar *bar = get_bar(in_axis);
	const bool by_item = (AccessibilitySystemEnums::AccessibilityScrollUnit)in_unit == AccessibilitySystemEnums::SCROLL_UNIT_ITEM;
	const double step = by_item ? bar->get_page() / ScrollBar::PAGE_DIVISOR : bar->get_page();
	bar->set_value(bar->get_value() + in_direction * step);
}

void ScrollContainer::on_accessibility_scroll_up(const Variant &in_unit) {
	scroll_for_accessibility(AXIS_Y, -1, in_unit);
}

void ScrollContainer::on_accessibility_scroll_down(const Variant &in_unit) {
	scroll_for_accessibility(AXIS_Y, 1, in_unit);
}

void ScrollContainer::on_accessibility_scroll_left(const Variant &in_unit) {
	scroll_for_accessibility(AXIS_X, -1, in_unit);
}

void ScrollContainer::on_accessibility_scroll_right(const Variant &in_unit) {
	scroll_for_accessibility(AXIS_X, 1, in_unit);
}

void ScrollContainer::on_accessibility_set_offset(const Variant &in_offset) {
	const Point2 offset = in_offset;
	h_bar->set_value(offset.x);
	v_bar->set_value(offset.y);
}
