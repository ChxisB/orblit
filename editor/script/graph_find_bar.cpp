/**************************************************************************/
/*  graph_find_bar.cpp                                                    */

#include "graph_find_bar.h"

#include "core/input/input_event.h"
#include "core/object/callable_mp.h"
#include "scene/ui/box_container.h"
#include "scene/ui/button.h"
#include "scene/ui/label.h"
#include "scene/ui/line_edit.h"

Button *GraphFindBar::_add_button(Control *p_row, const String &p_text, const String &p_tooltip, const Callable &p_pressed) {
	Button *button = memnew(Button(p_text));
	button->set_tooltip_text(p_tooltip);
	button->connect(SceneStringName(pressed), p_pressed);
	p_row->add_child(button);
	return button;
}

void GraphFindBar::_on_find_pressed(bool p_forward) {
	handlers.find.call(find_text->get_text(), p_forward);
}

void GraphFindBar::_on_goto_pressed() {
	handlers.go_to.call(goto_text->get_text());
}

// Escape closes the bar from either box. Shift with Enter finds the step before, which the box alone would not.
void GraphFindBar::_on_key(const Ref<InputEvent> &p_event, bool p_in_find) {
	const Ref<InputEventKey> key = p_event;
	if (key.is_null() || !key->is_pressed() || key->is_echo()) {
		return;
	}
	LineEdit *edit = p_in_find ? find_text : goto_text;
	if (key->get_keycode() == Key::ESCAPE) {
		close();
		edit->accept_event();
	} else if (p_in_find && key->is_shift_pressed() && (key->get_keycode() == Key::ENTER || key->get_keycode() == Key::KP_ENTER)) {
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

void GraphFindBar::report(const String &p_line) {
	status->set_text(p_line);
	show();
}

String GraphFindBar::get_find_text() const {
	return find_text->get_text();
}

String GraphFindBar::get_status() const {
	return status->get_text();
}

GraphFindBar::GraphFindBar(const Handlers &p_handlers) :
		handlers(p_handlers) {
	HBoxContainer *row = memnew(HBoxContainer);
	add_child(row);

	find_text = memnew(LineEdit);
	find_text->set_placeholder(TTR("Find a step"));
	find_text->set_custom_minimum_size(Size2(180, 0));
	find_text->set_clear_button_enabled(true);
	find_text->connect(SceneStringName(text_submitted), callable_mp(this, &GraphFindBar::_on_find_pressed).bind(true).unbind(1));
	find_text->connect(SceneStringName(gui_input), callable_mp(this, &GraphFindBar::_on_key).bind(true));
	row->add_child(find_text);
	_add_button(row, TTR("Previous"), TTR("Find the step before"), callable_mp(this, &GraphFindBar::_on_find_pressed).bind(false));
	_add_button(row, TTR("Next"), TTR("Find the step after"), callable_mp(this, &GraphFindBar::_on_find_pressed).bind(true));

	goto_text = memnew(LineEdit);
	goto_text->set_placeholder(TTR("Step number"));
	goto_text->set_custom_minimum_size(Size2(96, 0));
	goto_text->connect(SceneStringName(text_submitted), callable_mp(this, &GraphFindBar::_on_goto_pressed).unbind(1));
	goto_text->connect(SceneStringName(gui_input), callable_mp(this, &GraphFindBar::_on_key).bind(false));
	row->add_child(goto_text);
	_add_button(row, TTR("Go to"), TTR("Go to the step with this number"), callable_mp(this, &GraphFindBar::_on_goto_pressed));

	_add_button(row, TTR("Bookmark"), TTR("Mark or unmark the selected steps"), handlers.toggle_bookmark);
	_add_button(row, TTR("Previous bookmark"), TTR("Go to the bookmark before"), handlers.step_bookmark.bind(false));
	_add_button(row, TTR("Next bookmark"), TTR("Go to the bookmark after"), handlers.step_bookmark.bind(true));

	status = memnew(Label);
	status->set_h_size_flags(SIZE_EXPAND_FILL);
	status->set_clip_text(true);
	row->add_child(status);

	_add_button(row, TTR("Close"), TTR("Close the bar"), callable_mp(this, &GraphFindBar::close));
	hide();
}
