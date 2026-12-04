/**************************************************************************/
/*  scroll_bar_input.cpp                                                  */

#include "core/object/callable_mp.h"
#include "scene/ui/scroll_bar.h"

namespace scroll_bar_input {

constexpr int ANY_ORIENTATION = -1;

// One keyboard action and what it does to the bar. Direction -1 moves
// towards the minimum and +1 towards the maximum.
struct KeyMove {
	const char *action;
	int orientation;
	int direction;
	bool to_limit;
};

// Arrow keys only work along the bar's own axis. Home and End work on both.
// The first action that matches the event wins.
constexpr KeyMove KEY_MOVES[] = {
	{ "ui_left", HORIZONTAL, -1, false },
	{ "ui_right", HORIZONTAL, 1, false },
	{ "ui_up", VERTICAL, -1, false },
	{ "ui_down", VERTICAL, 1, false },
	{ "ui_home", ANY_ORIENTATION, -1, true },
	{ "ui_end", ANY_ORIENTATION, 1, true },
};

} // namespace scroll_bar_input

void ScrollBar::gui_input(const Ref<InputEvent> &in_event) {
	RETURN_IF(in_event.is_null());

	const Ref<InputEventPanGesture> pan = in_event;
	if (pan.is_valid()) {
		accept_event();
		scroll_by_pan(pan->get_delta());
		return;
	}

	const Ref<InputEventMouseButton> button = in_event;
	if (button.is_valid()) {
		handle_mouse_button(button);
		return;
	}

	const Ref<InputEventMouseMotion> motion = in_event;
	if (motion.is_valid()) {
		accept_event();
		const double offset = motion->get_position()[orientation];
		if (grabber_drag.active) {
			drag_grabber_to(offset);
		} else {
			update_hover(offset);
		}
		return;
	}

	if (in_event->is_pressed()) {
		apply_key_action(in_event);
	}
}

void ScrollBar::handle_mouse_button(const Ref<InputEventMouseButton> &in_button) {
	accept_event();

	const MouseButton index = in_button->get_button_index();
	if (index == MouseButton::WHEEL_DOWN || index == MouseButton::WHEEL_UP) {
		if (in_button->is_pressed()) {
			scroll_by_wheel(in_button, index == MouseButton::WHEEL_DOWN ? 1 : -1);
		}
		return;
	}
	if (index != MouseButton::LEFT) {
		return;
	}

	if (!in_button->is_pressed()) {
		release_buttons();
		return;
	}

	const double offset = in_button->get_position()[orientation];
	const HoverPart part = get_part_at(offset);
	if (part == HOVER_TRACK) {
		press_track(offset);
	} else {
		press_arrow(part == HOVER_INCREMENT ? 1 : -1);
	}
}

// Horizontal bars also follow a vertical pan when the gesture has no
// horizontal motion, so a plain two-finger swipe scrolls them.
void ScrollBar::scroll_by_pan(const Vector2 &in_delta) {
	float amount = in_delta[orientation];
	if (amount == 0 && orientation == HORIZONTAL) {
		amount = in_delta.y;
	}

	if (amount < 0) {
		scroll(-MAX(Math::abs(amount), get_step()));
	} else if (amount > 0) {
		scroll(MAX(amount, get_step()));
	}
}

// A wheel notch moves by an eighth of a page. Without a page it moves by a
// sixteenth of the range.
void ScrollBar::scroll_by_wheel(const Ref<InputEventMouseButton> &in_button, int in_direction) {
	const double notch = (get_page() != 0.0 ? get_page() / PAGE_DIVISOR : (get_max() - get_min()) / 16.0) * in_button->get_factor();
	const double previous = get_value();
	scroll(in_direction * MAX(notch, get_step()));
	// An unchanged value means the bar was already at that end.
	play_value_sound(!Math::is_equal_approx(get_value(), previous));
}

void ScrollBar::press_arrow(int in_direction) {
	(in_direction < 0 ? decrement_held : increment_held) = true;
	play_value_sound(!Math::is_equal_approx(get_value(), in_direction < 0 ? get_min() : get_max()));
	scroll(in_direction * get_click_step());
	queue_redraw();
}

// A press on the track either grabs the grabber or pages towards the press.
void ScrollBar::press_track(double in_offset) {
	const double grabber_start = get_grabber_offset();
	const double grabber_length = get_grabber_size();

	double offset = get_track_offset(in_offset);
	if (offset < grabber_start) {
		page_towards(-1);
		return;
	}

	offset -= grabber_start;
	if (offset < grabber_length) {
		begin_grabber_drag(grabber_start + offset);
	} else {
		page_towards(1);
	}
}

void ScrollBar::begin_grabber_drag(double in_grab_point) {
	if (!grabber_drag.active) {
		play_theme_sound(theme_cache.drag_started_sound);
	}
	grabber_drag.active = true;
	grabber_drag.start_offset = in_grab_point;
	grabber_drag.start_ratio = get_as_ratio();
	queue_redraw();
}

// Pages by one page, or by a sixteenth of the range when there is no page.
// While a smooth scroll is running, repeated clicks stack on its target.
void ScrollBar::page_towards(int in_direction) {
	const double upper_limit = get_max() - get_page();
	if (smooth.active) {
		smooth.target = CLAMP(smooth.target + in_direction * get_page(), get_min(), upper_limit);
	} else {
		const double change = get_page() != 0.0 ? get_page() : (get_max() - get_min()) / 16.0;
		smooth.target = CLAMP(get_value() + in_direction * change, get_min(), upper_limit);
	}

	play_theme_sound(theme_cache.value_changed_sound);

	if (smooth_scroll_enabled) {
		smooth.active = true;
		set_internal_frame_enabled(true);
	} else {
		scroll_to(smooth.target);
	}
}

void ScrollBar::release_buttons() {
	increment_held = false;
	decrement_held = false;

	if (grabber_drag.active) {
		play_theme_sound(theme_cache.drag_ended_sound);
	}
	grabber_drag.active = false;
	queue_redraw();
}

// The grabber follows the pointer by the distance moved since the press,
// measured as a share of the track.
void ScrollBar::drag_grabber_to(double in_offset) {
	const double moved = (get_track_offset(in_offset) - grabber_drag.start_offset) / get_area_size();
	const double previous = get_value();
	set_as_ratio(grabber_drag.start_ratio + moved);
	emit_scrolling_if_moved(previous);
}

void ScrollBar::update_hover(double in_offset) {
	const HoverPart part = get_part_at(in_offset);
	if (part != hover) {
		hover = part;
		queue_redraw();
	}
}

void ScrollBar::apply_key_action(const Ref<InputEvent> &in_event) {
	for (const scroll_bar_input::KeyMove &move : scroll_bar_input::KEY_MOVES) {
		if (!in_event->is_action(move.action, true)) {
			continue;
		}
		if (move.orientation != scroll_bar_input::ANY_ORIENTATION && move.orientation != orientation) {
			return;
		}

		const double limit = move.direction < 0 ? get_min() : get_max();
		play_value_sound(!Math::is_equal_approx(get_value(), limit));
		if (move.to_limit) {
			scroll_to(limit);
		} else {
			scroll(move.direction * get_click_step());
		}
		return;
	}
}

void ScrollBar::attach_touch_source() {
	if (has_entity(touch_source_path)) {
		touch_source = Object::cast_to<Control>(get_entity(touch_source_path));
	}
	if (touch_source == nullptr) {
		return;
	}

	touch_source->connect(SCENE_NAME(gui_input), member_callable(this, &ScrollBar::on_touch_source_input));
	touch_source->connect(SCENE_NAME(stage_exiting), member_callable(this, &ScrollBar::on_touch_source_exit), CONNECT_ONE_SHOT);
}

void ScrollBar::detach_touch_source() {
	if (touch_source) {
		touch_source->disconnect(SCENE_NAME(gui_input), member_callable(this, &ScrollBar::on_touch_source_input));
		touch_source->disconnect(SCENE_NAME(stage_exiting), member_callable(this, &ScrollBar::on_touch_source_exit));
	}
	touch_source = nullptr;
}

// The exit connection is one-shot, so only the input connection is left to remove.
void ScrollBar::on_touch_source_exit() {
	if (touch_source) {
		touch_source->disconnect(SCENE_NAME(gui_input), member_callable(this, &ScrollBar::on_touch_source_input));
	}
	touch_source = nullptr;
}

void ScrollBar::set_drag_node(const EntityPath &in_path) {
	detach_touch_source();
	touch_source_path = in_path;

	if (is_inside_stage()) {
		attach_touch_source();
	}
}

EntityPath ScrollBar::get_drag_node() const {
	return touch_source_path;
}

void ScrollBar::on_touch_source_input(const Ref<InputEvent> &in_event) {
	if (!touch_source_enabled) {
		return;
	}
	// Mouse input is already handled directly, so skip the touches emulated from it.
	if (in_event->get_device() == InputEvent::DEVICE_ID_EMULATION) {
		return;
	}

	const Ref<InputEventScreenTouch> screen_touch = in_event;
	if (screen_touch.is_valid()) {
		if (screen_touch->is_pressed()) {
			begin_touch();
		} else {
			end_touch();
		}
		return;
	}

	const Ref<InputEventScreenDrag> screen_drag = in_event;
	if (screen_drag.is_valid() && touch_scroll.touching && !touch_scroll.coasting) {
		// Dragging the content one way scrolls the bar the other way.
		touch_scroll.accumulated -= screen_drag->get_relative();
		const Vector2 position = touch_scroll.origin + touch_scroll.accumulated;
		scroll_to(position[orientation]);
		touch_scroll.since_motion = 0;
	}
}

void ScrollBar::begin_touch() {
	touch_scroll.speed = Vector2();
	touch_scroll.accumulated = Vector2();
	touch_scroll.sampled = Vector2();
	touch_scroll.origin = axis_vector(get_value());
	touch_scroll.touching = true;
	touch_scroll.coasting = false;
	touch_scroll.since_motion = 0;
	set_internal_frame_enabled(true);
}

// Lifting the finger while it was moving starts a coast. A finger that was
// held still just stops.
void ScrollBar::end_touch() {
	if (!touch_scroll.touching) {
		return;
	}

	if (touch_scroll.speed == Vector2()) {
		touch_scroll.coasting = false;
		touch_scroll.touching = false;
		set_internal_frame_enabled(false);
	} else {
		touch_scroll.coasting = true;
	}
}

void ScrollBar::process_frame() {
	if (smooth.active) {
		advance_smooth_scroll();
	} else if (touch_scroll.touching) {
		if (touch_scroll.coasting) {
			coast_touch();
		} else {
			sample_touch_speed();
		}
	}
}

// Moves towards the target at 500 units a second and snaps onto it on the
// frame that would overshoot.
void ScrollBar::advance_smooth_scroll() {
	if (get_value() == smooth.target) {
		stop_smooth_scroll();
		return;
	}

	const double remaining = smooth.target - get_value();
	const double distance = Math::abs(remaining);
	const double step = ((remaining / distance) * 500) * get_frame_delta();
	if (Math::abs(step) >= distance) {
		scroll_to(smooth.target);
		stop_smooth_scroll();
	} else {
		scroll(step);
	}
}

void ScrollBar::stop_smooth_scroll() {
	smooth.active = false;
	set_internal_frame_enabled(false);
}

// After the finger lifts, the bar keeps moving at the last sampled speed
// and slows down by 1000 units a second until it stops or hits an end.
void ScrollBar::coast_touch() {
	Vector2 position = axis_vector(get_value());
	position += touch_scroll.speed * get_frame_delta();

	bool finished = false;
	real_t &along = position[orientation];
	if (along < 0) {
		along = 0;
		finished = true;
	}
	if (along > (get_max() - get_page())) {
		along = get_max() - get_page();
		finished = true;
	}
	scroll_to(along);

	real_t &speed = touch_scroll.speed[orientation];
	const float sign = speed < 0 ? -1 : 1;
	float magnitude = Math::abs(speed);
	magnitude -= 1000 * get_frame_delta();
	if (magnitude < 0) {
		finished = true;
	}
	speed = sign * magnitude;

	if (finished) {
		set_internal_frame_enabled(false);
		touch_scroll.touching = false;
		touch_scroll.coasting = false;
	}
}

// While the finger is down the speed is measured once at the start and then
// again whenever the finger has been still for a tenth of a second.
void ScrollBar::sample_touch_speed() {
	if (touch_scroll.since_motion == 0 || touch_scroll.since_motion > 0.1) {
		const Vector2 travelled = touch_scroll.accumulated - touch_scroll.sampled;
		touch_scroll.sampled = touch_scroll.accumulated;
		touch_scroll.speed = travelled / get_frame_delta();
	}

	touch_scroll.since_motion += get_frame_delta();
}
