/**************************************************************************/
/*  project_settings_editor.cpp                                           */

#include "project_settings_editor.h"

#include "core/config/project_settings.h"
#include "core/input/input_map.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/export/editor_export.h"
#include "editor/inspector/editor_inspector.h"
#include "editor/settings/editor_settings.h"
#include "editor/settings/editor_settings_dialog.h"
#include "editor/settings/native_extension/project_settings_native_extension.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/editor_variant_type_selectors.h"
#include "scene/ui/check_button.h"
#include "systems/movie_writer/movie_writer.h"

void ProjectSettingsEditor::connect_filesystem_dock_signals(FileSystemDock *in_fs_dock) {
	localization_editor->connect_filesystem_dock_signals(in_fs_dock);
	group_settings->connect_filesystem_dock_signals(in_fs_dock);
}

void ProjectSettingsEditor::popup_project_settings(bool in_clear_filter) {
	// Restore valid window bounds or pop up at default size.
#ifdef ANDROID_ENABLED
	// The Android Editor's aspect ratio may change when the device orientation changes, and `saved_size` may correspond to a different orientation (example, a very small width if it was last opened in portrait mode).
	// Always reset the popup size so that it covers most of the available area.
	popup_centered_clamped(Size2(1200, 700) * EDSCALE, 0.8);
#else
	Rect2 saved_size = EditorSettings::get_singleton()->get_project_metadata("dialog_bounds", "project_settings", Rect2());
	if (saved_size != Rect2()) {
		popup(saved_size);
	} else {
		popup_centered_clamped(Size2(1200, 700) * EDSCALE, 0.8);
	}
#endif

	_add_feature_overrides();
	general_settings_inspector->update_category_list();
	set_shortcut_input_enabled(true);

	localization_editor->update_translations();
	autoload_settings->update_autoload();
	group_settings->update_groups();
	plugin_settings->update_plugins();
	import_defaults_editor->clear();

	if (in_clear_filter) {
		search_box->clear();
	}

	_focus_current_search_box();
}

void ProjectSettingsEditor::popup_for_override(const String &in_override) {
	popup_project_settings();
	tab_container->set_current_tab(0);
	search_box->clear();
	general_settings_inspector->set_current_section(ProjectSettings::EDITOR_SETTING_OVERRIDE_PREFIX + in_override.get_slicec('/', 0));
}

void ProjectSettingsEditor::set_filter(const String &in_filter) {
	search_box->set_text(in_filter);
}

void ProjectSettingsEditor::queue_save() {
	settings_changed = true;
	timer->start();
}

void ProjectSettingsEditor::_save() {
	settings_changed = false;
	if (ps) {
		ps->save();
	}
	if (pending_override_notify) {
		pending_override_notify = false;
		EditorNode::get_singleton()->notify_settings_overrides_changed();
	}
}

void ProjectSettingsEditor::set_plugins_page() {
	tab_container->set_current_tab(tab_container->get_tab_idx_from_control(addons_container));
	addons_container->set_current_tab(0);
}

void ProjectSettingsEditor::set_general_page(const String &in_category) {
	tab_container->set_current_tab(tab_container->get_tab_idx_from_control(general_editor));
	general_settings_inspector->set_current_section(in_category);
}

void ProjectSettingsEditor::update_plugins() {
	plugin_settings->update_plugins();
}

void ProjectSettingsEditor::init_autoloads() {
	autoload_settings->init_autoloads();
}

void ProjectSettingsEditor::_setting_edited(const String &in_name_arg) {
	const String full_name = general_settings_inspector->get_full_item_path(in_name_arg);
	if (full_name.begins_with(ProjectSettings::EDITOR_SETTING_OVERRIDE_PREFIX)) {
		EditorSettings::get_singleton()->mark_setting_changed(full_name.trim_prefix(ProjectSettings::EDITOR_SETTING_OVERRIDE_PREFIX));
		pending_override_notify = true;
	}
	queue_save();
}

void ProjectSettingsEditor::_update_advanced(bool in_is_advanced) {
	custom_properties->set_visible(in_is_advanced);
}

void ProjectSettingsEditor::_on_category_changed(const String &in_new_category) {
	general_settings_inspector->get_inspector()->set_use_deletable_properties(in_new_category.begins_with(ProjectSettings::EDITOR_SETTING_OVERRIDE_PREFIX));
}

void ProjectSettingsEditor::_on_editor_override_deleted(const String &in_setting) {
	String setting_name = general_settings_inspector->get_full_item_path(in_setting);
	RETURN_IF(!setting_name.begins_with(ProjectSettings::EDITOR_SETTING_OVERRIDE_PREFIX));

	setting_name = setting_name.trim_prefix(ProjectSettings::EDITOR_SETTING_OVERRIDE_PREFIX);

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(vformat(TTR("Remove project override for setting: %s"), setting_name));
	undo_redo->add_do_method(EditorSettingsDialog::get_singleton(), "_remove_setting_override", setting_name);
	undo_redo->add_undo_method(EditorSettingsDialog::get_singleton(), "_create_setting_override", setting_name, ProjectSettings::get_singleton()->get_editor_setting_override(setting_name));
	undo_redo->commit_action();
}

void ProjectSettingsEditor::_advanced_toggled(bool in_button_pressed) {
	EditorSettings::get_singleton()->set("_project_settings_advanced_mode", in_button_pressed);
	EditorSettings::get_singleton()->save();
	_update_advanced(in_button_pressed);
}

void ProjectSettingsEditor::_setting_selected(const String &in_path) {
	if (in_path.is_empty()) {
		return;
	}

	property_box->set_text(general_settings_inspector->get_current_section() + "/" + in_path);

	_update_property_box(); // set_text doesn't trigger text_changed
}

void ProjectSettingsEditor::_add_setting() {
	String setting = _get_setting_name();

	// Initialize the property with the default value for the given type.
	Callable::CallError ce;
	Variant value;
	Variant::construct(type_box->get_selected_type(), value, nullptr, 0, ce);

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Add Project Setting"));
	undo_redo->add_do_property(ps, setting, value);
	undo_redo->add_undo_property(ps, setting, ps->has_setting(setting) ? ps->get(setting) : Variant());

	undo_redo->add_do_method(general_settings_inspector, "update_category_list");
	undo_redo->add_undo_method(general_settings_inspector, "update_category_list");
	undo_redo->add_do_method(this, "queue_save");
	undo_redo->add_undo_method(this, "queue_save");
	undo_redo->commit_action();

	general_settings_inspector->set_current_section(setting.get_slicec('/', 1));
	add_button->release_focus();
}

void ProjectSettingsEditor::_delete_setting() {
	String setting = _get_setting_name();
	Variant value = ps->get(setting);
	int order = ps->get_order(setting);

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Delete Item"));

	undo_redo->add_do_method(ps, "clear", setting);
	undo_redo->add_undo_method(ps, "set", setting, value);
	undo_redo->add_undo_method(ps, "set_order", setting, order);

	undo_redo->add_do_method(general_settings_inspector, "update_category_list");
	undo_redo->add_undo_method(general_settings_inspector, "update_category_list");
	undo_redo->add_do_method(this, "queue_save");
	undo_redo->add_undo_method(this, "queue_save");

	undo_redo->commit_action();

	property_box->clear();
	del_button->release_focus();
}

void ProjectSettingsEditor::_property_box_changed(const String &in_text) {
	_update_property_box();
}

void ProjectSettingsEditor::_feature_selected(int in_index) {
	const String property = property_box->get_text().strip_edges().get_slicec('.', 0);
	if (in_index == FEATURE_ALL) {
		property_box->set_text(property);
	} else if (in_index == FEATURE_CUSTOM) {
		property_box->set_text(property + ".custom");
		const int len = property.length() + 1;
		property_box->select(len);
		property_box->set_caret_column(len);
		property_box->grab_focus();
	} else {
		property_box->set_text(property + "." + feature_box->get_item_text(in_index));
	};
	_update_property_box();
}

void ProjectSettingsEditor::_update_property_box() {
	const String setting = _get_setting_name();
	int slices = setting.get_slice_count(".");
	const String name = setting.get_slicec('.', 0);
	const String feature = setting.get_slicec('.', 1);
	bool feature_invalid = slices > 2 || (slices == 2 && feature.is_empty());

	add_button->set_disabled(true);
	del_button->set_disabled(true);

	if (feature.is_empty() || feature_invalid) {
		feature_box->select(FEATURE_ALL);
	} else {
		bool is_custom = true;
		for (int i = FEATURE_FIRST; i < feature_box->get_item_count(); i++) {
			if (feature == feature_box->get_item_text(i)) {
				is_custom = false;
				feature_box->select(i);
				break;
			}
		}
		if (is_custom) {
			feature_box->select(FEATURE_CUSTOM);
		}
	}

	if (property_box->get_text().is_empty()) {
		return;
	}

	if (ps->has_setting(setting)) {
		del_button->set_disabled(ps->is_builtin_setting(setting) || setting.begins_with(ProjectSettings::EDITOR_SETTING_OVERRIDE_PREFIX));
		_select_type(ps->get_setting(setting).get_type());
	} else {
		if (ps->has_setting(name)) {
			_select_type(ps->get_setting(name).get_type());
		} else {
			type_box->select(0);
		}

		if (feature_invalid || name.begins_with(ProjectSettings::EDITOR_SETTING_OVERRIDE_PREFIX)) {
			return;
		}

		const Vector<String> names = name.split("/");
		for (int i = 0; i < names.size(); i++) {
			if (!names[i].is_valid_ascii_identifier()) {
				return;
			}
		}

		add_button->set_disabled(false);
	}
}

void ProjectSettingsEditor::_select_type(Variant::Type in_type_arg) {
	type_box->select(type_box->get_item_index(in_type_arg));
}

void ProjectSettingsEditor::shortcut_input(const Ref<InputEvent> &in_event) {
	const Ref<InputEventKey> k = in_event;
	if (k.is_valid() && k->is_pressed()) {
		bool handled = false;

		if (ED_IS_SHORTCUT("ui_undo", in_event)) {
			EditorNode::get_singleton()->undo();
			handled = true;
		}

		if (ED_IS_SHORTCUT("ui_redo", in_event)) {
			EditorNode::get_singleton()->redo();
			handled = true;
		}

		if (ED_IS_SHORTCUT("editor/open_search", in_event)) {
			_focus_current_search_box();
			handled = true;
		}

		if (ED_IS_SHORTCUT("filesystem_dock/focus_path", in_event)) {
			_focus_current_path_box();
			handled = true;
		}

		if (handled) {
			set_input_as_handled();
		}
	}
}

String ProjectSettingsEditor::_get_setting_name() const {
	String name = property_box->get_text().strip_edges();
	if (!name.begins_with("_") && !name.contains_char('/')) {
		name = "global/" + name;
	}
	return name;
}

void ProjectSettingsEditor::_add_feature_overrides() {
	HashSet<String> presets;

	presets.insert("bptc");
	presets.insert("s3tc");
	presets.insert("etc2");
	presets.insert("editor");
	presets.insert("editor_hint");
	presets.insert("editor_runtime");
	presets.insert("template_debug");
	presets.insert("template_release");
	presets.insert("debug");
	presets.insert("release");
	presets.insert("template");
	presets.insert("double");
	presets.insert("single");
	presets.insert("32");
	presets.insert("64");
	presets.insert("movie");
	presets.insert("xr_editor");

	EditorExport *ee = EditorExport::get_singleton();

	for (int i = 0; i < ee->get_export_platform_count(); i++) {
		List<String> p;
		ee->get_export_platform(i)->get_platform_features(&p);
		for (const String &E : p) {
			presets.insert(E);
		}
	}

	for (int i = 0; i < ee->get_export_preset_count(); i++) {
		List<String> p;
		ee->get_export_preset(i)->get_platform()->get_preset_features(ee->get_export_preset(i), &p);
		for (const String &E : p) {
			presets.insert(E);
		}

		String custom = ee->get_export_preset(i)->get_custom_features();
		Vector<String> custom_list = custom.split(",");
		for (int j = 0; j < custom_list.size(); j++) {
			String f = custom_list[j].strip_edges();
			if (!f.is_empty()) {
				presets.insert(f);
			}
		}
	}

	feature_box->clear();
	feature_box->add_item(TTRC("All"), FEATURE_ALL); // So it is always on top.
	feature_box->set_item_auto_translate_mode(-1, AUTO_TRANSLATE_MODE_ALWAYS);
	feature_box->add_item(TTRC("Custom"), FEATURE_CUSTOM);
	feature_box->set_item_auto_translate_mode(-1, AUTO_TRANSLATE_MODE_ALWAYS);
	feature_box->add_separator();

	int id = FEATURE_FIRST;
	for (const String &E : presets) {
		feature_box->add_item(E, id++);
	}
}

void ProjectSettingsEditor::_tabs_tab_changed(int in_tab) {
	_focus_current_search_box();
}

void ProjectSettingsEditor::_focus_current_search_box() {
	Control *tab = tab_container->get_current_tab_control();
	LineEdit *current_search_box = nullptr;
	if (tab == general_editor) {
		current_search_box = search_box;
	} else if (tab == action_map_editor) {
		current_search_box = action_map_editor->get_search_box();
	}

	if (current_search_box) {
		current_search_box->grab_focus();
		current_search_box->select_all();
	}
}

void ProjectSettingsEditor::_focus_current_path_box() {
	Control *tab = tab_container->get_current_tab_control();
	LineEdit *current_path_box = nullptr;
	if (tab == general_editor) {
		current_path_box = property_box;
	} else if (tab == action_map_editor) {
		current_path_box = action_map_editor->get_path_box();
	} else if (tab == shaders_global_shader_uniforms_editor) {
		current_path_box = shaders_global_shader_uniforms_editor->get_name_box();
	} else if (tab == group_settings) {
		current_path_box = group_settings->get_name_box();
	}

	if (current_path_box) {
		current_path_box->grab_focus();
		current_path_box->select_all();
	}
}

void ProjectSettingsEditor::_editor_restart() {
	ProjectSettings::get_singleton()->save();
	EditorNode::get_singleton()->save_all_scenes();
	EditorNode::get_singleton()->restart_editor();
}

void ProjectSettingsEditor::_editor_restart_request() {
	restart_container->show();
}

void ProjectSettingsEditor::_editor_restart_close() {
	restart_container->hide();
}

void ProjectSettingsEditor::_action_added(const String &in_name_arg) {
	String name = "input/" + in_name_arg;

	RETURN_IF_MSG(ProjectSettings::get_singleton()->has_setting(name),
			"An action with this name already exists.");

	Dictionary action;
	action["events"] = Array();
	action["deadzone"] = InputMap::DEFAULT_DEADZONE;

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Add Input Action"));
	undo_redo->add_do_method(ProjectSettings::get_singleton(), "set", name, action);
	undo_redo->add_undo_method(ProjectSettings::get_singleton(), "clear", name);

	undo_redo->add_do_method(this, "_update_action_map_editor");
	undo_redo->add_undo_method(this, "_update_action_map_editor");
	undo_redo->add_do_method(this, "queue_save");
	undo_redo->add_undo_method(this, "queue_save");
	undo_redo->commit_action();
}

void ProjectSettingsEditor::_action_edited(const String &in_name_arg, const Dictionary &in_action_arg) {
	const String property_name = "input/" + in_name_arg;
	Dictionary old_val = GET_PROJECT_SETTING(property_name);

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	if (old_val["deadzone"] != in_action_arg["deadzone"]) {
		// Deadzone Changed
		undo_redo->create_action(TTR("Change Action deadzone"));
		undo_redo->add_do_method(ProjectSettings::get_singleton(), "set", property_name, in_action_arg);
		undo_redo->add_undo_method(ProjectSettings::get_singleton(), "set", property_name, old_val);

	} else {
		// Events changed
		undo_redo->create_action(TTR("Change Input Action Event(s)"));
		undo_redo->add_do_method(ProjectSettings::get_singleton(), "set", property_name, in_action_arg);
		undo_redo->add_undo_method(ProjectSettings::get_singleton(), "set", property_name, old_val);
	}

	undo_redo->add_do_method(this, "_update_action_map_editor");
	undo_redo->add_undo_method(this, "_update_action_map_editor");
	undo_redo->add_do_method(this, "queue_save");
	undo_redo->add_undo_method(this, "queue_save");
	undo_redo->commit_action();
}

void ProjectSettingsEditor::_action_removed(const String &in_name_arg) {
	const String property_name = "input/" + in_name_arg;

	Dictionary old_val = GET_PROJECT_SETTING(property_name);
	int order = ProjectSettings::get_singleton()->get_order(property_name);

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Erase Input Action"));
	undo_redo->add_do_method(ProjectSettings::get_singleton(), "clear", property_name);
	undo_redo->add_undo_method(ProjectSettings::get_singleton(), "set", property_name, old_val);
	undo_redo->add_undo_method(ProjectSettings::get_singleton(), "set_order", property_name, order);

	undo_redo->add_do_method(this, "_update_action_map_editor");
	undo_redo->add_undo_method(this, "_update_action_map_editor");
	undo_redo->add_do_method(this, "queue_save");
	undo_redo->add_undo_method(this, "queue_save");
	undo_redo->commit_action();
}

void ProjectSettingsEditor::_action_renamed(const String &in_old_name, const String &in_new_name) {
	const String old_property_name = "input/" + in_old_name;
	const String new_property_name = "input/" + in_new_name;

	RETURN_IF_MSG(ProjectSettings::get_singleton()->has_setting(new_property_name),
			"An action with this name already exists.");

	int order = ProjectSettings::get_singleton()->get_order(old_property_name);
	Dictionary action = GET_PROJECT_SETTING(old_property_name);

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Rename Input Action"));
	// Do: clear old, set new
	undo_redo->add_do_method(ProjectSettings::get_singleton(), "clear", old_property_name);
	undo_redo->add_do_method(ProjectSettings::get_singleton(), "set", new_property_name, action);
	undo_redo->add_do_method(ProjectSettings::get_singleton(), "set_order", new_property_name, order);
	// Undo: clear new, set old
	undo_redo->add_undo_method(ProjectSettings::get_singleton(), "clear", new_property_name);
	undo_redo->add_undo_method(ProjectSettings::get_singleton(), "set", old_property_name, action);
	undo_redo->add_undo_method(ProjectSettings::get_singleton(), "set_order", old_property_name, order);

	undo_redo->add_do_method(this, "_update_action_map_editor");
	undo_redo->add_undo_method(this, "_update_action_map_editor");
	undo_redo->add_do_method(this, "queue_save");
	undo_redo->add_undo_method(this, "queue_save");
	undo_redo->commit_action();
}

void ProjectSettingsEditor::_action_reordered(const String &in_action_name, const String &in_relative_to, bool in_before) {
	const String action_name = "input/" + in_action_name;
	const String target_name = "input/" + in_relative_to;

	// It is much easier to rebuild the custom "input" properties rather than messing around with the "order" values of them.
	Variant action_value = ps->get(action_name);
	Variant target_value = ps->get(target_name);

	List<PropertyInfo> props;
	HashMap<String, Variant> action_values;
	ProjectSettings::get_singleton()->get_property_list(&props);

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Update Input Action Order"));

	for (const PropertyInfo &prop : props) {
		// Skip builtins and non-inputs
		// Order matters here, checking for "input/" filters out properties that aren't settings and produce errors in is_builtin_setting().
		if (!prop.name.begins_with("input/") || ProjectSettings::get_singleton()->is_builtin_setting(prop.name)) {
			continue;
		}

		action_values.insert(prop.name, ps->get(prop.name));

		undo_redo->add_do_method(ProjectSettings::get_singleton(), "clear", prop.name);
		undo_redo->add_undo_method(ProjectSettings::get_singleton(), "clear", prop.name);
	}

	for (const KeyValue<String, Variant> &E : action_values) {
		String name = E.key;
		const Variant &value = E.value;

		if (name == target_name) {
			if (in_before) {
				// Insert before target
				undo_redo->add_do_method(ProjectSettings::get_singleton(), "set", action_name, action_value);
				undo_redo->add_do_method(ProjectSettings::get_singleton(), "set", target_name, target_value);

				undo_redo->add_undo_method(ProjectSettings::get_singleton(), "set", target_name, target_value);
				undo_redo->add_undo_method(ProjectSettings::get_singleton(), "set", action_name, action_value);
			} else {
				// Insert after target
				undo_redo->add_do_method(ProjectSettings::get_singleton(), "set", target_name, target_value);
				undo_redo->add_do_method(ProjectSettings::get_singleton(), "set", action_name, action_value);

				undo_redo->add_undo_method(ProjectSettings::get_singleton(), "set", action_name, action_value);
				undo_redo->add_undo_method(ProjectSettings::get_singleton(), "set", target_name, target_value);
			}

		} else if (name != action_name) {
			undo_redo->add_do_method(ProjectSettings::get_singleton(), "set", name, value);
			undo_redo->add_undo_method(ProjectSettings::get_singleton(), "set", name, value);
		}
	}

	undo_redo->add_do_method(this, "_update_action_map_editor");
	undo_redo->add_undo_method(this, "_update_action_map_editor");
	undo_redo->add_do_method(this, "queue_save");
	undo_redo->add_undo_method(this, "queue_save");
	undo_redo->commit_action();
}

void ProjectSettingsEditor::_update_action_map_editor() {
	Vector<ActionMapEditor::ActionInfo> actions;

	List<PropertyInfo> props;
	ProjectSettings::get_singleton()->get_property_list(&props);

	const Ref<Texture2D> builtin_icon = get_editor_theme_icon(CACHED_NAME("PinPressed"));
	for (const PropertyInfo &E : props) {
		const String property_name = E.name;

		if (!property_name.begins_with("input/")) {
			continue;
		}

		// Strip the "input/" from the left.
		String display_name = property_name.substr(String("input/").size() - 1);
		Dictionary action = GET_PROJECT_SETTING(property_name);

		if (!action.has("events")) {
			PRINT_EDITOR_WARNING_ONCE(vformat("Attempted to load invalid input action from setting at \"%s\". The `input/` prefix should only be used for input actions, and cannot be changed in the settings editor. Consider changing the category.", property_name));
			continue;
		}

		ActionMapEditor::ActionInfo action_info;
		action_info.action = action;
		action_info.editable = true;
		action_info.name = display_name;

		const bool is_builtin_input = ProjectSettings::get_singleton()->get_input_presets().find(property_name) != nullptr;
		if (is_builtin_input) {
			action_info.editable = false;
			action_info.icon = builtin_icon;
			action_info.has_initial = true;
			action_info.action_initial = ProjectSettings::get_singleton()->property_get_revert(property_name);
		}

		actions.push_back(action_info);
	}

	action_map_editor->update_action_list(actions);
}

void ProjectSettingsEditor::_update_theme() {
	add_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("Add")));
	del_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("Remove")));
	search_box->set_right_icon(get_editor_theme_icon(CACHED_NAME("Search")));
	restart_close_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("Close")));
	restart_container->add_theme_style_override(SCENE_NAME(panel), get_theme_stylebox(SCENE_NAME(panel), CACHED_NAME("Tree")));
	restart_icon->set_texture(get_editor_theme_icon(CACHED_NAME("StatusWarning")));
	restart_label->add_theme_color_override(SCENE_NAME(font_color), get_theme_color(CACHED_NAME("warning_color"), EditorStringName(Editor)));
}

void ProjectSettingsEditor::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_VISIBILITY_CHANGED: {
			if (is_visible()) {
				HashMap<String, PropertyInfo> editor_settings_info;

				List<PropertyInfo> infos;
				EditorSettings::get_singleton()->get_property_list(&infos);

				for (const PropertyInfo &pi : infos) {
					editor_settings_info[pi.name] = pi;
				}
				ProjectSettings::get_singleton()->editor_settings_info = editor_settings_info;
			} else {
				EditorSettings::get_singleton()->set_project_metadata("dialog_bounds", "project_settings", Rect2(get_position(), get_size()));
				if (settings_changed) {
					timer->stop();
					_save();
				}
			}
		} break;

		case NOTIFICATION_ENTER_STAGE: {
			general_settings_inspector->edit(ps);
			_update_action_map_editor();
			_update_theme();
		} break;

		case NOTIFICATION_THEME_CHANGED: {
			_update_theme();
		} break;

		case EditorSettings::NOTIFICATION_EDITOR_SETTINGS_CHANGED: {
			if (EditorSettings::get_singleton()->check_changed_settings_in_group("interface/touchscreen")) {
				general_settings_inspector->set_touch_dragger_enabled(GET_EDITOR_SETTING("interface/touchscreen/enable_touch_optimizations"));
			}
		} break;
	}
}

void ProjectSettingsEditor::register_members() {
	ClassRegistry::bind_method(D_METHOD("queue_save"), &ProjectSettingsEditor::queue_save);

	ClassRegistry::bind_method(D_METHOD("_update_action_map_editor"), &ProjectSettingsEditor::_update_action_map_editor);
}

ProjectSettingsEditor::ProjectSettingsEditor(EditorData *in_data_arg) {
	singleton = this;
	set_title(TTRC("Project Settings (project.orblit)"));
	set_flag(FLAG_MAXIMIZE_DISABLED, false);
	set_clamp_to_embedder(true);

	ps = ProjectSettings::get_singleton();
	data = in_data_arg;

	tab_container = heap_new(TabContainer);
	tab_container->set_use_hidden_tabs_for_min_size(true);
	tab_container->set_theme_type_variation("TabContainerOdd");
	tab_container->connect("tab_changed", member_callable(this, &ProjectSettingsEditor::_tabs_tab_changed));
	add_child(tab_container);

	general_editor = heap_new(VBoxContainer);
	general_editor->set_name(TTRC("General"));
	general_editor->set_alignment(BoxContainer::ALIGNMENT_BEGIN);
	general_editor->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	tab_container->add_child(general_editor);

	HBoxContainer *search_bar = heap_new(HBoxContainer);
	general_editor->add_child(search_bar);

	search_box = heap_new(LineEdit);
	search_box->set_placeholder(TTRC("Filter Settings"));
	search_box->set_accessibility_name(TTRC("Filter Settings"));
	search_box->set_clear_button_enabled(true);
	search_box->set_virtual_keyboard_show_on_focus(false);
	search_box->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	search_bar->add_child(search_box);

	advanced = heap_new(CheckButton);
	advanced->set_text(TTRC("Advanced Settings"));
	search_bar->add_child(advanced);

	custom_properties = heap_new(HBoxContainer);
	general_editor->add_child(custom_properties);

	property_box = heap_new(LineEdit);
	property_box->set_placeholder(TTRC("Select a Setting or Type its Name"));
	property_box->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	property_box->connect(SCENE_NAME(text_changed), member_callable(this, &ProjectSettingsEditor::_property_box_changed));
	custom_properties->add_child(property_box);

	feature_box = heap_new(OptionButton);
	feature_box->set_custom_minimum_size(Size2(120, 0) * EDSCALE);
	feature_box->set_accessibility_name(TTRC("Feature"));
	feature_box->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	feature_box->connect(SCENE_NAME(item_selected), member_callable(this, &ProjectSettingsEditor::_feature_selected));
	custom_properties->add_child(feature_box);

	type_box = heap_new(EditorVariantTypeOptionButton);
	type_box->populate({ Variant::NIL, Variant::OBJECT });
	type_box->set_custom_minimum_size(Size2(120, 0) * EDSCALE);
	type_box->set_accessibility_name(TTRC("Type"));
	custom_properties->add_child(type_box);

	add_button = heap_new(Button);
	add_button->set_text(TTRC("Add"));
	add_button->set_disabled(true);
	add_button->connect(SCENE_NAME(pressed), member_callable(this, &ProjectSettingsEditor::_add_setting));
	custom_properties->add_child(add_button);

	del_button = heap_new(Button);
	del_button->set_text(TTRC("Delete"));
	del_button->set_disabled(true);
	del_button->connect(SCENE_NAME(pressed), member_callable(this, &ProjectSettingsEditor::_delete_setting));
	custom_properties->add_child(del_button);

	general_settings_inspector = heap_new(SectionedInspector);
	general_settings_inspector->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	general_settings_inspector->register_search_box(search_box);
	general_settings_inspector->register_advanced_toggle(advanced);
	general_settings_inspector->connect("category_changed", member_callable(this, &ProjectSettingsEditor::_on_category_changed));
	general_settings_inspector->get_inspector()->set_use_filter(true);
	general_settings_inspector->get_inspector()->set_mark_unsaved(false);
	general_settings_inspector->get_inspector()->remap_doc_property_class(ProjectSettings::EDITOR_SETTING_OVERRIDE_PREFIX, "EditorSettings");
	general_settings_inspector->get_inspector()->connect("property_selected", member_callable(this, &ProjectSettingsEditor::_setting_selected));
	general_settings_inspector->get_inspector()->connect("property_edited", member_callable(this, &ProjectSettingsEditor::_setting_edited));
	general_settings_inspector->get_inspector()->connect("property_deleted", member_callable(this, &ProjectSettingsEditor::_on_editor_override_deleted));
	general_settings_inspector->get_inspector()->connect("restart_requested", member_callable(this, &ProjectSettingsEditor::_editor_restart_request));
	general_editor->add_child(general_settings_inspector);

	if (GET_EDITOR_SETTING("interface/touchscreen/enable_touch_optimizations")) {
		general_settings_inspector->set_touch_dragger_enabled(true);
	}

	restart_container = heap_new(PanelContainer);
	general_editor->add_child(restart_container);

	HBoxContainer *restart_hb = heap_new(HBoxContainer);
	restart_container->hide();
	restart_container->add_child(restart_hb);

	restart_icon = heap_new(TextureRect);
	restart_icon->set_v_size_flags(Control::SIZE_SHRINK_CENTER);
	restart_hb->add_child(restart_icon);

	restart_label = heap_new(Label);
	restart_label->set_focus_mode(Control::FOCUS_ACCESSIBILITY);
	restart_label->set_text(TTRC("Changed settings will be applied to the editor after restarting."));
	restart_hb->add_child(restart_label);
	restart_hb->add_spacer();

	Button *restart_button = heap_new(Button);
	restart_button->connect(SCENE_NAME(pressed), member_callable(this, &ProjectSettingsEditor::_editor_restart));
	restart_hb->add_child(restart_button);
	restart_button->set_text(TTRC("Save & Restart"));

	restart_close_button = heap_new(Button);
	restart_close_button->set_flat(true);
	restart_close_button->connect(SCENE_NAME(pressed), member_callable(this, &ProjectSettingsEditor::_editor_restart_close));
	restart_close_button->set_accessibility_name(TTRC("Close"));
	restart_hb->add_child(restart_close_button);

	action_map_editor = heap_new(ActionMapEditor);
	action_map_editor->set_name(TTRC("Input Map"));
	action_map_editor->connect("action_added", member_callable(this, &ProjectSettingsEditor::_action_added));
	action_map_editor->connect("action_edited", member_callable(this, &ProjectSettingsEditor::_action_edited));
	action_map_editor->connect("action_removed", member_callable(this, &ProjectSettingsEditor::_action_removed));
	action_map_editor->connect("action_renamed", member_callable(this, &ProjectSettingsEditor::_action_renamed));
	action_map_editor->connect("action_reordered", member_callable(this, &ProjectSettingsEditor::_action_reordered));
	tab_container->add_child(action_map_editor);

	localization_editor = heap_new(LocalizationEditor);
	localization_editor->set_name(TTRC("Localization"));
	localization_editor->connect("localization_changed", member_callable(this, &ProjectSettingsEditor::queue_save));
	tab_container->add_child(localization_editor);

	TabContainer *globals_container = heap_new(TabContainer);
	globals_container->set_theme_type_variation("TabContainerInner");
	globals_container->set_name(TTRC("Globals"));
	tab_container->add_child(globals_container);

	autoload_settings = heap_new(EditorAutoloadSettings);
	autoload_settings->set_name(TTRC("Autoload"));
	autoload_settings->connect("autoload_changed", member_callable(this, &ProjectSettingsEditor::queue_save));
	globals_container->add_child(autoload_settings);

	shaders_global_shader_uniforms_editor = heap_new(ShaderGlobalsEditor);
	shaders_global_shader_uniforms_editor->set_name(TTRC("Shader Globals"));
	shaders_global_shader_uniforms_editor->connect("globals_changed", member_callable(this, &ProjectSettingsEditor::queue_save));
	globals_container->add_child(shaders_global_shader_uniforms_editor);

	group_settings = heap_new(GroupSettingsEditor);
	group_settings->set_name(TTRC("Groups"));
	group_settings->connect("group_changed", member_callable(this, &ProjectSettingsEditor::queue_save));
	globals_container->add_child(group_settings);

	addons_container = heap_new(TabContainer);
	addons_container->set_theme_type_variation("TabContainerInner");
	addons_container->set_name(TTRC("Addons"));
	tab_container->add_child(addons_container);

	plugin_settings = heap_new(EditorPluginSettings);
	plugin_settings->set_name(TTRC("Plugins"));
	addons_container->add_child(plugin_settings);

	native_extension_settings = heap_new(ProjectSettingsNativeExtension);
	native_extension_settings->set_name(TTRC("NativeExtension"));
	addons_container->add_child(native_extension_settings);

	timer = heap_new(Timer);
	timer->set_wait_time(1.5);
	timer->connect("timeout", member_callable(this, &ProjectSettingsEditor::_save));
	timer->set_one_shot(true);
	add_child(timer);

	set_ok_button_text(TTRC("Close"));
	get_ok_button()->set_theme_type_variation("DialogCloseButton");
	set_hide_on_ok(true);

	bool use_advanced = DEFINE_EDITOR_SETTING("_project_settings_advanced_mode", false);
	if (use_advanced) {
		advanced->set_pressed(true);
	}
	advanced->connect(SCENE_NAME(toggled), member_callable(this, &ProjectSettingsEditor::_advanced_toggled));

	_update_advanced(use_advanced);

	import_defaults_editor = heap_new(ImportDefaultsEditor);
	import_defaults_editor->set_name(TTRC("Import Defaults"));
	tab_container->add_child(import_defaults_editor);

	MovieWriter::set_extensions_hint(); // ensure extensions are properly displayed.
}
