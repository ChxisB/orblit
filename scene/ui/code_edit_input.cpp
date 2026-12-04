/**************************************************************************/
/*  code_edit_input.cpp                                                   */

#include "core/os/keyboard.h"
#include "core/os/os.h"
#include "scene/ui/code_edit.h"

namespace {
// A modifier on its own never edits text, so the editor ignores it.
bool is_bare_modifier(Key in_keycode) {
	return in_keycode == Key::CTRL || in_keycode == Key::ALT || in_keycode == Key::SHIFT || in_keycode == Key::META || in_keycode == Key::CAPSLOCK;
}

bool is_key_press_with_content(const Ref<InputEventKey> &in_key) {
	return in_key->is_pressed() && !is_bare_modifier(in_key->get_keycode());
}

// Characters are typed only while no modifier other than Shift or Caps Lock is held.
bool types_characters(const Ref<InputEventKey> &in_key) {
	return !(in_key->is_ctrl_pressed() || in_key->is_alt_pressed() || in_key->is_meta_pressed());
}

constexpr const char *CARET_MOTION_ACTIONS[] = {
	"ui_text_caret_up",
	"ui_text_caret_down",
	"ui_text_caret_line_start",
	"ui_text_caret_line_end",
	"ui_text_caret_page_up",
	"ui_text_caret_page_down",
};
} // namespace

void CodeEdit::gui_input(const Ref<InputEvent> &in_gui_input) {
	if (_handle_touch(in_gui_input) || _handle_completion_scroll(in_gui_input) || _handle_mouse_button(in_gui_input) || _handle_mouse_motion(in_gui_input)) {
		return;
	}
	if (TextEdit::alt_input(in_gui_input)) {
		accept_event();
		return;
	}

	const Ref<InputEventKey> key = in_gui_input;
	if (key.is_valid()) {
		_handle_key_input(in_gui_input, key);
		return;
	}
	// A mouse drag that started on the completion list must not select text underneath it.
	const bool is_list_drag = Ref<InputEventMouseMotion>(in_gui_input).is_valid() && is_code_completion_drag_started;
	if (!is_list_drag) {
		TextEdit::gui_input(in_gui_input);
	}
}

Vector2i CodeEdit::_mirror_for_rtl(const Point2 &in_pos) const {
	Vector2i mirrored = in_pos;
	if (is_layout_rtl()) {
		mirrored.x = get_size().x - mirrored.x;
	}
	return mirrored;
}

void CodeEdit::_select_completion_option(int in_option) {
	code_completion_current_selected = in_option;
	code_completion_force_item_center = -1;
	code_completion_pan_offset = 0.0f;
	queue_accessibility_update();
	queue_redraw();
}

void CodeEdit::_press_completion_row(real_t in_y) {
	// The list keeps its scroll position until the selection moves by keyboard or wheel.
	if (code_completion_force_item_center == -1) {
		code_completion_force_item_center = code_completion_current_selected;
	}
	code_completion_current_selected = CLAMP(code_completion_line_ofs + (in_y - code_completion_rect.position.y) / get_line_height(), 0, code_completion_options.size() - 1);
	code_completion_pan_offset = 0.0f;
	queue_redraw();
	queue_accessibility_update();
}

bool CodeEdit::_is_over_folded_eol_icon(int in_line, int in_column, real_t in_x) const {
	if (in_line == -1 || !is_line_folded(in_line)) {
		return false;
	}
	// The icon sits after the last wrapped row of a folded line.
	const int wrap_index = get_line_wrap_index_at_column(in_line, in_column);
	if (wrap_index != get_line_wrap_count(in_line)) {
		return false;
	}
	const int icon_width = theme_cache.folded_eol_icon->get_width();
	const int icon_left = get_total_gutter_width() + icon_width + get_line_width(in_line, wrap_index) - get_h_scroll();
	return in_x > icon_left && in_x <= icon_left + icon_width + 3;
}

/* Touch and scrolling */

bool CodeEdit::_handle_touch(const Ref<InputEvent> &in_event) {
	const Ref<InputEventScreenTouch> touch = in_event;
	if (touch.is_null() || in_event->get_device() == InputEvent::DEVICE_ID_EMULATION) {
		return false;
	}
	if (!code_completion_active) {
		if (touch->is_pressed()) {
			set_code_hint("");
		}
		return false;
	}

	const Vector2 touch_pos = touch->get_position();
	if (code_completion_rect.has_point(touch_pos) || code_completion_scroll_rect.has_point(touch_pos)) {
		if (touch->is_pressed()) {
			is_code_completion_drag_started = true;
			_press_completion_row(touch_pos.y);
			if (touch->is_double_tap()) {
				confirm_code_completion();
			}
		} else {
			is_code_completion_drag_started = false;
		}
		accept_event();
		return true;
	}

	// The touch landed outside the completion popup.
	if (touch->is_pressed()) {
		cancel_code_completion();
		set_code_hint("");
		return false;
	}
	is_code_completion_drag_started = false;
	accept_event();
	return true;
}

bool CodeEdit::_get_completion_scroll_delta(const Ref<InputEvent> &in_event, real_t &out_delta) const {
	if (!code_completion_active) {
		return false;
	}
	const Ref<InputEventPanGesture> pan = in_event;
	if (pan.is_valid() && code_completion_rect.has_point(pan->get_position())) {
		out_delta = pan->get_delta().y;
		return true;
	}
	const Ref<InputEventScreenDrag> drag = in_event;
	if (drag.is_valid() && in_event->get_device() != InputEvent::DEVICE_ID_EMULATION && is_code_completion_drag_started) {
		out_delta = -(drag->get_relative().y / (real_t)get_line_height());
		return true;
	}
	return false;
}

bool CodeEdit::_handle_completion_scroll(const Ref<InputEvent> &in_event) {
	real_t rows = 0.0;
	if (!_get_completion_scroll_delta(in_event, rows)) {
		return false;
	}
	// Small movements add up until they amount to one row.
	code_completion_pan_offset += rows;
	if (code_completion_pan_offset <= -1.0) {
		if (code_completion_current_selected > 0) {
			_select_completion_option(code_completion_current_selected - 1);
		}
		code_completion_pan_offset = 0;
	} else if (code_completion_pan_offset >= +1.0) {
		if (code_completion_current_selected < code_completion_options.size() - 1) {
			_select_completion_option(code_completion_current_selected + 1);
		}
		code_completion_pan_offset = 0;
	}
	accept_event();
	return true;
}

/* Mouse buttons */

bool CodeEdit::_handle_mouse_button(const Ref<InputEvent> &in_event) {
	const Ref<InputEventMouseButton> button = in_event;
	if (button.is_null() || in_event->get_device() == InputEvent::DEVICE_ID_EMULATION) {
		return false;
	}
	// Ignore mouse clicks in IME input mode, let TextEdit handle it.
	if (has_ime_text()) {
		TextEdit::gui_input(in_event);
		return true;
	}
	if (_finish_completion_drag(button) || _handle_completion_click(button)) {
		return true;
	}

	cancel_code_completion();
	set_code_hint("");
	if (button->is_pressed()) {
		return _unfold_clicked_line(button);
	}
	_emit_symbol_lookup_for_click(button);
	// TextEdit still gets the event so it can clear its mouse pressed state.
	return false;
}

bool CodeEdit::_finish_completion_drag(const Ref<InputEventMouseButton> &in_button) {
	if (is_code_completion_scroll_pressed && in_button->get_button_index() == MouseButton::LEFT) {
		is_code_completion_scroll_pressed = false;
		accept_event();
		queue_redraw();
		return true;
	}
	if (is_code_completion_drag_started && !in_button->is_pressed()) {
		is_code_completion_drag_started = false;
		accept_event();
		queue_redraw();
		return true;
	}
	return false;
}

bool CodeEdit::_handle_completion_click(const Ref<InputEventMouseButton> &in_button) {
	if (!code_completion_active) {
		return false;
	}
	const Point2 click_pos = in_button->get_position();
	if (code_completion_rect.has_point(click_pos)) {
		_click_completion_list(in_button);
		return true;
	}
	if (code_completion_scroll_rect.has_point(click_pos)) {
		_click_completion_scrollbar(in_button);
		return true;
	}
	return false;
}

void CodeEdit::_click_completion_list(const Ref<InputEventMouseButton> &in_button) {
	if (in_button->is_pressed()) {
		is_code_completion_drag_started = true;
		switch (in_button->get_button_index()) {
			case MouseButton::WHEEL_UP: {
				if (code_completion_current_selected > 0) {
					_select_completion_option(code_completion_current_selected - 1);
				}
			} break;
			case MouseButton::WHEEL_DOWN: {
				if (code_completion_current_selected < code_completion_options.size() - 1) {
					_select_completion_option(code_completion_current_selected + 1);
				}
			} break;
			case MouseButton::LEFT: {
				_press_completion_row(in_button->get_position().y);
				if (in_button->is_double_click()) {
					confirm_code_completion();
				}
			} break;
			default:
				break;
		}
	}
	accept_event();
}

void CodeEdit::_click_completion_scrollbar(const Ref<InputEventMouseButton> &in_button) {
	if (in_button->get_button_index() == MouseButton::LEFT && in_button->is_pressed()) {
		is_code_completion_drag_started = true;
		is_code_completion_scroll_pressed = true;
		_update_scroll_selected_line(in_button->get_position().y);
		queue_accessibility_update();
		queue_redraw();
	}
	accept_event();
}

bool CodeEdit::_unfold_clicked_line(const Ref<InputEventMouseButton> &in_button) {
	if (in_button->get_button_index() != MouseButton::LEFT) {
		return false;
	}
	const Vector2i click_pos = _mirror_for_rtl(in_button->get_position());
	const Point2i line_column = get_line_column_at_pos(click_pos, false);
	if (!_is_over_folded_eol_icon(line_column.y, line_column.x, click_pos.x)) {
		return false;
	}
	unfold_line(line_column.y);
	return true;
}

void CodeEdit::_emit_symbol_lookup_for_click(const Ref<InputEventMouseButton> &in_button) {
	if (in_button->get_button_index() != MouseButton::LEFT || !in_button->is_command_or_control_pressed() || symbol_lookup_word.is_empty()) {
		return;
	}
	const Vector2i click_pos = _mirror_for_rtl(in_button->get_position());
	const Point2i line_column = get_line_column_at_pos(click_pos, false, false);
	if (line_column.y != -1) {
		emit_signal(CACHED_NAME("symbol_lookup"), symbol_lookup_word, line_column.y, line_column.x);
	}
}

/* Mouse motion */

bool CodeEdit::_handle_mouse_motion(const Ref<InputEvent> &in_event) {
	const Ref<InputEventMouseMotion> motion = in_event;
	if (motion.is_null() || in_event->get_device() == InputEvent::DEVICE_ID_EMULATION) {
		return false;
	}
	const Vector2i motion_pos = _mirror_for_rtl(motion->get_position());

	if (symbol_lookup_on_click_enabled) {
		_track_symbol_lookup_hover(motion, motion_pos);
	}
	if (symbol_tooltip_on_hover_enabled) {
		_track_symbol_tooltip_hover(motion_pos);
	}

	const bool scroll_hovered = code_completion_scroll_rect.has_point(motion_pos);
	if (is_code_completion_scroll_hovered != scroll_hovered) {
		is_code_completion_scroll_hovered = scroll_hovered;
		accept_event();
		queue_redraw();
	}
	if (is_code_completion_scroll_pressed) {
		_update_scroll_selected_line(motion_pos.y);
		accept_event();
		queue_accessibility_update();
		queue_redraw();
		return true;
	}
	if (code_completion_active && code_completion_rect.has_point(motion->get_position())) {
		accept_event();
		return true;
	}
	return false;
}

void CodeEdit::_request_symbol_validation(const Point2i &in_line_column) {
	symbol_lookup_new_word = get_lookup_word(in_line_column.y, in_line_column.x);
	if (symbol_lookup_new_word != symbol_lookup_word) {
		emit_signal(CACHED_NAME("symbol_validate"), symbol_lookup_new_word);
	}
}

void CodeEdit::_track_symbol_lookup_hover(const Ref<InputEventMouseMotion> &in_motion, const Vector2i &in_pos) {
	const bool command_held = in_motion->is_command_or_control_pressed();
	const bool no_button_held = in_motion->get_button_mask().is_empty();
	if (command_held && no_button_held) {
		symbol_lookup_pos = get_line_column_at_pos(in_pos, false, false);
		_request_symbol_validation(symbol_lookup_pos);
		return;
	}
	// A drag started under the lookup word, so the word is no longer a link.
	if (!command_held || (!no_button_held && symbol_lookup_pos != get_line_column_at_pos(in_pos, false, false))) {
		set_symbol_lookup_word_as_valid(false);
	}
}

void CodeEdit::_track_symbol_tooltip_hover(const Vector2i &in_pos) {
	const Point2i previous_pos = symbol_tooltip_pos;
	symbol_tooltip_pos = get_line_column_at_pos(in_pos, false, false);
	symbol_tooltip_word = get_lookup_word(symbol_tooltip_pos.y, symbol_tooltip_pos.x);
	if (symbol_tooltip_pos != previous_pos) {
		symbol_tooltip_timer->start();
	}
}

/* Keys */

void CodeEdit::_handle_key_input(const Ref<InputEvent> &in_event, const Ref<InputEventKey> &in_key) {
	if (_handle_lookup_modifier_key(in_key) || !is_key_press_with_content(in_key)) {
		return;
	}
	symbol_tooltip_timer->stop();

	if (_handle_completion_query_key(in_key)) {
		return;
	}
	// Typing or moving the caret narrows the list, unless the list closes first.
	const bool refilter_completion = code_completion_active && _is_completion_filter_key(in_key);
	if (_handle_completion_key(in_key)) {
		return;
	}
	if (_handle_hint_key(in_key) || _handle_indent_or_newline_key(in_key)) {
		return;
	}
	if (_is_caret_motion_key(in_key)) {
		set_code_hint("");
	}

	TextEdit::gui_input(in_event);
	if (refilter_completion) {
		_filter_code_completion_candidates_impl();
	}
}

bool CodeEdit::_handle_lookup_modifier_key(const Ref<InputEventKey> &in_key) {
	const Key lookup_modifier = OS::prefer_meta_over_ctrl() ? Key::META : Key::CTRL;
	if (in_key->get_keycode() != lookup_modifier) {
		return false;
	}
	if (!symbol_lookup_on_click_enabled) {
		return true;
	}
	if (in_key->is_pressed() && !is_dragging_cursor()) {
		_request_symbol_validation(get_line_column_at_pos(get_local_mouse_pos(), false, false));
	} else {
		set_symbol_lookup_word_as_valid(false);
	}
	return true;
}

bool CodeEdit::_handle_completion_query_key(const Ref<InputEventKey> &in_key) {
	if (!code_completion_enabled || !in_key->is_action("ui_text_completion_query", true)) {
		return false;
	}
	request_code_completion(true);
	accept_event();
	return true;
}

bool CodeEdit::_is_completion_filter_key(const Ref<InputEventKey> &in_key) const {
	return in_key->is_action("ui_left", true) || in_key->is_action("ui_right", true) || (types_characters(in_key) && in_key->get_unicode() >= 32);
}

bool CodeEdit::_handle_completion_key(const Ref<InputEventKey> &in_key) {
	if (!code_completion_active) {
		return false;
	}
	if (_handle_completion_navigation_key(in_key)) {
		return true;
	}
	// The caret leaves the word, so the list closes and the key still moves the caret.
	if (in_key->is_action("ui_text_caret_line_end", true)) {
		cancel_code_completion();
	}
	if (in_key->is_action("ui_text_completion_replace", true) || in_key->is_action("ui_text_completion_accept", true)) {
		confirm_code_completion(in_key->is_action("ui_text_completion_replace", true));
	} else if (in_key->is_action("ui_cancel", true)) {
		cancel_code_completion();
	} else if (in_key->is_action("ui_text_backspace", true)) {
		backspace();
		_filter_code_completion_candidates_impl();
	} else {
		return false;
	}
	accept_event();
	return true;
}

bool CodeEdit::_handle_completion_navigation_key(const Ref<InputEventKey> &in_key) {
	const int selected = code_completion_current_selected;
	const int last_option = code_completion_options.size() - 1;
	const int page_rows = theme_cache.code_completion_max_lines;

	// Up and down wrap around the ends of the list. Paging stops at them.
	int target = 0;
	if (in_key->is_action("ui_up", true)) {
		target = selected > 0 ? selected - 1 : last_option;
	} else if (in_key->is_action("ui_down", true)) {
		target = selected < last_option ? selected + 1 : 0;
	} else if (in_key->is_action("ui_page_up", true)) {
		target = MAX(0, selected - page_rows);
	} else if (in_key->is_action("ui_page_down", true)) {
		target = MIN(last_option, selected + page_rows);
	} else {
		return false;
	}
	_select_completion_option(target);
	accept_event();
	return true;
}

bool CodeEdit::_handle_hint_key(const Ref<InputEventKey> &in_key) {
	if (!code_hint.is_empty() && in_key->is_action("ui_cancel", true)) {
		set_code_hint("");
		accept_event();
		return true;
	}
	// A closing bracket ends the argument list. The key still reaches the text.
	if (types_characters(in_key) && in_key->get_unicode() == ')') {
		set_code_hint("");
	}
	return false;
}

bool CodeEdit::_handle_indent_or_newline_key(const Ref<InputEventKey> &in_key) {
	// These replace the TextEdit actions so that auto indent applies.
	if (in_key->is_action("ui_text_indent", true)) {
		do_indent();
		_reset_caret_blink_timer();
	} else if (in_key->is_action("ui_text_dedent", true)) {
		unindent_lines();
		_reset_caret_blink_timer();
	} else if (in_key->is_action("ui_text_newline_above", true)) {
		_new_line(false, true);
	} else if (in_key->is_action("ui_text_newline_blank", true)) {
		_new_line(false);
	} else if (in_key->is_action("ui_text_newline", true)) {
		_new_line();
	} else {
		return false;
	}
	accept_event();
	return true;
}

bool CodeEdit::_is_caret_motion_key(const Ref<InputEventKey> &in_key) const {
	// Shift extends the selection, but the actions are bound without it.
	Ref<InputEventKey> unshifted;
	unshifted = in_key->duplicate();
	unshifted->set_shift_pressed(false);
	for (const char *action : CARET_MOTION_ACTIONS) {
		if (unshifted->is_action(action, true)) {
			return true;
		}
	}
	return false;
}
