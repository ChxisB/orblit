/**************************************************************************/
/*  editor_paginator.cpp                                                  */

#include "core/object/callable_mp.h"
#include "editor/inspector/editor_inspector.h"
#include "scene/ui/label.h"
#include "scene/ui/line_edit.h"

EditorPaginator::EditorPaginator() {
	set_h_size_flags(SIZE_EXPAND_FILL);
	set_alignment(ALIGNMENT_CENTER);

	first_page_button = _add_flat_button(TTRC("First Page"), member_callable(this, &EditorPaginator::_first_page_button_pressed));
	prev_page_button = _add_flat_button(TTRC("Previous Page"), member_callable(this, &EditorPaginator::_prev_page_button_pressed));

	page_line_edit = heap_new(LineEdit);
	page_line_edit->set_accessibility_name(TTRC("Page Number"));
	page_line_edit->add_theme_constant_override("minimum_character_width", 2);
	page_line_edit->connect(SCENE_NAME(text_submitted), member_callable(this, &EditorPaginator::_page_line_edit_text_submitted));
	add_child(page_line_edit);

	page_count_label = heap_new(Label);
	page_count_label->set_focus_mode(FOCUS_ACCESSIBILITY);
	add_child(page_count_label);

	next_page_button = _add_flat_button(TTRC("Next Page"), member_callable(this, &EditorPaginator::_next_page_button_pressed));
	last_page_button = _add_flat_button(TTRC("Last Page"), member_callable(this, &EditorPaginator::_last_page_button_pressed));
}

Button *EditorPaginator::_add_flat_button(const String &in_name, const Callable &in_on_pressed) {
	Button *button = heap_new(Button);
	button->set_accessibility_name(in_name);
	button->set_flat(true);
	button->connect(SCENE_NAME(pressed), in_on_pressed);
	add_child(button);
	return button;
}

void EditorPaginator::register_members() {
	ADD_SIGNAL(MethodInfo("page_changed", PropertyInfo(Variant::INT, "page")));
}

void EditorPaginator::_notification(int in_what) {
	if (in_what != NOTIFICATION_THEME_CHANGED) {
		return;
	}
	first_page_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("PageFirst")));
	last_page_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("PageLast")));
	prev_page_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("PagePrevious")));
	next_page_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("PageNext")));
}

void EditorPaginator::update(int in_page, int in_max_page) {
	page = in_page;
	max_page = in_max_page;

	const bool at_first = page == 0;
	const bool at_last = page == max_page;
	first_page_button->set_disabled(at_first);
	prev_page_button->set_disabled(at_first);
	next_page_button->set_disabled(at_last);
	last_page_button->set_disabled(at_last);

	page_line_edit->set_text(vformat("%d", page + 1));
	page_count_label->set_text(vformat("/ %d", max_page + 1));
}

void EditorPaginator::_first_page_button_pressed() {
	emit_signal("page_changed", 0);
}

void EditorPaginator::_prev_page_button_pressed() {
	emit_signal("page_changed", MAX(0, page - 1));
}

void EditorPaginator::_next_page_button_pressed() {
	emit_signal("page_changed", MIN(max_page, page + 1));
}

void EditorPaginator::_last_page_button_pressed() {
	emit_signal("page_changed", max_page);
}

void EditorPaginator::_page_line_edit_text_submitted(const String &in_text) {
	if (!in_text.is_valid_int()) {
		page_line_edit->set_text(Variant(page));
		return;
	}
	// The field counts pages from one.
	const int target = MIN(MAX(0, in_text.to_int() - 1), max_page);
	page_line_edit->set_text(Variant(target));
	emit_signal("page_changed", target);
}
