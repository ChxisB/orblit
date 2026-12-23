/**************************************************************************/
/*  code_editor_find_ui.cpp                                               */

#include "core/object/callable_mp.h"
#include "editor/editor_string_names.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "editor/themes/editor_theme_manager.h"
#include "editor/widgets/code_editor.h"
#include "scene/ui/button.h"
#include "scene/ui/check_box.h"
#include "scene/ui/label.h"
#include "scene/ui/line_edit.h"

#include <initializer_list>

static void set_all_shown(bool in_shown, std::initializer_list<CanvasItem *> in_items) {
	for (CanvasItem *item : in_items) {
		if (in_shown) {
			item->show();
		} else {
			item->hide();
		}
	}
}

void FindReplaceBar::_notification(int in_what) {
	const bool settings_changed = in_what == EditorSettings::NOTIFICATION_EDITOR_SETTINGS_CHANGED && EditorThemeManager::is_generated_theme_outdated();
	if (in_what == NOTIFICATION_START || settings_changed) {
		hide_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("Close")));
		find_next->set_button_icon(get_editor_theme_icon(CACHED_NAME("MoveDown")));
		find_prev->set_button_icon(get_editor_theme_icon(CACHED_NAME("MoveUp")));
		_update_toggle_replace_button(replace_text->is_visible_in_stage());
		return;
	}

	switch (in_what) {
		case NOTIFICATION_TRANSLATION_CHANGED: {
			if (matches_label->is_visible()) {
				_update_matches_display();
			}
			[[fallthrough]];
		}
		case NOTIFICATION_LAYOUT_DIRECTION_CHANGED: {
			_update_toggle_replace_button(replace_text->is_visible_in_stage());
		} break;

		case NOTIFICATION_VISIBILITY_CHANGED: {
			set_input_enabled(is_visible_in_stage());
		} break;

		case NOTIFICATION_THEME_CHANGED: {
			_set_matches_color(results_count > 0);
		} break;

		case NOTIFICATION_PREDELETE: {
			if (base_text_editor) {
				base_text_editor->remove_find_replace_bar();
				base_text_editor = nullptr;
			}
		} break;
	}
}

void FindReplaceBar::_update_toggle_replace_button(bool in_replace_visible) {
	// The shortcut shown is the one that the button does next, so it is the opposite one.
	const String shortcut = ED_GET_SHORTCUT(in_replace_visible ? "script_text_editor/find" : "script_text_editor/replace")->get_as_text();
	const String tooltip = in_replace_visible ? TTRC("Hide Replace") : TTRC("Show Replace");
	toggle_replace_button->set_tooltip_text(vformat("%s (%s)", tooltip, shortcut));

	const StringName &closed_arrow = is_layout_rtl() ? CACHED_NAME("GuiTreeArrowLeft") : CACHED_NAME("GuiTreeArrowRight");
	toggle_replace_button->set_button_icon(get_editor_theme_icon(in_replace_visible ? CACHED_NAME("GuiTreeArrowDown") : closed_arrow));
}

void FindReplaceBar::_show_search(bool in_with_replace, bool in_show_only) {
	show();
	if (in_show_only) {
		return;
	}

	const bool on_one_line = text_editor->has_selection(0) && text_editor->get_selection_from_line(0) == text_editor->get_selection_to_line(0);
	// A selected word is a search term. With the replace row open, the replacement is typed next.
	LineEdit *focused = in_with_replace && on_one_line ? replace_text : search_text;
	LineEdit *other = focused == search_text ? replace_text : search_text;
	other->deselect();
	member_callable((Control *)focused, &Control::grab_focus).call_deferred(false);

	if (on_one_line) {
		search_text->set_text(text_editor->get_selected_text(0));
		result_line = text_editor->get_selection_from_line();
		result_col = text_editor->get_selection_from_column();
	}
	if (get_search_text().is_empty()) {
		return;
	}

	focused->select_all();
	focused->set_caret_column(focused->get_text().length());
	preserve_cursor = true;
	_search_text_changed(get_search_text());
	preserve_cursor = false;
}

void FindReplaceBar::popup_search(bool in_show_only) {
	set_all_shown(false, { replace_text, hbc_button_replace, hbc_option_replace });
	selection_only->set_pressed(false);
	_update_toggle_replace_button(false);
	_show_search(false, in_show_only);
}

void FindReplaceBar::popup_replace() {
	if (!replace_text->is_visible_in_stage()) {
		set_all_shown(true, { replace_text, hbc_button_replace, hbc_option_replace });
		_update_toggle_replace_button(true);
	}

	// A selection over several lines is the range to replace in.
	const bool spans_lines = text_editor->has_selection(0) && text_editor->get_selection_from_line(0) < text_editor->get_selection_to_line(0);
	selection_only->set_pressed(spans_lines);
	_show_search(true, false);
}

static Button *make_flat_button(const Callable &in_pressed) {
	Button *button = heap_new(Button);
	button->set_theme_type_variation(SCENE_NAME(FlatButton));
	button->set_focus_mode(Control::FOCUS_ACCESSIBILITY);
	button->connect(SCENE_NAME(pressed), in_pressed);
	return button;
}

static CheckBox *make_option(HBoxContainer *in_row, const char *in_label, const Callable &in_toggled) {
	CheckBox *option = heap_new(CheckBox);
	in_row->add_child(option);
	option->set_text(in_label);
	option->set_focus_mode(Control::FOCUS_ACCESSIBILITY);
	option->connect(SCENE_NAME(toggled), in_toggled);
	return option;
}

static LineEdit *make_field(VBoxContainer *in_column, const char *in_label) {
	LineEdit *field = heap_new(LineEdit);
	field->set_keep_editing_on_text_submit(true);
	in_column->add_child(field);
	field->set_placeholder(in_label);
	field->set_tooltip_text(in_label);
	field->set_accessibility_name(in_label);
	field->set_custom_minimum_size(Size2(100 * EDSCALE, 0));
	return field;
}

void FindReplaceBar::_build_search_row(VBoxContainer *in_fields, VBoxContainer *in_buttons, VBoxContainer *in_options) {
	search_text = make_field(in_fields, TTRC("Find"));
	search_text->connect(SCENE_NAME(text_changed), member_callable(this, &FindReplaceBar::_search_text_changed));
	search_text->connect(SCENE_NAME(text_submitted), member_callable(this, &FindReplaceBar::_search_text_submitted));

	HBoxContainer *button_row = heap_new(HBoxContainer);
	button_row->set_v_size_flags(SIZE_EXPAND_FILL);
	button_row->set_alignment(BoxContainer::ALIGNMENT_END);
	in_buttons->add_child(button_row);

	matches_label = heap_new(Label);
	matches_label->set_focus_mode(FOCUS_ACCESSIBILITY);
	matches_label->hide();
	button_row->add_child(matches_label);

	find_prev = make_flat_button(member_callable(this, &FindReplaceBar::search_prev));
	find_prev->set_tooltip_text(TTRC("Previous Match"));
	find_prev->set_disabled(results_count < 1);
	button_row->add_child(find_prev);

	find_next = make_flat_button(member_callable(this, &FindReplaceBar::search_next));
	find_next->set_tooltip_text(TTRC("Next Match"));
	find_next->set_disabled(results_count < 1);
	button_row->add_child(find_next);

	HBoxContainer *option_row = heap_new(HBoxContainer);
	in_options->add_child(option_row);
	const Callable options_changed = member_callable(this, &FindReplaceBar::_search_options_changed);
	case_sensitive = make_option(option_row, TTRC("Match Case"), options_changed);
	whole_words = make_option(option_row, TTRC("Whole Words"), options_changed);
}

void FindReplaceBar::_build_replace_row(VBoxContainer *in_fields, VBoxContainer *in_buttons, VBoxContainer *in_options) {
	replace_text = make_field(in_fields, TTRC("Replace"));
	replace_text->connect(SCENE_NAME(text_submitted), member_callable(this, &FindReplaceBar::_replace_text_submitted));

	hbc_button_replace = heap_new(HBoxContainer);
	hbc_button_replace->set_v_size_flags(SIZE_EXPAND_FILL);
	hbc_button_replace->set_alignment(BoxContainer::ALIGNMENT_END);
	in_buttons->add_child(hbc_button_replace);

	replace = heap_new(Button);
	replace->set_text(TTRC("Replace"));
	replace->connect(SCENE_NAME(pressed), member_callable(this, &FindReplaceBar::_replace_button_pressed));
	hbc_button_replace->add_child(replace);

	replace_all = heap_new(Button);
	replace_all->set_text(TTRC("Replace All"));
	replace_all->connect(SCENE_NAME(pressed), member_callable(this, &FindReplaceBar::_replace_all));
	hbc_button_replace->add_child(replace_all);

	hbc_option_replace = heap_new(HBoxContainer);
	in_options->add_child(hbc_option_replace);
	selection_only = make_option(hbc_option_replace, TTRC("Selection Only"), member_callable(this, &FindReplaceBar::_search_options_changed));
}

FindReplaceBar::FindReplaceBar() {
	toggle_replace_button = make_flat_button(member_callable(this, &FindReplaceBar::_toggle_replace_pressed));
	toggle_replace_button->set_accessibility_name(TTRC("Replace Mode"));
	add_child(toggle_replace_button);

	VBoxContainer *fields = heap_new(VBoxContainer);
	fields->set_alignment(BoxContainer::ALIGNMENT_CENTER);
	fields->set_h_size_flags(SIZE_EXPAND_FILL);
	add_child(fields);
	VBoxContainer *buttons = heap_new(VBoxContainer);
	add_child(buttons);
	VBoxContainer *options = heap_new(VBoxContainer);
	add_child(options);

	_build_search_row(fields, buttons, options);
	_build_replace_row(fields, buttons, options);

	hide_button = make_flat_button(member_callable(this, &FindReplaceBar::_hide_bar));
	hide_button->set_tooltip_text(TTRC("Hide"));
	hide_button->set_v_size_flags(SIZE_SHRINK_CENTER);
	add_child(hide_button);
}
