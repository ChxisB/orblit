/**************************************************************************/
/*  spin_box_input.cpp                                                    */

#include "core/input/input.h"
#include "scene/ui/spin_box.h"

namespace spin_box_input {

// Holding an arrow waits this long before it starts repeating.
constexpr double FIRST_REPEAT_DELAY = 0.6;
constexpr double REPEAT_INTERVAL = 0.075;

// A press turns into a drag once the pointer moves further than this from where it went down.
constexpr real_t DRAG_START_DISTANCE = 2;

// Dragging scrubs the value by travel^DRAG_EXPONENT * DRAG_SCALE steps, so a short drag is fine and a long one is fast.
constexpr double DRAG_SCALE = 0.01;
constexpr double DRAG_EXPONENT = 1.8;

} // namespace spin_box_input

void SpinBox::_play_press_sound(const ButtonState &in_state) {
	const bool disabled = !is_editable() || in_state.disabled;
	play_theme_sound(disabled ? theme_cache.pressed_disabled_sound : theme_cache.pressed_sound);
}

void SpinBox::_arrow_clicked(ArrowHit in_arrow) {
	const bool up = in_arrow == UP_ARROW;
	double arrow_step = custom_arrow_step != 0.0 ? custom_arrow_step : get_step();

	// The sound comes first. Once the value has moved onto a limit, the button
	// counts as disabled and this press would play the disabled sound.
	_play_press_sound(up ? up_state : down_state);

	if (!custom_arrow_round) {
		set_value(get_value() + (up ? arrow_step : -arrow_step));
		return;
	}

	// Snapped to the range step, because a step that is not a multiple of it may not move the value.
	arrow_step = Math::snapped(arrow_step, get_step());
	const double value = get_value();
	double target = _calc_value(value, arrow_step);
	// A value that already sits on a multiple of the step does not move, so step once more first.
	const bool stuck = up ? target <= value : target >= value;
	if (stuck) {
		target = _calc_value(value + (up ? arrow_step : -arrow_step), arrow_step);
	}
	set_value(target);
}

void SpinBox::_repeat_arrow() {
	if (drag.active || !Input::get_singleton()->is_mouse_button_pressed(MouseButton::LEFT)) {
		repeat_timer->stop();
		return;
	}

	const ArrowHit arrow = arrow_layout.arrow_at(get_local_mouse_position());
	if (arrow != NO_ARROW) {
		_arrow_clicked(arrow);
	}

	// The first timeout is the long delay. After it the timer runs at the repeat rate.
	if (repeat_timer->is_one_shot()) {
		repeat_timer->set_wait_time(spin_box_input::REPEAT_INTERVAL);
		repeat_timer->set_one_shot(false);
		repeat_timer->start();
	}
}

void SpinBox::_press_left(ArrowHit in_arrow, const Point2 &in_point) {
	text_confirmed = true;
	line_edit->grab_focus(true);

	if (in_arrow != NO_ARROW) {
		_arrow_clicked(in_arrow);
	}
	up_state.pressed = in_arrow == UP_ARROW;
	down_state.pressed = in_arrow == DOWN_ARROW;
	queue_redraw();

	repeat_timer->set_wait_time(spin_box_input::FIRST_REPEAT_DELAY);
	repeat_timer->set_one_shot(true);
	repeat_timer->start();

	drag.allowed = true;
	drag.anchor = in_point;
}

void SpinBox::_press_right(ArrowHit in_arrow) {
	line_edit->grab_focus(true);
	if (in_arrow == NO_ARROW) {
		return;
	}

	const bool up = in_arrow == UP_ARROW;
	_play_press_sound(up ? up_state : down_state);
	set_value(up ? get_max() : get_min());
}

// The wheel only scrolls the value while the field is being edited. Otherwise the event is left unaccepted.
void SpinBox::_scroll_value(const ButtonState &in_state, double in_change) {
	if (!line_edit->is_editing()) {
		return;
	}
	_play_press_sound(in_state);
	set_value(get_value() + in_change);
	accept_event();
}

void SpinBox::_handle_button(const Ref<InputEventMouseButton> &in_button) {
	const Point2 position = in_button->get_position();
	const MouseButton index = in_button->get_button_index();

	if (!in_button->is_pressed()) {
		if (index == MouseButton::LEFT) {
			_release_left();
		}
		return;
	}

	const double wheel_change = get_step() * in_button->get_factor();
	switch (index) {
		case MouseButton::LEFT:
			_press_left(arrow_layout.arrow_at(position), position);
			break;
		case MouseButton::RIGHT:
			_press_right(arrow_layout.arrow_at(position));
			break;
		case MouseButton::WHEEL_UP:
			_scroll_value(up_state, wheel_change);
			break;
		case MouseButton::WHEEL_DOWN:
			_scroll_value(down_state, -wheel_change);
			break;
		default:
			break;
	}
}

void SpinBox::_release_left() {
	if (up_state.pressed || down_state.pressed) {
		up_state.pressed = false;
		down_state.pressed = false;
		queue_redraw();
	}

	repeat_timer->stop();
	_end_drag();
	drag.allowed = false;
	line_edit->clear_pending_select_all_on_focus();
}

void SpinBox::_set_hover(ArrowHit in_arrow) {
	const bool up = in_arrow == UP_ARROW;
	const bool down = in_arrow == DOWN_ARROW;
	if (up == up_state.hovered && down == down_state.hovered) {
		return;
	}
	up_state.hovered = up;
	down_state.hovered = down;
	queue_redraw();
}

void SpinBox::_handle_motion(const Ref<InputEventMouseMotion> &in_motion) {
	_set_hover(arrow_layout.arrow_at(in_motion->get_position()));
	if (in_motion->get_button_mask().has_flag(MouseButtonMask::LEFT)) {
		_drag_motion(in_motion);
	}
}

void SpinBox::_drag_motion(const Ref<InputEventMouseMotion> &in_motion) {
	if (!drag.active) {
		if (drag.allowed && drag.anchor.distance_to(in_motion->get_position()) > spin_box_input::DRAG_START_DISTANCE) {
			_begin_drag();
		}
		return;
	}

	// Moving the pointer up raises the value, so the offset has the opposite sign of the travel.
	drag.travel_y += in_motion->get_relative().y;
	const double offset = -spin_box_input::DRAG_SCALE * Math::pow(Math::abs(drag.travel_y), spin_box_input::DRAG_EXPONENT) * SIGN(drag.travel_y);
	set_value(CLAMP(drag.base_value + get_step() * offset, get_min(), get_max()));
}

void SpinBox::_begin_drag() {
	Input::get_singleton()->set_mouse_mode(Input::MouseMode::MOUSE_MODE_CAPTURED);
	drag.active = true;
	drag.base_value = get_value();
	drag.travel_y = 0;
	play_theme_sound(theme_cache.drag_started_sound);
}

// Moves the pointer back to the point where the press happened.
void SpinBox::_end_drag() {
	if (!drag.active) {
		return;
	}
	drag.active = false;
	Input::get_singleton()->set_mouse_mode(Input::MouseMode::MOUSE_MODE_HIDDEN);
	warp_mouse(drag.anchor);
	Input::get_singleton()->set_mouse_mode(Input::MouseMode::MOUSE_MODE_VISIBLE);
	play_theme_sound(theme_cache.drag_ended_sound);
}

// The signal runs before the line edit's own handler, and an accepted event skips that handler.
void SpinBox::_line_edit_gui_input(const Ref<InputEvent> &) {
	if (drag.active) {
		line_edit->accept_event();
	}
}

void SpinBox::gui_input(const Ref<InputEvent> &in_event) {
	RETURN_IF(in_event.is_null());

	if (!is_editable()) {
		return;
	}

	const Ref<InputEventMouseButton> button = in_event;
	if (button.is_valid()) {
		_handle_button(button);
		return;
	}

	const Ref<InputEventMouseMotion> motion = in_event;
	if (motion.is_valid()) {
		_handle_motion(motion);
	}
}
