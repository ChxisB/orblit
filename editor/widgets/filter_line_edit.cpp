/**************************************************************************/
/*  filter_line_edit.cpp                                                  */

#include "filter_line_edit.h"

void FilterLineEdit::_notification(int in_what) {
	if (in_what == NOTIFICATION_THEME_CHANGED) {
		set_right_icon(get_editor_theme_icon(CACHED_NAME("Search")));
	}
}

void FilterLineEdit::gui_input(const Ref<InputEvent> &in_event) {
	RETURN_IF_NULL(forward_control);

	Ref<InputEventKey> key = in_event;
	if (key.is_null()) {
		LineEdit::gui_input(in_event);
		return;
	}

	// Redirect navigational key events to the control.
	if (key->is_action(CACHED_NAME("ui_up"), true) || key->is_action(CACHED_NAME("ui_down"), true) || key->is_action(CACHED_NAME("ui_page_up")) || key->is_action(CACHED_NAME("ui_page_down"))) {
		forward_control->gui_input(key);
		accept_event();
		return;
	}
	LineEdit::gui_input(in_event);
}

void FilterLineEdit::set_forward_control(Control *in_control) {
	RETURN_IF_NULL(in_control);
	forward_control = in_control;
}

FilterLineEdit::FilterLineEdit() {
	set_clear_button_enabled(true);
}
