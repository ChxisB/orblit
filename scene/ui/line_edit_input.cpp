/**************************************************************************/
/*  line_edit_input.cpp                                                   */

#include "core/input/input.h"
#include "core/os/keyboard.h"
#include "core/os/os.h"
#include "scene/ui/label.h"
#include "scene/ui/line_edit.h"
#include "systems/display/display_system.h"
#include "systems/text/text_system.h"

namespace line_edit_input {

// A second click that is this close in time and place to a double click makes a triple click.
constexpr uint64_t TRIPLE_CLICK_TIMEOUT_MSEC = 600;
constexpr float TRIPLE_CLICK_TOLERANCE = 5;

bool has_primary_clipboard() {
	return DisplaySystem::get_singleton()->has_feature(DisplaySystemEnums::FEATURE_CLIPBOARD_PRIMARY);
}

String character_to_string(char32_t in_character) {
	const char32_t buffer[2] = { in_character, 0 };
	return String(buffer);
}

} // namespace line_edit_input

/* Typed characters. */

void LineEdit::unhandled_key_input(const Ref<InputEvent> &in_event) {
	// A field that was only just focused does not take typing yet.
	if (!editing) {
		return;
	}

	const Ref<InputEventKey> key = in_event;
	if (key.is_null() || !key->is_pressed()) {
		return;
	}

	// Text with modifiers held reaches here after the shortcuts had their chance.
	if (has_focus() && editable && key->get_unicode() >= 32) {
		selection_delete();
		const int previous_length = text.length();
		insert_text_at_caret(line_edit_input::character_to_string(key->get_unicode()));
		if (text.length() != previous_length) {
			_text_changed();
		}
		accept_event();
	}
}

// Handles the keys of a number typed with Alt. Returns whether the key was used.
bool LineEdit::_handle_alt_code_key(const Ref<InputEventKey> &in_key) {
	if (alt_code_entry.is_start_key(in_key)) {
		if (selection.enabled) {
			selection_delete();
		}
		alt_code_entry.begin(in_key);
		_show_alt_code_preview();
		return true;
	}

	if (alt_code_entry.is_update_key(in_key)) {
		alt_code_entry.add_key(in_key);
		_show_alt_code_preview();
		return true;
	}

	if (alt_code_entry.is_submit_key(in_key)) {
		_submit_alt_code();
		return true;
	}

	if (alt_code_entry.is_cancel_key(in_key)) {
		alt_code_entry.end();
		_clear_alt_code_preview();
		_shape();
		return true;
	}
	return false;
}

// The typed number stands in for an IME composition, so the field draws it at the caret.
void LineEdit::_show_alt_code_preview() {
	ime_text = alt_code_entry.get_preview();
	ime_selection = Vector2i(0, -1);
	_shape();
}

void LineEdit::_clear_alt_code_preview() {
	ime_text = String();
	ime_selection = Vector2i();
}

void LineEdit::_submit_alt_code() {
	const int previous_length = text.length();
	const char32_t typed = alt_code_entry.get_typed_character();
	alt_code_entry.end();
	_clear_alt_code_preview();
	if (typed == 0) {
		_shape();
		return;
	}

	insert_text_at_caret(String::chr(typed));
	_queue_text_changed(text.length() != previous_length);
}

/* Events. */

void LineEdit::gui_input(const Ref<InputEvent> &in_event) {
	RETURN_IF(in_event.is_null());

	const Ref<InputEventMouseButton> button = in_event;
	if (button.is_valid()) {
		_on_mouse_button(button);
		return;
	}

	const Ref<InputEventMouseMotion> motion = in_event;
	if (motion.is_valid()) {
		_on_mouse_motion(motion);
		return;
	}

	if (editable && !editing && in_event->is_action_pressed("ui_text_submit", false)) {
		edit();
		emit_signal(CACHED_NAME("editing_toggled"), true);
		accept_event();
		return;
	}

	if (context_menu_enabled && in_event->is_action("ui_menu", true)) {
		_popup_context_menu(get_screen_transform().xform(_get_caret_popup_anchor()));
		menu->grab_focus();
		accept_event();
		return;
	}

	if (is_shortcut_keys_enabled()) {
		if (_handle_clipboard_shortcut(in_event)) {
			accept_event();
			return;
		}
	}

	if (!editing) {
		return;
	}

	const Ref<InputEventKey> key = in_event;
	if (key.is_valid()) {
		_on_key(key);
	}
}

// Copy, cut and select all work without editing, so a read only field can still be copied from.
bool LineEdit::_handle_clipboard_shortcut(const Ref<InputEvent> &in_event) {
	if (in_event->is_action("ui_copy", true)) {
		copy_text();
		return true;
	}
	if (in_event->is_action("ui_text_select_all", true)) {
		select();
		return true;
	}
	if (in_event->is_action("ui_cut", true)) {
		if (editable) {
			cut_text();
		} else {
			copy_text();
		}
		return true;
	}
	return false;
}

/* Mouse. */

void LineEdit::_on_mouse_button(const Ref<InputEventMouseButton> &in_button) {
	const bool pressed = in_button->is_pressed();
	const MouseButton which = in_button->get_button_index();

	if (pressed && which == MouseButton::RIGHT) {
		_on_right_press(in_button);
		return;
	}

	if (editable && is_middle_mouse_paste_enabled() && pressed && which == MouseButton::MIDDLE && line_edit_input::has_primary_clipboard()) {
		_on_middle_press(in_button);
		return;
	}

	if (which != MouseButton::LEFT) {
		return;
	}

	if (editing) {
		_reset_caret_blink_timer();
	}

	if (pressed) {
		_on_left_press(in_button);
	} else {
		_on_left_release(in_button);
	}
}

void LineEdit::_on_right_press(const Ref<InputEventMouseButton> &in_button) {
	apply_ime();

	if (editable && !selection.enabled) {
		set_caret_at_pixel_pos(in_button->get_position().x);
	}

	if (context_menu_enabled) {
		_popup_context_menu(get_screen_transform().xform(get_local_mouse_position()));
	}

	if (editable && !editing) {
		edit(true);
		emit_signal(CACHED_NAME("editing_toggled"), true);
	}

	accept_event();
}

// Pastes the primary clipboard where the middle button was pressed.
void LineEdit::_on_middle_press(const Ref<InputEventMouseButton> &in_button) {
	apply_ime();

	const String pasted_text = DisplaySystem::get_singleton()->clipboard_get_primary().strip_escapes();

	deselect();
	set_caret_at_pixel_pos(in_button->get_position().x);

	if (!editing) {
		edit(true);
		emit_signal(CACHED_NAME("editing_toggled"), true);
	}

	if (!pasted_text.is_empty()) {
		insert_text_at_caret(pasted_text);
		_queue_text_changed(true);
	}
	accept_event();
}

void LineEdit::_on_left_press(const Ref<InputEventMouseButton> &in_button) {
	apply_ime();

	accept_event();

	const Point2 position = in_button->get_position();
	if (editable && !text.is_empty() && _is_over_clear_button(position)) {
		clear_button_status.press_attempt = true;
		clear_button_status.pressing_inside = true;
		queue_redraw();
		return;
	}

	const bool extends_selection = in_button->is_shift_pressed();
	if (extends_selection) {
		shift_selection_check_pre(true);
	}

	set_caret_at_pixel_pos(position.x);
	play_theme_sound(theme_cache.caret_moved_sound);

	if (extends_selection) {
		selection_fill_at_caret();
		selection.creating = true;
	} else {
		_start_pointer_selection(in_button);
	}

	if (editable && !editing) {
		edit(true);
		emit_signal(CACHED_NAME("editing_toggled"), true);
		return;
	}

	queue_redraw();
}

// A plain press selects by click count, starts dragging an existing selection, or starts a new one.
void LineEdit::_start_pointer_selection(const Ref<InputEventMouseButton> &in_button) {
	if (selecting_enabled && !text.is_empty()) {
		const bool is_triple_click = !in_button->is_double_click() &&
				OS::get_singleton()->get_ticks_msec() - last_dblclk < line_edit_input::TRIPLE_CLICK_TIMEOUT_MSEC &&
				in_button->get_position().distance_to(last_dblclk_pos) < line_edit_input::TRIPLE_CLICK_TOLERANCE;
		if (is_triple_click) {
			_select_whole_text();
		} else if (in_button->is_double_click()) {
			_select_word_at_caret(in_button->get_position());
		}
	}

	selection.drag_attempt = false;
	if (selection.double_click) {
		return;
	}

	const bool is_inside_selection = selection.enabled && caret_column >= selection.begin && caret_column <= selection.end;
	if (!pass && drag_and_drop_selection_enabled && is_inside_selection) {
		selection.drag_attempt = true;
	} else {
		deselect();
		selection.start_column = caret_column;
		selection.creating = true;
	}
}

void LineEdit::_select_whole_text() {
	selection.enabled = true;
	selection.begin = 0;
	selection.end = text.length();
	selection.double_click = true;
	last_dblclk = 0;
	set_caret_column(selection.begin);
	_copy_selection_to_primary_clipboard();
	queue_accessibility_update();
}

void LineEdit::_select_word_at_caret(const Point2 &in_position) {
	last_dblclk = OS::get_singleton()->get_ticks_msec();
	last_dblclk_pos = in_position;

	const PackedInt32Array words = TS->shaped_text_get_word_breaks(text_rid);
	for (int i = 0; i < words.size(); i += 2) {
		if (words[i] <= caret_column && words[i + 1] >= caret_column) {
			selection.enabled = true;
			selection.begin = words[i];
			selection.end = words[i + 1];
			selection.double_click = true;
			selection.creating = true;
			selection.start_column = caret_column;
			set_caret_column(selection.end);
			queue_accessibility_update();
			break;
		}
	}
	_copy_selection_to_primary_clipboard();
}

void LineEdit::_copy_selection_to_primary_clipboard() {
	if (!pass && line_edit_input::has_primary_clipboard()) {
		DisplaySystem::get_singleton()->clipboard_set_primary(get_selected_text());
	}
}

void LineEdit::_on_left_release(const Ref<InputEventMouseButton> &in_button) {
	if (selection.enabled) {
		_copy_selection_to_primary_clipboard();
	}

	if (editable && !text.is_empty() && clear_button_enabled) {
		const bool press_attempt = clear_button_status.press_attempt;
		clear_button_status.press_attempt = false;
		if (press_attempt && clear_button_status.pressing_inside && _is_over_clear_button(in_button->get_position())) {
			clear();
			return;
		}
	}

	if (!selection.creating && !selection.double_click) {
		deselect();
	}
	selection.creating = false;
	selection.double_click = false;
	if (!drag_action) {
		selection.drag_attempt = false;
	}

	if (pending_select_all_on_focus) {
		select_all();
		pending_select_all_on_focus = false;
	}

	if (editable) {
		show_virtual_keyboard();
	}

	queue_redraw();
}

void LineEdit::_on_mouse_motion(const Ref<InputEventMouseMotion> &in_motion) {
	const Point2 position = in_motion->get_position();

	if (editable && !text.is_empty() && clear_button_enabled) {
		const bool was_pressing_inside = clear_button_status.pressing_inside;
		clear_button_status.pressing_inside = clear_button_status.press_attempt && _is_over_clear_button(position);
		if (was_pressing_inside != clear_button_status.pressing_inside) {
			queue_redraw();
		}
	}

	if (in_motion->get_button_mask().has_flag(MouseButtonMask::LEFT) && selection.creating) {
		set_caret_at_pixel_pos(position.x);
		selection_fill_at_caret();
		if (selection.double_click) {
			_expand_selection_to_words();
		}
	}

	if (drag_action && can_drop_data(position, get_viewport()->gui_get_drag_data())) {
		drag_caret_force_displayed = true;
		set_caret_at_pixel_pos(position.x);
	}
}

// After a double click, dragging selects whole words.
void LineEdit::_expand_selection_to_words() {
	const PackedInt32Array words = TS->shaped_text_get_word_breaks(text_rid);
	for (int i = 0; i < words.size(); i += 2) {
		if (words[i] <= selection.begin && words[i + 1] >= selection.begin) {
			selection.begin = words[i];
		}
		if (words[i] <= selection.end && words[i + 1] >= selection.end) {
			selection.end = words[i + 1];
			selection.enabled = true;
			break;
		}
	}

	set_caret_column(caret_column < selection.start_column ? selection.begin : selection.end);
}

/* Keys while editing. */

void LineEdit::_on_key(const Ref<InputEventKey> &in_key) {
	if (_handle_alt_code_key(in_key)) {
		queue_redraw();
		accept_event();
		return;
	}

	if (!in_key->is_pressed()) {
		return;
	}

	last_key_is_echo = in_key->is_echo();

	if (_handle_submit_or_cancel_key(in_key) ||
			(is_shortcut_keys_enabled() && _handle_history_key(in_key)) ||
			_handle_delete_key(in_key) ||
			_handle_caret_key(in_key)) {
		accept_event();
		return;
	}

	_reset_caret_blink_timer();

	// Modifiers other than Shift turn a key into a command, so only plain keys type text.
	const bool has_command_modifier = in_key->is_ctrl_pressed() || in_key->is_alt_pressed() || in_key->is_meta_pressed();
	if (!has_command_modifier && editable && in_key->get_unicode() >= 32) {
		selection_delete();
		const int previous_length = text.length();
		insert_text_at_caret(line_edit_input::character_to_string(in_key->get_unicode()));
		if (text.length() != previous_length) {
			_queue_text_changed(true);
		}
		accept_event();
	}
}

// The submit action defaults to Enter and keypad Enter. ui_accept would include Space.
bool LineEdit::_handle_submit_or_cancel_key(const Ref<InputEventKey> &in_key) {
	if (in_key->is_action_pressed("ui_text_submit")) {
		emit_signal(SCENE_NAME(text_submitted), text);

		if (editing && !keep_editing_on_text_submit) {
			unedit();
			play_theme_sound(theme_cache.text_submitted_sound);
			emit_signal(CACHED_NAME("editing_toggled"), false);
			if (DisplaySystem::get_singleton()->has_feature(DisplaySystemEnums::FEATURE_VIRTUAL_KEYBOARD) && virtual_keyboard_enabled) {
				DisplaySystem::get_singleton()->virtual_keyboard_hide();
			}
		}
		return true;
	}

	if (in_key->is_action("ui_cancel")) {
		if (editing) {
			unedit();
			emit_signal(CACHED_NAME("editing_toggled"), false);
		}
		return true;
	}
	return false;
}

bool LineEdit::_handle_history_key(const Ref<InputEventKey> &in_key) {
	if (in_key->is_action("ui_paste", true)) {
		paste_text();
		return true;
	}

	if (in_key->is_action("ui_undo", true)) {
		if (!has_undo()) {
			play_theme_sound(theme_cache.text_change_rejected_sound);
		}
		undo();
		return true;
	}

	if (in_key->is_action("ui_redo", true)) {
		if (!has_redo()) {
			play_theme_sound(theme_cache.text_change_rejected_sound);
		}
		redo();
		return true;
	}
	return false;
}

bool LineEdit::_handle_delete_key(const Ref<InputEventKey> &in_key) {
	struct DeleteKeyAction {
		const char *action;
		bool backwards;
		DeleteSpan span;
	};
	static const DeleteKeyAction actions[] = {
		{ "ui_text_backspace_all_to_left", true, DeleteSpan::LINE_EDGE },
		{ "ui_text_backspace_word", true, DeleteSpan::WHOLE_WORD },
		{ "ui_text_backspace", true, DeleteSpan::CHARACTER },
		{ "ui_text_delete_all_to_right", false, DeleteSpan::LINE_EDGE },
		{ "ui_text_delete_word", false, DeleteSpan::WHOLE_WORD },
		{ "ui_text_delete", false, DeleteSpan::CHARACTER },
	};

	for (const DeleteKeyAction &entry : actions) {
		if (!in_key->is_action(entry.action, true)) {
			continue;
		}
		if (entry.backwards) {
			_backspace(entry.span);
		} else {
			_delete(entry.span);
		}
		return true;
	}
	return false;
}

bool LineEdit::_handle_caret_key(const Ref<InputEventKey> &in_key) {
	struct CaretKeyAction {
		const char *action;
		void (*run)(LineEdit *in_edit, bool in_extend_selection);
	};
	// Up, down and the page keys act as Home and End on a single line.
	static const CaretKeyAction actions[] = {
		{ "ui_text_caret_word_left", [](LineEdit *in_edit, bool in_extend) { in_edit->_move_caret_left(in_extend, true); } },
		{ "ui_text_caret_left", [](LineEdit *in_edit, bool in_extend) { in_edit->_move_caret_left(in_extend); } },
		{ "ui_text_caret_word_right", [](LineEdit *in_edit, bool in_extend) { in_edit->_move_caret_right(in_extend, true); } },
		{ "ui_text_caret_right", [](LineEdit *in_edit, bool in_extend) { in_edit->_move_caret_right(in_extend, false); } },
		{ "ui_text_caret_up", [](LineEdit *in_edit, bool in_extend) { in_edit->_move_caret_start(in_extend); } },
		{ "ui_text_caret_line_start", [](LineEdit *in_edit, bool in_extend) { in_edit->_move_caret_start(in_extend); } },
		{ "ui_text_caret_page_up", [](LineEdit *in_edit, bool in_extend) { in_edit->_move_caret_start(in_extend); } },
		{ "ui_text_caret_down", [](LineEdit *in_edit, bool in_extend) { in_edit->_move_caret_end(in_extend); } },
		{ "ui_text_caret_line_end", [](LineEdit *in_edit, bool in_extend) { in_edit->_move_caret_end(in_extend); } },
		{ "ui_text_caret_page_down", [](LineEdit *in_edit, bool in_extend) { in_edit->_move_caret_end(in_extend); } },
		{ "ui_swap_input_direction", [](LineEdit *in_edit, bool in_extend) { in_edit->_swap_current_input_direction(); } },
	};

	// Shift extends the selection, so the actions are matched without it.
	const Ref<InputEventKey> unshifted = in_key->duplicate();
	const bool extend_selection = unshifted->is_shift_pressed();
	unshifted->set_shift_pressed(false);

	for (const CaretKeyAction &entry : actions) {
		if (unshifted->is_action(entry.action, true)) {
			entry.run(this, extend_selection);
			return true;
		}
	}
	return false;
}

/* Drag and drop. */

Variant LineEdit::get_drag_data(const Point2 &in_point) {
	const Variant custom_data = Control::get_drag_data(in_point);
	if (custom_data != Variant()) {
		return custom_data;
	}

	if (!selection.drag_attempt || !selection.enabled) {
		return Variant();
	}

	const String dragged_text = get_selected_text();
	Label *preview = heap_new(Label);
	preview->set_text(dragged_text);
	preview->set_focus_mode(FOCUS_ACCESSIBILITY);
	preview->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED); // The text is user input.
	preview->add_theme_font_override(SCENE_NAME(font), theme_cache.font);
	preview->add_theme_font_size_override(SCENE_NAME(font_size), theme_cache.font_size);
	preview->add_theme_constant_override(CACHED_NAME("outline_size"), theme_cache.font_outline_size);
	preview->add_theme_color_override(SCENE_NAME(font_color), theme_cache.font_color);
	preview->add_theme_color_override(CACHED_NAME("font_outline_color"), theme_cache.font_outline_color);
	preview->add_theme_style_override(CoreStringName(normal), heap_new(StyleBoxEmpty())); // The label takes no margins from the theme.
	set_drag_preview(preview);
	return dragged_text;
}

bool LineEdit::can_drop_data(const Point2 &in_point, const Variant &in_data_arg) const {
	// A project can accept its own kinds of data.
	if (Control::can_drop_data(in_point, in_data_arg)) {
		return true;
	}
	return is_editable() && in_data_arg.is_string();
}

void LineEdit::drop_data(const Point2 &in_point, const Variant &in_data_arg) {
	Control::drop_data(in_point, in_data_arg);

	if (!in_data_arg.is_string() || !is_editable()) {
		return;
	}

	apply_ime();

	if (in_point != Vector2(Math::INF, Math::INF)) {
		set_caret_at_pixel_pos(in_point.x);
	}

	const bool is_copying = Input::get_singleton()->is_key_pressed(Key::CMD_OR_CTRL);
	// A copy counts the ends of the selection as outside it.
	const bool is_inside_selection = is_copying
			? selection.enabled && caret_column > selection.begin && caret_column < selection.end
			: selection.enabled && caret_column >= selection.begin && caret_column <= selection.end;

	int drop_column = caret_column;
	if (selection.drag_attempt) {
		selection.drag_attempt = false;
		if (!is_inside_selection) {
			if (!is_copying) {
				// Removing the dragged text moves everything after it to the left.
				if (drop_column > selection.end) {
					drop_column -= selection.end - selection.begin;
				}
				selection_delete();
			}
			set_caret_column(drop_column);
			insert_text_at_caret(in_data_arg);
		}
	} else if (selection.enabled && caret_column >= selection.begin && caret_column <= selection.end) {
		drop_column = selection.begin;
		selection_delete();
		set_caret_column(drop_column);
		insert_text_at_caret(in_data_arg);
		grab_focus(true);
	} else {
		insert_text_at_caret(in_data_arg);
		grab_focus(true);
	}

	select(drop_column, caret_column);
	_queue_text_changed(true);
	queue_accessibility_update();
	queue_redraw();
}

Control::CursorShape LineEdit::get_cursor_shape(const Point2 &in_pos_arg) const {
	const bool over_clear_button = !text.is_empty() && is_editable() && _is_over_clear_button(in_pos_arg);
	const bool nothing_to_select = !is_editable() && (!is_selecting_enabled() || text.is_empty());
	if (over_clear_button || nothing_to_select) {
		return CURSOR_ARROW;
	}
	return Control::get_cursor_shape(in_pos_arg);
}

bool LineEdit::_is_over_clear_button(const Point2 &in_pos_arg) const {
	if (!clear_button_enabled || !has_point(in_pos_arg)) {
		return false;
	}
	const Point2 icon_size = _get_right_icon_size(theme_cache.clear_icon);
	return is_layout_rtl() ? in_pos_arg.x < theme_cache.normal->get_margin(SIDE_LEFT) + icon_size.x : in_pos_arg.x > get_size().width - icon_size.y - theme_cache.normal->get_margin(SIDE_RIGHT);
}
