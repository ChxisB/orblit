/**************************************************************************/
/*  tab_bar_input.cpp                                                     */

#include "core/input/input.h"
#include "scene/stage/viewport.h"
#include "scene/ui/tab_bar.h"

// Scroll arrows.

TabBar::ScrollArrow TabBar::_get_arrow_at(const Point2 &in_pos) const {
	const int decrement_width = theme_cache.decrement_icon->get_width();
	if (is_layout_rtl()) {
		// The arrows swap sides, so the one at the far left leads to the last tab.
		if (in_pos.x < decrement_width) {
			return ScrollArrow::TOWARD_END;
		}
		if (in_pos.x < _get_scroll_buttons_width()) {
			return ScrollArrow::TOWARD_START;
		}
		return ScrollArrow::NO_ARROW;
	}

	const int arrows_left = _get_room_beside_buttons();
	if (in_pos.x > arrows_left + decrement_width) {
		return ScrollArrow::TOWARD_END;
	}
	if (in_pos.x > arrows_left) {
		return ScrollArrow::TOWARD_START;
	}
	return ScrollArrow::NO_ARROW;
}

bool TabBar::_can_scroll(ScrollArrow in_arrow) const {
	if (in_arrow == ScrollArrow::TOWARD_START) {
		return first_drawn_tab > 0;
	}
	return tabs_clipped_at_end && first_drawn_tab < tabs.size();
}

bool TabBar::_press_scroll_button(const Point2 &in_pos) {
	const ScrollArrow arrow = _get_arrow_at(in_pos);
	if (arrow == ScrollArrow::NO_ARROW) {
		return false;
	}

	if (_can_scroll(arrow)) {
		first_drawn_tab += static_cast<int>(arrow);
		play_theme_sound(theme_cache.pressed_sound);
		_relayout();
		queue_redraw();
	} else {
		play_theme_sound(theme_cache.pressed_disabled_sound);
	}
	// Pressing a disabled arrow still uses up the click.
	return true;
}

void TabBar::_update_scroll_button_highlight(const Point2 &in_pos) {
	const ScrollArrow arrow = _get_arrow_at(in_pos);
	if (arrow == highlighted_arrow) {
		return;
	}
	highlighted_arrow = arrow;
	queue_redraw();
}

void TabBar::_scroll_by_wheel(const InputEventMouseButton &in_button) {
	if (!in_button.is_pressed() || in_button.is_command_or_control_pressed() || !scrolling_enabled || !scroll_buttons_shown) {
		return;
	}

	const MouseButton button = in_button.get_button_index();
	const bool rtl = is_layout_rtl();
	ScrollArrow arrow = ScrollArrow::NO_ARROW;
	if (button == MouseButton::WHEEL_UP || button == (rtl ? MouseButton::WHEEL_RIGHT : MouseButton::WHEEL_LEFT)) {
		arrow = ScrollArrow::TOWARD_START;
	} else if (button == MouseButton::WHEEL_DOWN || button == (rtl ? MouseButton::WHEEL_LEFT : MouseButton::WHEEL_RIGHT)) {
		arrow = ScrollArrow::TOWARD_END;
	}

	if (arrow == ScrollArrow::NO_ARROW || !_can_scroll(arrow)) {
		return;
	}
	first_drawn_tab += static_cast<int>(arrow);
	_relayout();
	queue_redraw();
}

void TabBar::_scroll_by_touch_drag(const Vector2 &in_motion) {
	if (!scrolling_enabled || !scroll_buttons_shown || !touch_scroll_armed || valid_drag_over) {
		return;
	}

	if (!touch_scroll_active) {
		touch_scroll_accum += in_motion;
		if (touch_scroll_accum.length() > TOUCH_SCROLL_START_DISTANCE) {
			touch_scroll_active = true;
			touch_pressed_tab = -1;

			// Scrolling cancels a press that began on a tab button.
			if (right_button_pressed || close_button_pressed) {
				right_button_pressed = false;
				close_button_pressed = false;
				queue_redraw();
			}
		}
	}
	if (!touch_scroll_active) {
		return;
	}

	// The motion that crossed the start distance is counted again here.
	touch_scroll_accum.x += in_motion.x * (is_layout_rtl() ? -1.0f : 1.0f);

	// Dragging left moves the tabs left, so it reveals tabs at the end.
	while (Math::abs(touch_scroll_accum.x) >= TOUCH_SCROLL_STEP) {
		const ScrollArrow arrow = touch_scroll_accum.x < 0 ? ScrollArrow::TOWARD_END : ScrollArrow::TOWARD_START;
		if (!_can_scroll(arrow)) {
			touch_scroll_accum.x = 0.0f;
			break;
		}
		first_drawn_tab += static_cast<int>(arrow);
		// The pointer is a finger, so there is no hover to refresh.
		_layout_tabs();
		queue_redraw();
		touch_scroll_accum.x += static_cast<float>(static_cast<int>(arrow)) * TOUCH_SCROLL_STEP;
	}
}

// Drags from another tab bar or dock.

bool TabBar::_is_droppable_drag_at(const Point2 &in_pos) const {
	return get_viewport()->gui_is_dragging() && can_drop_data(in_pos, get_viewport()->gui_get_drag_data());
}

void TabBar::_mark_drag_over() {
	if (!valid_drag_over) {
		// Played once, when the drag first reaches this bar.
		play_theme_sound(theme_cache.drag_started_sound);
	}
	valid_drag_over = true;
	queue_redraw();
}

// Tab buttons and tab selection.

TabBar::ButtonHit TabBar::_get_button_hit(int in_tab, const Point2 &in_pos) const {
	const Tab &tab = tabs[in_tab];
	if (tab.right_button_rect.has_point(in_pos)) {
		return ButtonHit::RIGHT_BUTTON;
	}
	if (tab.close_button_rect.has_point(in_pos) && _shows_close_button(in_tab)) {
		return ButtonHit::CLOSE_BUTTON;
	}
	return ButtonHit::NO_BUTTON;
}

void TabBar::_arm_button(ButtonHit in_hit) {
	switch (in_hit) {
		case ButtonHit::RIGHT_BUTTON:
			right_button_pressed = true;
			break;
		case ButtonHit::CLOSE_BUTTON:
			close_button_pressed = true;
			break;
		case ButtonHit::NO_BUTTON:
			return;
	}
	_refresh_hover();
	queue_redraw();
}

void TabBar::_fire_button_signal(const StringName &in_signal, int in_tab) {
	// The pointer left the button before the release, so the press is dropped.
	if (in_tab == -1) {
		return;
	}
	play_theme_sound(theme_cache.pressed_sound);
	emit_signal(in_signal, in_tab);
}

void TabBar::_release_pressed_buttons() {
	if (right_button_pressed) {
		_fire_button_signal(CACHED_NAME("tab_button_pressed"), right_button_hover);
		right_button_pressed = false;
		queue_redraw();
	}
	if (close_button_pressed) {
		_fire_button_signal(CACHED_NAME("tab_close_pressed"), close_button_hover);
		close_button_pressed = false;
		queue_redraw();
	}
}

void TabBar::_activate_tab(int in_tab) {
	const bool disabled = tabs[in_tab].disabled;
	// The sound is chosen here so a disabled tab can answer with its own.
	if (current_tab != in_tab) {
		play_theme_sound(disabled ? theme_cache.pressed_disabled_sound : theme_cache.pressed_sound);
	}
	if (disabled) {
		return;
	}

	if (deselect_enabled && current_tab == in_tab) {
		set_current_tab(-1);
	} else {
		set_current_tab(in_tab);
	}
	emit_signal(CACHED_NAME("tab_clicked"), in_tab);
}

// Mouse.

void TabBar::_handle_mouse_motion(const InputEventMouseMotion &in_motion) {
	const Point2 pos = in_motion.get_position();
	if (scroll_buttons_shown) {
		_update_scroll_button_highlight(pos);
	}
	if (_is_droppable_drag_at(pos)) {
		_mark_drag_over();
	}
	if (!tabs.is_empty()) {
		_refresh_hover();
	}
}

bool TabBar::_click_at(const Point2 &in_pos, MouseButton in_button) {
	const bool selecting = in_button == MouseButton::LEFT || (select_with_rmb && in_button == MouseButton::RIGHT);

	if (scroll_buttons_shown && selecting && _press_scroll_button(in_pos)) {
		return true;
	}
	// Without tabs there is nothing else to click.
	if (tabs.is_empty()) {
		return true;
	}

	const int found = get_tab_idx_at_point(in_pos);
	if (found == -1) {
		return false;
	}

	const ButtonHit hit = _get_button_hit(found, in_pos);
	if (hit != ButtonHit::NO_BUTTON) {
		if (selecting) {
			_arm_button(hit);
			if (current_tab != found) {
				play_theme_sound(theme_cache.pressed_sound);
			}
		}
		return true;
	}

	if (selecting) {
		_activate_tab(found);
	}
	if (in_button == MouseButton::RIGHT) {
		emit_signal(CACHED_NAME("tab_rmb_clicked"), found);
	}
	return false;
}

// Acts on the click and reports whether the navigation check may be skipped.
bool TabBar::_handle_mouse_button(const InputEventMouseButton &in_button) {
	drag_drop_allowed = true;
	_scroll_by_wheel(in_button);

	const MouseButton button = in_button.get_button_index();
	const bool pressed = in_button.is_pressed();
	if (hovered_tab != -1 && button == MouseButton::LEFT) {
		accept_event();
	}
	if (!pressed && button == MouseButton::LEFT) {
		_release_pressed_buttons();
	}
	if (close_with_middle_mouse && pressed && button == MouseButton::MIDDLE && hovered_tab != -1) {
		emit_signal(CACHED_NAME("tab_close_pressed"), hovered_tab);
	}

	// A click lands on press, or on release when `switch_on_release` is set.
	if (pressed == switch_on_release) {
		return false;
	}
	return _click_at(in_button.get_position(), button);
}

// Touch.

void TabBar::_handle_screen_drag(const InputEventScreenDrag &in_drag) {
	const Point2 pos = in_drag.get_position();
	if (scroll_buttons_shown) {
		_update_scroll_button_highlight(pos);
	}
	if (_is_droppable_drag_at(pos)) {
		long_press_drag = true;
		_mark_drag_over();
	}
	_scroll_by_touch_drag(in_drag.get_relative());
}

void TabBar::_begin_touch(const Point2 &in_pos) {
	drag_drop_allowed = false;
	touch_scroll_armed = true;
	touch_scroll_active = false;
	touch_scroll_accum = Vector2();
	touch_pressed_tab = -1;

	if (scroll_buttons_shown && _press_scroll_button(in_pos)) {
		return;
	}
	if (tabs.is_empty()) {
		return;
	}

	const int found = get_tab_idx_at_point(in_pos);
	if (found == -1) {
		return;
	}
	touch_pressed_tab = found;
	_arm_button(_get_button_hit(found, in_pos));
}

void TabBar::_complete_touch_tap(const Point2 &in_pos) {
	if (right_button_pressed) {
		_fire_button_signal(CACHED_NAME("tab_button_pressed"), right_button_hover);
	} else if (close_button_pressed) {
		_fire_button_signal(CACHED_NAME("tab_close_pressed"), close_button_hover);
	} else if (touch_pressed_tab != -1 && get_tab_idx_at_point(in_pos) == touch_pressed_tab) {
		_activate_tab(touch_pressed_tab);
	}
}

void TabBar::_end_touch(const Point2 &in_pos) {
	// A finger that scrolled the bar did not tap anything.
	if (!touch_scroll_active) {
		_complete_touch_tap(in_pos);
	}
	right_button_pressed = false;
	close_button_pressed = false;
	touch_pressed_tab = -1;
	touch_scroll_armed = false;
	touch_scroll_active = false;
}

void TabBar::_end_long_press(const Point2 &in_pos) {
	// A long press that did not become a drag acts like a right click.
	if (!long_press_drag) {
		const int tab = get_tab_idx_at_point(in_pos);
		if (tab != -1) {
			play_theme_sound(theme_cache.pressed_sound);
			emit_signal(CACHED_NAME("tab_rmb_clicked"), tab);
		}
	}
	drag_drop_allowed = false;
	long_press_drag = false;
}

void TabBar::_handle_screen_touch(const InputEventScreenTouch &in_touch) {
	const Point2 pos = in_touch.get_position();
	if (in_touch.is_long_press()) {
		if (in_touch.is_pressed()) {
			drag_drop_allowed = true;
		} else if (in_touch.is_released()) {
			_end_long_press(pos);
		}
		return;
	}

	if (in_touch.is_pressed()) {
		_begin_touch(pos);
	} else if (in_touch.is_released()) {
		_end_touch(pos);
	}
}

// Keyboard and gamepad.

int TabBar::_get_available_tab_toward(bool in_toward_end) const {
	// A right-to-left bar shows its last tab at the left.
	return in_toward_end != is_layout_rtl() ? get_next_available() : get_previous_available();
}

bool TabBar::_navigate_to(int in_tab) {
	if (in_tab == -1) {
		return false;
	}
	set_current_tab(in_tab);
	play_theme_sound(theme_cache.pressed_sound);
	return true;
}

void TabBar::_handle_navigation_action(const Ref<InputEvent> &in_event) {
	const bool toward_end = in_event->is_action("ui_right", true);
	if (!toward_end && !in_event->is_action("ui_left", true)) {
		return;
	}

	// Makes the focus visible.
	grab_focus();

	const Ref<InputEventJoypadMotion> joypad_motion = in_event;
	const Ref<InputEventJoypadButton> joypad_button = in_event;
	if (joypad_motion.is_valid() || joypad_button.is_valid()) {
		// A held stick sends many events. Only the first one moves the selection,
		// then the frame callback repeats it.
		const StringName &action = toward_end ? CACHED_NAME("ui_right") : CACHED_NAME("ui_left");
		if (!Input::get_singleton()->is_action_just_pressed_by_event(action, in_event, true)) {
			return;
		}
		set_internal_frame_enabled(true);
	}

	if (_navigate_to(_get_available_tab_toward(toward_end))) {
		accept_event();
	}
}

// Dispatch.

// Returns true when the event is used up and the navigation check must not see it.
bool TabBar::_handle_pointer_event(const Ref<InputEvent> &in_event) {
	const Ref<InputEventMouseMotion> motion = in_event;
	if (motion.is_valid()) {
		_handle_mouse_motion(*motion.ptr());
		return true;
	}

	const Ref<InputEventMouseButton> button = in_event;
	if (button.is_valid()) {
		return _handle_mouse_button(*button.ptr());
	}

	const Ref<InputEventScreenDrag> drag = in_event;
	if (drag.is_valid()) {
		_handle_screen_drag(*drag.ptr());
		return true;
	}

	const Ref<InputEventScreenTouch> touch = in_event;
	if (touch.is_valid()) {
		_handle_screen_touch(*touch.ptr());
		return true;
	}
	return false;
}

void TabBar::gui_input(const Ref<InputEvent> &in_event) {
	RETURN_IF(in_event.is_null());

	// A touch screen also sends emulated mouse events. The touch events are used instead.
	if (in_event->get_device() != InputEvent::DEVICE_ID_EMULATION && _handle_pointer_event(in_event)) {
		return;
	}
	if (in_event->is_pressed()) {
		_handle_navigation_action(in_event);
	}
}

String TabBar::get_tooltip(const Point2 &in_pos) const {
	const int tab_index = get_tab_idx_at_point(in_pos);
	if (tab_index < 0) {
		return Control::get_tooltip(in_pos);
	}

	const Tab &tab = tabs[tab_index];
	// A shortened title is shown in full instead.
	if (tab.tooltip.is_empty() && tab.truncated) {
		return tab.text;
	}
	return tab.tooltip;
}

void TabBar::_on_mouse_exited() {
	right_button_hover = -1;
	close_button_hover = -1;
	hovered_tab = -1;
	highlighted_arrow = ScrollArrow::NO_ARROW;
	valid_drag_over = false;

	// The pointer is gone, so the hover refresh is skipped.
	_layout_tabs();
	queue_redraw();
}
