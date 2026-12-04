/**************************************************************************/
/*  slider_input.cpp                                                      */

#include "core/input/input.h"
#include "scene/ui/slider.h"

namespace slider_input {

// One arrow direction and what it does to the value.
struct Direction {
	const char *action;
	Orientation orientation;
	// +1 raises the value and -1 lowers it, before any mirroring.
	int sign;
	// A right-to-left layout swaps the horizontal directions.
	bool mirrors_in_rtl;
	// The limit that plays the "rejected" sound instead of the "changed" one.
	bool rejected_at_max;
};

// In a left-to-right layout, Left and Right check the limit they move
// towards. Up and Down check the limit they move away from. That is how the
// slider has always sounded, so it stays.
constexpr Direction MOVE_LEFT = { "ui_left", HORIZONTAL, -1, true, false };
constexpr Direction MOVE_RIGHT = { "ui_right", HORIZONTAL, 1, true, true };
constexpr Direction MOVE_UP = { "ui_up", VERTICAL, 1, false, false };
constexpr Direction MOVE_DOWN = { "ui_down", VERTICAL, -1, false, true };

// The order a key event is matched in. The first direction that matches wins.
constexpr const Direction *KEY_ORDER[] = { &MOVE_LEFT, &MOVE_RIGHT, &MOVE_UP, &MOVE_DOWN };

// Held gamepad directions apply in this order each repeat. The order shows
// when two opposite directions are held at a limit: the one applied last
// decides where the value ends up.
constexpr const Direction *REPEAT_ORDER[] = { &MOVE_LEFT, &MOVE_RIGHT, &MOVE_DOWN, &MOVE_UP };

// Home and End jump to a limit.
struct LimitKey {
	const char *action;
	bool to_max;
};

constexpr LimitKey LIMIT_KEYS[] = {
	{ "ui_home", false },
	{ "ui_end", true },
};

double signed_step(const Direction &in_direction, double in_step, bool in_rtl) {
	const bool flipped = in_rtl && in_direction.mirrors_in_rtl;
	return (flipped ? -in_direction.sign : in_direction.sign) * in_step;
}

bool is_pad_event(const Ref<InputEvent> &in_event) {
	return Object::cast_to<InputEventJoypadMotion>(in_event.ptr()) || Object::cast_to<InputEventJoypadButton>(in_event.ptr());
}

} // namespace slider_input

bool Slider::is_ratio_inverted() const {
	return orientation == VERTICAL || is_layout_rtl();
}

double Slider::get_arrow_step() const {
	return custom_step >= 0 ? custom_step : get_step();
}

// How wide the grabber is along the main axis. A centered grabber counts as
// zero wide, so the pointer maps straight onto the track.
double Slider::get_grabber_extent(const Ref<Texture2D> &in_icon) const {
	if (theme_cache.center_grabber) {
		return 0.0;
	}
	return orientation == VERTICAL ? (double)in_icon->get_height() : (double)in_icon->get_width();
}

void Slider::play_value_sound(bool in_rejected) {
	play_theme_sound(in_rejected ? theme_cache.value_change_rejected_sound : theme_cache.value_changed_sound);
}

void Slider::nudge_value(double in_delta, double in_limit) {
	play_value_sound(Math::is_equal_approx(get_value(), in_limit));
	set_value(get_value() + in_delta);
}

void Slider::jump_to_limit(double in_limit) {
	play_value_sound(Math::is_equal_approx(get_value(), in_limit));
	set_value(in_limit);
}

void Slider::gui_input(const Ref<InputEvent> &in_event) {
	RETURN_IF(in_event.is_null());

	if (!editable) {
		return;
	}

	const Ref<InputEventMouseButton> button = in_event;
	if (button.is_valid()) {
		handle_mouse_button(button);
		return;
	}

	const Ref<InputEventMouseMotion> motion = in_event;
	if (motion.is_valid()) {
		if (drag.active) {
			drag_to(motion->get_position());
		}
		return;
	}

	apply_key_action(in_event);
}

void Slider::handle_mouse_button(const Ref<InputEventMouseButton> &in_button) {
	const MouseButton index = in_button->get_button_index();
	if (index == MouseButton::LEFT) {
		if (in_button->is_pressed()) {
			begin_drag(in_button->get_position());
		} else {
			end_drag();
		}
		return;
	}

	if (!scrollable || !in_button->is_pressed()) {
		return;
	}
	if (index == MouseButton::WHEEL_UP) {
		scroll_by_wheel(true);
	} else if (index == MouseButton::WHEEL_DOWN) {
		scroll_by_wheel(false);
	}
}

// A press jumps the grabber to the pointer and starts a drag. Along the
// vertical axis the value grows upward, so the position is flipped.
void Slider::begin_drag(const Vector2 &in_position) {
	const Ref<Texture2D> grabber = get_grabber_icon();
	drag.press_offset = (int)in_position[orientation];
	drag.ratio_before = get_as_ratio();
	play_theme_sound(theme_cache.drag_started_sound);
	emit_signal(CACHED_NAME("drag_started"));

	// The press path measures the icon that is showing. Dragging measures the
	// highlighted one, so the two differ only if the icons differ in size.
	const double grabber_extent = get_grabber_extent(grabber);
	const double travel = get_size()[orientation] - grabber_extent;
	const double fraction = ((double)drag.press_offset - (grabber_extent / 2.0)) / travel;

	set_block_signals(true);
	set_as_ratio(is_ratio_inverted() ? 1 - fraction : fraction);
	set_block_signals(false);

	drag.active = true;
	drag.press_ratio = get_as_ratio();
	_notify_shared_value_changed();
}

void Slider::end_drag() {
	drag.active = false;

	const bool value_changed = !Math::is_equal_approx(drag.ratio_before, get_as_ratio());
	play_theme_sound(theme_cache.drag_ended_sound);
	emit_signal(CACHED_NAME("drag_ended"), value_changed);
}

// A drag moves the ratio by the pointer's travel since the press, as a
// share of the track. The track size is cut to whole pixels here, unlike on
// the press.
void Slider::drag_to(const Vector2 &in_position) {
	const Size2i size = get_size();
	const double travel = size[orientation] - get_grabber_extent(theme_cache.grabber_hl_icon);
	if (travel <= 0) {
		return;
	}

	double motion = in_position[orientation] - drag.press_offset;
	if (is_ratio_inverted()) {
		motion = -motion;
	}
	set_as_ratio(drag.press_ratio + motion / travel);
}

void Slider::scroll_by_wheel(bool in_towards_max) {
	if (_is_focusable()) {
		grab_focus();
	}
	if (in_towards_max) {
		nudge_value(get_step(), get_max());
	} else {
		nudge_value(-get_step(), get_min());
	}
}

void Slider::apply_key_action(const Ref<InputEvent> &in_event) {
	for (const slider_input::Direction *direction : slider_input::KEY_ORDER) {
		if (!in_event->is_action_pressed(direction->action, true)) {
			continue;
		}
		if (direction->orientation != orientation) {
			return;
		}
		if (slider_input::is_pad_event(in_event)) {
			// A held pad direction arrives as a stream of events. Only the
			// first one moves the value. The frame callback repeats it.
			if (!Input::get_singleton()->is_action_just_pressed_by_event(direction->action, in_event, true)) {
				return;
			}
			set_internal_frame_enabled(true);
		}

		const double step = slider_input::signed_step(*direction, get_arrow_step(), is_layout_rtl());
		nudge_value(step, direction->rejected_at_max ? get_max() : get_min());
		accept_event();
		return;
	}

	for (const slider_input::LimitKey &key : slider_input::LIMIT_KEYS) {
		if (in_event->is_action(key.action, true) && in_event->is_pressed()) {
			jump_to_limit(key.to_max ? get_max() : get_min());
			accept_event();
			return;
		}
	}
}

void Slider::repeat_held_directions() {
	const Input *input = Input::get_singleton();

	for (const slider_input::Direction *direction : slider_input::KEY_ORDER) {
		if (input->is_action_just_released(direction->action)) {
			pad_repeat_countdown = PAD_REPEAT_DELAY;
			set_internal_frame_enabled(false);
			return;
		}
	}

	pad_repeat_countdown -= get_frame_delta();
	if (pad_repeat_countdown <= 0) {
		pad_repeat_countdown = PAD_REPEAT_INTERVAL + pad_repeat_countdown;

		for (const slider_input::Direction *direction : slider_input::REPEAT_ORDER) {
			if (direction->orientation == orientation && input->is_action_pressed(direction->action)) {
				set_value(get_value() + slider_input::signed_step(*direction, get_arrow_step(), is_layout_rtl()));
			}
		}
	}
}
