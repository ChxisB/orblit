/**************************************************************************/
/*  editor_settings.cpp                                                   */

#include "editor_settings.h"

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/containers/rb_set.h"
#include "core/input/input_map.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/ip.h"
#include "core/io/resource_loader.h"
#include "core/io/resource_saver.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "core/os/os.h"
#include "core/version.h"
#include "editor/file_system/editor_paths.h"
#include "editor/settings/editor_settings_rules.h"
#include "scene/stage/entity.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "systems/display/display_system.h"

Ref<EditorSettings> EditorSettings::singleton = nullptr;

namespace {

// One setting as the inspector lists it. The settings are listed in the order they were added.
struct ListedSetting {
	String name;
	int order = 0;
	Variant::Type type = Variant::Type::NIL;
	bool save = false; // Written to the file.
	bool basic = false; // Shown on the simple settings page.
	bool restart_if_changed = false; // Changing it asks for a restart.

	bool operator<(const ListedSetting &in_other) const { return order < in_other.order; }
};

uint32_t get_listed_usage(const ListedSetting &in_setting, bool in_optimize_save) {
	uint32_t usage = (in_setting.save || !in_optimize_save) ? PROPERTY_USAGE_STORAGE : PROPERTY_USAGE_NONE;
	// Names that the editor hides must always be saved, or they would be lost.
	const bool hidden = in_setting.name.begins_with("_") || in_setting.name.begins_with("projects/");
	return usage | (hidden ? PROPERTY_USAGE_STORAGE : PROPERTY_USAGE_EDITOR);
}

bool takes_setting_name(const String &in_function) {
	static const char *const FUNCTIONS[] = {
		"has_setting",
		"set_setting",
		"get_setting",
		"erase",
		"set_initial_value",
		"set_as_basic",
		"mark_setting_changed",
	};
	for (const char *name : FUNCTIONS) {
		if (in_function == name) {
			return true;
		}
	}
	return false;
}

} //namespace

// Values and property list

bool EditorSettings::_set(const StringName &in_name_arg, const Variant &in_value) {
	_THREAD_SAFE_METHOD_

	const bool changed = _set_only(in_name_arg, in_value);
	if (!changed || !initialized) {
		return true;
	}

	changed_settings.insert(in_name_arg);
	if (in_name_arg == CACHED_NAME("text_editor/external/exec_path")) {
		// Pick the flags that fit the editor the user just chose.
		const StringName flags_name = "text_editor/external/exec_flags";
		const String flags = EditorSettingsRules::guess_external_editor_flags(in_value);
		if (!flags.is_empty() && _set_only(flags_name, flags)) {
			changed_settings.insert(flags_name);
		}
	}
	emit_signal(CACHED_NAME("settings_changed"));
	return true;
}

bool EditorSettings::_set_only(const StringName &in_name_arg, const Variant &in_value) {
	_THREAD_SAFE_METHOD_

	if (in_name_arg == "shortcuts") {
		_set_shortcut_definitions(in_value);
		return false;
	}
	if (in_name_arg == "builtin_action_overrides") {
		_set_action_overrides(in_value);
		return false;
	}

	// Setting nil removes the entry.
	if (in_value.get_type() == Variant::NIL) {
		return props.erase(in_name_arg);
	}

	bool changed = false;
	VariantContainer *entry = props.getptr(in_name_arg);
	if (!entry) {
		entry = &(props[in_name_arg] = VariantContainer(in_value, last_order++));
		changed = true;
	} else if (in_value != entry->variant) {
		entry->variant = in_value;
		changed = true;
	}

	if (save_changed_setting && !entry->save) {
		entry->save = true;
		changed = true;
	}
	return changed;
}

bool EditorSettings::_get(const StringName &in_name_arg, Variant &out_ret) const {
	_THREAD_SAFE_METHOD_

	if (in_name_arg == "shortcuts") {
		out_ret = _get_shortcut_definitions();
		return true;
	}
	if (in_name_arg == "builtin_action_overrides") {
		out_ret = _get_action_overrides();
		return true;
	}

	const VariantContainer *entry = props.getptr(in_name_arg);
	if (!entry) {
		return false;
	}
	out_ret = entry->variant;
	return true;
}

void EditorSettings::_initial_set(const StringName &in_name_arg, const Variant &in_value, bool in_basic) {
	set(in_name_arg, in_value);
	VariantContainer &entry = props[in_name_arg];
	entry.initial = in_value;
	entry.has_default_value = true;
	entry.basic = in_basic;
}

void EditorSettings::_get_property_list(List<PropertyInfo> *in_list_arg) const {
	_THREAD_SAFE_METHOD_

	RBSet<ListedSetting> listed;
	for (const KeyValue<String, VariantContainer> &entry : props) {
		const VariantContainer &container = entry.value;
		if (container.hide_from_editor) {
			continue;
		}

		ListedSetting setting;
		setting.name = entry.key;
		setting.order = container.order;
		setting.type = container.variant.get_type();
		setting.basic = container.basic;
		// A value that still equals its default is not written to the file.
		const bool is_default = container.initial.get_type() != Variant::NIL && container.initial == container.variant;
		setting.save = container.save && !is_default;
		setting.restart_if_changed = container.restart_if_changed;
		listed.insert(setting);
	}

	for (const ListedSetting &setting : listed) {
		const PropertyInfo *hint = hints.getptr(setting.name);
		PropertyInfo info(setting.type, setting.name);
		info.usage = get_listed_usage(setting, optimize_save);
		if (hint) {
			info = *hint;
		}
		if (setting.basic) {
			info.usage |= PROPERTY_USAGE_EDITOR_BASIC_SETTING;
		}
		if (setting.restart_if_changed) {
			info.usage |= PROPERTY_USAGE_RESTART_IF_CHANGED;
		}
		in_list_arg->push_back(info);
	}

	// These two hold the shortcut data. They are saved, and the settings dialog never shows them.
	const uint32_t internal_usage = PROPERTY_USAGE_NO_EDITOR | PROPERTY_USAGE_INTERNAL;
	in_list_arg->push_back(PropertyInfo(Variant::ARRAY, "shortcuts", PROPERTY_HINT_NONE, "", internal_usage));
	in_list_arg->push_back(PropertyInfo(Variant::ARRAY, "builtin_action_overrides", PROPERTY_HINT_NONE, "", internal_usage));
}

void EditorSettings::_add_property_info_bind(const Dictionary &in_info) {
	RETURN_IF_MSG(!in_info.has("name"), "Property info is missing \"name\" field.");
	RETURN_IF_MSG(!in_info.has("type"), "Property info is missing \"type\" field.");

	if (in_info.has("usage")) {
		PRINT_WARNING("\"usage\" is not supported in add_property_info().");
	}

	PropertyInfo pinfo;
	pinfo.name = in_info["name"];
	RETURN_IF(!props.has(pinfo.name));
	pinfo.type = Variant::Type(in_info["type"].operator int());
	RETURN_IF_BAD_INDEX(pinfo.type, Variant::VARIANT_MAX);

	if (in_info.has("hint")) {
		pinfo.hint = PropertyHint(in_info["hint"].operator int());
	}
	if (in_info.has("hint_string")) {
		pinfo.hint_string = in_info["hint_string"];
	}

	add_property_hint(pinfo);
}

bool EditorSettings::_property_can_revert(const StringName &in_name_arg) const {
	const VariantContainer *entry = props.getptr(in_name_arg);
	return entry && entry->has_default_value;
}

bool EditorSettings::_property_get_revert(const StringName &in_name_arg, Variant &out_property) const {
	const VariantContainer *entry = props.getptr(in_name_arg);
	if (!entry || !entry->has_default_value) {
		return false;
	}
	out_property = entry->initial;
	return true;
}

// Setting access

void EditorSettings::_set_initialized() {
	initialized = true;
}

bool EditorSettings::has_default_value(const String &in_setting) const {
	_THREAD_SAFE_METHOD_

	const VariantContainer *entry = props.getptr(in_setting);
	return entry && entry->has_default_value;
}

void EditorSettings::set_setting(const String &in_setting, const Variant &in_value) {
	_THREAD_SAFE_METHOD_
	set(in_setting, in_value);
}

Variant EditorSettings::get_setting(const String &in_setting) const {
	_THREAD_SAFE_METHOD_
	// A project can pin an editor setting. The pinned value wins over the saved one.
	ProjectSettings *project = ProjectSettings::get_singleton();
	return project->has_editor_setting_override(in_setting) ? project->get_editor_setting_override(in_setting) : get(in_setting);
}

bool EditorSettings::has_setting(const String &in_setting) const {
	_THREAD_SAFE_METHOD_

	return props.has(in_setting);
}

void EditorSettings::erase(const String &in_setting) {
	_THREAD_SAFE_METHOD_

	props.erase(in_setting);
}

void EditorSettings::raise_order(const String &in_setting) {
	_THREAD_SAFE_METHOD_

	RETURN_IF(!props.has(in_setting));
	props[in_setting].order = ++last_order;
}

void EditorSettings::set_restart_if_changed(const StringName &in_setting, bool in_restart) {
	_THREAD_SAFE_METHOD_

	VariantContainer *entry = props.getptr(in_setting);
	if (entry) {
		entry->restart_if_changed = in_restart;
	}
}

void EditorSettings::set_basic(const StringName &in_setting, bool in_basic) {
	_THREAD_SAFE_METHOD_

	VariantContainer *entry = props.getptr(in_setting);
	if (entry) {
		entry->basic = in_basic;
	}
}

void EditorSettings::set_initial_value(const StringName &in_setting, const Variant &in_value, bool in_update_current) {
	_THREAD_SAFE_METHOD_

	VariantContainer *entry = props.getptr(in_setting);
	if (!entry) {
		return;
	}
	entry->initial = in_value;
	entry->has_default_value = true;
	if (in_update_current) {
		set(in_setting, in_value);
	}
}

void EditorSettings::add_property_hint(const PropertyInfo &in_hint) {
	_THREAD_SAFE_METHOD_

	hints[in_hint.name] = in_hint;
}

void EditorSettings::set_optimize_save(bool in_optimize) {
	optimize_save = in_optimize;
}

PackedStringArray EditorSettings::get_changed_settings() const {
	PackedStringArray names;
	for (const String &setting : changed_settings) {
		names.push_back(setting);
	}
	return names;
}

bool EditorSettings::check_changed_settings_in_group(const String &in_setting_prefix) const {
	for (const String &setting : changed_settings) {
		if (setting.begins_with(in_setting_prefix)) {
			return true;
		}
	}
	return false;
}

void EditorSettings::mark_setting_changed(const String &in_setting) {
	changed_settings.insert(in_setting);
}

Variant _EDITOR_DEF(const String &in_setting, const Variant &in_default, bool in_restart_if_changed, bool in_basic) {
	RETURN_VALUE_IF_NULL_MSG(EditorSettings::get_singleton(), in_default, "EditorSettings not instantiated yet.");

	EditorSettings *settings = EditorSettings::get_singleton();

	Variant value = in_default;
	if (settings->has_setting(in_setting)) {
		value = GET_EDITOR_SETTING(in_setting);
	} else {
		settings->set_manually(in_setting, in_default);
	}
	settings->set_restart_if_changed(in_setting, in_restart_if_changed);
	settings->set_basic(in_setting, in_basic);

	if (!settings->has_default_value(in_setting)) {
		settings->set_initial_value(in_setting, in_default);
	}
	return value;
}

Variant _EDITOR_GET(const String &in_setting) {
	RETURN_VALUE_IF_NULL_MSG(EditorSettings::get_singleton(), Variant(), vformat(R"(EditorSettings not instantiated yet when getting setting "%s".)", in_setting));
	RETURN_VALUE_IF_MSG(!EditorSettings::get_singleton()->has_setting(in_setting), Variant(), vformat(R"(Editor setting "%s" does not exist.)", in_setting));
	return EditorSettings::get_singleton()->get_setting(in_setting);
}

// Settings file

// Null until create() has run.
EditorSettings *EditorSettings::get_singleton() {
	return singleton.ptr();
}

String EditorSettings::get_existing_settings_path() {
	const String config_dir = EditorPaths::get_singleton()->get_config_dir();
	// Older minor versions are searched too, so an upgrade keeps the settings.
	const auto exists = [&config_dir](const String &in_name) { return FileAccess::exists(config_dir.path_join(in_name)); };
	return config_dir.path_join(EditorSettingsRules::find_settings_file_name(ORBLIT_VERSION_MAJOR, ORBLIT_VERSION_MINOR, exists));
}

String EditorSettings::get_newest_settings_path() {
	const String name = EditorSettingsRules::get_settings_file_name(ORBLIT_VERSION_MAJOR, ORBLIT_VERSION_MINOR);
	return EditorPaths::get_singleton()->get_config_dir().path_join(name);
}

void EditorSettings::create() {
	// The rest of the engine assumes a settings object, so create() leaves one behind.
	// The only early return is the missing config folder, and it reports an error.
	if (singleton.ptr()) {
		PRINT_ERROR("Can't recreate EditorSettings as it already exists.");
		return;
	}

	String config_file_path;
	Ref<ConfigFile> extra_config = heap_new(ConfigFile);
	EditorPaths *paths = EditorPaths::get_singleton();

	if (!paths) {
		PRINT_ERROR("Bug (please report): EditorPaths haven't been initialized, EditorSettings cannot be created properly.");
	} else if (paths->is_self_contained() && extra_config->load(paths->get_self_contained_file()) != OK) {
		PRINT_ERROR("Can't load extra config from path: " + paths->get_self_contained_file());
	}

	if (paths && paths->are_paths_valid()) {
		RETURN_IF(!DirAccess::dir_exists_absolute(EditorPaths::get_singleton()->get_config_dir()));

		config_file_path = get_existing_settings_path();
		if (FileAccess::exists(config_file_path)) {
			singleton = ResourceLoader::load(config_file_path, "EditorSettings");
			if (singleton.is_valid()) {
				_finish_loading();
				return;
			}
			PRINT_ERROR("Could not load editor settings from path: " + config_file_path);
		}
		config_file_path = get_newest_settings_path();
	}

	_create_with_defaults(config_file_path, extra_config);
}

void EditorSettings::_finish_loading() {
	// The file may come from an older version. Saving must go to the newest name.
	singleton->set_path(get_newest_settings_path());
	singleton->save_changed_setting = true;

	print_verbose("EditorSettings: Load OK!");

	singleton->init_shortcuts();
	// The saved remote host may no longer be an address of this machine.
	singleton->setup_network();
	// The favorite and recent folders are kept in their own files.
	singleton->load_favorites_and_recent_dirs();
	singleton->update_text_editor_themes_list();
}

void EditorSettings::_create_with_defaults(const String &in_config_path, const Ref<ConfigFile> &in_extra_config) {
	// Projects listed in the self-contained config are relative to the executable.
	if (in_extra_config->has_section("init_projects")) {
		const String exe_dir = OS::get_singleton()->get_executable_path().get_base_dir();
		Vector<String> list = in_extra_config->get_value("init_projects", "list");
		for (int i = 0; i < list.size(); i++) {
			list.write[i] = exe_dir.path_join(list[i]);
		}
		in_extra_config->set_value("init_projects", "list", list);
	}

	singleton.instantiate();
	singleton->set_path(in_config_path, true);
	singleton->save_changed_setting = true;
	singleton->_load_defaults(in_extra_config);
	singleton->init_shortcuts();
	singleton->setup_network();
	singleton->update_text_editor_themes_list();
}

void EditorSettings::save() {
	if (!singleton.ptr()) {
		return;
	}
	// Writing only after a change keeps several open editors from overwriting each other.
	// A missing file for this version is also a reason to write.
	const bool nothing_to_write = singleton->changed_settings.is_empty() && FileAccess::exists(singleton->get_path());
	if (nothing_to_write) {
		return;
	}

	if (ResourceSaver::save(singleton) != OK) {
		PRINT_ERROR("Error saving editor settings to " + singleton->get_path());
		return;
	}
	singleton->changed_settings.clear();
	print_verbose("EditorSettings: Save OK!");
}

// Writes pending changes and drops the singleton.
void EditorSettings::destroy() {
	if (!singleton.ptr()) {
		return;
	}
	save();
	singleton = Ref<EditorSettings>();
}

// Environment

void EditorSettings::setup_network() {
	List<IPAddress> local_addresses;
	IP::get_singleton()->get_local_addresses(&local_addresses);
	const String current = has_setting("network/debug/remote_host") ? get("network/debug/remote_host") : "";

	// Offer the usable addresses, and replace a host that is no longer one of them.
	const EditorSettingsRules::RemoteHostChoice choice = EditorSettingsRules::pick_remote_host(local_addresses, current);
	add_property_hint(PropertyInfo(Variant::STRING, "network/debug/remote_host", PROPERTY_HINT_ENUM, choice.hints));
	set("network/debug/remote_host", choice.selected);
}

float EditorSettings::get_auto_display_scale() {
#ifdef LINUXBSD_ENABLED
	if (DisplaySystem::get_singleton()->get_name() == "Wayland") {
		float main_window_scale = DisplaySystem::get_singleton()->screen_get_scale(DisplaySystemEnums::SCREEN_OF_MAIN_WINDOW);

		if (DisplaySystem::get_singleton()->get_screen_count() == 1 || Math::fract(main_window_scale) != 0) {
			// If we have a single screen or the screen of the window is fractional, all
			// bets are off. At this point, let's just return the current's window scale,
			// which is special-cased to the scale of `DisplaySystemEnums::SCREEN_OF_MAIN_WINDOW`.
			return main_window_scale;
		}

		// If the above branch didn't fire, fractional scaling isn't going to work
		// properly anyways (we're need the ability to change the UI scale at runtime).
		// At this point it's more convenient to "supersample" like we do with other
		// platforms, hoping that the user is only using integer-scaled screens.
		return DisplaySystem::get_singleton()->screen_get_max_scale();
	}
#endif

	return DisplaySystem::get_singleton()->screen_get_max_scale();
}

void EditorSettings::notify_changes() {
	_THREAD_SAFE_METHOD_

	Stage *stage = Object::cast_to<Stage>(OS::get_singleton()->get_main_loop());
	if (!stage) {
		return;
	}
	Entity *root = stage->get_root()->get_child(0);
	if (root) {
		root->propagate_notification(NOTIFICATION_EDITOR_SETTINGS_CHANGED);
	}
}

void EditorSettings::get_argument_options(const StringName &in_function, int in_idx_arg, List<String> *out_options) const {
	const String function = in_function;
	if (in_idx_arg == 0) {
		if (takes_setting_name(function)) {
			for (const KeyValue<String, VariantContainer> &entry : props) {
				if (!entry.value.hide_from_editor) {
					out_options->push_back(entry.key.quote());
				}
			}
		} else if (function == "get_project_metadata" && project_metadata.is_valid()) {
			for (const String &section : project_metadata->get_sections()) {
				out_options->push_back(section.quote());
			}
		} else if (function == "set_builtin_action_override") {
			for (const Variant &action : InputMap::get_singleton()->get_actions()) {
				out_options->push_back(String(action).quote());
			}
		}
	}
	Object::get_argument_options(in_function, in_idx_arg, out_options);
}

void EditorSettings::register_members() {
	ClassRegistry::bind_method(D_METHOD("has_setting", "name"), &EditorSettings::has_setting);
	ClassRegistry::bind_method(D_METHOD("set_setting", "name", "value"), &EditorSettings::set_setting);
	ClassRegistry::bind_method(D_METHOD("get_setting", "name"), &EditorSettings::get_setting);
	ClassRegistry::bind_method(D_METHOD("erase", "property"), &EditorSettings::erase);
	ClassRegistry::bind_method(D_METHOD("set_initial_value", "name", "value", "update_current"), &EditorSettings::set_initial_value);
	ClassRegistry::bind_method(D_METHOD("add_property_info", "info"), &EditorSettings::_add_property_info_bind);

	ClassRegistry::bind_method(D_METHOD("set_project_metadata", "section", "key", "data"), &EditorSettings::set_project_metadata);
	ClassRegistry::bind_method(D_METHOD("get_project_metadata", "section", "key", "default"), &EditorSettings::get_project_metadata, DEFVAL(Variant()));

	ClassRegistry::bind_method(D_METHOD("set_favorites", "dirs"), &EditorSettings::set_favorites_bind);
	ClassRegistry::bind_method(D_METHOD("get_favorites"), &EditorSettings::get_favorites);
	ClassRegistry::bind_method(D_METHOD("set_recent_dirs", "dirs"), &EditorSettings::set_recent_dirs_bind);
	ClassRegistry::bind_method(D_METHOD("get_recent_dirs"), &EditorSettings::get_recent_dirs);

	ClassRegistry::bind_method(D_METHOD("set_builtin_action_override", "name", "actions_list"), &EditorSettings::set_builtin_action_override);

	ClassRegistry::bind_method(D_METHOD("add_shortcut", "path", "shortcut"), &EditorSettings::add_shortcut);
	ClassRegistry::bind_method(D_METHOD("remove_shortcut", "path"), &EditorSettings::remove_shortcut);
	ClassRegistry::bind_method(D_METHOD("is_shortcut", "path", "event"), &EditorSettings::is_shortcut);
	ClassRegistry::bind_method(D_METHOD("has_shortcut", "path"), &EditorSettings::has_shortcut);
	ClassRegistry::bind_method(D_METHOD("get_shortcut", "path"), &EditorSettings::get_shortcut);
	ClassRegistry::bind_method(D_METHOD("get_shortcut_list"), &EditorSettings::_get_shortcut_list);

	ClassRegistry::bind_method(D_METHOD("check_changed_settings_in_group", "setting_prefix"), &EditorSettings::check_changed_settings_in_group);
	ClassRegistry::bind_method(D_METHOD("get_changed_settings"), &EditorSettings::get_changed_settings);
	ClassRegistry::bind_method(D_METHOD("mark_setting_changed", "setting"), &EditorSettings::mark_setting_changed);

	ADD_SIGNAL(MethodInfo("settings_changed"));
	ADD_SIGNAL(MethodInfo("_favorites_changed"));

	// Sent to the stage root after the settings changed. See notify_changes().
	BIND_CONSTANT(NOTIFICATION_EDITOR_SETTINGS_CHANGED);
}

// The defaults are loaded at once. Changes count as user edits only after the deferred call below.
EditorSettings::EditorSettings() {
	last_order = 0;

	_load_defaults();
	member_callable(this, &EditorSettings::_set_initialized).call_deferred();
}
