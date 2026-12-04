/**************************************************************************/
/*  line_edit.cpp                                                         */

#include "line_edit.h"

#include "core/config/engine.h"
#include "core/input/input.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "core/os/keyboard.h"
#include "core/os/main_loop.h"
#include "scene/stage/window.h"
#include "scene/theme/theme_db.h"
#include "systems/display/accessibility_system.h"
#include "systems/display/display_system.h"
#include "systems/text/text_system.h"

#ifdef TOOLS_ENABLED
#include "editor/settings/editor_settings.h"
#endif

void LineEdit::edit(bool in_hide_focus) {
	_edit(true, in_hide_focus);
}

void LineEdit::_edit(bool in_show_virtual_keyboard, bool in_hide_focus) {
	if (!is_inside_stage()) {
		return;
	}

	if (!has_focus()) {
		grab_focus(in_hide_focus);
		return;
	}

	if (!editable || editing) {
		return;
	}

	if (select_all_on_focus) {
		if (Input::get_singleton()->is_mouse_button_pressed(MouseButton::LEFT)) {
			// Select all when the mouse button is up.
			pending_select_all_on_focus = true;
		} else {
			select_all();
		}
	}

	editing = true;
	_validate_caret_can_draw();

	if (in_show_virtual_keyboard && !pending_select_all_on_focus) {
		show_virtual_keyboard();
	}
	queue_redraw();
}

void LineEdit::unedit() {
	if (!editing) {
		return;
	}

	editing = false;
	_validate_caret_can_draw();

	apply_ime();
	set_caret_column(caret_column); // Update scroll_offset.

	if (DisplaySystem::get_singleton()->has_feature(DisplaySystemEnums::FEATURE_VIRTUAL_KEYBOARD) && virtual_keyboard_enabled) {
		DisplaySystem::get_singleton()->virtual_keyboard_hide();
	}

	if (deselect_on_focus_loss_enabled && !selection.drag_attempt) {
		deselect();
	}
}

bool LineEdit::is_editing() const {
	return editing;
}

void LineEdit::set_keep_editing_on_text_submit(bool in_enabled) {
	keep_editing_on_text_submit = in_enabled;
}

bool LineEdit::is_editing_kept_on_text_submit() const {
	return keep_editing_on_text_submit;
}

// The window that the IME talks to, or INVALID_WINDOW_ID when there is none or the platform has no IME.
DisplaySystemEnums::WindowID LineEdit::_get_ime_window() const {
	if (!get_window() || !DisplaySystem::get_singleton()->has_feature(DisplaySystemEnums::FEATURE_IME)) {
		return DisplaySystemEnums::INVALID_WINDOW_ID;
	}
	return get_window()->get_window_id();
}

void LineEdit::_close_ime_window() {
	const DisplaySystemEnums::WindowID window_id = _get_ime_window();
	if (window_id == DisplaySystemEnums::INVALID_WINDOW_ID) {
		return;
	}
	DisplaySystem::get_singleton()->window_set_ime_position(Point2i(), window_id);
	DisplaySystem::get_singleton()->window_set_ime_rect(Rect2i(), window_id);
	DisplaySystem::get_singleton()->window_set_ime_active(false, window_id);
}

void LineEdit::_update_ime_window_position() {
	const DisplaySystemEnums::WindowID window_id = _get_ime_window();
	if (window_id == DisplaySystemEnums::INVALID_WINDOW_ID) {
		return;
	}

	Point2 position = _get_caret_popup_anchor() + get_global_position();
	Rect2i rect = Rect2i(get_global_position(), get_size());
	if (get_window()->get_embedder()) {
		position += get_viewport()->get_popup_base_transform().get_origin();
		rect.position += get_viewport()->get_popup_base_transform().get_origin();
	}
	// Take into account the window's transform.
	position = get_window()->get_screen_transform().xform(position);
	rect = get_window()->get_screen_transform().xform(rect);
	// The window will move to the updated position the next time the IME is updated, not immediately.
	DisplaySystem::get_singleton()->window_set_ime_active(true, window_id);
	DisplaySystem::get_singleton()->window_set_ime_position(position, window_id);
	DisplaySystem::get_singleton()->window_set_ime_rect(rect, window_id);
}

bool LineEdit::has_ime_text() const {
	return !ime_text.is_empty();
}

void LineEdit::cancel_ime() {
	if (!has_ime_text()) {
		_close_ime_window();
		return;
	}
	ime_text = String();
	ime_selection = Vector2i();
	alt_code_entry.end();
	_close_ime_window();
	_shape();
}

void LineEdit::apply_ime() {
	if (!has_ime_text()) {
		_close_ime_window();
		return;
	}

	// An unfinished number is typed as it stands, without the code page table.
	if (alt_code_entry.is_active()) {
		const char32_t typed = alt_code_entry.get_number_as_character();
		cancel_ime();
		if (typed != 0) {
			insert_text_at_caret(String::chr(typed));
		}
	} else {
		String insert_ime_text = ime_text;
		cancel_ime();
		insert_text_at_caret(insert_ime_text);
	}
}

void LineEdit::set_horizontal_alignment(HorizontalAlignment in_alignment) {
	RETURN_IF_BAD_INDEX((int)in_alignment, 4);
	if (alignment == in_alignment) {
		return;
	}

	alignment = in_alignment;
	_shape();
	queue_redraw();
}

HorizontalAlignment LineEdit::get_horizontal_alignment() const {
	return alignment;
}

void LineEdit::_update_theme_item_cache() {
	Control::_update_theme_item_cache();

	theme_cache.base_scale = get_theme_default_base_scale();
}

void LineEdit::_accessibility_action_set_selection(const Variant &in_data_arg) {
	Dictionary new_selection = in_data_arg;
	int sel_start_pos = new_selection["start_char"];
	int sel_end_pos = new_selection["end_char"];
	select(sel_start_pos, sel_end_pos);
}

void LineEdit::_accessibility_action_replace_selected(const Variant &in_data_arg) {
	String new_text = in_data_arg;
	insert_text_at_caret(new_text);
}

void LineEdit::_accessibility_action_set_value(const Variant &in_data_arg) {
	String new_text = in_data_arg;
	set_text(new_text);
}

void LineEdit::_accessibility_action_menu(const Variant &in_data_arg) {
	_popup_context_menu(get_screen_position() + _get_caret_popup_anchor());
	menu->grab_focus();
}

String LineEdit::_get_accessibility_name() const {
	const String &ac_name = Control::_get_accessibility_name();
	if (!placeholder.is_empty() && ac_name.is_empty()) {
		return atr(placeholder);
	} else {
		return ac_name;
	}
}

void LineEdit::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ENTER_STAGE:
			_follow_editor_caret_settings();
			break;
		case NOTIFICATION_EXIT_STAGE:
		case NOTIFICATION_ACCESSIBILITY_INVALIDATE:
			accessibility_text_root_element = RID();
			break;
		case NOTIFICATION_ACCESSIBILITY_UPDATE:
			_update_accessibility();
			break;
		case NOTIFICATION_RESIZED:
			_fit_to_width();
			scroll_offset = 0.0;
			set_caret_column(get_caret_column());
			break;
		case NOTIFICATION_LAYOUT_DIRECTION_CHANGED:
		case NOTIFICATION_THEME_CHANGED:
			_shape();
			queue_redraw();
			break;
		case NOTIFICATION_TRANSLATION_CHANGED:
			placeholder_translated = atr(placeholder);
			_shape();
			queue_redraw();
			break;
		case NOTIFICATION_WM_WINDOW_FOCUS_IN:
			_set_window_has_focus(true);
			break;
		case NOTIFICATION_WM_WINDOW_FOCUS_OUT:
			_set_window_has_focus(false);
			break;
		case NOTIFICATION_INTERNAL_FRAME:
			_advance_caret_blink();
			break;
		case NOTIFICATION_DRAW:
			_draw_field();
			break;
		case NOTIFICATION_FOCUS_ENTER:
			_on_focus_enter();
			break;
		case NOTIFICATION_FOCUS_EXIT:
			_on_focus_exit();
			break;
		case MainLoop::NOTIFICATION_OS_IME_UPDATE:
			_on_os_ime_update();
			break;
		case NOTIFICATION_DRAG_BEGIN:
			drag_action = true;
			break;
		case NOTIFICATION_DRAG_END:
			_on_drag_end();
			break;
		case NOTIFICATION_MOUSE_EXIT:
			if (drag_caret_force_displayed) {
				drag_caret_force_displayed = false;
				queue_redraw();
			}
			break;
	}
}

// In the editor, the caret follows the editor settings for as long as the field is in the stage.
void LineEdit::_follow_editor_caret_settings() {
#ifdef TOOLS_ENABLED
	if (!Engine::get_singleton()->is_editor_hint() || is_part_of_edited_scene()) {
		return;
	}

	_apply_editor_caret_settings();

	const Callable on_settings_changed = member_callable(this, &LineEdit::_editor_settings_changed);
	if (!EditorSettings::get_singleton()->is_connected("settings_changed", on_settings_changed)) {
		EditorSettings::get_singleton()->connect("settings_changed", on_settings_changed);
	}
#endif
}

void LineEdit::_apply_editor_caret_settings() {
#ifdef TOOLS_ENABLED
	set_caret_blink_enabled(GET_EDITOR_SETTING("text_editor/appearance/caret/caret_blink"));
	set_caret_blink_interval(GET_EDITOR_SETTING("text_editor/appearance/caret/caret_blink_interval"));
#endif
}

void LineEdit::_set_window_has_focus(bool in_focused) {
	window_has_focus = in_focused;
	_validate_caret_can_draw();
	queue_redraw();
}

void LineEdit::_advance_caret_blink() {
	if (!caret_blink_enabled || !caret_can_draw) {
		return;
	}

	caret_blink_timer += get_frame_delta();
	if (caret_blink_timer >= caret_blink_interval) {
		caret_blink_timer = 0.0;
		_toggle_draw_caret();
	}
}

void LineEdit::_on_focus_enter() {
	// Moving focus with the arrow keys must not start editing.
	const Input *input = Input::get_singleton();
	if (input->is_action_pressed("ui_up") || input->is_action_pressed("ui_down") || input->is_action_pressed("ui_left") || input->is_action_pressed("ui_right")) {
		return;
	}

	_edit(virtual_keyboard_show_on_focus);
	emit_signal(CACHED_NAME("editing_toggled"), true);
}

void LineEdit::_on_focus_exit() {
	if (editing) {
		unedit();
		emit_signal(CACHED_NAME("editing_toggled"), false);
	} else if (deselect_on_focus_loss_enabled && !selection.drag_attempt) {
		deselect();
	}
}

void LineEdit::_on_os_ime_update() {
	if (!editing) {
		return;
	}

	const String &new_ime_text = DisplaySystem::get_singleton()->ime_get_text();
	const Vector2i &new_ime_selection = DisplaySystem::get_singleton()->ime_get_selection();
	if (ime_text == new_ime_text && ime_selection == new_ime_selection) {
		return;
	}
	// A window without focus must not start a composition.
	if (!window_has_focus && !new_ime_text.is_empty()) {
		return;
	}

	ime_text = new_ime_text;
	ime_selection = new_ime_selection;

	if (!ime_text.is_empty()) {
		selection_delete();
	}

	_shape();
	set_caret_column(caret_column); // Update scroll_offset.
}

// Ends a drag that began in this field. A successful drag out of the field moves the dragged text, unless it was a copy.
void LineEdit::_on_drag_end() {
	if (!is_drag_successful()) {
		selection.drag_attempt = false;
	} else if (selection.drag_attempt) {
		selection.drag_attempt = false;
		if (is_editable() && !Input::get_singleton()->is_key_pressed(Key::CMD_OR_CTRL)) {
			selection_delete();
		} else if (deselect_on_focus_loss_enabled) {
			deselect();
		}
	}

	drag_action = false;
	drag_caret_force_displayed = false;
	queue_redraw();
}

void LineEdit::set_caret_mid_grapheme_enabled(const bool in_enabled) {
	caret_mid_grapheme_enabled = in_enabled;
}

bool LineEdit::is_caret_mid_grapheme_enabled() const {
	return caret_mid_grapheme_enabled;
}

bool LineEdit::is_caret_blink_enabled() const {
	return caret_blink_enabled;
}

void LineEdit::set_caret_blink_enabled(const bool in_enabled) {
	if (caret_blink_enabled == in_enabled) {
		return;
	}

	caret_blink_enabled = in_enabled;
	set_internal_frame_enabled(in_enabled);

	draw_caret = !caret_blink_enabled;
	if (caret_blink_enabled) {
		caret_blink_timer = 0.0;
	}
	queue_redraw();

	notify_property_list_changed();
}

bool LineEdit::is_caret_force_displayed() const {
	return caret_force_displayed;
}

void LineEdit::set_caret_force_displayed(const bool in_enabled) {
	if (caret_force_displayed == in_enabled) {
		return;
	}

	caret_force_displayed = in_enabled;
	_validate_caret_can_draw();

	queue_redraw();
}

float LineEdit::get_caret_blink_interval() const {
	return caret_blink_interval;
}

void LineEdit::set_caret_blink_interval(const float in_interval) {
	RETURN_IF(in_interval <= 0);
	caret_blink_interval = in_interval;
}

void LineEdit::_reset_caret_blink_timer() {
	if (caret_blink_enabled) {
		draw_caret = true;
		if (caret_can_draw) {
			caret_blink_timer = 0.0;
			queue_redraw();
		}
	}
}

void LineEdit::_toggle_draw_caret() {
	draw_caret = !draw_caret;
	if (is_visible_in_stage() && caret_can_draw) {
		queue_redraw();
	}
}

void LineEdit::_validate_caret_can_draw() {
	if (caret_blink_enabled) {
		draw_caret = true;
		caret_blink_timer = 0.0;
	}
	caret_can_draw = (caret_force_displayed && !is_part_of_edited_scene()) || (editing && (window_has_focus || (menu && menu->has_focus())) && has_focus());
}

void LineEdit::_set_text(String in_text, bool in_emit_signal) {
	clear_internal();

	String previous_text = get_text();
	insert_text_at_caret(in_text);

	if (get_text() != previous_text) {
		_create_undo_state();
		if (in_emit_signal) {
			_text_changed();
		}
	}

	queue_redraw();
	caret_column = 0;
	scroll_offset = 0.0;
}

void LineEdit::set_text(String in_text) {
	_set_text(in_text);
}

void LineEdit::set_text_with_selection(const String &in_text) {
	Selection selection_copy = selection;

	clear_internal();

	String previous_text = get_text();
	insert_text_at_caret(in_text);

	if (get_text() != previous_text) {
		_create_undo_state();
	}

	int tlen = text.length();
	selection = selection_copy;
	selection.begin = MIN(selection.begin, tlen);
	selection.end = MIN(selection.end, tlen);
	selection.start_column = MIN(selection.start_column, tlen);

	queue_redraw();
}

void LineEdit::set_text_direction(Control::TextDirection in_text_direction) {
	RETURN_IF((int)in_text_direction < -1 || (int)in_text_direction > 3);
	if (text_direction != in_text_direction) {
		text_direction = in_text_direction;
		if (text_direction != TEXT_DIRECTION_AUTO && text_direction != TEXT_DIRECTION_INHERITED) {
			input_direction = text_direction;
		}
		_shape();

		if (menu_dir) {
			menu_dir->set_item_checked(menu_dir->get_item_index(MENU_DIR_INHERITED), text_direction == TEXT_DIRECTION_INHERITED);
			menu_dir->set_item_checked(menu_dir->get_item_index(MENU_DIR_AUTO), text_direction == TEXT_DIRECTION_AUTO);
			menu_dir->set_item_checked(menu_dir->get_item_index(MENU_DIR_LTR), text_direction == TEXT_DIRECTION_LTR);
			menu_dir->set_item_checked(menu_dir->get_item_index(MENU_DIR_RTL), text_direction == TEXT_DIRECTION_RTL);
		}
		queue_redraw();
	}
}

Control::TextDirection LineEdit::get_text_direction() const {
	return text_direction;
}

void LineEdit::set_language(const String &in_language) {
	if (language != in_language) {
		language = in_language;
		_shape();
		queue_redraw();
	}
}

String LineEdit::get_language() const {
	return language;
}

void LineEdit::set_draw_control_chars(bool in_draw_control_chars) {
	if (draw_control_chars != in_draw_control_chars) {
		draw_control_chars = in_draw_control_chars;
		if (menu && menu->get_item_index(MENU_DISPLAY_UCC) >= 0) {
			menu->set_item_checked(menu->get_item_index(MENU_DISPLAY_UCC), draw_control_chars);
		}
		_shape();
		queue_redraw();
	}
}

bool LineEdit::get_draw_control_chars() const {
	return draw_control_chars;
}

void LineEdit::set_structured_text_bidi_override(TextSystem::StructuredTextParser in_parser) {
	if (st_parser != in_parser) {
		st_parser = in_parser;
		_shape();
		queue_redraw();
	}
}

TextSystem::StructuredTextParser LineEdit::get_structured_text_bidi_override() const {
	return st_parser;
}

void LineEdit::set_structured_text_bidi_override_options(const Array &in_args) {
	st_args = Array(in_args);
	_shape();
	queue_redraw();
}

Array LineEdit::get_structured_text_bidi_override_options() const {
	return Array(st_args);
}

void LineEdit::clear() {
	bool was_empty = text.is_empty();
	clear_internal();
	_clear_redo();
	if (!was_empty) {
		_emit_text_change();
	}

	// This should reset virtual keyboard state if needed.
	if (editing) {
		show_virtual_keyboard();
	}
}

void LineEdit::show_virtual_keyboard() {
	_update_ime_window_position();

	if (DisplaySystem::get_singleton()->has_feature(DisplaySystemEnums::FEATURE_VIRTUAL_KEYBOARD) && virtual_keyboard_enabled) {
		if (selection.enabled) {
			DisplaySystem::get_singleton()->virtual_keyboard_show(text, get_global_rect(), DisplaySystemEnums::VirtualKeyboardType(virtual_keyboard_type), max_length, selection.begin, selection.end);
		} else {
			DisplaySystem::get_singleton()->virtual_keyboard_show(text, get_global_rect(), DisplaySystemEnums::VirtualKeyboardType(virtual_keyboard_type), max_length, caret_column);
		}
	}
}

String LineEdit::get_text() const {
	return text;
}

void LineEdit::set_placeholder(String in_text) {
	if (placeholder == in_text) {
		return;
	}

	placeholder = in_text;
	placeholder_translated = atr(placeholder);
	_shape();
	queue_redraw();
	update_configuration_warnings();
}

String LineEdit::get_placeholder() const {
	return placeholder;
}

int LineEdit::get_caret_column() const {
	return caret_column;
}

int LineEdit::get_next_composite_character_column(int in_column) const {
	RETURN_VALUE_IF_BAD_INDEX(in_column, text.length() + 1, -1);
	if (in_column == text.length()) {
		return in_column;
	} else {
		return TS->shaped_text_next_character_pos(text_rid, in_column);
	}
}

int LineEdit::get_previous_composite_character_column(int in_column) const {
	RETURN_VALUE_IF_BAD_INDEX(in_column, text.length() + 1, -1);
	if (in_column == 0) {
		return 0;
	} else {
		return TS->shaped_text_prev_character_pos(text_rid, in_column);
	}
}

void LineEdit::set_scroll_offset(float in_pos_arg) {
	scroll_offset = in_pos_arg;
	if (scroll_offset < 0.0) {
		scroll_offset = 0.0;
	}
}

float LineEdit::get_scroll_offset() const {
	return scroll_offset;
}

void LineEdit::clear_internal() {
	deselect();
	_clear_undo_stack();
	caret_column = 0;
	scroll_offset = 0.0;
	undo_text = "";
	text = "";
	_shape();
	queue_redraw();
}

void LineEdit::set_max_length(int in_max_length) {
	RETURN_IF(in_max_length < 0);
	max_length = in_max_length;
	set_text(text);
}

int LineEdit::get_max_length() const {
	return max_length;
}

void LineEdit::set_editable(bool in_editable) {
	if (editable == in_editable) {
		return;
	}

	editable = in_editable;

	if (!editable && editing) {
		unedit();
		emit_signal(CACHED_NAME("editing_toggled"), false);
	}

	if (editable && has_focus() && !editing) {
		edit();
		emit_signal(CACHED_NAME("editing_toggled"), true);
	}

	_validate_caret_can_draw();

	update_minimum_size();
	queue_accessibility_update();
	queue_redraw();
}

bool LineEdit::is_editable() const {
	return editable;
}

void LineEdit::set_secret(bool in_secret) {
	if (pass == in_secret) {
		return;
	}

	pass = in_secret;
	_shape();
	set_caret_column(caret_column); // Update scroll_offset.
	queue_redraw();
}

bool LineEdit::is_secret() const {
	return pass;
}

void LineEdit::set_secret_character(const String &in_string_arg) {
	String c = in_string_arg;
	if (c.length() > 1) {
		PRINT_WARNING("Secret character must be exactly one character long (" + itos(c.length()) + " characters given).");
		c = c.left(1);
	}
	if (secret_character == c) {
		return;
	}
	secret_character = c;
	_shape();
	set_caret_column(caret_column); // Update scroll_offset.
	queue_redraw();
}

String LineEdit::get_secret_character() const {
	return secret_character;
}

bool LineEdit::is_text_field() const {
	return true;
}

void LineEdit::set_context_menu_enabled(bool in_enable) {
	context_menu_enabled = in_enable;
}

bool LineEdit::is_context_menu_enabled() {
	return context_menu_enabled;
}

void LineEdit::show_emoji_and_symbol_picker() {
	_update_ime_window_position();
	DisplaySystem::get_singleton()->show_emoji_and_symbol_picker();
}

void LineEdit::set_emoji_menu_enabled(bool in_enabled) {
	if (emoji_menu_enabled != in_enabled) {
		emoji_menu_enabled = in_enabled;
	}
}

bool LineEdit::is_emoji_menu_enabled() const {
	return emoji_menu_enabled;
}

void LineEdit::set_backspace_deletes_composite_character_enabled(bool in_enabled) {
	backspace_deletes_composite_character_enabled = in_enabled;
}

bool LineEdit::is_backspace_deletes_composite_character_enabled() const {
	return backspace_deletes_composite_character_enabled;
}

void LineEdit::_editor_settings_changed() {
#ifdef TOOLS_ENABLED
	if (!EditorSettings::get_singleton()->check_changed_settings_in_group("text_editor/appearance/caret")) {
		return;
	}
	set_caret_blink_enabled(GET_EDITOR_SETTING("text_editor/appearance/caret/caret_blink"));
	set_caret_blink_interval(GET_EDITOR_SETTING("text_editor/appearance/caret/caret_blink_interval"));
#endif
}

void LineEdit::set_expand_to_text_length_enabled(bool in_enabled) {
	expand_to_text_length = in_enabled;
	update_minimum_size();
	set_caret_column(caret_column);
}

bool LineEdit::is_expand_to_text_length_enabled() const {
	return expand_to_text_length;
}

void LineEdit::set_clear_button_enabled(bool in_enabled) {
	if (clear_button_enabled == in_enabled) {
		return;
	}
	clear_button_enabled = in_enabled;
	_fit_to_width();
	update_minimum_size();
	queue_redraw();
}

bool LineEdit::is_clear_button_enabled() const {
	return clear_button_enabled;
}

void LineEdit::set_shortcut_keys_enabled(bool in_enabled) {
	shortcut_keys_enabled = in_enabled;
}

bool LineEdit::is_shortcut_keys_enabled() const {
	return shortcut_keys_enabled;
}

void LineEdit::set_virtual_keyboard_enabled(bool in_enable) {
	virtual_keyboard_enabled = in_enable;
}

bool LineEdit::is_virtual_keyboard_enabled() const {
	return virtual_keyboard_enabled;
}

void LineEdit::set_virtual_keyboard_show_on_focus(bool in_show_on_focus) {
	virtual_keyboard_show_on_focus = in_show_on_focus;
}

bool LineEdit::get_virtual_keyboard_show_on_focus() const {
	return virtual_keyboard_show_on_focus;
}

void LineEdit::set_virtual_keyboard_type(VirtualKeyboardType in_type_arg) {
	virtual_keyboard_type = in_type_arg;
}

LineEdit::VirtualKeyboardType LineEdit::get_virtual_keyboard_type() const {
	return virtual_keyboard_type;
}

void LineEdit::set_middle_mouse_paste_enabled(bool in_enabled) {
	middle_mouse_paste_enabled = in_enabled;
}

bool LineEdit::is_middle_mouse_paste_enabled() const {
	return middle_mouse_paste_enabled;
}

void LineEdit::set_selecting_enabled(bool in_enabled) {
	if (selecting_enabled == in_enabled) {
		return;
	}

	selecting_enabled = in_enabled;

	if (!selecting_enabled) {
		deselect();
	}
}

bool LineEdit::is_selecting_enabled() const {
	return selecting_enabled;
}

void LineEdit::set_deselect_on_focus_loss_enabled(const bool in_enabled) {
	if (deselect_on_focus_loss_enabled == in_enabled) {
		return;
	}

	deselect_on_focus_loss_enabled = in_enabled;
	if (in_enabled && selection.enabled && !has_focus()) {
		deselect();
	}
}

bool LineEdit::is_deselect_on_focus_loss_enabled() const {
	return deselect_on_focus_loss_enabled;
}

void LineEdit::set_drag_and_drop_selection_enabled(const bool in_enabled) {
	drag_and_drop_selection_enabled = in_enabled;
}

bool LineEdit::is_drag_and_drop_selection_enabled() const {
	return drag_and_drop_selection_enabled;
}

void LineEdit::_texture_changed() {
	_fit_to_width();
	update_minimum_size();
	queue_redraw();
}

void LineEdit::set_right_icon(const Ref<Texture2D> &in_icon) {
	if (right_icon == in_icon) {
		return;
	}

	if (right_icon.is_valid()) {
		right_icon->disconnect_changed(member_callable(this, &LineEdit::_texture_changed));
	}

	right_icon = in_icon;

	if (right_icon.is_valid()) {
		right_icon->connect_changed(member_callable(this, &LineEdit::_texture_changed));
	}

	_fit_to_width();
	update_minimum_size();
	queue_redraw();
}

Ref<Texture2D> LineEdit::get_right_icon() {
	return right_icon;
}

void LineEdit::set_icon_expand_mode(ExpandMode in_mode) {
	if (icon_expand_mode == in_mode) {
		return;
	}

	icon_expand_mode = in_mode;
	queue_redraw();
	update_minimum_size();
	notify_property_list_changed();
}

LineEdit::ExpandMode LineEdit::get_icon_expand_mode() const {
	return icon_expand_mode;
}

void LineEdit::set_right_icon_scale(float in_scale) {
	if (right_icon_scale == in_scale) {
		return;
	}

	right_icon_scale = in_scale;
	queue_redraw();
	update_minimum_size();
}

float LineEdit::get_right_icon_scale() const {
	return right_icon_scale;
}

void LineEdit::set_flat(bool in_enabled) {
	if (flat != in_enabled) {
		flat = in_enabled;
		queue_redraw();
	}
}

bool LineEdit::is_flat() const {
	return flat;
}

void LineEdit::set_select_all_on_focus(bool in_enabled) {
	select_all_on_focus = in_enabled;
}

bool LineEdit::is_select_all_on_focus() const {
	return select_all_on_focus;
}

void LineEdit::clear_pending_select_all_on_focus() {
	pending_select_all_on_focus = false;
}

PackedStringArray LineEdit::get_configuration_warnings() const {
	PackedStringArray warnings = Control::get_configuration_warnings();
	if (secret_character.length() > 1) {
		warnings.push_back("Secret Character property supports only one character. Extra characters will be ignored.");
	}
	return warnings;
}

// The text as it is shaped: the placeholder for an empty field, bullets for a secret, and the
// IME composition spliced in at the caret.
String LineEdit::_get_displayed_text() const {
	if (_is_showing_placeholder()) {
		return placeholder_translated;
	}
	if (pass) {
		const String bullet = secret_character.is_empty() ? U"•" : secret_character.left(1);
		return bullet.repeat(text.length() + ime_text.length());
	}
	if (ime_text.is_empty()) {
		return text;
	}
	return text.substr(0, caret_column) + ime_text + text.substr(caret_column);
}

void LineEdit::_shape() {
	const Ref<Font> &font = theme_cache.font;
	if (font.is_null()) {
		return;
	}

	const Size2 old_size = TS->shaped_text_get_size(text_rid);
	TS->shaped_text_clear(text_rid);

	const String displayed_text = _get_displayed_text();
	if (text_direction == Control::TEXT_DIRECTION_INHERITED) {
		TS->shaped_text_set_direction(text_rid, is_layout_rtl() ? TextSystem::DIRECTION_RTL : TextSystem::DIRECTION_LTR);
	} else {
		TS->shaped_text_set_direction(text_rid, (TextSystem::Direction)text_direction);
	}
	TS->shaped_text_set_preserve_control(text_rid, draw_control_chars);

	const String &lang = language.is_empty() ? _get_locale() : language;
	TS->shaped_text_add_string(text_rid, displayed_text, font->get_rids(), theme_cache.font_size, font->get_opentype_features(), lang);
	TS->shaped_text_set_bidi_override(text_rid, structured_text_parser(st_parser, st_args, displayed_text));

	full_width = TS->shaped_text_get_size(text_rid).x;
	_fit_to_width();

	const Size2 new_size = TS->shaped_text_get_size(text_rid);
	if ((expand_to_text_length && old_size.x != new_size.x) || old_size.y != new_size.y) {
		update_minimum_size();
	}

	// The text elements of the old shape are stale.
	if (accessibility_text_root_element.is_valid()) {
		AccessibilitySystem::get_singleton()->free_element(accessibility_text_root_element);
		accessibility_text_root_element = RID();
	}

	queue_accessibility_update();
}

void LineEdit::_validate_property(PropertyInfo &in_property) const {
	if (!Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	if (!caret_blink_enabled && in_property.name == "caret_blink_interval") {
		in_property.usage = PROPERTY_USAGE_NO_EDITOR;
	} else if (icon_expand_mode != EXPAND_MODE_FIT_TO_LINE_EDIT && in_property.name == "right_icon_scale") {
		in_property.usage = PROPERTY_USAGE_NO_EDITOR;
	}
}

void LineEdit::register_members() {
	// Private exposed API.
	ClassRegistry::bind_method(D_METHOD("_set_text", "text", "emit_signal"), &LineEdit::_set_text, DEFVAL(false));

	// Public API.
	ClassRegistry::bind_method(D_METHOD("has_ime_text"), &LineEdit::has_ime_text);
	ClassRegistry::bind_method(D_METHOD("cancel_ime"), &LineEdit::cancel_ime);
	ClassRegistry::bind_method(D_METHOD("apply_ime"), &LineEdit::apply_ime);

	ClassRegistry::bind_method(D_METHOD("set_horizontal_alignment", "alignment"), &LineEdit::set_horizontal_alignment);
	ClassRegistry::bind_method(D_METHOD("get_horizontal_alignment"), &LineEdit::get_horizontal_alignment);

	ClassRegistry::bind_method(D_METHOD("edit", "hide_focus"), &LineEdit::edit, DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("unedit"), &LineEdit::unedit);
	ClassRegistry::bind_method(D_METHOD("is_editing"), &LineEdit::is_editing);
	ClassRegistry::bind_method(D_METHOD("set_keep_editing_on_text_submit", "enable"), &LineEdit::set_keep_editing_on_text_submit);
	ClassRegistry::bind_method(D_METHOD("is_editing_kept_on_text_submit"), &LineEdit::is_editing_kept_on_text_submit);
	ClassRegistry::bind_method(D_METHOD("clear"), &LineEdit::clear);
	ClassRegistry::bind_method(D_METHOD("select", "from", "to"), &LineEdit::select, DEFVAL(0), DEFVAL(-1));
	ClassRegistry::bind_method(D_METHOD("select_all"), &LineEdit::select_all);
	ClassRegistry::bind_method(D_METHOD("deselect"), &LineEdit::deselect);
	ClassRegistry::bind_method(D_METHOD("has_undo"), &LineEdit::has_undo);
	ClassRegistry::bind_method(D_METHOD("has_redo"), &LineEdit::has_redo);
	ClassRegistry::bind_method(D_METHOD("has_selection"), &LineEdit::has_selection);
	ClassRegistry::bind_method(D_METHOD("get_selected_text"), &LineEdit::get_selected_text);
	ClassRegistry::bind_method(D_METHOD("get_selection_from_column"), &LineEdit::get_selection_from_column);
	ClassRegistry::bind_method(D_METHOD("get_selection_to_column"), &LineEdit::get_selection_to_column);
	ClassRegistry::bind_method(D_METHOD("set_text", "text"), &LineEdit::set_text);
	ClassRegistry::bind_method(D_METHOD("get_text"), &LineEdit::get_text);
	ClassRegistry::bind_method(D_METHOD("get_draw_control_chars"), &LineEdit::get_draw_control_chars);
	ClassRegistry::bind_method(D_METHOD("set_draw_control_chars", "enable"), &LineEdit::set_draw_control_chars);
	ClassRegistry::bind_method(D_METHOD("set_text_direction", "direction"), &LineEdit::set_text_direction);
	ClassRegistry::bind_method(D_METHOD("get_text_direction"), &LineEdit::get_text_direction);
	ClassRegistry::bind_method(D_METHOD("set_language", "language"), &LineEdit::set_language);
	ClassRegistry::bind_method(D_METHOD("get_language"), &LineEdit::get_language);
	ClassRegistry::bind_method(D_METHOD("set_structured_text_bidi_override", "parser"), &LineEdit::set_structured_text_bidi_override);
	ClassRegistry::bind_method(D_METHOD("get_structured_text_bidi_override"), &LineEdit::get_structured_text_bidi_override);
	ClassRegistry::bind_method(D_METHOD("set_structured_text_bidi_override_options", "args"), &LineEdit::set_structured_text_bidi_override_options);
	ClassRegistry::bind_method(D_METHOD("get_structured_text_bidi_override_options"), &LineEdit::get_structured_text_bidi_override_options);
	ClassRegistry::bind_method(D_METHOD("set_placeholder", "text"), &LineEdit::set_placeholder);
	ClassRegistry::bind_method(D_METHOD("get_placeholder"), &LineEdit::get_placeholder);
	ClassRegistry::bind_method(D_METHOD("set_caret_column", "position"), &LineEdit::set_caret_column);
	ClassRegistry::bind_method(D_METHOD("get_caret_column"), &LineEdit::get_caret_column);
	ClassRegistry::bind_method(D_METHOD("get_next_composite_character_column", "column"), &LineEdit::get_next_composite_character_column);
	ClassRegistry::bind_method(D_METHOD("get_previous_composite_character_column", "column"), &LineEdit::get_previous_composite_character_column);
	ClassRegistry::bind_method(D_METHOD("get_scroll_offset"), &LineEdit::get_scroll_offset);
	ClassRegistry::bind_method(D_METHOD("set_expand_to_text_length_enabled", "enabled"), &LineEdit::set_expand_to_text_length_enabled);
	ClassRegistry::bind_method(D_METHOD("is_expand_to_text_length_enabled"), &LineEdit::is_expand_to_text_length_enabled);
	ClassRegistry::bind_method(D_METHOD("set_caret_blink_enabled", "enabled"), &LineEdit::set_caret_blink_enabled);
	ClassRegistry::bind_method(D_METHOD("is_caret_blink_enabled"), &LineEdit::is_caret_blink_enabled);
	ClassRegistry::bind_method(D_METHOD("set_caret_mid_grapheme_enabled", "enabled"), &LineEdit::set_caret_mid_grapheme_enabled);
	ClassRegistry::bind_method(D_METHOD("is_caret_mid_grapheme_enabled"), &LineEdit::is_caret_mid_grapheme_enabled);
	ClassRegistry::bind_method(D_METHOD("set_caret_force_displayed", "enabled"), &LineEdit::set_caret_force_displayed);
	ClassRegistry::bind_method(D_METHOD("is_caret_force_displayed"), &LineEdit::is_caret_force_displayed);
	ClassRegistry::bind_method(D_METHOD("set_caret_blink_interval", "interval"), &LineEdit::set_caret_blink_interval);
	ClassRegistry::bind_method(D_METHOD("get_caret_blink_interval"), &LineEdit::get_caret_blink_interval);
	ClassRegistry::bind_method(D_METHOD("set_max_length", "chars"), &LineEdit::set_max_length);
	ClassRegistry::bind_method(D_METHOD("get_max_length"), &LineEdit::get_max_length);
	ClassRegistry::bind_method(D_METHOD("insert_text_at_caret", "text"), &LineEdit::insert_text_at_caret);
	ClassRegistry::bind_method(D_METHOD("delete_char_at_caret"), &LineEdit::delete_char);
	ClassRegistry::bind_method(D_METHOD("delete_text", "from_column", "to_column"), &LineEdit::delete_text);
	ClassRegistry::bind_method(D_METHOD("set_editable", "enabled"), &LineEdit::set_editable);
	ClassRegistry::bind_method(D_METHOD("is_editable"), &LineEdit::is_editable);
	ClassRegistry::bind_method(D_METHOD("set_secret", "enabled"), &LineEdit::set_secret);
	ClassRegistry::bind_method(D_METHOD("is_secret"), &LineEdit::is_secret);
	ClassRegistry::bind_method(D_METHOD("set_secret_character", "character"), &LineEdit::set_secret_character);
	ClassRegistry::bind_method(D_METHOD("get_secret_character"), &LineEdit::get_secret_character);
	ClassRegistry::bind_method(D_METHOD("menu_option", "option"), &LineEdit::menu_option);
	// Builds without the advanced GUI leave out PopupMenu, so this getter goes too.
#ifndef ADVANCED_GUI_DISABLED
	ClassRegistry::bind_method(D_METHOD("get_menu"), &LineEdit::get_menu);
#endif // ADVANCED_GUI_DISABLED
	ClassRegistry::bind_method(D_METHOD("is_menu_visible"), &LineEdit::is_menu_visible);
	ClassRegistry::bind_method(D_METHOD("set_context_menu_enabled", "enable"), &LineEdit::set_context_menu_enabled);
	ClassRegistry::bind_method(D_METHOD("is_context_menu_enabled"), &LineEdit::is_context_menu_enabled);
	ClassRegistry::bind_method(D_METHOD("set_emoji_menu_enabled", "enable"), &LineEdit::set_emoji_menu_enabled);
	ClassRegistry::bind_method(D_METHOD("is_emoji_menu_enabled"), &LineEdit::is_emoji_menu_enabled);
	ClassRegistry::bind_method(D_METHOD("set_backspace_deletes_composite_character_enabled", "enable"), &LineEdit::set_backspace_deletes_composite_character_enabled);
	ClassRegistry::bind_method(D_METHOD("is_backspace_deletes_composite_character_enabled"), &LineEdit::is_backspace_deletes_composite_character_enabled);
	ClassRegistry::bind_method(D_METHOD("set_virtual_keyboard_enabled", "enable"), &LineEdit::set_virtual_keyboard_enabled);
	ClassRegistry::bind_method(D_METHOD("is_virtual_keyboard_enabled"), &LineEdit::is_virtual_keyboard_enabled);
	ClassRegistry::bind_method(D_METHOD("set_virtual_keyboard_show_on_focus", "show_on_focus"), &LineEdit::set_virtual_keyboard_show_on_focus);
	ClassRegistry::bind_method(D_METHOD("get_virtual_keyboard_show_on_focus"), &LineEdit::get_virtual_keyboard_show_on_focus);
	ClassRegistry::bind_method(D_METHOD("set_virtual_keyboard_type", "type"), &LineEdit::set_virtual_keyboard_type);
	ClassRegistry::bind_method(D_METHOD("get_virtual_keyboard_type"), &LineEdit::get_virtual_keyboard_type);
	ClassRegistry::bind_method(D_METHOD("set_clear_button_enabled", "enable"), &LineEdit::set_clear_button_enabled);
	ClassRegistry::bind_method(D_METHOD("is_clear_button_enabled"), &LineEdit::is_clear_button_enabled);
	ClassRegistry::bind_method(D_METHOD("set_shortcut_keys_enabled", "enable"), &LineEdit::set_shortcut_keys_enabled);
	ClassRegistry::bind_method(D_METHOD("is_shortcut_keys_enabled"), &LineEdit::is_shortcut_keys_enabled);
	ClassRegistry::bind_method(D_METHOD("set_middle_mouse_paste_enabled", "enable"), &LineEdit::set_middle_mouse_paste_enabled);
	ClassRegistry::bind_method(D_METHOD("is_middle_mouse_paste_enabled"), &LineEdit::is_middle_mouse_paste_enabled);
	ClassRegistry::bind_method(D_METHOD("set_selecting_enabled", "enable"), &LineEdit::set_selecting_enabled);
	ClassRegistry::bind_method(D_METHOD("is_selecting_enabled"), &LineEdit::is_selecting_enabled);
	ClassRegistry::bind_method(D_METHOD("set_deselect_on_focus_loss_enabled", "enable"), &LineEdit::set_deselect_on_focus_loss_enabled);
	ClassRegistry::bind_method(D_METHOD("is_deselect_on_focus_loss_enabled"), &LineEdit::is_deselect_on_focus_loss_enabled);
	ClassRegistry::bind_method(D_METHOD("set_drag_and_drop_selection_enabled", "enable"), &LineEdit::set_drag_and_drop_selection_enabled);
	ClassRegistry::bind_method(D_METHOD("is_drag_and_drop_selection_enabled"), &LineEdit::is_drag_and_drop_selection_enabled);
	ClassRegistry::bind_method(D_METHOD("set_right_icon", "icon"), &LineEdit::set_right_icon);
	ClassRegistry::bind_method(D_METHOD("get_right_icon"), &LineEdit::get_right_icon);
	ClassRegistry::bind_method(D_METHOD("set_icon_expand_mode", "mode"), &LineEdit::set_icon_expand_mode);
	ClassRegistry::bind_method(D_METHOD("get_icon_expand_mode"), &LineEdit::get_icon_expand_mode);
	ClassRegistry::bind_method(D_METHOD("set_right_icon_scale", "scale"), &LineEdit::set_right_icon_scale);
	ClassRegistry::bind_method(D_METHOD("get_right_icon_scale"), &LineEdit::get_right_icon_scale);
	ClassRegistry::bind_method(D_METHOD("set_flat", "enabled"), &LineEdit::set_flat);
	ClassRegistry::bind_method(D_METHOD("is_flat"), &LineEdit::is_flat);
	ClassRegistry::bind_method(D_METHOD("set_select_all_on_focus", "enabled"), &LineEdit::set_select_all_on_focus);
	ClassRegistry::bind_method(D_METHOD("is_select_all_on_focus"), &LineEdit::is_select_all_on_focus);

	ADD_SIGNAL(MethodInfo("text_changed", PropertyInfo(Variant::STRING, "new_text")));
	ADD_SIGNAL(MethodInfo("text_change_rejected", PropertyInfo(Variant::STRING, "rejected_substring")));
	ADD_SIGNAL(MethodInfo("text_submitted", PropertyInfo(Variant::STRING, "new_text")));
	ADD_SIGNAL(MethodInfo("editing_toggled", PropertyInfo(Variant::BOOL, "toggled_on")));

	BIND_ENUM_VALUE(MENU_CUT);
	BIND_ENUM_VALUE(MENU_COPY);
	BIND_ENUM_VALUE(MENU_PASTE);
	BIND_ENUM_VALUE(MENU_CLEAR);
	BIND_ENUM_VALUE(MENU_SELECT_ALL);
	BIND_ENUM_VALUE(MENU_UNDO);
	BIND_ENUM_VALUE(MENU_REDO);
	BIND_ENUM_VALUE(MENU_SUBMENU_TEXT_DIR);
	BIND_ENUM_VALUE(MENU_DIR_INHERITED);
	BIND_ENUM_VALUE(MENU_DIR_AUTO);
	BIND_ENUM_VALUE(MENU_DIR_LTR);
	BIND_ENUM_VALUE(MENU_DIR_RTL);
	BIND_ENUM_VALUE(MENU_DISPLAY_UCC);
	BIND_ENUM_VALUE(MENU_SUBMENU_INSERT_UCC);
	BIND_ENUM_VALUE(MENU_INSERT_LRM);
	BIND_ENUM_VALUE(MENU_INSERT_RLM);
	BIND_ENUM_VALUE(MENU_INSERT_LRE);
	BIND_ENUM_VALUE(MENU_INSERT_RLE);
	BIND_ENUM_VALUE(MENU_INSERT_LRO);
	BIND_ENUM_VALUE(MENU_INSERT_RLO);
	BIND_ENUM_VALUE(MENU_INSERT_PDF);
	BIND_ENUM_VALUE(MENU_INSERT_ALM);
	BIND_ENUM_VALUE(MENU_INSERT_LRI);
	BIND_ENUM_VALUE(MENU_INSERT_RLI);
	BIND_ENUM_VALUE(MENU_INSERT_FSI);
	BIND_ENUM_VALUE(MENU_INSERT_PDI);
	BIND_ENUM_VALUE(MENU_INSERT_ZWJ);
	BIND_ENUM_VALUE(MENU_INSERT_ZWNJ);
	BIND_ENUM_VALUE(MENU_INSERT_WJ);
	BIND_ENUM_VALUE(MENU_INSERT_SHY);
	BIND_ENUM_VALUE(MENU_EMOJI_AND_SYMBOL);
	BIND_ENUM_VALUE(MENU_MAX);

	BIND_ENUM_VALUE(DisplaySystemEnums::KEYBOARD_TYPE_DEFAULT);
	BIND_ENUM_VALUE(DisplaySystemEnums::KEYBOARD_TYPE_MULTILINE);
	BIND_ENUM_VALUE(DisplaySystemEnums::KEYBOARD_TYPE_NUMBER);
	BIND_ENUM_VALUE(DisplaySystemEnums::KEYBOARD_TYPE_NUMBER_DECIMAL);
	BIND_ENUM_VALUE(DisplaySystemEnums::KEYBOARD_TYPE_PHONE);
	BIND_ENUM_VALUE(DisplaySystemEnums::KEYBOARD_TYPE_EMAIL_ADDRESS);
	BIND_ENUM_VALUE(DisplaySystemEnums::KEYBOARD_TYPE_PASSWORD);
	BIND_ENUM_VALUE(DisplaySystemEnums::KEYBOARD_TYPE_URL);

	BIND_ENUM_VALUE(EXPAND_MODE_ORIGINAL_SIZE);
	BIND_ENUM_VALUE(EXPAND_MODE_FIT_TO_TEXT);
	BIND_ENUM_VALUE(EXPAND_MODE_FIT_TO_LINE_EDIT);

	ADD_PROPERTY(PropertyInfo(Variant::STRING, "text"), "set_text", "get_text");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "placeholder_text"), "set_placeholder", "get_placeholder");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "alignment", PROPERTY_HINT_ENUM, "Left,Center,Right,Fill"), "set_horizontal_alignment", "get_horizontal_alignment");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "max_length", PROPERTY_HINT_RANGE, "0,1000,1,or_greater"), "set_max_length", "get_max_length");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "editable"), "set_editable", "is_editable");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "keep_editing_on_text_submit"), "set_keep_editing_on_text_submit", "is_editing_kept_on_text_submit");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "expand_to_text_length"), "set_expand_to_text_length_enabled", "is_expand_to_text_length_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "context_menu_enabled"), "set_context_menu_enabled", "is_context_menu_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "emoji_menu_enabled"), "set_emoji_menu_enabled", "is_emoji_menu_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "backspace_deletes_composite_character_enabled"), "set_backspace_deletes_composite_character_enabled", "is_backspace_deletes_composite_character_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "clear_button_enabled"), "set_clear_button_enabled", "is_clear_button_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "shortcut_keys_enabled"), "set_shortcut_keys_enabled", "is_shortcut_keys_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "middle_mouse_paste_enabled"), "set_middle_mouse_paste_enabled", "is_middle_mouse_paste_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "selecting_enabled"), "set_selecting_enabled", "is_selecting_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "deselect_on_focus_loss_enabled"), "set_deselect_on_focus_loss_enabled", "is_deselect_on_focus_loss_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "drag_and_drop_selection_enabled"), "set_drag_and_drop_selection_enabled", "is_drag_and_drop_selection_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "flat"), "set_flat", "is_flat");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "draw_control_chars"), "set_draw_control_chars", "get_draw_control_chars");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "select_all_on_focus"), "set_select_all_on_focus", "is_select_all_on_focus");

	ADD_GROUP("Virtual Keyboard", "virtual_keyboard_");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "virtual_keyboard_enabled", PROPERTY_HINT_GROUP_ENABLE), "set_virtual_keyboard_enabled", "is_virtual_keyboard_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "virtual_keyboard_show_on_focus"), "set_virtual_keyboard_show_on_focus", "get_virtual_keyboard_show_on_focus");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "virtual_keyboard_type", PROPERTY_HINT_ENUM, "Default,Multiline,Number,Decimal,Phone,Email,Password,URL"), "set_virtual_keyboard_type", "get_virtual_keyboard_type");

	ADD_GROUP("Caret", "caret_");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "caret_blink"), "set_caret_blink_enabled", "is_caret_blink_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "caret_blink_interval", PROPERTY_HINT_RANGE, "0.1,10,0.01"), "set_caret_blink_interval", "get_caret_blink_interval");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "caret_column", PROPERTY_HINT_RANGE, "0,1000,1,or_greater"), "set_caret_column", "get_caret_column");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "caret_force_displayed"), "set_caret_force_displayed", "is_caret_force_displayed");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "caret_mid_grapheme"), "set_caret_mid_grapheme_enabled", "is_caret_mid_grapheme_enabled");

	ADD_GROUP("Secret", "secret");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "secret", PROPERTY_HINT_GROUP_ENABLE), "set_secret", "is_secret");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "secret_character"), "set_secret_character", "get_secret_character");

	ADD_GROUP("BiDi", "");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "text_direction", PROPERTY_HINT_ENUM, "Auto,Left-to-Right,Right-to-Left,Inherited"), "set_text_direction", "get_text_direction");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "language", PROPERTY_HINT_LOCALE_ID, ""), "set_language", "get_language");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "structured_text_bidi_override", PROPERTY_HINT_ENUM, "Default,URI,File,Email,List,None,Custom"), "set_structured_text_bidi_override", "get_structured_text_bidi_override");
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "structured_text_bidi_override_options"), "set_structured_text_bidi_override_options", "get_structured_text_bidi_override_options");

	ADD_GROUP("Icon", "");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "right_icon", PROPERTY_HINT_RESOURCE_TYPE, Texture2D::get_static_class_name()), "set_right_icon", "get_right_icon");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "icon_expand_mode", PROPERTY_HINT_ENUM, "Original,Fit to Text,Fit to LineEdit"), "set_icon_expand_mode", "get_icon_expand_mode");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "right_icon_scale", PROPERTY_HINT_RANGE, "0.1,1.0,0.01"), "set_right_icon_scale", "get_right_icon_scale");

	BIND_THEME_ITEM(Theme::DATA_TYPE_STYLEBOX, LineEdit, normal);
	BIND_THEME_ITEM(Theme::DATA_TYPE_STYLEBOX, LineEdit, read_only);
	BIND_THEME_ITEM(Theme::DATA_TYPE_STYLEBOX, LineEdit, focus);

	BIND_THEME_ITEM(Theme::DATA_TYPE_FONT, LineEdit, font);
	BIND_THEME_ITEM(Theme::DATA_TYPE_FONT_SIZE, LineEdit, font_size);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, LineEdit, font_color);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, LineEdit, font_uneditable_color);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, LineEdit, font_selected_color);
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_CONSTANT, LineEdit, font_outline_size, "outline_size");
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, LineEdit, font_outline_color);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, LineEdit, font_placeholder_color);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, LineEdit, caret_width);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, LineEdit, caret_color);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, LineEdit, minimum_character_width);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, LineEdit, selection_color);

	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_ICON, LineEdit, clear_icon, "clear");
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, LineEdit, clear_button_color);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, LineEdit, clear_button_color_pressed);

	BIND_THEME_ITEM(Theme::DATA_TYPE_SOUND, LineEdit, focus_sound);
	BIND_THEME_ITEM(Theme::DATA_TYPE_SOUND, LineEdit, caret_moved_sound);
	BIND_THEME_ITEM(Theme::DATA_TYPE_SOUND, LineEdit, caret_move_rejected_sound);
	BIND_THEME_ITEM(Theme::DATA_TYPE_SOUND, LineEdit, text_submitted_sound);
	BIND_THEME_ITEM(Theme::DATA_TYPE_SOUND, LineEdit, text_changed_sound);
	BIND_THEME_ITEM(Theme::DATA_TYPE_SOUND, LineEdit, text_change_rejected_sound);

	ADD_CLASS_DEPENDENCY("PopupMenu");
}

LineEdit::LineEdit(const String &in_placeholder) {
	text_rid = TS->create_shaped_text();
	_create_undo_state();

	deselect();
	set_focus_mode(FOCUS_ALL);
	set_default_cursor_shape(CURSOR_IBEAM);
	set_mouse_filter(MOUSE_FILTER_STOP);
	set_unhandled_key_input_enabled(true);

	set_caret_blink_enabled(false);

	set_placeholder(in_placeholder);

	set_editable(true); // Initialize to opposite first, so we get past the early-out in set_editable.
}

LineEdit::~LineEdit() {
	TS->free_rid(text_rid);
}
