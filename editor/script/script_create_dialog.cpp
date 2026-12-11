/**************************************************************************/
/*  script_create_dialog.cpp                                              */

#include "script_create_dialog.h"

#include "core/config/project_settings.h"
#include "core/io/dir_access.h"
#include "core/io/resource_loader.h"
#include "core/io/resource_saver.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/file_system/editor_file_system.h"
#include "editor/file_system/editor_paths.h"
#include "editor/script/script_templates.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/create_dialog.h"
#include "editor/widgets/editor_file_dialog.h"
#include "editor/widgets/editor_validation_panel.h"
#include "scene/theme/theme_db.h"
#include "scene/ui/grid_container.h"
#include "scene/ui/line_edit.h"

static Label *add_script_form_row(GridContainer *in_grid, const String &in_title, Control *in_field) {
	Label *title = heap_new(Label(in_title));
	in_grid->add_child(title);
	in_grid->add_child(in_field);
	return title;
}

// What is wrong with the file name itself, before anything touches the disk.
static String get_script_file_name_error(const String &in_path) {
	if (in_path.is_empty()) {
		return TTRC("Path is empty.");
	}
	const String name = in_path.get_file().get_basename();
	if (name.is_empty()) {
		return TTRC("Filename is empty.");
	}
	if (!name.is_valid_filename()) {
		return TTRC("Filename is invalid.");
	}
	if (in_path.get_file().begins_with(".")) {
		return TTRC("Name begins with a dot.");
	}
	return String();
}

void ScriptCreateDialog::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ENTER_STAGE: {
			_restore_language();
			is_using_templates = GET_EDITOR_SETTING("_script_setup_use_script_templates");
			use_templates->set_pressed(is_using_templates);
		} break;

		case NOTIFICATION_THEME_CHANGED: {
			_apply_theme();
		} break;
	}
}

void ScriptCreateDialog::_restore_language() {
	const String last = EditorSettings::get_singleton()->get_project_metadata("script_setup", "last_selected_language", "");
	if (last.is_empty()) {
		// Selecting nothing would leave no language to browse or create with.
		language_menu->select(0);
		return;
	}
	for (int i = 0; i < language_menu->get_item_count(); i++) {
		if (language_menu->get_item_text(i) == last) {
			language_menu->select(i);
			return;
		}
	}
}

void ScriptCreateDialog::_set_language_icon(int in_index, int in_max_width) {
	const String type = ScriptSystem::get_language(in_index)->get_type();
	Ref<Texture2D> icon = get_editor_theme_icon(type);
	if (icon.is_null() || icon == ThemeDB::get_singleton()->get_fallback_icon()) {
		// The theme has none for this language. An extension may bring its own.
		const Ref<Texture2D> extension_icon = EditorNode::get_editor_data().extension_class_get_icon(type);
		if (extension_icon.is_valid()) {
			language_menu->get_popup()->set_item_icon_max_width(in_index, in_max_width);
			icon = extension_icon;
		}
	}
	if (icon.is_valid()) {
		language_menu->set_item_icon(in_index, icon);
	}
}

void ScriptCreateDialog::_apply_theme() {
	const int icon_size = get_theme_constant(CACHED_NAME("class_icon_size"), EditorStringName(Editor));
	for (int i = 0; i < ScriptSystem::get_language_count(); i++) {
		_set_language_icon(i, icon_size);
	}

	path_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("Folder")));
	parent_browse_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("Folder")));
	parent_search_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("ClassList")));
}

// Leaves the file name selected, ready to be typed over.
void ScriptCreateDialog::_path_hbox_sorted() {
	if (!is_visible()) {
		return;
	}
	const String path = file_path->get_text();
	const int name_start = path.rfind_char('/') + 1;
	if (!is_built_in) {
		file_path->select(name_start, path.get_basename().length());
	}
	// Going to the end first scrolls a long path so the name is in view.
	file_path->set_caret_column(path.length());
	file_path->set_caret_column(name_start);
	file_path->grab_focus();
}

ScriptLanguage *ScriptCreateDialog::_get_selected_language() const {
	const int index = language_menu->get_selected();
	if (index < 0 || index >= ScriptSystem::get_language_count()) {
		return nullptr;
	}
	return ScriptSystem::get_language(index);
}

bool ScriptCreateDialog::_can_be_built_in() const {
	return supports_built_in && built_in_enabled;
}

// Gives the file the casing and extension the language prefers.
String ScriptCreateDialog::_adjust_file_path(const String &in_base_path) const {
	if (in_base_path.is_empty()) {
		return in_base_path;
	}
	const String name = EditorNode::adjust_script_name_casing(in_base_path.get_file().get_basename(), language->preferred_file_name_casing());
	return in_base_path.get_base_dir().path_join(name + "." + language->get_extension());
}

void ScriptCreateDialog::config(const String &in_base_name, const String &in_base_path, bool in_built_in_enabled, bool in_load_enabled) {
	parent_name->set_text(in_base_name);
	parent_name->deselect();
	built_in_name->set_text("");
	file_path->set_text(in_base_path);
	file_path->deselect();

	built_in_enabled = in_built_in_enabled;
	load_enabled = in_load_enabled;
	_language_changed(language_menu->get_selected());

	if (_can_be_built_in()) {
		built_in->set_pressed(EditorSettings::get_singleton()->get_project_metadata("script_setup", "create_built_in_script", false));
		_built_in_pressed();
	}
}

void ScriptCreateDialog::set_inheritance_base_type(const String &in_base) {
	base_type = in_base;
}

bool ScriptCreateDialog::_validate_parent(const String &in_parent) {
	if (in_parent.is_empty()) {
		return false;
	}
	// A quoted parent names a script file.
	if (can_inherit_from_file && in_parent.is_quoted() && _validate_path(in_parent.substr(1, in_parent.length() - 2), true).is_empty()) {
		return true;
	}
	return EditorNode::get_editor_data().is_type_recognized(in_parent);
}

String ScriptCreateDialog::_check_on_disk(const String &in_path, bool in_file_must_exist) {
	// A missing folder is made on OK, so it is noted rather than refused.
	const Ref<DirAccess> dir = DirAccess::create(DirAccess::ACCESS_RESOURCES);
	missing_base_dir = dir->change_dir(in_path.get_base_dir()) != OK;

	const Ref<DirAccess> resources = DirAccess::create(DirAccess::ACCESS_RESOURCES);
	if (resources->dir_exists(in_path)) {
		return TTRC("A directory with the same name exists.");
	}
	if (in_file_must_exist && !resources->file_exists(in_path)) {
		return TTRC("File does not exist.");
	}
	return String();
}

String ScriptCreateDialog::_check_language(const String &in_path) const {
	for (int i = 0; i < ScriptSystem::get_language_count(); i++) {
		ScriptLanguage *candidate = ScriptSystem::get_language(i);
		if (!in_path.has_extension(candidate->get_extension())) {
			continue;
		}
		if (i != language_menu->get_selected()) {
			return TTRC("Extension doesn't match chosen language.");
		}
		// The language may have rules of its own.
		return candidate->validate_path(in_path);
	}
	return TTRC("Invalid extension.");
}

// Empty when the path can be used. out_path_valid also passes a path whose only
// fault is its extension.
String ScriptCreateDialog::_validate_path(const String &in_path, bool in_file_must_exist, bool *out_path_valid) {
	if (out_path_valid) {
		*out_path_valid = false;
	}
	const String typed = in_path.strip_edges();
	const String name_error = get_script_file_name_error(typed);
	if (!name_error.is_empty()) {
		return name_error;
	}

	const String local = ProjectSettings::get_singleton()->localize_path(typed);
	if (!local.begins_with("res://")) {
		return TTRC("Path is not local.");
	}
	const String disk_error = _check_on_disk(local, in_file_must_exist);
	if (!disk_error.is_empty()) {
		return disk_error;
	}

	if (out_path_valid) {
		*out_path_valid = true;
	}
	return _check_language(local);
}

void ScriptCreateDialog::_parent_name_changed(const String &in_parent) {
	is_parent_name_valid = _validate_parent(parent_name->get_text());
	validation_panel->update();
}

// A project template is only offered again in this project.
void ScriptCreateDialog::_remember_template(const ScriptLanguage::ScriptTemplate &in_template) {
	const String parent_class = parent_name->get_text();
	EditorSettings *settings = EditorSettings::get_singleton();
	Dictionary in_project = settings->get_project_metadata("script_setup", "templates_dictionary", Dictionary());
	if (in_template.origin == ScriptLanguage::TEMPLATE_PROJECT) {
		in_project[parent_class] = in_template.get_hash();
	} else {
		Dictionary everywhere = GET_EDITOR_SETTING("_script_setup_templates_dictionary");
		everywhere[parent_class] = in_template.get_hash();
		settings->set("_script_setup_templates_dictionary", everywhere);
		// An older project choice would otherwise win over this newer one.
		if (!in_project.erase(parent_class)) {
			return;
		}
	}
	settings->set_project_metadata("script_setup", "templates_dictionary", in_project);
}

void ScriptCreateDialog::_template_changed(int in_template) {
	const ScriptLanguage::ScriptTemplate chosen = _get_current_template();
	// Script parents are too specific to be worth remembering.
	if (is_using_templates && !parent_name->get_text().begins_with("\"res:")) {
		_remember_template(chosen);
	}

	String info = U"•  ";
	info += TTR("Template:");
	info += " " + chosen.name;
	if (!chosen.description.is_empty()) {
		info += " - " + chosen.description;
	}
	validation_panel->set_message(MSG_ID_TEMPLATE, info, EditorValidationPanel::MSG_INFO, false);
}

void ScriptCreateDialog::_update_template_menu() {
	if (language == nullptr) {
		return;
	}
	template_menu->set_disabled(false);
	template_menu->clear();
	template_list.clear();
	if (language->is_using_templates()) {
		_fill_template_menu();
	}
	_template_changed(template_menu->get_selected());
}

void ScriptCreateDialog::_fill_template_menu() {
	const String parent_class = parent_name->get_text();
	// A script parent has no template folder of its own. Its named ancestor does.
	const String extended = parent_class.begins_with("\"") ? ScriptTemplates::parent_class_of_script(parent_class.unquote()) : parent_class;
	const Vector<String> hierarchy = ScriptTemplates::class_hierarchy(extended);

	const Dictionary in_project = EditorSettings::get_singleton()->get_project_metadata("script_setup", "templates_dictionary", Dictionary());
	const Dictionary everywhere = GET_EDITOR_SETTING("_script_setup_templates_dictionary");
	ScriptTemplateChoice choice(in_project.get(parent_class, String()), everywhere.get(parent_class, String()));

	_add_template_group(ScriptLanguage::TEMPLATE_PROJECT, TTRC("Project"), hierarchy, choice);
	_add_template_group(ScriptLanguage::TEMPLATE_EDITOR, TTRC("Editor"), hierarchy, choice);
	_add_template_group(ScriptLanguage::TEMPLATE_BUILT_IN, TTRC("Built-in"), hierarchy, choice);

	if (choice.get_index() != -1) {
		template_menu->select(choice.get_index());
	}
}

// One titled group for a place templates come from, nearest class first.
void ScriptCreateDialog::_add_template_group(ScriptLanguage::TemplateLocation in_location, const String &in_title, const Vector<String> &in_hierarchy, ScriptTemplateChoice &r_choice) {
	bool titled = false;
	for (int level = 0; level < in_hierarchy.size(); level++) {
		Vector<ScriptLanguage::ScriptTemplate> found = _templates_for(in_hierarchy[level], in_location);
		if (!titled && !found.is_empty()) {
			template_menu->add_separator(in_title);
			template_menu->set_item_auto_translate_mode(-1, AUTO_TRANSLATE_MODE_ALWAYS);
			titled = true;
		}
		for (ScriptLanguage::ScriptTemplate &offered : found) {
			_add_template_item(offered);
			r_choice.offer(offered.get_hash(), offered.id, level);
		}
	}
}

Vector<ScriptLanguage::ScriptTemplate> ScriptCreateDialog::_templates_for(const String &in_class_name, ScriptLanguage::TemplateLocation in_location) const {
	if (in_location == ScriptLanguage::TEMPLATE_BUILT_IN) {
		return language->get_built_in_templates(in_class_name);
	}
	const EditorPaths *paths = EditorPaths::get_singleton();
	const String root = in_location == ScriptLanguage::TEMPLATE_PROJECT ? paths->get_project_script_templates_dir() : paths->get_script_templates_dir();
	return ScriptTemplates::in_folder(language, root.path_join(in_class_name), in_class_name, in_location);
}

void ScriptCreateDialog::_add_template_item(ScriptLanguage::ScriptTemplate &r_template) {
	template_menu->add_item(r_template.inherit + ": " + r_template.name);
	r_template.id = template_menu->get_item_count() - 1;
	template_list.push_back(r_template);
	const String icon_name = has_theme_icon(r_template.inherit, EditorStringName(EditorIcons)) ? r_template.inherit : String("Object");
	template_menu->set_item_icon(r_template.id, get_editor_theme_icon(icon_name));
}

ScriptLanguage::ScriptTemplate ScriptCreateDialog::_get_current_template() const {
	const int selected = template_menu->get_selected();
	for (const ScriptLanguage::ScriptTemplate &offered : template_list) {
		// With templates off, every new script starts from the built-in empty one.
		const bool wanted = is_using_templates ? offered.id == selected : offered.origin == ScriptLanguage::TEMPLATE_BUILT_IN && offered.name == "Empty";
		if (wanted) {
			return offered;
		}
	}
	return ScriptLanguage::ScriptTemplate();
}

// The order matters: a later message on the same line replaces an earlier one.
void ScriptCreateDialog::_update_dialog() {
	_update_template_menu();
	_report_path_and_parent();
	_sync_path_editing();

	const bool built_in_allowed = _can_be_built_in();
	if (!built_in_allowed) {
		built_in->set_pressed(false);
	}
	built_in->set_disabled(!built_in_allowed);

	_report_built_in();
	for (Control *control : path_controls) {
		control->set_visible(!is_built_in);
	}
	for (Control *control : name_controls) {
		control->set_visible(is_built_in);
	}
	_sync_new_or_existing_file();
	_sync_template_state();
}

void ScriptCreateDialog::_report_path_and_parent() {
	if (missing_base_dir) {
		validation_panel->set_message(MSG_ID_SCRIPT, TTRC("Base path is invalid, the target folder will be created automatically."), EditorValidationPanel::MSG_WARNING);
	}
	if (!is_built_in && !is_path_valid) {
		validation_panel->set_message(MSG_ID_SCRIPT, TTRC("Invalid path."), EditorValidationPanel::MSG_ERROR);
	}
	if (!is_parent_name_valid && is_new_script_created) {
		validation_panel->set_message(MSG_ID_SCRIPT, TTRC("Invalid inherited parent name or path."), EditorValidationPanel::MSG_ERROR);
	}
	if (validation_panel->is_valid() && !is_new_script_created) {
		validation_panel->set_message(MSG_ID_SCRIPT, TTRC("File exists, it will be reused."), EditorValidationPanel::MSG_OK);
	}
	if (!is_built_in && !path_error.is_empty()) {
		validation_panel->set_message(MSG_ID_PATH, path_error, EditorValidationPanel::MSG_ERROR);
	}
}

void ScriptCreateDialog::_sync_path_editing() {
	file_path->set_editable(!is_built_in);
	path_button->set_disabled(is_built_in);
	if (is_built_in) {
		// The path goes unchecked while built-in, so check it on the way back.
		re_check_path = true;
	} else if (re_check_path) {
		re_check_path = false;
		_path_changed(file_path->get_text());
	}
}

void ScriptCreateDialog::_report_built_in() {
	if (is_built_in) {
		validation_panel->set_message(MSG_ID_BUILT_IN, TTRC("Note: Built-in scripts have some limitations and can't be edited using an external editor."), EditorValidationPanel::MSG_INFO, false);
	} else if (file_path->get_text().get_file().get_basename() == parent_name->get_text()) {
		validation_panel->set_message(MSG_ID_BUILT_IN, TTRC("Warning: Having the script name be the same as a built-in type is usually not desired."), EditorValidationPanel::MSG_WARNING, false);
	}
}

void ScriptCreateDialog::_sync_new_or_existing_file() {
	// Loading a file takes its parent as written, so those fields lock.
	const bool is_new_file = is_built_in || is_new_script_created;
	parent_name->set_editable(is_new_file);
	parent_search_button->set_disabled(!is_new_file);
	parent_browse_button->set_disabled(!is_new_file || !can_inherit_from_file);
	set_ok_button_text(is_new_file ? TTR("Create") : TTR("Load"));
	template_inactive_message = "";

	if (is_new_file) {
		if (is_built_in) {
			validation_panel->set_message(MSG_ID_PATH, TTRC("Built-in script (into scene file)."), EditorValidationPanel::MSG_OK);
		}
		return;
	}
	template_inactive_message = TTRC("Using existing script file.");
	if (!load_enabled) {
		validation_panel->set_message(MSG_ID_PATH, TTRC("Script file already exists."), EditorValidationPanel::MSG_ERROR);
	} else if (is_path_valid) {
		validation_panel->set_message(MSG_ID_PATH, TTRC("Will load an existing script file."), EditorValidationPanel::MSG_OK);
	}
}

// A template menu that cannot be used says why in its only item.
void ScriptCreateDialog::_sync_template_state() {
	if (!is_using_templates) {
		template_inactive_message = TTRC("Empty");
	} else if (template_menu->get_item_count() == 0 && template_inactive_message.is_empty()) {
		template_inactive_message = TTRC("No suitable template.");
	}
	if (template_inactive_message.is_empty()) {
		return;
	}
	template_menu->set_disabled(true);
	template_menu->clear();
	template_menu->add_item(template_inactive_message);
	template_menu->set_item_auto_translate_mode(-1, AUTO_TRANSLATE_MODE_ALWAYS);
	validation_panel->set_message(MSG_ID_TEMPLATE, "", EditorValidationPanel::MSG_INFO);
}

void ScriptCreateDialog::ok_pressed() {
	if (missing_base_dir) {
		const String folder = file_path->get_text().strip_edges().get_base_dir();
		if (EditorFileSystem::get_singleton()->make_dir_recursive(folder) != OK) {
			_show_alert(TTR("Error - Could not create the directory for the script."));
			return;
		}
	}

	if (is_new_script_created) {
		_create_new();
		// A disabled checkbox says nothing about what the user wants.
		if (_can_be_built_in()) {
			EditorSettings::get_singleton()->set_project_metadata("script_setup", "create_built_in_script", built_in->is_pressed());
		}
	} else {
		_load_exist();
	}

	EditorSettings::get_singleton()->save();
	is_new_script_created = true;
	validation_panel->update();
}

void ScriptCreateDialog::_show_alert(const String &in_message) {
	alert->set_text(in_message);
	alert->popup_centered();
}

void ScriptCreateDialog::_finish(const Ref<Resource> &in_script) {
	emit_signal(CACHED_NAME("script_created"), in_script);
	hide();
}

void ScriptCreateDialog::_create_new() {
	ScriptLanguage *chosen = _get_selected_language();
	RETURN_IF_NULL(chosen);

	String parent_class = parent_name->get_text();
	if (!parent_class.is_quoted() && !ClassRegistry::class_exists(parent_class) && !ScriptSystem::is_global_class(parent_class)) {
		// The language does not know a custom type, so the script extends its file.
		const EditorData::CustomType *type = EditorNode::get_editor_data().get_custom_type_by_name(parent_class);
		RETURN_IF_NULL(type);
		parent_class = "\"" + type->script->get_path() + "\"";
	}

	const String class_name = file_path->get_text().get_file().get_basename();
	const Ref<Script> created = chosen->make_template(_get_current_template().content, class_name, parent_class);
	// A language that cannot make templates returns nothing.
	RETURN_IF(created.is_null());

	if (is_built_in) {
		created->set_name(built_in_name->get_text());
		// Compiling makes the type known before the scene is saved.
		created->reload();
	} else {
		const String local = ProjectSettings::get_singleton()->localize_path(file_path->get_text());
		created->set_path(local);
		if (ResourceSaver::save(created, local, ResourceSaver::FLAG_CHANGE_PATH) != OK) {
			_show_alert(TTR("Error - Could not create script in filesystem."));
			return;
		}
	}
	_finish(created);
}

void ScriptCreateDialog::_load_exist() {
	const String path = file_path->get_text();
	const Ref<Resource> existing = ResourceLoader::load(path, "Script");
	if (existing.is_null()) {
		_show_alert(vformat(TTR("Error loading script from %s"), path));
		return;
	}
	_finish(existing);
}

void ScriptCreateDialog::_language_changed(int in_index) {
	language = ScriptSystem::get_language(in_index);
	if (language == nullptr) {
		return;
	}
	can_inherit_from_file = language->can_inherit_from_file();
	supports_built_in = language->supports_builtin_mode();
	is_built_in = is_built_in && supports_built_in;

	const String path = _adjust_file_path(file_path->get_text());
	_path_changed(path);
	file_path->set_text(path);

	EditorSettings::get_singleton()->set_project_metadata("script_setup", "last_selected_language", language_menu->get_item_text(language_menu->get_selected()));

	_parent_name_changed(parent_name->get_text());
	validation_panel->update();
}

void ScriptCreateDialog::_built_in_pressed() {
	is_built_in = built_in->is_pressed();
	if (is_built_in) {
		is_new_script_created = true;
	} else {
		_path_changed(file_path->get_text());
	}
	validation_panel->update();
}

void ScriptCreateDialog::_use_template_pressed() {
	is_using_templates = use_templates->is_pressed();
	EditorSettings::get_singleton()->set("_script_setup_use_script_templates", is_using_templates);
	validation_panel->update();
}

void ScriptCreateDialog::_browse_path(bool in_browse_parent, bool in_save) {
	const ScriptLanguage *chosen = _get_selected_language();
	if (chosen == nullptr) {
		return;
	}
	is_browsing_parent = in_browse_parent;

	// Changing the mode resets the button text, so the text is set after it.
	file_browse->set_file_mode(in_save ? EditorFileDialog::FILE_MODE_SAVE_FILE : EditorFileDialog::FILE_MODE_OPEN_FILE);
	file_browse->set_title(in_save ? TTR("Open Script / Choose Location") : TTR("Open Script"));
	if (in_save) {
		file_browse->set_ok_button_text(TTR("Open"));
	}
	// Picking an existing script loads it, so there is nothing to overwrite.
	file_browse->set_customization_flag_enabled(FileDialog::CUSTOMIZATION_OVERWRITE_WARNING, false);

	file_browse->clear_filters();
	file_browse->add_filter("*." + chosen->get_extension());
	file_browse->set_current_path(file_path->get_text());
	file_browse->popup_file_dialog();
}

void ScriptCreateDialog::_file_selected(const String &in_file) {
	const String path = ProjectSettings::get_singleton()->localize_path(in_file);
	if (is_browsing_parent) {
		parent_name->set_text("\"" + path + "\"");
		_parent_name_changed(parent_name->get_text());
		return;
	}
	file_path->set_text(path);
	_path_changed(path);

	const String name = path.get_file().get_basename();
	const int name_start = path.rfind(name);
	file_path->select(name_start, name_start + name.length());
	file_path->set_caret_column(name_start + name.length());
	file_path->grab_focus();
}

void ScriptCreateDialog::_create() {
	parent_name->set_text(select_class->get_selected_type_name());
	_parent_name_changed(parent_name->get_text());
}

void ScriptCreateDialog::_browse_class_in_tree() {
	select_class->set_base_type(base_type);
	select_class->popup_create(true);
	select_class->set_title(vformat(TTR("Inherit %s"), base_type));
	select_class->set_ok_button_text(TTR("Inherit"));
}

void ScriptCreateDialog::_path_changed(const String &in_path) {
	if (is_built_in) {
		return;
	}
	is_new_script_created = true;
	path_error = _validate_path(in_path, false, &is_path_valid);
	if (path_error.is_empty()) {
		const Ref<DirAccess> resources = DirAccess::create(DirAccess::ACCESS_RESOURCES);
		const String local = ProjectSettings::get_singleton()->localize_path(in_path.strip_edges());
		is_new_script_created = !resources->file_exists(local);
	}
	validation_panel->update();
}

void ScriptCreateDialog::register_members() {
	ClassRegistry::bind_method(D_METHOD("config", "inherits", "path", "built_in_enabled", "load_enabled"), &ScriptCreateDialog::config, DEFVAL(true), DEFVAL(true));

	ADD_SIGNAL(MethodInfo("script_created", PropertyInfo(Variant::OBJECT, "script", PROPERTY_HINT_RESOURCE_TYPE, Script::get_static_class_name())));
}

void ScriptCreateDialog::_build_language_row(GridContainer *in_grid) {
	language_menu = heap_new(OptionButton);
	language_menu->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	language_menu->set_custom_minimum_size(Size2(350, 0) * EDSCALE);
	language_menu->set_expand_icon(true);
	language_menu->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	language_menu->set_accessibility_name(TTRC("Language:"));
	add_script_form_row(in_grid, TTR("Language:"), language_menu);

	for (int i = 0; i < ScriptSystem::get_language_count(); i++) {
		language_menu->add_item(ScriptSystem::get_language(i)->get_name());
	}
	if (ScriptSystem::get_language_count() > 0) {
		language_menu->select(0);
	} else {
		// There is nothing to create, and OK would act on a missing language.
		get_ok_button()->set_disabled(true);
		language_menu->set_disabled(true);
		language_menu->set_auto_translate_mode(AUTO_TRANSLATE_MODE_ALWAYS);
		language_menu->add_item(TTR("No Scripting Languages Available"));
	}
	language_menu->connect(SCENE_NAME(item_selected), member_callable(this, &ScriptCreateDialog::_language_changed));
}

void ScriptCreateDialog::_build_inherits_row(GridContainer *in_grid) {
	HBoxContainer *row = heap_new(HBoxContainer);
	row->set_h_size_flags(Control::SIZE_EXPAND_FILL);

	parent_name = heap_new(LineEdit);
	parent_name->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	parent_name->set_accessibility_name(TTRC("Parent Name"));
	parent_name->connect(SCENE_NAME(text_changed), member_callable(this, &ScriptCreateDialog::_parent_name_changed));
	row->add_child(parent_name);
	register_text_enter(parent_name);

	parent_search_button = heap_new(Button);
	parent_search_button->set_accessibility_name(TTRC("Search Parent"));
	parent_search_button->connect(SCENE_NAME(pressed), member_callable(this, &ScriptCreateDialog::_browse_class_in_tree));
	row->add_child(parent_search_button);

	parent_browse_button = heap_new(Button);
	parent_browse_button->set_accessibility_name(TTRC("Select Parent"));
	parent_browse_button->connect(SCENE_NAME(pressed), member_callable(this, &ScriptCreateDialog::_browse_path).bind(true, false));
	row->add_child(parent_browse_button);

	add_script_form_row(in_grid, TTR("Inherits:"), row);
}

void ScriptCreateDialog::_build_template_row(GridContainer *in_grid) {
	HBoxContainer *row = heap_new(HBoxContainer);
	row->set_h_size_flags(Control::SIZE_EXPAND_FILL);

	use_templates = heap_new(CheckBox);
	use_templates->set_pressed(is_using_templates);
	use_templates->set_accessibility_name(TTRC("Use Template"));
	use_templates->connect(SCENE_NAME(pressed), member_callable(this, &ScriptCreateDialog::_use_template_pressed));
	row->add_child(use_templates);

	template_menu = heap_new(OptionButton);
	template_menu->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	template_menu->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	template_menu->set_accessibility_name(TTRC("Template"));
	template_menu->connect(SCENE_NAME(item_selected), member_callable(this, &ScriptCreateDialog::_template_changed));
	row->add_child(template_menu);

	add_script_form_row(in_grid, TTR("Template:"), row);
}

void ScriptCreateDialog::_build_built_in_row(GridContainer *in_grid) {
	built_in = heap_new(CheckBox);
	built_in->set_text(TTR("On"));
	built_in->set_accessibility_name(TTRC("Built-in Script:"));
	built_in->connect(SCENE_NAME(pressed), member_callable(this, &ScriptCreateDialog::_built_in_pressed));
	add_script_form_row(in_grid, TTR("Built-in Script:"), built_in);
}

void ScriptCreateDialog::_build_path_row(GridContainer *in_grid) {
	HBoxContainer *row = heap_new(HBoxContainer);
	row->connect(SCENE_NAME(sort_children), member_callable(this, &ScriptCreateDialog::_path_hbox_sorted));

	file_path = heap_new(LineEdit);
	file_path->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	file_path->set_accessibility_name(TTRC("Path:"));
	file_path->connect(SCENE_NAME(text_changed), member_callable(this, &ScriptCreateDialog::_path_changed));
	row->add_child(file_path);
	register_text_enter(file_path);

	path_button = heap_new(Button);
	path_button->set_accessibility_name(TTRC("Select File"));
	path_button->connect(SCENE_NAME(pressed), member_callable(this, &ScriptCreateDialog::_browse_path).bind(false, true));
	row->add_child(path_button);

	path_controls[0] = add_script_form_row(in_grid, TTR("Path:"), row);
	path_controls[1] = row;
}

void ScriptCreateDialog::_build_name_row(GridContainer *in_grid) {
	built_in_name = heap_new(LineEdit);
	built_in_name->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	built_in_name->set_accessibility_name(TTRC("Name:"));
	register_text_enter(built_in_name);

	name_controls[0] = add_script_form_row(in_grid, TTR("Name:"), built_in_name);
	name_controls[1] = built_in_name;
	for (Control *control : name_controls) {
		control->hide();
	}
}

void ScriptCreateDialog::_build_popups() {
	select_class = heap_new(CreateDialog);
	select_class->connect("create", member_callable(this, &ScriptCreateDialog::_create));
	select_class->for_inherit();
	add_child(select_class);

	file_browse = heap_new(EditorFileDialog);
	file_browse->connect("file_selected", member_callable(this, &ScriptCreateDialog::_file_selected));
	file_browse->set_file_mode(EditorFileDialog::FILE_MODE_OPEN_FILE);
	add_child(file_browse);

	alert = heap_new(AcceptDialog);
	alert->set_flag(Window::FLAG_RESIZE_DISABLED, true);
	Label *message = alert->get_label();
	message->set_autowrap_mode(TextSystem::AUTOWRAP_WORD_SMART);
	message->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_CENTER);
	message->set_vertical_alignment(VERTICAL_ALIGNMENT_CENTER);
	message->set_custom_minimum_size(Size2(325, 60) * EDSCALE);
	add_child(alert);
}

ScriptCreateDialog::ScriptCreateDialog() {
	if (EditorSettings::get_singleton()) {
		DEFINE_EDITOR_SETTING("_script_setup_templates_dictionary", Dictionary());
		DEFINE_EDITOR_SETTING("_script_setup_use_script_templates", true);
	}

	GridContainer *grid = heap_new(GridContainer);
	grid->set_columns(2);

	validation_panel = heap_new(EditorValidationPanel);
	validation_panel->add_line(MSG_ID_SCRIPT, TTRC("Script path/name is valid."));
	validation_panel->add_line(MSG_ID_PATH, TTRC("Will create a new script file."));
	validation_panel->add_line(MSG_ID_BUILT_IN);
	validation_panel->add_line(MSG_ID_TEMPLATE);
	validation_panel->set_update_callback(member_callable(this, &ScriptCreateDialog::_update_dialog));
	validation_panel->set_accept_button(get_ok_button());

	Control *gap = heap_new(Control);
	gap->set_custom_minimum_size(Size2(0, 10 * EDSCALE));

	VBoxContainer *column = heap_new(VBoxContainer);
	column->add_child(grid);
	column->add_child(gap);
	column->add_child(validation_panel);
	add_child(column);

	_build_language_row(grid);
	_build_inherits_row(grid);
	_build_template_row(grid);
	_build_built_in_row(grid);
	_build_path_row(grid);
	_build_name_row(grid);
	_build_popups();

	set_hide_on_ok(false);
	set_ok_button_text(TTR("Create"));
	set_title(TTR("Attach Node Script"));
}
