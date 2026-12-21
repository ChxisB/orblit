/**************************************************************************/
/*  editor_node_addons.cpp                                                */

#include "core/config/project_settings.h"
#include "core/io/config_file.h"
#include "core/io/dir_access.h"
#include "core/io/resource_loader.h"
#include "core/native_extension/native_extension.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "editor/editor_node.h"
#include "editor/file_system/editor_file_system.h"
#include "editor/plugins/editor_plugin.h"
#include "editor/plugins/editor_plugin_list.h"
#include "editor/settings/project_settings_editor.h"

void EditorNode::init_plugins() {
	_initializing_plugins = true;
	if (ProjectSettings::get_singleton()->has_setting("editor_plugins/enabled")) {
		const Vector<String> enabled = GET_PROJECT_SETTING("editor_plugins/enabled");
		for (const String &addon : enabled) {
			set_addon_plugin_enabled(addon, true);
		}
	}
	_initializing_plugins = false;

	if (!pending_addons.is_empty()) {
		EditorFileSystem::get_singleton()->connect("script_classes_updated", member_callable(this, &EditorNode::_enable_pending_addons), CONNECT_ONE_SHOT);
	}
}

void EditorNode::_on_plugin_ready(Object *in_script, const String &in_activate_name) {
	const Ref<Script> script = Object::cast_to<Script>(in_script);
	if (script.is_null()) {
		return;
	}

	project_settings_editor->update_plugins();
	project_settings_editor->hide();
	push_item(script.ptr());
	if (!in_activate_name.is_empty()) {
		set_addon_plugin_enabled(in_activate_name, true);
	}
}

void EditorNode::_remove_plugin_from_enabled(const String &in_name_arg) {
	ProjectSettings *project = ProjectSettings::get_singleton();
	PackedStringArray enabled = project->get("editor_plugins/enabled");
	const int index = enabled.find(in_name_arg);
	if (index >= 0) {
		enabled.remove_at(index);
	}
	project->set("editor_plugins/enabled", enabled);
}

void EditorNode::_plugin_over_edit(EditorPlugin *in_plugin, Object *in_object, bool in_set_current) {
	if (!in_object) {
		editor_plugins_over->remove_plugin(in_plugin);
		in_plugin->edit(nullptr);
		in_plugin->make_visible(false);
		return;
	}
	editor_plugins_over->add_plugin(in_plugin);
	in_plugin->edit(in_object);
	in_plugin->make_visible(true);
	if (in_set_current) {
		in_plugin->set_current();
	}
}

void EditorNode::_plugin_over_self_own(EditorPlugin *in_plugin) {
	active_plugins[in_plugin->get_instance_id()].insert(in_plugin);
}

void EditorNode::add_editor_plugin(EditorPlugin *in_editor_arg, bool in_config_changed) {
	singleton->editor_data.add_editor_plugin(in_editor_arg);
	singleton->add_child(in_editor_arg);
	if (in_config_changed) {
		in_editor_arg->enable_plugin();
	}
}

void EditorNode::remove_editor_plugin(EditorPlugin *in_editor_arg, bool in_config_changed) {
	in_editor_arg->make_visible(false);
	in_editor_arg->clear();
	if (in_config_changed) {
		in_editor_arg->disable_plugin();
	}
	singleton->editor_plugins_over->remove_plugin(in_editor_arg);
	singleton->editor_plugins_force_over->remove_plugin(in_editor_arg);
	singleton->editor_plugins_force_input_forwarding->remove_plugin(in_editor_arg);
	singleton->remove_child(in_editor_arg);
	singleton->editor_data.remove_editor_plugin(in_editor_arg);

	for (KeyValue<ObjectID, HashSet<EditorPlugin *>> &owner : singleton->active_plugins) {
		owner.value.erase(in_editor_arg);
	}
}

void EditorNode::add_extension_editor_plugin(const StringName &in_class_name) {
	RETURN_IF_MSG(!ClassRegistry::class_exists(in_class_name), vformat("No such editor plugin registered: %s", in_class_name));
	RETURN_IF_MSG(!ClassRegistry::is_parent_class(in_class_name, CACHED_NAME("EditorPlugin")), vformat("Class is not an editor plugin: %s", in_class_name));
	RETURN_IF_MSG(singleton->editor_data.has_extension_editor_plugin(in_class_name), vformat("Editor plugin already added for class: %s", in_class_name));

	EditorPlugin *plugin = Object::cast_to<EditorPlugin>(ClassRegistry::_instantiate_allow_unexposed(in_class_name));
	singleton->editor_data.add_extension_editor_plugin(in_class_name, plugin);
	add_editor_plugin(plugin);
}

void EditorNode::remove_extension_editor_plugin(const StringName &in_class_name) {
	// A closing editor cleans its plugins up itself.
	if (!singleton || singleton->exiting) {
		return;
	}
	RETURN_IF_MSG(!singleton->editor_data.has_extension_editor_plugin(in_class_name), vformat("No editor plugin added for class: %s", in_class_name));

	EditorPlugin *plugin = singleton->editor_data.get_extension_editor_plugin(in_class_name);
	remove_editor_plugin(plugin);
	heap_delete(plugin);
	singleton->editor_data.remove_extension_editor_plugin(in_class_name);
}

void EditorNode::unload_editor_addons() {
	for (const KeyValue<String, EditorPlugin *> &addon : addon_name_to_plugin) {
		print_verbose(vformat("Unloading addon: %s", addon.key));
		remove_editor_plugin(addon.value, false);
		heap_delete(addon.value);
	}
	addon_name_to_plugin.clear();
}

void EditorNode::_update_addon_config() {
	if (_initializing_plugins) {
		return;
	}

	Vector<String> enabled_addons;
	for (const KeyValue<String, EditorPlugin *> &addon : addon_name_to_plugin) {
		enabled_addons.push_back(addon.key);
	}
	// An empty list removes the setting, so the project file stays free of it.
	enabled_addons.sort();
	ProjectSettings::get_singleton()->set("editor_plugins/enabled", enabled_addons.is_empty() ? Variant() : Variant(enabled_addons));
	project_settings_editor->queue_save();
}

bool EditorNode::is_addon_plugin_enabled(const String &in_addon) const {
	return addon_name_to_plugin.has(in_addon.begins_with("res://") ? in_addon : "res://addons/" + in_addon + "/plugin.cfg");
}

// Loads the init script of an addon and creates its plugin. Shows a warning and gives null when that fails. An
// empty script path is a plugin without an init script.
EditorPlugin *EditorNode::_create_addon_plugin(const String &in_addon, const String &in_addon_path, const String &in_script_name) {
	if (in_script_name.is_empty()) {
		return heap_new(EditorPlugin);
	}

	const String script_path = in_addon_path.get_base_dir().path_join(in_script_name);
	// The cache is skipped after startup, so an addon script that autoloads already run is not reloaded.
	const ResourceFormatLoader::CacheMode cache_mode = EditorFileSystem::get_singleton()->doing_first_scan() ? ResourceFormatLoader::CACHE_MODE_REUSE : ResourceFormatLoader::CACHE_MODE_IGNORE;
	const Ref<Script> script = ResourceLoader::load(script_path, "Script", cache_mode);
	if (script.is_null()) {
		show_warning(vformat(TTR("Unable to load addon script from path: '%s'."), script_path));
		return nullptr;
	}

	const StringName base_type = script->get_instance_base_type();
	if (base_type == StringName()) {
		// A script with errors has no base type. During startup a file scan may fix that, so the addon waits.
		if (_initializing_plugins) {
			pending_addons.push_back(in_addon);
			return nullptr;
		}
		show_warning(vformat(TTR("Unable to load addon script from path: '%s'. This might be due to a code error in that script.\nDisabling the addon at '%s' to prevent further errors."), script_path, in_addon_path));
		_remove_plugin_from_enabled(in_addon_path);
		return nullptr;
	}
	if (!ClassRegistry::is_parent_class(base_type, "EditorPlugin")) {
		show_warning(vformat(TTR("Unable to load addon script from path: '%s'. Base type is not 'EditorPlugin'."), script_path));
		return nullptr;
	}
	if (!script->is_tool()) {
		show_warning(vformat(TTR("Unable to load addon script from path: '%s'. Script is not in tool mode."), script_path));
		return nullptr;
	}

	EditorPlugin *plugin = Object::cast_to<EditorPlugin>(ClassRegistry::instantiate(base_type));
	RETURN_VALUE_IF_NULL(plugin, nullptr);
	plugin->set_script(script);
	return plugin;
}

void EditorNode::set_addon_plugin_enabled(const String &in_addon, bool in_enabled, bool in_config_changed) {
	const String addon_path = in_addon.begins_with("res://") ? in_addon : "res://addons/" + in_addon + "/plugin.cfg";
	if (in_enabled == addon_name_to_plugin.has(addon_path)) {
		return;
	}

	if (!in_enabled) {
		EditorPlugin *plugin = addon_name_to_plugin[addon_path];
		remove_editor_plugin(plugin, in_config_changed);
		heap_delete(plugin);
		addon_name_to_plugin.erase(addon_path);
		_update_addon_config();
		return;
	}

	if (!DirAccess::exists(addon_path.get_base_dir())) {
		_remove_plugin_from_enabled(addon_path);
		PRINT_WARNING("Addon '" + addon_path + "' failed to load. No directory found. Removing from enabled plugins.");
		return;
	}
	Ref<ConfigFile> config;
	config.instantiate();
	if (config->load(addon_path) != OK) {
		show_warning(vformat(TTR("Unable to enable addon plugin at: '%s' parsing of config failed."), addon_path));
		return;
	}
	if (!config->has_section_key("plugin", "script")) {
		show_warning(vformat(TTR("Unable to find script field for addon plugin at: '%s'."), addon_path));
		return;
	}

	EditorPlugin *plugin = _create_addon_plugin(in_addon, addon_path, config->get_value("plugin", "script"));
	if (!plugin) {
		return;
	}
	plugin->set_plugin_version(config->has_section_key("plugin", "version") ? String(config->get_value("plugin", "version")) : String());
	addon_name_to_plugin[addon_path] = plugin;
	add_editor_plugin(plugin, in_config_changed);
	_update_addon_config();
}

void EditorNode::_hook_extension_plugins() {
	for (const StringName &extension_class : NativeExtensionEditorPlugins::get_extension_classes()) {
		add_extension_editor_plugin(extension_class);
	}
	NativeExtensionEditorPlugins::editor_node_add_plugin = &EditorNode::add_extension_editor_plugin;
	NativeExtensionEditorPlugins::editor_node_remove_plugin = &EditorNode::remove_extension_editor_plugin;
}
