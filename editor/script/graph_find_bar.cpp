/**************************************************************************/
/*  graph_find_bar.cpp                                                    */

#include "graph_find_bar.h"

#include "core/input/input_event.h"
#include "core/object/callable_mp.h"
#include "scene/ui/box_container.h"
#include "scene/ui/button.h"
#include "scene/ui/label.h"
#include "scene/ui/line_edit.h"

Button *GraphFindBar::_add_button(Control *in_row_arg, const String &in_text, const String &in_tooltip, const Callable &in_pressed) {
	Button *button = heap_new(Button(in_text));
	button->set_tooltip_text(in_tooltip);
	button->connect(SCENE_NAME(pressed), in_pressed);
	in_row_arg->add_child(button);
	return button;
}

void GraphFindBar::_on_find_pressed(bool in_forward) {
	handlers.find.call(find_text->get_text(), in_forward);
}

void GraphFindBar::_on_goto_pressed() {
	handlers.go_to.call(goto_text->get_text());
}

// Escape closes the bar from either box. Shift with Enter finds the step before, which the box alone would not.
void GraphFindBar::_on_key(const Ref<InputEvent> &in_event, bool in_in_find) {
	const Ref<InputEventKey> key = in_event;
	if (key.is_null() || !key->is_pressed() || key->is_echo()) {
		return;
	}
	LineEdit *edit = in_in_find ? find_text : goto_text;
	if (key->get_keycode() == Key::ESCAPE) {
		close();
		edit->accept_event();
	} else if (in_in_find && key->is_shift_pressed() && (key->get_keycode() == Key::ENTER || key->get_keycode() == Key::KP_ENTER)) {
		_on_find_pressed(false);
		edit->accept_event();
	}
}

void GraphFindBar::open() {
	show();
	find_text->grab_focus();
	find_text->select_all();
}

void GraphFindBar::open_goto() {
	show();
	goto_text->grab_focus();
	goto_text->select_all();
}

void GraphFindBar::close() {
	hide();
}

void GraphFindBar::report(const String &in_line) {
	status->set_text(in_line);
	show();
}

String GraphFindBar::get_find_text() const {
	return find_text->get_text();
}

String GraphFindBar::get_status() const {
	return status->get_text();
}

GraphFindBar::GraphFindBar(const Handlers &in_handlers) :
		handlers(in_handlers) {
	HBoxContainer *row = heap_new(HBoxContainer);
	add_child(row);

	find_text = heap_new(LineEdit);
	find_text->set_placeholder(TTR("Find a step"));
	find_text->set_custom_minimum_size(Size2(180, 0));
	find_text->set_clear_button_enabled(true);
	find_text->connect(SCENE_NAME(text_submitted), member_callable(this, &GraphFindBar::_on_find_pressed).bind(true).unbind(1));
	find_text->connect(SCENE_NAME(gui_input), member_callable(this, &GraphFindBar::_on_key).bind(true));
	row->add_child(find_text);
	_add_button(row, TTR("Previous"), TTR("Find the step before"), member_callable(this, &GraphFindBar::_on_find_pressed).bind(false));
	_add_button(row, TTR("Next"), TTR("Find the step after"), member_callable(this, &GraphFindBar::_on_find_pressed).bind(true));

	goto_text = heap_new(LineEdit);
	goto_text->set_placeholder(TTR("Step number"));
	goto_text->set_custom_minimum_size(Size2(96, 0));
	goto_text->connect(SCENE_NAME(text_submitted), member_callable(this, &GraphFindBar::_on_goto_pressed).unbind(1));
	goto_text->connect(SCENE_NAME(gui_input), member_callable(this, &GraphFindBar::_on_key).bind(false));
	row->add_child(goto_text);
	_add_button(row, TTR("Go to"), TTR("Go to the step with this number"), member_callable(this, &GraphFindBar::_on_goto_pressed));

	_add_button(row, TTR("Bookmark"), TTR("Mark or unmark the selected steps"), handlers.toggle_bookmark);
	_add_button(row, TTR("Previous bookmark"), TTR("Go to the bookmark before"), handlers.step_bookmark.bind(false));
	_add_button(row, TTR("Next bookmark"), TTR("Go to the bookmark after"), handlers.step_bookmark.bind(true));

	status = heap_new(Label);
	status->set_h_size_flags(SIZE_EXPAND_FILL);
	status->set_clip_text(true);
	row->add_child(status);

	_add_button(row, TTR("Close"), TTR("Close the bar"), member_callable(this, &GraphFindBar::close));
	hide();
}
