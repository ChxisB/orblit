/**************************************************************************/
/*  text_edit_input.cpp                                                   */

#include "core/os/keyboard.h"
#include "core/os/os.h"
#include "scene/ui/text_edit.h"
#include "systems/display/display_system.h"

namespace {
// A modifier pressed on its own never edits text.
bool is_modifier_only(Key in_keycode) {
	return in_keycode == Key::CTRL || in_keycode == Key::ALT || in_keycode == Key::SHIFT || in_keycode == Key::META || in_keycode == Key::CAPSLOCK;
}

bool has_primary_clipboard() {
	return DisplaySystem::get_singleton()->has_feature(DisplaySystemEnums::FEATURE_CLIPBOARD_PRIMARY);
}

// One built-in shortcut: the input action that triggers it and what it does. The function returns
// false when it declines the key, so that the shortcuts after it still get a chance.
struct KeyAction {
	StringName name;
	bool (*run)(TextEdit &in_edit);

	KeyAction(const char *in_name, bool (*in_run)(TextEdit &)) :
			name(in_name, true), run(in_run) {}
};

bool run_first_matching_action(TextEdit &in_edit, const Ref<InputEventKey> &in_key, Span<KeyAction> in_actions) {
	for (const KeyAction &action : in_actions) {
		if (in_key->is_action(action.name, true) && action.run(in_edit)) {
			return true;
		}
	}
	return false;
}
} // namespace

void TextEdit::gui_input(const Ref<InputEvent> &in_gui_input) {
	RETURN_IF(in_gui_input.is_null());

	const Ref<InputEventPanGesture> pan_gesture = in_gui_input;
	if (pan_gesture.is_valid()) {
		_on_pan_gesture_event(pan_gesture);
		return;
	}

	const ScrollValues scroll_before = _get_scroll_values();
	if (in_gui_input->get_device() != InputEvent::DEVICE_ID_EMULATION && _on_pointer_event(in_gui_input)) {
		return;
	}

	if (draw_minimap && !dragging_selection) {
		_update_minimap_hover();
	}
	if (_has_scrolled_since(scroll_before)) {
		accept_event();
	}

	const Ref<InputEventKey> key = in_gui_input;
	if (key.is_valid()) {
		_on_key_event(key);
	}
}

/* Shared helpers. */

TextEdit::ScrollValues TextEdit::_get_scroll_values() const {
	return { h_scroll->get_value(), v_scroll->get_value() };
}

bool TextEdit::_has_scrolled_since(const ScrollValues &in_before) const {
	return v_scroll->get_value() != in_before.vertical || h_scroll->get_value() != in_before.horizontal;
}

// Right to left layouts mirror the text area, so a pointer position is mirrored to match the text.
Vector2i TextEdit::_to_layout_position(Vector2i in_position) const {
	if (is_layout_rtl()) {
		in_position.x = get_size().x - in_position.x;
	}
	return in_position;
}

int TextEdit::_get_text_begin_x() const {
	return get_line_start_margin() + get_total_gutter_width();
}

void TextEdit::_refresh_hovered_gutter(const Vector2i &in_position) {
	const Vector2i gutter = _get_hovered_gutter(in_position);
	if (gutter != hovered_gutter) {
		hovered_gutter = gutter;
		queue_redraw();
	}
}

void TextEdit::_store_selection_in_primary_clipboard() {
	if (has_primary_clipboard()) {
		DisplaySystem::get_singleton()->clipboard_set_primary(get_selected_text());
	}
}

// The selection drag is over: stop extending the selection and offer the result to the primary clipboard.
void TextEdit::_end_selection_drag() {
	dragging_selection = false;
	set_selection_mode(SelectionMode::SELECTION_MODE_NONE);
	click_select_held->stop();
	_store_selection_in_primary_clipboard();
}

void TextEdit::_begin_word_selection() {
	set_selection_mode(SelectionMode::SELECTION_MODE_WORD);
	_update_selection_mode_word(true);
}

void TextEdit::_popup_context_menu(const Vector2 &in_local_position) {
	menu->set_position(get_screen_transform().xform(in_local_position));
	menu->reset_size();
	menu->popup();
}

// The menu key always counts as handled, even when there is no context menu to show.
void TextEdit::_on_context_menu_key() {
	_push_current_op();
	if (!context_menu_enabled) {
		return;
	}
	_update_context_menu();
	adjust_viewport_to_caret();
	_popup_context_menu(get_caret_draw_pos());
	menu->grab_focus();
}

// Calls the click handler for the inline object under a click. The handler gets the object's data and its rectangle on screen.
void TextEdit::_click_inline_object_at(const Point2i &in_click, int in_click_x) {
	if (!inline_object_click_handler.is_valid()) {
		return;
	}

	const int line = in_click.y;
	const int wrap_index = get_line_wrap_index_at_column(line, in_click.x);
	const float wrap_indent = _get_wrap_indent_offset(line, wrap_index, is_layout_rtl());
	const float object_offset = _get_text_begin_x() + wrap_indent - first_visible_col;

	Ref<TextParagraph> paragraph = text.get_line_data(line);
	for (const Variant &inline_key : paragraph->get_line_objects(wrap_index)) {
		if (!_is_inline_info_valid(inline_key)) {
			continue;
		}
		Rect2 object_rect = paragraph->get_line_object_rect(wrap_index, inline_key);
		object_rect.position.x += object_offset;
		if (in_click_x <= object_rect.position.x || in_click_x >= object_rect.get_end().x) {
			continue;
		}

		Dictionary info = inline_key.duplicate();
		info["line"] = line;
		Rect2 column_rect = get_rect_at_line_column(line, in_click.x);
		column_rect.position += get_screen_position() + Vector2(column_rect.size.x, 0);
		column_rect.size = object_rect.size;
		set_selection_mode(SelectionMode::SELECTION_MODE_NONE);
		inline_object_click_handler.call(info, column_rect);
		break;
	}
}

/* Pointer events. */

bool TextEdit::_on_pointer_event(const Ref<InputEvent> &in_event) {
	const Ref<InputEventMouseButton> button = in_event;
	if (button.is_valid()) {
		return _on_mouse_button_event(button);
	}
	const Ref<InputEventScreenTouch> touch = in_event;
	if (touch.is_valid()) {
		return _on_screen_touch_event(touch);
	}
	const Ref<InputEventScreenDrag> drag = in_event;
	if (drag.is_valid()) {
		return _on_screen_drag_event(drag);
	}
	const Ref<InputEventMouseMotion> motion = in_event;
	if (motion.is_valid()) {
		_on_drag_or_mouse_motion_event(motion->get_position(), motion->get_button_mask().has_flag(MouseButtonMask::LEFT));
	}
	return false;
}

bool TextEdit::_on_mouse_button_event(const Ref<InputEventMouseButton> &in_button) {
	// A mouse is in use, so the touch selection handles go away.
	show_selection_handle = false;

	const Vector2i position = _to_layout_position(in_button->get_position());
	return in_button->is_pressed() ? _on_button_press(in_button, position) : _on_button_release(in_button);
}

bool TextEdit::_on_button_press(const Ref<InputEventMouseButton> &in_button, const Vector2i &in_position) {
	switch (in_button->get_button_index()) {
		case MouseButton::WHEEL_UP:
			_on_wheel(in_button, -1);
			break;
		case MouseButton::WHEEL_DOWN:
			_on_wheel(in_button, 1);
			break;
		case MouseButton::WHEEL_LEFT:
			_on_horizontal_wheel(in_button, -1);
			break;
		case MouseButton::WHEEL_RIGHT:
			_on_horizontal_wheel(in_button, 1);
			break;
		case MouseButton::LEFT:
			return _on_left_press(in_button, in_position);
		case MouseButton::MIDDLE:
			_on_middle_press();
			break;
		case MouseButton::RIGHT:
			_on_right_press(in_position);
			break;
		default:
			break;
	}
	return false;
}

bool TextEdit::_on_button_release(const Ref<InputEventMouseButton> &in_button) {
	if (has_ime_text()) {
		// The release belongs to the IME composition.
		return true;
	}
	if (in_button->get_button_index() != MouseButton::LEFT) {
		return false;
	}

	if (!drag_action && selection_drag_attempt && is_mouse_over_selection()) {
		_collapse_selection_to_click_position();
	}
	dragging_minimap = false;
	can_drag_minimap = false;
	_end_selection_drag();
	if (editable) {
		_show_virtual_keyboard();
	}
	return false;
}

/* Wheel. */

void TextEdit::_scroll_by_wheel(int in_direction, real_t in_lines) {
	if (in_direction < 0) {
		_scroll_up(in_lines, true);
	} else {
		_scroll_down(in_lines, true);
	}
}

void TextEdit::_scroll_horizontally_by(double in_amount) {
	h_scroll->set_value(h_scroll->get_value() + in_amount);
	queue_accessibility_update();
}

// The direction is -1 for up and 1 for down.
void TextEdit::_on_wheel(const Ref<InputEventMouseButton> &in_button, int in_direction) {
	if (in_button->is_command_or_control_pressed()) {
		return;
	}

	const real_t factor = in_button->get_factor();
	if (in_button->is_shift_pressed()) {
		_scroll_horizontally_by(in_direction * 100 * factor);
	} else if (in_button->is_alt_pressed()) {
		// Alt scrolls five times as fast as the plain wheel, which is how Visual Studio Code behaves.
		_scroll_by_wheel(in_direction, 15 * factor);
	} else if (v_scroll->is_visible()) {
		_scroll_by_wheel(in_direction, 3 * factor);
	}
	_selection_mode_update();
}

// The direction is -1 for left and 1 for right.
void TextEdit::_on_horizontal_wheel(const Ref<InputEventMouseButton> &in_button, int in_direction) {
	_scroll_horizontally_by(in_direction * 100 * in_button->get_factor());
	_selection_mode_update();
}

/* Left button. */

bool TextEdit::_follows_double_click(const Ref<InputEventMouseButton> &in_button) const {
	constexpr uint64_t timeout_msec = 600;
	constexpr float tolerance_pixels = 5;
	return (OS::get_singleton()->get_ticks_msec() - last_dblclk) < timeout_msec && in_button->get_position().distance_to(last_dblclk_pos) < tolerance_pixels;
}

bool TextEdit::_on_left_press(const Ref<InputEventMouseButton> &in_button, const Vector2i &in_position) {
	_reset_caret_blink_timer();
	apply_ime();

	const Point2i click = get_line_column_at_pos(in_position);

	_refresh_hovered_gutter(in_position);
	if (hovered_gutter != Vector2i(-1, -1)) {
		emit_signal(CACHED_NAME("gutter_clicked"), hovered_gutter.y, hovered_gutter.x);
		return true;
	}
	if (in_position.x < _get_text_begin_x()) {
		return true;
	}

	if (draw_minimap) {
		_update_minimap_click();
		if (dragging_minimap) {
			return true;
		}
	}

	if (in_button->is_double_click()) {
		_begin_word_selection();
		last_dblclk = OS::get_singleton()->get_ticks_msec();
		last_dblclk_pos = in_button->get_position();
	} else if (_follows_double_click(in_button)) {
		set_selection_mode(SelectionMode::SELECTION_MODE_LINE);
		_update_selection_mode_line(true);
		last_dblclk = 0;
	} else if (_on_single_click(in_button, click)) {
		return true;
	}

	_click_inline_object_at(click, in_position.x);
	queue_accessibility_update();
	queue_redraw();
	return false;
}

// Returns true when the click is fully handled and the rest of the left press must be skipped.
bool TextEdit::_on_single_click(const Ref<InputEventMouseButton> &in_button, const Point2i &in_click) {
	int caret = carets.size() - 1;
	Point2i previous(get_caret_column(caret), get_caret_line(caret));
	const int hit_caret = get_selection_at_line_column(in_click.y, in_click.x, true);

	if (in_button->is_alt_pressed()) {
		previous = in_click;
		caret = _toggle_caret_at_click(in_click, hit_caret);
		if (caret == -1) {
			return true;
		}
	} else if (!in_button->is_shift_pressed()) {
		if (drag_and_drop_selection_enabled && hit_caret >= 0) {
			_begin_drag_and_drop_attempt(hit_caret);
			return true;
		}
		// A plain click leaves a single caret.
		caret = 0;
		remove_secondary_carets();
		deselect();
	}

	_move_caret_for_click(caret, in_click, previous, in_button->is_shift_pressed());
	return false;
}

// Alt click removes a caret that was clicked and otherwise adds one. It returns the caret to
// move, or -1 when the click needs no further handling.
int TextEdit::_toggle_caret_at_click(const Point2i &in_click, int in_hit_caret) {
	if (get_caret_count() > 1) {
		const int clicked_caret = get_selection_at_line_column(in_click.y, in_click.x, true, false);
		if (clicked_caret != -1) {
			remove_caret(clicked_caret);
			last_dblclk = 0;
			return -1;
		}
	}
	if (in_hit_caret >= 0) {
		// A selection that survived the click is not a place for a new caret.
		return -1;
	}

	const int caret = add_caret(in_click.y, in_click.x);
	if (caret == -1) {
		return -1;
	}
	queue_accessibility_update();
	last_dblclk = 0;
	return caret;
}

// The caret stays where it is until a release without a drag shows that this was only a click.
void TextEdit::_begin_drag_and_drop_attempt(int in_hit_caret) {
	set_selection_mode(SelectionMode::SELECTION_MODE_NONE);
	selection_drag_attempt = true;
	drag_and_drop_origin_caret_index = in_hit_caret;
	last_dblclk = 0;
}

void TextEdit::_move_caret_for_click(int in_caret, const Point2i &in_click, const Point2i &in_previous, bool in_extend_selection) {
	_push_current_op();
	set_caret_line(in_click.y, false, true, -1, in_caret);
	set_caret_column(in_click.x, false, in_caret);
	play_theme_sound(theme_cache.caret_moved_sound);
	selection_drag_attempt = false;

	const bool caret_moved = get_caret_column(in_caret) != in_previous.x || get_caret_line(in_caret) != in_previous.y;
	if (selecting_enabled && in_extend_selection && !has_selection(in_caret) && caret_moved) {
		select(in_previous.y, in_previous.x, in_click.y, in_click.x, in_caret);
	}

	set_selection_mode(SelectionMode::SELECTION_MODE_POINTER);
	_update_selection_mode_pointer(true);
}

// The press was on a selection but the button came up without a drag, so it was a click.
void TextEdit::_collapse_selection_to_click_position() {
	selection_drag_attempt = false;
	remove_secondary_carets();
	deselect();

	const Point2i click = get_line_column_at_pos(get_local_mouse_pos());
	if (get_caret_line() != click.y || get_caret_column() != click.x) {
		play_theme_sound(theme_cache.caret_moved_sound);
	}
	set_caret_line(click.y, false, true, -1, 0);
	set_caret_column(click.x, true, 0);
}

/* Middle and right buttons. */

void TextEdit::_on_middle_press() {
	if (!is_middle_mouse_paste_enabled() || !has_primary_clipboard()) {
		return;
	}
	apply_ime();
	paste_primary_clipboard();
}

void TextEdit::_on_right_press(const Vector2i &in_position) {
	if (!context_menu_enabled && !is_move_caret_on_right_click_enabled()) {
		return;
	}

	_push_current_op();
	_reset_caret_blink_timer();
	apply_ime();
	_cancel_drag_and_drop_text();
	set_selection_mode(SelectionMode::SELECTION_MODE_NONE);

	if (is_move_caret_on_right_click_enabled()) {
		_move_caret_to_right_click(get_line_column_at_pos(in_position));
	}
	if (context_menu_enabled) {
		_update_context_menu();
		_popup_context_menu(in_position);
		grab_focus(true);
	}
}

// A right click inside a selection keeps it. Anywhere else it moves the caret there.
void TextEdit::_move_caret_to_right_click(const Point2i &in_click) {
	if (get_selection_at_line_column(in_click.y, in_click.x, true) >= 0) {
		return;
	}

	deselect();
	remove_secondary_carets();
	if (get_caret_line() != in_click.y || get_caret_column() != in_click.x) {
		play_theme_sound(theme_cache.caret_moved_sound);
	}
	set_caret_line(in_click.y, false, false, -1);
	set_caret_column(in_click.x);
}

/* Motion. */

void TextEdit::_on_drag_or_mouse_motion_event(Vector2i in_event_position, bool in_is_left_click_or_drag) {
	in_event_position = _to_layout_position(in_event_position);

	if (in_is_left_click_or_drag && get_viewport()->gui_get_drag_data() == Variant()) {
		// This is a selection drag, not a drag and drop.
		_reset_caret_blink_timer();

		if (draw_minimap && !dragging_selection) {
			_update_minimap_drag();
		}
		if (!dragging_minimap && !has_ime_text()) {
			_selection_mode_update();
		}
	}

	_refresh_hovered_gutter(in_event_position);

	if (drag_action && can_drop_data(in_event_position, get_viewport()->gui_get_drag_data())) {
		apply_ime();
		_show_drop_caret();
	}
}

// The drop position is shown with an extra caret that exists only while the drag lasts.
void TextEdit::_show_drop_caret() {
	drag_caret_force_displayed = true;
	const Point2i pos = get_line_column_at_pos(get_local_mouse_pos());

	if (drag_caret_index == -1) {
		carets.push_back(Caret());
		drag_caret_index = carets.size() - 1;
	}

	set_caret_line(pos.y, false, true, -1, drag_caret_index);
	set_caret_column(pos.x, true, drag_caret_index);
	dragging_selection = true;
}

/* Touch. */

bool TextEdit::_on_screen_touch_event(const Ref<InputEventScreenTouch> &in_touch) {
	// A touch screen is in use, so the selection handles come back.
	show_selection_handle = true;

	// A touch on a selection handle takes priority over everything else.
	if (in_touch->is_pressed() && selection_handle_enabled && _grab_selection_handle(in_touch)) {
		return true;
	}
	if (in_touch->is_released() && selection_handle_drag_type != SELECTION_HANDLE_NONE) {
		selection_handle_drag_type = SELECTION_HANDLE_NONE;
		dragging_caret_index = -1;
		accept_event();
		return true;
	}
	if (in_touch->is_pressed() && !in_touch->is_double_tap() && _on_touch_press()) {
		return true;
	}
	if (_is_tap(in_touch) && _on_tap(in_touch)) {
		return true;
	}
	if (in_touch->is_released()) {
		_on_touch_release(in_touch->is_canceled());
	}
	return false;
}

// Returns 0 when the first handle is touched, 1 for the second handle and -1 when neither is. The
// handle sits below the line it belongs to. When both are in reach the nearer one wins.
int TextEdit::_get_touched_handle(const Vector<Point2i> &in_handles, const Vector2 &in_touch_position) const {
	const Vector2 handle_offset(0, get_line_height() + selection_handle_radius);
	const float reach = selection_handle_radius * 2;

	int touched = -1;
	float nearest_distance = reach;
	for (int handle = 0; handle < 2; handle++) {
		if (in_handles[handle].x == -1) {
			continue;
		}
		const float distance = in_touch_position.distance_to(Vector2(in_handles[handle]) + handle_offset);
		if (distance < reach && (touched == -1 || distance <= nearest_distance)) {
			touched = handle;
			nearest_distance = distance;
		}
	}
	return touched;
}

bool TextEdit::_grab_selection_handle(const Ref<InputEventScreenTouch> &in_touch) {
	for (int caret = 0; caret < get_caret_count(); caret++) {
		if (!has_selection(caret)) {
			continue;
		}

		const Vector<Point2i> handles = _get_selection_handles_pos(caret);
		const int handle = _get_touched_handle(handles, in_touch->get_position());
		if (handle == -1) {
			continue;
		}

		// The handle drawn first is the start of the selection on screen. Which end of the
		// selection it moves depends on whether the caret is at the start or at the end.
		const bool is_first_handle = handle == 0;
		selection_handle_drag_type = is_first_handle == is_caret_after_selection_origin(caret) ? SELECTION_HANDLE_START : SELECTION_HANDLE_END;
		const int half_line_height = get_line_height() / 2;
		selection_handle_drag_offset = in_touch->get_position() - Vector2(handles[handle]) - Vector2(0, half_line_height);
		dragging_caret_index = caret;
		_cancel_inertial_scroll();
		accept_event();
		return true;
	}
	return false;
}

// Returns true when the press was a touch on the minimap, which then takes the whole gesture.
bool TextEdit::_on_touch_press() {
	if (draw_minimap) {
		_update_minimap_click();
		if (dragging_minimap) {
			return true;
		}
	}

	if (touch_dragging_deaccel) {
		_cancel_inertial_scroll();
	}
	_begin_touch_drag();
	return false;
}

// A press may turn into a scroll drag, so the scroll position it started from is kept.
void TextEdit::_begin_touch_drag() {
	touch_dragging_starting = true;
	touch_dragging_in_progress = false;

	drag_speed = Vector2();
	drag_accum = Vector2();
	last_drag_accum = Vector2();
	drag_from = Vector2(h_scroll->get_value(), v_scroll->get_value());
	touch_dragging_deaccel = false;
	time_since_motion = 0.0;

	set_internal_frame_enabled(true);
}

// A double tap acts on the press. A single tap acts on the release, because the press may still
// become a drag. A release after a drag or a pan is not a tap.
bool TextEdit::_is_tap(const Ref<InputEventScreenTouch> &in_touch) const {
	if (in_touch->is_double_tap()) {
		return in_touch->is_pressed();
	}
	return in_touch->is_released() && !touch_dragging_in_progress && !pan_gesture_performed;
}

// Returns true when the tap needs no further handling.
bool TextEdit::_on_tap(const Ref<InputEventScreenTouch> &in_touch) {
	const Vector2i position = _to_layout_position(in_touch->get_position());
	_reset_caret_blink_timer();
	apply_ime();

	const Point2i click = get_line_column_at_pos(position);

	const Vector2i gutter = _get_hovered_gutter(position);
	if (gutter != Vector2i(-1, -1)) {
		emit_signal(CACHED_NAME("gutter_clicked"), gutter.y, gutter.x);
		return true;
	}
	if (position.x < _get_text_begin_x()) {
		return true;
	}
	if (draw_minimap && _tap_on_minimap(in_touch)) {
		return true;
	}

	if (in_touch->is_double_tap()) {
		_begin_word_selection();
	} else {
		_move_caret_to_tap(click);
	}

	_click_inline_object_at(click, position.x);
	queue_accessibility_update();
	queue_redraw();
	return false;
}

// Returns true when the tap belonged to the minimap.
bool TextEdit::_tap_on_minimap(const Ref<InputEventScreenTouch> &in_touch) {
	if (in_touch->is_double_tap()) {
		_update_minimap_click();
		return dragging_minimap;
	}
	if (dragging_minimap) {
		// The finger came up, so the minimap drag is over.
		dragging_minimap = false;
		can_drag_minimap = false;
		minimap_clicked = false;
		return true;
	}
	return false;
}

void TextEdit::_move_caret_to_tap(const Point2i &in_click) {
	remove_secondary_carets();
	deselect();

	_push_current_op();
	set_caret_line(in_click.y, false, true, -1, 0);
	set_caret_column(in_click.x, false, 0);
	play_theme_sound(theme_cache.caret_moved_sound);

	adjust_viewport_to_caret();
}

void TextEdit::_on_touch_release(bool in_canceled) {
	// Without a drag, the release finishes a tap like the mouse release finishes a click.
	if (!touch_dragging_in_progress && !has_ime_text()) {
		_end_selection_drag();

		// The virtual keyboard stays hidden after a release on the minimap or at the end of a pan.
		if (editable && !dragging_minimap && !pan_gesture_performed) {
			_show_virtual_keyboard();
		}
		dragging_minimap = false;
		can_drag_minimap = false;
		pan_gesture_performed = false;
	}

	if (touch_dragging_starting || touch_dragging_in_progress) {
		if (in_canceled || drag_speed == Vector2()) {
			_cancel_inertial_scroll();
		} else {
			touch_dragging_deaccel = true;
		}
	}

	touch_dragging_starting = false;
	touch_dragging_in_progress = false;
}

bool TextEdit::_on_screen_drag_event(const Ref<InputEventScreenDrag> &in_drag) {
	show_selection_handle = true;

	if (selection_handle_drag_type != SELECTION_HANDLE_NONE) {
		_drag_selection_handle(in_drag->get_position());
		accept_event();
		return true;
	}

	if (touch_dragging_starting && !touch_dragging_deaccel) {
		_scroll_by_touch_drag(in_drag->get_relative());
	} else {
		// This is probably the drag that follows a double tap, so it extends the selection like a mouse drag.
		_on_drag_or_mouse_motion_event(in_drag->get_position(), true);
	}
	return false;
}

void TextEdit::_drag_selection_handle(const Vector2 &in_position) {
	const Point2i pos = get_line_column_at_pos(in_position - selection_handle_drag_offset);
	const int caret = dragging_caret_index;

	if (selection_handle_drag_type == SELECTION_HANDLE_END) {
		select(get_selection_origin_line(caret), get_selection_origin_column(caret), pos.y, pos.x, caret);
	} else {
		select(pos.y, pos.x, get_caret_line(caret), get_caret_column(caret), caret);
	}
}

void TextEdit::_scroll_by_touch_drag(const Vector2 &in_relative_motion) {
	touch_dragging_in_progress = true;
	drag_accum -= in_relative_motion;

	// The vertical scroll position counts lines, so the pixels dragged are converted.
	const float line_height = MAX(1, get_line_height());
	const float vertical_line_offset = drag_accum.y / line_height;

	const Vector2 target = drag_from + Vector2(drag_accum.x, vertical_line_offset);
	h_scroll->scroll_to(target.x);
	v_scroll->scroll_to(target.y);

	time_since_motion = 0.0;
	accept_event();
	_selection_mode_update();
}

// A pan gesture starts with two fingers, so it marks both a drag and a pan as in progress. The
// first finger that lifts sends a touch release that clears touch_dragging_in_progress, like the
// end of a one finger drag. pan_gesture_performed stays set until the second release, which tells
// that release not to show the virtual keyboard.
void TextEdit::_on_pan_gesture_event(const Ref<InputEventPanGesture> &in_pan) {
	const ScrollValues scroll_before = _get_scroll_values();

	touch_dragging_in_progress = true;
	pan_gesture_performed = true;

	const real_t line_height = text.get_line_height();
	const real_t delta = in_pan->get_delta().y / line_height;
	if (delta < 0) {
		_scroll_up(-delta, false);
	} else {
		_scroll_down(delta, false);
	}
	h_scroll->set_value(h_scroll->get_value() + in_pan->get_delta().x);

	if (_has_scrolled_since(scroll_before)) {
		accept_event();
	}
	_selection_mode_update();
	queue_accessibility_update();
}

/* Keyboard. */

void TextEdit::_on_key_event(const Ref<InputEventKey> &in_key) {
	if (alt_input(in_key)) {
		accept_event();
		return;
	}
	if (!in_key->is_pressed() || is_modifier_only(in_key->get_keycode())) {
		return;
	}

	last_key_is_echo = in_key->is_echo();
	_cancel_drag_and_drop_text();
	_reset_caret_blink_timer();

	if (_run_shortcut(in_key) || _handle_caret_and_text_key(in_key)) {
		accept_event();
	}
}

// The groups run in this order, so an action that two groups share goes to the first one.
bool TextEdit::_run_shortcut(const Ref<InputEventKey> &in_key) {
	return _run_newline_shortcut(in_key) ||
			_handle_delete_key(in_key) ||
			_run_scroll_shortcut(in_key) ||
			(is_shortcut_keys_enabled() && _run_editing_shortcut(in_key)) ||
			_run_misc_shortcut(in_key);
}

bool TextEdit::_run_newline_shortcut(const Ref<InputEventKey> &in_key) {
	static const KeyAction actions[] = {
		{ "ui_text_newline_above", [](TextEdit &in_edit) {
			 in_edit._new_line(false, true);
			 return true;
		 } },
		{ "ui_text_newline_blank", [](TextEdit &in_edit) {
			 in_edit._new_line(false);
			 return true;
		 } },
		{ "ui_text_newline", [](TextEdit &in_edit) {
			 in_edit._new_line();
			 return true;
		 } },
	};
	return run_first_matching_action(*this, in_key, actions);
}

bool TextEdit::_run_scroll_shortcut(const Ref<InputEventKey> &in_key) {
	static const KeyAction actions[] = {
		{ "ui_text_scroll_up", [](TextEdit &in_edit) {
			 in_edit._scroll_lines_up();
			 return true;
		 } },
		{ "ui_text_scroll_down", [](TextEdit &in_edit) {
			 in_edit._scroll_lines_down();
			 return true;
		 } },
	};
	return run_first_matching_action(*this, in_key, actions);
}

// These shortcuts can be switched off together with is_shortcut_keys_enabled().
bool TextEdit::_run_editing_shortcut(const Ref<InputEventKey> &in_key) {
	static const KeyAction actions[] = {
		{ "ui_text_select_all", [](TextEdit &in_edit) {
			 in_edit.select_all();
			 return true;
		 } },
		{ "ui_text_select_word_under_caret", [](TextEdit &in_edit) {
			 in_edit.select_word_under_caret();
			 return true;
		 } },
		{ "ui_text_add_selection_for_next_occurrence", [](TextEdit &in_edit) {
			 in_edit.add_selection_for_next_occurrence();
			 return true;
		 } },
		{ "ui_text_skip_selection_for_next_occurrence", [](TextEdit &in_edit) {
			 in_edit.skip_selection_for_next_occurrence();
			 return true;
		 } },
		// The default key is Escape, which other controls also want, so the event is only taken when something was cleared.
		{ "ui_text_clear_carets_and_selection", [](TextEdit &in_edit) { return in_edit._clear_carets_and_selection(); } },
		{ "ui_cut", [](TextEdit &in_edit) {
			 in_edit.cut();
			 return true;
		 } },
		{ "ui_copy", [](TextEdit &in_edit) {
			 in_edit.copy();
			 return true;
		 } },
		{ "ui_paste", [](TextEdit &in_edit) {
			 in_edit.paste();
			 return true;
		 } },
		{ "ui_undo", [](TextEdit &in_edit) {
			 if (!in_edit.has_undo()) {
				 in_edit.play_theme_sound(in_edit.theme_cache.text_change_rejected_sound);
			 }
			 in_edit.undo();
			 return true;
		 } },
		{ "ui_redo", [](TextEdit &in_edit) {
			 if (!in_edit.has_redo()) {
				 in_edit.play_theme_sound(in_edit.theme_cache.text_change_rejected_sound);
			 }
			 in_edit.redo();
			 return true;
		 } },
		{ "ui_text_caret_add_below", [](TextEdit &in_edit) {
			 in_edit.add_caret_at_carets(true);
			 return true;
		 } },
		{ "ui_text_caret_add_above", [](TextEdit &in_edit) {
			 in_edit.add_caret_at_carets(false);
			 return true;
		 } },
	};
	return run_first_matching_action(*this, in_key, actions);
}

bool TextEdit::_run_misc_shortcut(const Ref<InputEventKey> &in_key) {
	static const KeyAction actions[] = {
		{ "ui_menu", [](TextEdit &in_edit) {
			 in_edit._on_context_menu_key();
			 return true;
		 } },
		{ "ui_text_toggle_insert_mode", [](TextEdit &in_edit) {
			 in_edit.set_overtype_mode_enabled(!in_edit.overtype_mode);
			 return true;
		 } },
		{ "ui_swap_input_direction", [](TextEdit &in_edit) {
			 in_edit._swap_current_input_direction();
			 return true;
		 } },
	};
	return run_first_matching_action(*this, in_key, actions);
}

bool TextEdit::_handle_caret_and_text_key(const Ref<InputEventKey> &in_key) {
	// Shift is taken off because the caret actions do not match with it. It is passed on
	// separately as the modifier that extends the selection.
	Ref<InputEventKey> unshifted = in_key->duplicate();
	unshifted->set_shift_pressed(false);

	return _handle_caret_key(unshifted, in_key->is_shift_pressed()) ||
			_handle_tab_key(unshifted) ||
			_type_character(unshifted);
}

bool TextEdit::_handle_tab_key(const Ref<InputEventKey> &in_key) {
	if (in_key->is_action("ui_focus_mode", true)) {
		tab_input_mode = !tab_input_mode;
		return true;
	}

	// Tab has no unicode value, so it is matched as an action.
	if (tab_input_mode && in_key->is_action("ui_text_indent", true)) {
		if (editable) {
			insert_text_at_caret("\t");
		}
		return true;
	}
	return false;
}

bool TextEdit::_type_character(const Ref<InputEventKey> &in_key) {
	// Only Shift may be held. Any other modifier makes the key a shortcut, not a character.
	const bool has_command_modifier = in_key->is_ctrl_pressed() || in_key->is_alt_pressed() || in_key->is_meta_pressed();
	if (has_command_modifier || !editable || in_key->get_unicode() < 32) {
		return false;
	}
	handle_unicode_input(in_key->get_unicode());
	return true;
}
