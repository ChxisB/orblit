/**************************************************************************/
/*  editor_feature_profile_manager.cpp                                    */

// The dialog: its widgets, the list of profiles and what can be done with one.

#include "editor/settings/editor_feature_profile.h"

#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/object/callable_mp.h"
#include "editor/editor_node.h"
#include "editor/file_system/editor_paths.h"
#include "editor/settings/editor_settings.h"
#include "editor/settings/feature_profile_rules.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/editor_file_dialog.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/separator.h"

// The import and export dialogs differ only in whether they read or write.
static EditorFileDialog *add_profile_file_dialog(Entity *in_owner, FileDialog::FileMode in_mode, const String &in_title) {
	EditorFileDialog *dialog = heap_new(EditorFileDialog);
	in_owner->add_child(dialog);
	dialog->set_file_mode(in_mode);
	dialog->add_filter("*.profile", TTRC("Orblit Feature Profile"));
	dialog->set_title(in_title);
	dialog->set_access(FileDialog::ACCESS_FILESYSTEM);
	return dialog;
}

Button *EditorFeatureProfileManager::_add_action_button(HBoxContainer *in_row, Action in_action, const String &in_text) {
	Button *button = heap_new(Button(in_text));
	in_row->add_child(button);
	button->connect(SCENE_NAME(pressed), member_callable(this, &EditorFeatureProfileManager::_profile_action).bind(in_action));
	picker.actions[in_action] = button;
	return button;
}

void EditorFeatureProfileManager::_build_current_row(VBoxContainer *in_main) {
	HBoxContainer *row = heap_new(HBoxContainer);
	LineEdit *name = heap_new(LineEdit);
	picker.current_name = name;
	row->add_child(name);
	name->set_accessibility_name(TTRC("Current Profile:"));
	name->set_text(TTRC("(none)"));
	name->set_editable(false);
	name->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	_add_action_button(row, PROFILE_CLEAR, TTRC("Reset to Default"))->set_disabled(true);
	in_main->add_margin_child(TTRC("Current Profile:"), row);
}

void EditorFeatureProfileManager::_build_picker_row(VBoxContainer *in_main) {
	HBoxContainer *row = heap_new(HBoxContainer);
	OptionButton *list = heap_new(OptionButton);
	picker.list = list;
	list->set_accessibility_name(TTRC("Available Profiles:"));
	list->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	list->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	row->add_child(list);
	list->connect(SCENE_NAME(item_selected), member_callable(this, &EditorFeatureProfileManager::_profile_selected));
	_add_action_button(row, PROFILE_NEW, TTRC("Create Profile"));
	_add_action_button(row, PROFILE_ERASE, TTRC("Remove Profile"))->set_disabled(true);
	in_main->add_margin_child(TTRC("Available Profiles:"), row);
}

void EditorFeatureProfileManager::_build_action_row(VBoxContainer *in_main) {
	HBoxContainer *row = heap_new(HBoxContainer);
	_add_action_button(row, PROFILE_SET, TTRC("Make Current"))->set_disabled(true);
	row->add_child(heap_new(VSeparator));
	_add_action_button(row, PROFILE_IMPORT, TTRC("Import"));
	_add_action_button(row, PROFILE_EXPORT, TTRC("Export"))->set_disabled(true);
	in_main->add_child(row);
}

void EditorFeatureProfileManager::_build_panes(VBoxContainer *in_main) {
	HSplitContainer *split = heap_new(HSplitContainer);
	split->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	split->set_split_offset(260 * EDSCALE, 0);
	in_main->add_child(split);
	_build_class_pane(split);
	_build_option_pane(split);
	_build_empty_help(split);
}

void EditorFeatureProfileManager::_build_class_pane(HSplitContainer *in_split) {
	class_pane.box = heap_new(VBoxContainer);
	in_split->add_child(class_pane.box);

	Tree *tree = heap_new(Tree);
	class_pane.tree = tree;
	tree->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	class_pane.box->add_margin_child(TTRC("Configure Selected Profile:"), tree, true);
	tree->set_hide_root(true);
	tree->set_edit_checkbox_cell_only_when_checkbox_is_pressed(true);
	tree->connect("cell_selected", member_callable(this, &EditorFeatureProfileManager::_class_list_item_selected));
	// Deferred, because the edit rebuilds the very item that reported it.
	tree->connect("item_edited", member_callable(this, &EditorFeatureProfileManager::_class_list_item_edited), CONNECT_DEFERRED);
	tree->connect("item_collapsed", member_callable(this, &EditorFeatureProfileManager::_class_list_item_collapsed));
	tree->set_theme_type_variation("TreeSecondary");
	tree->set_scroll_hint_mode(Tree::SCROLL_HINT_MODE_TOP);
	// Both panes stay hidden until there is a profile to show.
	class_pane.box->hide();
}

void EditorFeatureProfileManager::_build_option_pane(HSplitContainer *in_split) {
	option_pane.box = heap_new(VBoxContainer);
	in_split->add_child(option_pane.box);

	EditorHelpBit *help = heap_new(EditorHelpBit);
	option_pane.help = help;
	help->set_content_height_limits(80 * EDSCALE, 80 * EDSCALE);
	help->override_custom_minimum_width(320 * EDSCALE);
	help->connect("request_hide", member_callable(this, &EditorFeatureProfileManager::_hide_requested));
	option_pane.box->add_margin_child(TTRC("Description:"), help, false);

	Tree *tree = heap_new(Tree);
	option_pane.tree = tree;
	option_pane.box->add_margin_child(TTRC("Extra Options:"), tree, true);
	tree->set_hide_root(true);
	tree->set_hide_folding(true);
	tree->set_edit_checkbox_cell_only_when_checkbox_is_pressed(true);
	tree->connect("item_edited", member_callable(this, &EditorFeatureProfileManager::_property_item_edited), CONNECT_DEFERRED);
	tree->set_theme_type_variation("TreeSecondary");
	tree->set_custom_minimum_size(Size2(0, 180) * EDSCALE);
	tree->set_scroll_hint_mode(Tree::SCROLL_HINT_MODE_TOP);
	option_pane.box->hide();
}

void EditorFeatureProfileManager::_build_empty_help(HSplitContainer *in_split) {
	Label *help = heap_new(Label(TTRC("Create or import a profile to edit available classes and properties.")));
	no_profile_selected_help = help;
	// The margin keeps the text clear of the buttons above it.
	Ref<StyleBoxEmpty> spacing = heap_new(StyleBoxEmpty);
	spacing->set_content_margin(SIDE_TOP, 20 * EDSCALE);
	help->add_theme_style_override(CoreStringName(normal), spacing);
	help->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_CENTER);
	help->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	in_split->add_child(help);
}

void EditorFeatureProfileManager::_build_create_dialog() {
	ConfirmationDialog *dialog = heap_new(ConfirmationDialog);
	dialogs.create = dialog;
	dialog->set_title(TTRC("Create Profile"));
	VBoxContainer *box = heap_new(VBoxContainer);
	dialog->add_child(box);
	Label *label = heap_new(Label);
	label->set_text(TTRC("New profile name:"));
	box->add_child(label);
	LineEdit *name = heap_new(LineEdit);
	dialogs.create_name = name;
	box->add_child(name);
	name->set_custom_minimum_size(Size2(300 * EDSCALE, 1));
	name->set_accessibility_name(TTRC("New profile name:"));
	add_child(dialog);
	dialog->connect(SCENE_NAME(confirmed), member_callable(this, &EditorFeatureProfileManager::_create_new_profile));
	dialog->register_text_enter(name);
	dialog->set_ok_button_text(TTRC("Create"));
}

void EditorFeatureProfileManager::_build_erase_dialog() {
	ConfirmationDialog *dialog = heap_new(ConfirmationDialog);
	dialogs.erase = dialog;
	dialog->set_flag(Window::FLAG_RESIZE_DISABLED, true);
	add_child(dialog);
	dialog->set_title(TTRC("Remove Profile"));
	dialog->connect(SCENE_NAME(confirmed), member_callable(this, &EditorFeatureProfileManager::_erase_selected_profile));
}

EditorFeatureProfileManager::EditorFeatureProfileManager() {
	VBoxContainer *column = heap_new(VBoxContainer);
	add_child(column);
	_build_current_row(column);
	column->add_child(heap_new(HSeparator));
	_build_picker_row(column);
	_build_action_row(column);
	_build_panes(column);
	_build_create_dialog();
	_build_erase_dialog();

	dialogs.import_files = add_profile_file_dialog(this, FileDialog::FILE_MODE_OPEN_FILES, TTRC("Import Profile(s)"));
	dialogs.import_files->connect("files_selected", member_callable(this, &EditorFeatureProfileManager::_import_profiles));
	dialogs.export_file = add_profile_file_dialog(this, FileDialog::FILE_MODE_SAVE_FILE, TTRC("Export Profile"));
	dialogs.export_file->connect("file_selected", member_callable(this, &EditorFeatureProfileManager::_export_profile));

	set_title(TTRC("Manage Editor Feature Profiles"));
	set_flag(FLAG_MAXIMIZE_DISABLED, false);
	DEFINE_EDITOR_SETTING("_default_feature_profile", "");

	// Edits reach the editor a second after the last one, so a run of clicks rebuilds it once.
	update_timer = heap_new(Timer);
	update_timer->set_wait_time(1);
	add_child(update_timer);
	update_timer->connect("timeout", member_callable(this, &EditorFeatureProfileManager::_emit_current_profile_changed));
	update_timer->set_one_shot(true);

	singleton = this;
}

void EditorFeatureProfileManager::register_members() {
	ADD_SIGNAL(MethodInfo("current_feature_profile_changed"));
}

void EditorFeatureProfileManager::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_START: {
			_load_default_profile();
		} break;
		case NOTIFICATION_TRANSLATION_CHANGED: {
			_update_profile_list();
		} break;
		case NOTIFICATION_THEME_CHANGED: {
			// The icons differ between light and dark themes.
			_update_selected_profile();
		} break;
	}
}

String EditorFeatureProfileManager::_get_profile_path(const String &in_profile_name) const {
	return EditorPaths::get_singleton()->get_feature_profiles_dir().path_join(FeatureProfileRules::get_file_name(in_profile_name));
}

void EditorFeatureProfileManager::_load_default_profile() {
	current_profile = GET_EDITOR_SETTING("_default_feature_profile");
	if (!current_profile.is_empty()) {
		current.instantiate();
		if (current->load_from_file(_get_profile_path(current_profile)) != OK) {
			PRINT_ERROR("Error loading default feature profile: " + current_profile);
			current_profile = String();
			current.unref();
		}
	}
	_update_profile_list(current_profile);
}

String EditorFeatureProfileManager::_get_selected_profile() const {
	const int index = picker.list->get_selected();
	return index < 0 ? String() : String(picker.list->get_item_metadata(index));
}

// With no wish, the profile picked now stays picked as long as its file is there.
String EditorFeatureProfileManager::_resolve_selection(const String &in_wanted) const {
	if (!in_wanted.is_empty()) {
		return in_wanted;
	}
	const String picked = _get_selected_profile();
	return !picked.is_empty() && FileAccess::exists(_get_profile_path(picked)) ? picked : String();
}

void EditorFeatureProfileManager::_update_profile_list(const String &in_select_profile) {
	String selected = _resolve_selection(in_select_profile);

	Ref<DirAccess> d = DirAccess::open(EditorPaths::get_singleton()->get_feature_profiles_dir());
	RETURN_IF_MSG(d.is_null(), "Cannot open directory '" + EditorPaths::get_singleton()->get_feature_profiles_dir() + "'.");
	d->set_include_hidden(true);
	const Vector<String> profiles = FeatureProfileRules::get_profile_names(d->get_files());
	if (selected.is_empty() && !profiles.is_empty()) {
		selected = profiles[0];
	}

	picker.list->clear();
	for (const String &name : profiles) {
		picker.list->add_item(name == current_profile ? name + " " + TTR("(current)") : name);
		const int index = picker.list->get_item_count() - 1;
		picker.list->set_item_metadata(index, name);
		if (name == selected) {
			picker.list->select(index);
		}
	}

	_show_picker_state(selected);
	_update_selected_profile();
}

void EditorFeatureProfileManager::_show_picker_state(const String &in_selected) {
	const bool has_selection = !in_selected.is_empty();
	class_pane.box->set_visible(has_selection);
	option_pane.box->set_visible(has_selection);
	no_profile_selected_help->set_visible(!has_selection);
	picker.actions[PROFILE_CLEAR]->set_disabled(current_profile.is_empty());
	picker.actions[PROFILE_ERASE]->set_disabled(!has_selection);
	picker.actions[PROFILE_EXPORT]->set_disabled(!has_selection);
	picker.actions[PROFILE_SET]->set_disabled(!has_selection);
	picker.current_name->set_text(!current_profile.is_empty() ? current_profile : TTR("(none)"));
}

void EditorFeatureProfileManager::_profile_action(int in_action_arg) {
	switch (in_action_arg) {
		case PROFILE_CLEAR: {
			set_current_profile("", false);
		} break;
		case PROFILE_SET: {
			_make_selected_current();
		} break;
		case PROFILE_IMPORT: {
			dialogs.import_files->popup_file_dialog();
		} break;
		case PROFILE_EXPORT: {
			dialogs.export_file->popup_file_dialog();
			dialogs.export_file->set_current_file(FeatureProfileRules::get_file_name(_get_selected_profile()));
		} break;
		case PROFILE_NEW: {
			dialogs.create->popup_centered(Size2(240, 60) * EDSCALE);
			dialogs.create_name->clear();
			dialogs.create_name->grab_focus();
		} break;
		case PROFILE_ERASE: {
			_confirm_erase();
		} break;
	}
}

void EditorFeatureProfileManager::_make_selected_current() {
	const String selected = _get_selected_profile();
	RETURN_IF(selected.is_empty());
	if (selected != current_profile) {
		set_current_profile(selected, false);
	}
}

void EditorFeatureProfileManager::_confirm_erase() {
	const String selected = _get_selected_profile();
	RETURN_IF(selected.is_empty());
	dialogs.erase->set_text(vformat(TTR("Remove currently selected profile, '%s'? Cannot be undone."), selected));
	dialogs.erase->popup_centered(Size2(240, 60) * EDSCALE);
}

void EditorFeatureProfileManager::_erase_selected_profile() {
	const String selected = _get_selected_profile();
	RETURN_IF(selected.is_empty());
	Ref<DirAccess> da = DirAccess::open(EditorPaths::get_singleton()->get_feature_profiles_dir());
	RETURN_IF_MSG(da.is_null(), "Cannot open directory '" + EditorPaths::get_singleton()->get_feature_profiles_dir() + "'.");

	da->remove(FeatureProfileRules::get_file_name(selected));
	if (selected == current_profile) {
		_profile_action(PROFILE_CLEAR);
	} else {
		_update_profile_list();
	}
}

void EditorFeatureProfileManager::_create_new_profile() {
	const String name = dialogs.create_name->get_text().strip_edges();
	if (!FeatureProfileRules::is_valid_profile_name(name)) {
		EditorNode::get_singleton()->show_warning(TTR("Profile must be a valid filename and must not contain '.'"));
		return;
	}
	const String file = _get_profile_path(name);
	if (FileAccess::exists(file)) {
		EditorNode::get_singleton()->show_warning(TTR("Profile with this name already exists."));
		return;
	}

	Ref<EditorFeatureProfile> new_profile;
	new_profile.instantiate();
	new_profile->save_to_file(file);

	_update_profile_list(name);
	_adopt_only_profile();
}

// A profile that is the only one there is becomes the current one on its own.
void EditorFeatureProfileManager::_adopt_only_profile() {
	if (picker.list->get_item_count() == 1) {
		_profile_action(PROFILE_SET);
	}
}

// Why these files must not be imported, or an empty string when they may.
String EditorFeatureProfileManager::_get_import_problem(const Vector<String> &in_paths) const {
	for (const String &path : in_paths) {
		Ref<EditorFeatureProfile> profile;
		profile.instantiate();
		const String file = path.get_file();
		if (profile->load_from_file(path) != OK) {
			return vformat(TTR("File '%s' format is invalid, import aborted."), file);
		}
		if (FileAccess::exists(EditorPaths::get_singleton()->get_feature_profiles_dir().path_join(file))) {
			return vformat(TTR("Profile '%s' already exists. Remove it first before importing, import aborted."), file.get_basename());
		}
	}
	return String();
}

void EditorFeatureProfileManager::_import_profiles(const Vector<String> &in_paths) {
	// Every file is checked before any is written, so one bad file imports nothing.
	const String problem = _get_import_problem(in_paths);
	if (!problem.is_empty()) {
		EditorNode::get_singleton()->show_warning(problem);
		return;
	}
	for (const String &path : in_paths) {
		Ref<EditorFeatureProfile> profile;
		profile.instantiate();
		Error err = profile->load_from_file(path);
		CONTINUE_IF(err != OK);
		profile->save_to_file(EditorPaths::get_singleton()->get_feature_profiles_dir().path_join(path.get_file()));
	}
	_update_profile_list();
	_adopt_only_profile();
}

void EditorFeatureProfileManager::_export_profile(const String &in_path) {
	RETURN_IF(edited.is_null());
	if (edited->save_to_file(in_path) != OK) {
		EditorNode::get_singleton()->show_warning(vformat(TTR("Error saving profile to path: '%s'."), in_path));
	}
}

void EditorFeatureProfileManager::_save_and_update() {
	const String edited_path = _get_selected_profile();
	RETURN_IF(edited_path.is_empty());
	RETURN_IF(edited.is_null());

	edited->save_to_file(_get_profile_path(edited_path));
	if (edited == current) {
		update_timer->start();
	}
}

void EditorFeatureProfileManager::_profile_selected(int in_what) {
	_update_selected_profile();
}

void EditorFeatureProfileManager::_hide_requested() {
	_cancel_pressed(); // From AcceptDialog.
}

void EditorFeatureProfileManager::_emit_current_profile_changed() {
	emit_signal(CACHED_NAME("current_feature_profile_changed"));
}

void EditorFeatureProfileManager::notify_changed() {
	_emit_current_profile_changed();
}

void EditorFeatureProfileManager::_select_in_list(const String &in_profile_name) {
	for (int i = 0; i < picker.list->get_item_count(); i++) {
		if (picker.list->get_item_metadata(i) == in_profile_name) {
			picker.list->select(i);
			return;
		}
	}
}

void EditorFeatureProfileManager::set_current_profile(const String &in_profile_name, bool in_validate_profile) {
	if (in_validate_profile && !in_profile_name.is_empty()) {
		Ref<DirAccess> da = DirAccess::open(EditorPaths::get_singleton()->get_feature_profiles_dir());
		RETURN_IF_MSG(da.is_null(), "Cannot open directory '" + EditorPaths::get_singleton()->get_feature_profiles_dir() + "'.");
		RETURN_IF_MSG(!da->file_exists(in_profile_name + ".profile"), "Feature profile '" + in_profile_name + "' does not exist.");

		// What becomes current is the profile the list shows, so pick it there first.
		_select_in_list(in_profile_name);
		_update_selected_profile();
	}

	EditorSettings::get_singleton()->set("_default_feature_profile", in_profile_name);
	EditorSettings::get_singleton()->save();

	current_profile = in_profile_name;
	if (in_profile_name.is_empty()) {
		current.unref();
	} else {
		current = edited;
	}
	_update_profile_list();
	_emit_current_profile_changed();
}

Ref<EditorFeatureProfile> EditorFeatureProfileManager::get_current_profile() {
	return current;
}

String EditorFeatureProfileManager::get_current_profile_name() const {
	return current_profile;
}
