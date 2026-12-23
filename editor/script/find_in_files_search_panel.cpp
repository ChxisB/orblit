/**************************************************************************/
/*  find_in_files_search_panel.cpp                                        */

#include "find_in_files_search_panel.h"

#include "core/object/callable_mp.h"
#include "editor/editor_string_names.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/editor_file_dialog.h"
#include "scene/stage/timer.h"
#include "scene/ui/box_container.h"
#include "scene/ui/button.h"
#include "scene/ui/check_box.h"
#include "scene/ui/dialogs.h"
#include "scene/ui/flow_container.h"
#include "scene/ui/label.h"
#include "scene/ui/line_edit.h"

static constexpr double FIND_IN_FILES_TYPING_PAUSE_SEC = 0.5;

static Label *find_in_files_add_heading(Control *p_parent, const String &p_text) {
	Label *heading = heap_new(Label);
	heading->set_text(p_text);
	p_parent->add_child(heading);
	return heading;
}

static LineEdit *find_in_files_make_edit(const String &p_name, const String &p_placeholder) {
	LineEdit *edit = heap_new(LineEdit);
	edit->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	edit->set_accessibility_name(p_name);
	edit->set_placeholder(p_placeholder);
	edit->set_keep_editing_on_text_submit(true);
	return edit;
}

FindInFilesSearchPanel::FindInFilesSearchPanel() {
	set_name(TTRC("Find in Files"));
	set_anchors_preset(LayoutPreset::PRESET_FULL_RECT);
	set_custom_minimum_size(Size2(300 * EDSCALE, 50 * EDSCALE));
	set_horizontal_scroll_mode(SCROLL_MODE_DISABLED);

	Ref<StyleBoxEmpty> margins = heap_new(StyleBoxEmpty);
	margins->set_content_margin_all(6 * EDSCALE);
	add_theme_style_override("panel", margins);

	default_view = heap_new(VBoxContainer);
	default_view->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	add_child(default_view);
	_build_find_row();
	_build_replace_row();
	_build_filters();
	_build_rename_view();

	debounce_timer = heap_new(Timer);
	debounce_timer->set_one_shot(true);
	debounce_timer->connect("timeout", member_callable(this, &FindInFilesSearchPanel::_emit_find_requested));
	add_child(debounce_timer);
}

void FindInFilesSearchPanel::_search_on_edit(LineEdit *p_edit) {
	p_edit->connect(SCENE_NAME(text_changed), member_callable(this, &FindInFilesSearchPanel::_on_search_modified).unbind(1));
	p_edit->connect(SCENE_NAME(text_submitted), member_callable(this, &FindInFilesSearchPanel::_on_search_submitted).unbind(1));
}

Button *FindInFilesSearchPanel::_make_option_toggle(const String &p_tooltip) {
	Button *toggle = heap_new(Button);
	toggle->set_theme_type_variation(SCENE_NAME(FlatButton));
	toggle->set_toggle_mode(true);
	toggle->set_tooltip_text(p_tooltip);
	toggle->connect(SCENE_NAME(toggled), member_callable(this, &FindInFilesSearchPanel::_on_search_modified).unbind(1));
	return toggle;
}

void FindInFilesSearchPanel::_build_find_row() {
	find_in_files_add_heading(default_view, TTRC("Find"));

	HBoxContainer *row = heap_new(HBoxContainer);
	row->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	default_view->add_child(row);

	search_text_line_edit = find_in_files_make_edit(TTRC("Find"), TTRC("Find"));
	_search_on_edit(search_text_line_edit);
	row->add_child(search_text_line_edit);

	whole_words_checkbox = _make_option_toggle(TTRC("Whole Words"));
	row->add_child(whole_words_checkbox);
	match_case_checkbox = _make_option_toggle(TTRC("Match Case"));
	row->add_child(match_case_checkbox);
}

void FindInFilesSearchPanel::_build_replace_row() {
	toggle_replace_button = heap_new(CheckBox);
	toggle_replace_button->set_text(TTRC("Replace"));
	toggle_replace_button->set_tooltip_text(TTRC("Toggle Replace Mode"));
	toggle_replace_button->connect(SCENE_NAME(toggled), member_callable(this, &FindInFilesSearchPanel::_toggle_replace_pressed));
	default_view->add_child(toggle_replace_button);

	replace_hbox = heap_new(HBoxContainer);
	replace_hbox->set_visible(false);
	default_view->add_child(replace_hbox);

	replace_line_edit = find_in_files_make_edit(TTRC("Replace"), TTRC("Replace"));
	replace_hbox->add_child(replace_line_edit);
	_build_replace_confirm();

	replace_all_button = heap_new(Button);
	replace_all_button->set_theme_type_variation(SCENE_NAME(FlatButton));
	replace_all_button->set_tooltip_text(TTRC("Replace all"));
	replace_all_button->connect(SCENE_NAME(pressed), member_callable(this, &FindInFilesSearchPanel::_on_replace_all_clicked).bind(true));
	replace_hbox->add_child(replace_all_button);
}

void FindInFilesSearchPanel::_build_replace_confirm() {
	VBoxContainer *body = heap_new(VBoxContainer);
	Label *warning = find_in_files_add_heading(body, TTRC("\"Replace all\" can't be undone."));
	warning->set_h_size_flags(Control::SIZE_SHRINK_CENTER);
	dont_show_checkbox = heap_new(CheckBox);
	dont_show_checkbox->set_text(TTRC("Don't show again"));
	dont_show_checkbox->set_h_size_flags(Control::SIZE_SHRINK_CENTER);
	body->add_child(dont_show_checkbox);

	replace_all_confirm = heap_new(ConfirmationDialog);
	replace_all_confirm->add_child(body);
	replace_all_confirm->set_flag(Window::FLAG_RESIZE_DISABLED, true);
	replace_all_confirm->set_ok_button_text(TTRC("Replace all"));
	replace_all_confirm->connect(SCENE_NAME(confirmed), member_callable(this, &FindInFilesSearchPanel::_on_replace_all_clicked).bind(false));
	add_child(replace_all_confirm);
}

void FindInFilesSearchPanel::_build_filters() {
	filters_label = find_in_files_add_heading(default_view, TTRC("Filters"));

	VBoxContainer *filters = heap_new(VBoxContainer);
	filters->add_theme_constant_override("separation", 0);
	default_view->add_child(filters);

	_build_folder_row(filters);
	excludes_line_edit = _add_path_filter(filters, TTRC("Excludes"), TTRC("Exclude the files with the following expressions. Use \",\" to separate."), TTRC("Example: res://addons,scenes/test/*.cs"));
	includes_line_edit = _add_path_filter(filters, TTRC("Includes"), TTRC("Include the files with the following expressions. Use \",\" to separate."), TTRC("Example: scripts,scenes/*/test.cs"));

	filters_container = heap_new(HFlowContainer);
	filters->add_child(filters_container);
	EditorSettings::get_singleton()->connect("settings_changed", member_callable(this, &FindInFilesSearchPanel::_update_file_extensions).bind(false));
	_update_file_extensions(true);
}

void FindInFilesSearchPanel::_build_folder_row(VBoxContainer *p_parent) {
	HBoxContainer *outer = heap_new(HBoxContainer);
	p_parent->add_child(outer);
	HBoxContainer *row = heap_new(HBoxContainer);
	row->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	outer->add_child(row);

	Label *prefix = find_in_files_add_heading(row, "res://");
	prefix->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);

	folder_line_edit = find_in_files_make_edit(TTRC("Folder"), TTRC("Folder"));
	_search_on_edit(folder_line_edit);
	row->add_child(folder_line_edit);

	Button *browse = heap_new(Button);
	browse->set_accessibility_name(TTRC("Select Folder"));
	browse->set_text("...");
	browse->connect(SCENE_NAME(pressed), member_callable(this, &FindInFilesSearchPanel::_on_folder_button_pressed));
	row->add_child(browse);

	folder_dialog = heap_new(EditorFileDialog);
	folder_dialog->set_file_mode(FileDialog::FILE_MODE_OPEN_DIR);
	folder_dialog->connect("dir_selected", member_callable(this, &FindInFilesSearchPanel::_on_folder_selected));
	add_child(folder_dialog);
}

LineEdit *FindInFilesSearchPanel::_add_path_filter(VBoxContainer *p_parent, const String &p_name, const String &p_tooltip, const String &p_example) {
	Label *heading = find_in_files_add_heading(p_parent, p_name);
	heading->set_tooltip_text(p_tooltip);
	heading->set_mouse_filter(Control::MOUSE_FILTER_PASS);

	LineEdit *edit = find_in_files_make_edit(p_name, p_example);
	_search_on_edit(edit);
	p_parent->add_child(edit);
	return edit;
}

void FindInFilesSearchPanel::_build_rename_view() {
	rename_view = heap_new(VBoxContainer);
	rename_view->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	rename_view->hide();
	add_child(rename_view);

	find_in_files_add_heading(rename_view, TTRC("Rename Symbol"));
	renamed_symbol_name = heap_new(LineEdit);
	renamed_symbol_name->set_accessibility_name(TTRC("Symbol to Rename"));
	renamed_symbol_name->set_editable(false);
	rename_view->add_child(renamed_symbol_name);

	find_in_files_add_heading(rename_view, TTRC("New Name"));
	rename_line_edit = heap_new(LineEdit);
	rename_line_edit->set_accessibility_name(TTRC("New Name"));
	rename_view->add_child(rename_line_edit);
	const Callable apply = member_callable(this, &FindInFilesSearchPanel::_on_rename_apply).bind(false);
	rename_line_edit->connect(SCENE_NAME(text_submitted), apply.unbind(1));

	HBoxContainer *buttons = heap_new(HBoxContainer);
	buttons->set_alignment(BoxContainer::ALIGNMENT_CENTER);
	rename_view->add_child(buttons);

	Button *rename = heap_new(Button(TTRC("Rename Selected")));
	buttons->add_child(rename);
	rename->connect(SCENE_NAME(pressed), apply);

	Button *cancel = heap_new(Button(TTRC("Cancel")));
	buttons->add_child(cancel);
	cancel->connect(SCENE_NAME(pressed), member_callable(this, &FindInFilesSearchPanel::_on_rename_discard));
}

void FindInFilesSearchPanel::set_finder(FindInFilesSearch *p_finder, bool p_init) {
	finder = p_finder;

	default_view->set_visible(!finder->is_rename_mode());
	rename_view->set_visible(finder->is_rename_mode());

	search_text_line_edit->set_text(finder->get_search_text());
	renamed_symbol_name->set_text(finder->get_search_text());
	match_case_checkbox->set_pressed_no_signal(finder->is_match_case());
	whole_words_checkbox->set_pressed_no_signal(finder->is_whole_words());
	folder_line_edit->set_text(finder->get_folder());
	includes_line_edit->set_text(finder->get_includes());
	excludes_line_edit->set_text(finder->get_excludes());
	// A new search starts with every extension on.
	for (Entity *child : filters_container->iterate_children()) {
		CheckBox *filter = Object::cast_to<CheckBox>(child);
		filter->set_pressed_no_signal(p_init || finder->get_filter().has(filter->get_text()));
	}
	// Stored at once, in case the tab changes before a search starts.
	_update_finder();
	// Switching tabs must not search again and replace the old results.
	debounce_timer->stop();
}

void FindInFilesSearchPanel::show_search(FindInFilesSearch *p_finder, const String &p_replace_text) {
	set_replace_text(p_replace_text);
	set_finder(p_finder, false);
	if (p_finder->is_rename_mode()) {
		set_replace(true);
	}
}

void FindInFilesSearchPanel::show_rename(FindInFilesSearch *p_finder) {
	const String symbol = p_finder->get_search_text();
	// Filling the panel in would otherwise ask for the search early.
	set_block_signals(true);
	set_finder(p_finder, false);
	set_search_text(symbol);
	set_replace(true);
	set_replace_text(symbol);
	set_block_signals(false);
}

void FindInFilesSearchPanel::cancel_pending_search() {
	debounce_timer->stop();
}

void FindInFilesSearchPanel::set_search_text(const String &p_text) {
	renamed_symbol_name->set_text(p_text);
	if (!p_text.is_empty()) {
		search_text_line_edit->set_text(p_text);
		_on_search_submitted();
	}
	member_callable(this, &FindInFilesSearchPanel::_highlight_search_text).call_deferred();
}

void FindInFilesSearchPanel::set_replace_text(const String &p_text) {
	replace_line_edit->set_text(p_text);
	rename_line_edit->set_text(p_text);
	replace_line_edit->emit_signal(SCENE_NAME(text_changed), p_text);
}

void FindInFilesSearchPanel::set_replace(bool p_replace_mode) {
	toggle_replace_button->set_pressed(p_replace_mode);
}

String FindInFilesSearchPanel::get_search_text() const {
	return is_rename_mode() ? renamed_symbol_name->get_text() : search_text_line_edit->get_text();
}

bool FindInFilesSearchPanel::is_replace_pressed() const {
	return toggle_replace_button->is_pressed();
}

bool FindInFilesSearchPanel::is_rename_mode() const {
	return rename_view->is_visible();
}

// Read from the boxes, which exist before any preference is stored.
HashSet<String> FindInFilesSearchPanel::get_filter() const {
	HashSet<String> extensions;
	for (Entity *child : filters_container->iterate_children()) {
		const CheckBox *filter = Object::cast_to<CheckBox>(child);
		if (filter->is_pressed()) {
			extensions.insert(filter->get_text());
		}
	}
	return extensions;
}

void FindInFilesSearchPanel::_notification(int p_what) {
	if (p_what != NOTIFICATION_THEME_CHANGED) {
		return;
	}
	filters_label->add_theme_font_override(SCENE_NAME(font), get_theme_font(CACHED_NAME("bold"), EditorStringName(EditorFonts)));
	match_case_checkbox->set_button_icon(get_editor_theme_icon(CACHED_NAME("MatchCase")));
	whole_words_checkbox->set_button_icon(get_editor_theme_icon(CACHED_NAME("MatchWord")));
	replace_all_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("ReplaceText")));
}

void FindInFilesSearchPanel::_highlight_search_text() {
	search_text_line_edit->grab_focus(false);
	search_text_line_edit->select_all();
	search_text_line_edit->set_caret_column(search_text_line_edit->get_text().length());
}

void FindInFilesSearchPanel::_update_file_extensions(bool p_init) {
	if (!p_init && !EditorSettings::get_singleton()->check_changed_settings_in_group("text_editor/behavior/general/find_in_file_extensions")) {
		return;
	}
	for (Entity *child : filters_container->iterate_children()) {
		child->queue_destroy();
	}
	const PackedStringArray extensions = GET_EDITOR_SETTING("text_editor/behavior/general/find_in_file_extensions");
	for (const String &extension : extensions) {
		if (!filters_preferences.has(extension)) {
			filters_preferences[extension] = true;
		}
		CheckBox *filter = heap_new(CheckBox);
		filter->set_text(extension);
		filter->set_pressed(filters_preferences[extension]);
		filter->connect(SCENE_NAME(toggled), member_callable(this, &FindInFilesSearchPanel::_on_filter_toggled).bind(extension));
		filter->set_tooltip_text(TTRC("Include the files with the following extensions. Add or remove them in EditorSettings:\n\"text_editor/behavior/general/find_in_file_extensions\"."));
		filters_container->add_child(filter);
	}
}

void FindInFilesSearchPanel::_on_filter_toggled(bool p_pressed, const String &p_extension) {
	filters_preferences[p_extension] = p_pressed;
	_on_search_modified();
}

void FindInFilesSearchPanel::_on_folder_button_pressed() {
	folder_dialog->popup_file_dialog();
}

void FindInFilesSearchPanel::_on_folder_selected(const String &p_path) {
	const int scheme = p_path.find("://");
	folder_line_edit->set_text(scheme == -1 ? p_path : p_path.substr(scheme + 3));
	_on_search_modified();
}

void FindInFilesSearchPanel::_on_search_submitted() {
	debounce_timer->stop();
	_emit_find_requested();
}

void FindInFilesSearchPanel::_on_search_modified() {
	finder->stop();
	_update_finder();
	debounce_timer->start(FIND_IN_FILES_TYPING_PAUSE_SEC);
}

void FindInFilesSearchPanel::_update_finder() {
	finder->set_search_text(search_text_line_edit->get_text());
	finder->set_match_case(match_case_checkbox->is_pressed());
	finder->set_whole_words(whole_words_checkbox->is_pressed());
	finder->set_folder(folder_line_edit->get_text().strip_edges());
	finder->set_filter(get_filter());
	finder->set_includes(includes_line_edit->get_text());
	finder->set_excludes(excludes_line_edit->get_text());
}

void FindInFilesSearchPanel::_emit_find_requested() {
	_update_finder();
	emit_signal("find_requested");
}

void FindInFilesSearchPanel::_toggle_replace_pressed(bool p_with_replace) {
	replace_hbox->set_visible(p_with_replace);
	_emit_find_requested();
}

void FindInFilesSearchPanel::_on_replace_all_clicked(bool p_ask_first) {
	if (p_ask_first && !dont_show_checkbox->is_pressed()) {
		replace_all_confirm->popup_centered();
		return;
	}
	emit_signal("replace_all_requested");
}

void FindInFilesSearchPanel::_ask_to_accept_rename_risk() {
	if (!rename_confirm) {
		rename_confirm = heap_new(ConfirmationDialog);
		rename_confirm->set_autowrap(true);
		rename_confirm->set_text(TTRC("Symbol renaming is an experimental feature. It can be unreliable, and in worst case, cause data loss. Don't use without version control and/or backup."));
		rename_confirm->set_ok_button_text(TTRC("I understand the risk"));
		add_child(rename_confirm);
		rename_confirm->connect(SCENE_NAME(confirmed), member_callable(this, &FindInFilesSearchPanel::_on_rename_apply).bind(true));
	}
	rename_confirm->popup_centered(Vector2i(EDSCALE_RND(400), 0));
}

void FindInFilesSearchPanel::_on_rename_apply(bool p_confirmed) {
	const String new_name = rename_line_edit->get_text();
	if (new_name.is_empty() || new_name == renamed_symbol_name->get_text()) {
		return;
	}
	if (!p_confirmed) {
		_ask_to_accept_rename_risk();
		return;
	}
	emit_signal("replace_all_requested");
	emit_signal("close_tab_requested");
}

void FindInFilesSearchPanel::_on_rename_discard() {
	emit_signal("close_tab_requested");
}

void FindInFilesSearchPanel::register_members() {
	ADD_SIGNAL(MethodInfo("find_requested"));
	ADD_SIGNAL(MethodInfo("replace_all_requested"));
	ADD_SIGNAL(MethodInfo("close_tab_requested"));
}
