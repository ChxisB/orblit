/**************************************************************************/
/*  editor_export_preset.cpp                                              */

#include "editor_export_preset.h"

#include "core/config/project_settings.h"
#include "core/io/dir_access.h"
#include "core/object/class_registry.h"
#include "core/os/os.h"
#include "editor/export/editor_export.h"
#include "editor/settings/editor_settings.h"

bool EditorExportPreset::_set(const StringName &in_name_arg, const Variant &in_value) {
	values[in_name_arg] = in_value;
	EditorExport::singleton->save_presets();
	if (update_visibility.has(in_name_arg)) {
		if (update_visibility[in_name_arg]) {
			update_value_overrides();
			notify_property_list_changed();
		}
		return true;
	}

	return false;
}

bool EditorExportPreset::_get(const StringName &in_name_arg, Variant &out_ret) const {
	if (value_overrides.has(in_name_arg)) {
		out_ret = value_overrides[in_name_arg];
		return true;
	}

	if (values.has(in_name_arg)) {
		out_ret = values[in_name_arg];
		return true;
	}

	return false;
}

Variant EditorExportPreset::get_project_setting(const StringName &in_name_arg) {
	List<String> ftr_list;
	platform->get_platform_features(&ftr_list);
	platform->get_preset_features(this, &ftr_list);

	Vector<String> features;
	for (const String &E : ftr_list) {
		features.push_back(E);
	}

	if (!get_custom_features().is_empty()) {
		Vector<String> tmp_custom_list = get_custom_features().split(",");

		for (int i = 0; i < tmp_custom_list.size(); i++) {
			String f = tmp_custom_list[i].strip_edges();
			if (!f.is_empty()) {
				features.push_back(f);
			}
		}
	}
	return ProjectSettings::get_singleton()->get_setting_with_override_and_custom_features(in_name_arg, features);
}

void EditorExportPreset::register_members() {
	ClassRegistry::bind_method(D_METHOD("_get_property_warning", "name"), &EditorExportPreset::_get_property_warning);

	ClassRegistry::bind_method(D_METHOD("has", "property"), &EditorExportPreset::has);

	ClassRegistry::bind_method(D_METHOD("get_files_to_export"), &EditorExportPreset::get_files_to_export);
	ClassRegistry::bind_method(D_METHOD("get_customized_files"), &EditorExportPreset::get_customized_files);
	ClassRegistry::bind_method(D_METHOD("get_customized_files_count"), &EditorExportPreset::get_customized_files_count);
	ClassRegistry::bind_method(D_METHOD("has_export_file", "path"), &EditorExportPreset::has_export_file);
	ClassRegistry::bind_method(D_METHOD("get_file_export_mode", "path", "default"), &EditorExportPreset::get_file_export_mode, DEFVAL(MODE_FILE_NOT_CUSTOMIZED));
	ClassRegistry::bind_method(D_METHOD("get_project_setting", "name"), &EditorExportPreset::get_project_setting);

	ClassRegistry::bind_method(D_METHOD("get_preset_name"), &EditorExportPreset::get_name);
	ClassRegistry::bind_method(D_METHOD("is_runnable"), &EditorExportPreset::is_runnable);
	ClassRegistry::bind_method(D_METHOD("are_advanced_options_enabled"), &EditorExportPreset::are_advanced_options_enabled);
	ClassRegistry::bind_method(D_METHOD("is_dedicated_server"), &EditorExportPreset::is_dedicated_server);
	ClassRegistry::bind_method(D_METHOD("get_export_filter"), &EditorExportPreset::get_export_filter);
	ClassRegistry::bind_method(D_METHOD("get_include_filter"), &EditorExportPreset::get_include_filter);
	ClassRegistry::bind_method(D_METHOD("get_exclude_filter"), &EditorExportPreset::get_exclude_filter);
	ClassRegistry::bind_method(D_METHOD("get_custom_features"), &EditorExportPreset::get_custom_features);
	ClassRegistry::bind_method(D_METHOD("get_patches"), &EditorExportPreset::get_patches);
	ClassRegistry::bind_method(D_METHOD("get_export_path"), &EditorExportPreset::get_export_path);
	ClassRegistry::bind_method(D_METHOD("get_encryption_in_filter"), &EditorExportPreset::get_enc_in_filters_str);
	ClassRegistry::bind_method(D_METHOD("get_encryption_ex_filter"), &EditorExportPreset::get_enc_ex_filters_str);
	ClassRegistry::bind_method(D_METHOD("get_encrypt_pck"), &EditorExportPreset::get_enc_pck);
	ClassRegistry::bind_method(D_METHOD("get_encrypt_directory"), &EditorExportPreset::get_enc_directory);
	ClassRegistry::bind_method(D_METHOD("get_encryption_key"), &EditorExportPreset::get_script_encryption_key);
	ClassRegistry::bind_method(D_METHOD("resolve_encryption_key"), &EditorExportPreset::resolve_script_encryption_key);

	ClassRegistry::bind_method(D_METHOD("get_or_env", "name", "env_var"), &EditorExportPreset::_get_or_env);
	ClassRegistry::bind_method(D_METHOD("get_version", "name", "windows_version"), &EditorExportPreset::get_version);

	BIND_ENUM_VALUE(EXPORT_ALL_RESOURCES);
	BIND_ENUM_VALUE(EXPORT_SELECTED_SCENES);
	BIND_ENUM_VALUE(EXPORT_SELECTED_RESOURCES);
	BIND_ENUM_VALUE(EXCLUDE_SELECTED_RESOURCES);
	BIND_ENUM_VALUE(EXPORT_CUSTOMIZED);

	BIND_ENUM_VALUE(MODE_FILE_NOT_CUSTOMIZED);
	BIND_ENUM_VALUE(MODE_FILE_STRIP);
	BIND_ENUM_VALUE(MODE_FILE_KEEP);
	BIND_ENUM_VALUE(MODE_FILE_REMOVE);
}

String EditorExportPreset::_get_property_warning(const StringName &in_name_arg) const {
	if (value_overrides.has(in_name_arg)) {
		return String();
	}

	String warning = platform->get_export_option_warning(this, in_name_arg);
	if (!warning.is_empty()) {
		warning += "\n";
	}

	// Get property warning from editor export plugins.
	Vector<Ref<EditorExportPlugin>> export_plugins = EditorExport::get_singleton()->get_export_plugins();
	for (int i = 0; i < export_plugins.size(); i++) {
		if (!export_plugins[i]->supports_platform(platform)) {
			continue;
		}

		export_plugins.write[i]->set_export_preset(Ref<EditorExportPreset>(this));
		String plugin_warning = export_plugins[i]->_get_export_option_warning(platform, in_name_arg);
		if (!plugin_warning.is_empty()) {
			warning += plugin_warning + "\n";
		}
	}

	return warning;
}

void EditorExportPreset::_get_property_list(List<PropertyInfo> *in_list_arg) const {
	for (const KeyValue<StringName, PropertyInfo> &E : properties) {
		if (!value_overrides.has(E.key)) {
			bool property_visible = platform->get_export_option_visibility(this, E.key);
			if (!property_visible) {
				continue;
			}

			// Get option visibility from editor export plugins.
			Vector<Ref<EditorExportPlugin>> export_plugins = EditorExport::get_singleton()->get_export_plugins();
			for (int i = 0; i < export_plugins.size(); i++) {
				if (!export_plugins[i]->supports_platform(platform)) {
					continue;
				}

				export_plugins.write[i]->set_export_preset(Ref<EditorExportPreset>(this));
				property_visible = export_plugins[i]->_get_export_option_visibility(platform, E.key);
				if (!property_visible) {
					break;
				}
			}

			if (property_visible) {
				in_list_arg->push_back(E.value);
			}
		}
	}
}

Ref<EditorExportPlatform> EditorExportPreset::get_platform() const {
	return platform;
}

void EditorExportPreset::update_files() {
	{
		Vector<String> to_remove;
		for (const String &E : selected_files) {
			if (!FileAccess::exists(E)) {
				to_remove.push_back(E);
			}
		}
		for (int i = 0; i < to_remove.size(); ++i) {
			selected_files.erase(to_remove[i]);
		}
	}

	{
		Vector<String> to_remove;
		for (const KeyValue<String, FileExportMode> &E : customized_files) {
			if (!FileAccess::exists(E.key) && !DirAccess::exists(E.key)) {
				to_remove.push_back(E.key);
			}
		}
		for (int i = 0; i < to_remove.size(); ++i) {
			customized_files.erase(to_remove[i]);
		}
	}
}

void EditorExportPreset::update_value_overrides() {
	Vector<Ref<EditorExportPlugin>> export_plugins = EditorExport::get_singleton()->get_export_plugins();
	HashMap<StringName, Variant> new_value_overrides;

	value_overrides.clear();

	for (int i = 0; i < export_plugins.size(); i++) {
		if (!export_plugins[i]->supports_platform(platform)) {
			continue;
		}

		export_plugins.write[i]->set_export_preset(Ref<EditorExportPreset>(this));

		Dictionary plugin_overrides = export_plugins[i]->_get_export_options_overrides(platform);
		if (!plugin_overrides.is_empty()) {
			for (const KeyValue<Variant, Variant> &kv : plugin_overrides) {
				const StringName &key = kv.key;
				const Variant &value = kv.value;
				if (new_value_overrides.has(key) && new_value_overrides[key] != value) {
					PRINT_EDITOR_WARNING(vformat("Editor export plugin '%s' overrides pre-existing export option override '%s' with new value.", export_plugins[i]->get_name(), key));
				}
				new_value_overrides[key] = value;
			}
		}
	}

	value_overrides = new_value_overrides;
	notify_property_list_changed();
}

Vector<String> EditorExportPreset::get_files_to_export() const {
	Vector<String> files;
	for (const String &E : selected_files) {
		files.push_back(E);
	}
	return files;
}

HashSet<String> EditorExportPreset::get_selected_files() const {
	return HashSet<String>(selected_files);
}

void EditorExportPreset::set_selected_files(const HashSet<String> &in_files_arg) {
	selected_files = in_files_arg;
}

Dictionary EditorExportPreset::get_customized_files() const {
	Dictionary files;
	for (const KeyValue<String, FileExportMode> &E : customized_files) {
		String mode;
		switch (E.value) {
			case MODE_FILE_NOT_CUSTOMIZED: {
				continue;
			} break;
			case MODE_FILE_STRIP: {
				mode = "strip";
			} break;
			case MODE_FILE_KEEP: {
				mode = "keep";
			} break;
			case MODE_FILE_REMOVE: {
				mode = "remove";
			}
		}
		files[E.key] = mode;
	}
	return files;
}

int EditorExportPreset::get_customized_files_count() const {
	return customized_files.size();
}

void EditorExportPreset::set_customized_files(const Dictionary &in_files_arg) {
	for (const Variant *key = in_files_arg.next(nullptr); key; key = in_files_arg.next(key)) {
		EditorExportPreset::FileExportMode mode = EditorExportPreset::MODE_FILE_NOT_CUSTOMIZED;
		String value = in_files_arg[*key];
		if (value == "strip") {
			mode = EditorExportPreset::MODE_FILE_STRIP;
		} else if (value == "keep") {
			mode = EditorExportPreset::MODE_FILE_KEEP;
		} else if (value == "remove") {
			mode = EditorExportPreset::MODE_FILE_REMOVE;
		}
		set_file_export_mode(*key, mode);
	}
}

void EditorExportPreset::set_name(const String &in_name_arg) {
	name = in_name_arg;
	EditorExport::singleton->save_presets();
}

String EditorExportPreset::get_name() const {
	return name;
}

void EditorExportPreset::set_runnable(bool in_enable) {
	if (in_enable) {
		EditorExport::singleton->set_runnable_preset(this);
	} else {
		EditorExport::singleton->unset_runnable_preset(this);
	}
}

bool EditorExportPreset::is_runnable() const {
	return EditorExport::singleton->get_runnable_preset_for_platform(platform).ptr() == this;
}

bool EditorExportPreset::are_advanced_options_enabled() const {
	return options_search_active || GET_EDITOR_SETTING("_export_preset_advanced_mode");
}

void EditorExportPreset::set_options_search_active(bool in_active) {
	if (options_search_active == in_active) {
		return;
	}

	options_search_active = in_active;
	notify_property_list_changed();
}

void EditorExportPreset::set_dedicated_server(bool in_enable) {
	dedicated_server = in_enable;
	EditorExport::singleton->save_presets();
}

bool EditorExportPreset::is_dedicated_server() const {
	return dedicated_server;
}

void EditorExportPreset::set_export_filter(ExportFilter in_filter) {
	export_filter = in_filter;
	EditorExport::singleton->save_presets();
}

EditorExportPreset::ExportFilter EditorExportPreset::get_export_filter() const {
	return export_filter;
}

void EditorExportPreset::set_include_filter(const String &in_include) {
	include_filter = in_include;
	EditorExport::singleton->save_presets();
}

String EditorExportPreset::get_include_filter() const {
	return include_filter;
}

void EditorExportPreset::set_export_path(const String &in_path) {
	export_path = in_path;
	/* NOTE(SonerSound): if there is a need to implement a PropertyHint that specifically indicates a relative path,
	 * this should be removed. */
	if (export_path.is_absolute_path()) {
		String res_path = OS::get_singleton()->get_resource_dir();
		export_path = res_path.path_to_file(export_path);
	}
	EditorExport::singleton->save_presets();
}

String EditorExportPreset::get_export_path() const {
	return export_path;
}

void EditorExportPreset::set_exclude_filter(const String &in_exclude) {
	exclude_filter = in_exclude;
	EditorExport::singleton->save_presets();
}

String EditorExportPreset::get_exclude_filter() const {
	return exclude_filter;
}

void EditorExportPreset::add_export_file(const String &in_path) {
	selected_files.insert(in_path);
	EditorExport::singleton->save_presets();
}

void EditorExportPreset::remove_export_file(const String &in_path) {
	selected_files.erase(in_path);
	EditorExport::singleton->save_presets();
}

bool EditorExportPreset::has_export_file(const String &in_path) {
	return selected_files.has(in_path);
}

void EditorExportPreset::set_file_export_mode(const String &in_path, EditorExportPreset::FileExportMode in_mode) {
	if (in_mode == FileExportMode::MODE_FILE_NOT_CUSTOMIZED) {
		customized_files.erase(in_path);
	} else {
		customized_files.insert(in_path, in_mode);
	}
	EditorExport::singleton->save_presets();
}

EditorExportPreset::FileExportMode EditorExportPreset::get_file_export_mode(const String &in_path, EditorExportPreset::FileExportMode in_default) const {
	HashMap<String, FileExportMode>::ConstIterator i = customized_files.find(in_path);
	if (i) {
		return i->value;
	}
	return in_default;
}

void EditorExportPreset::add_patch(const String &in_path, int in_at_pos) {
	RETURN_IF_EDITOR_MSG(patches.has(in_path), vformat("Failed to add patch \"%s\". Patches must be unique.", in_path));

	if (in_at_pos < 0) {
		patches.push_back(in_path);
	} else {
		patches.insert(in_at_pos, in_path);
	}

	EditorExport::singleton->save_presets();
}

void EditorExportPreset::set_patch(int in_index, const String &in_path) {
	remove_patch(in_index);
	add_patch(in_path, in_index);
}

String EditorExportPreset::get_patch(int in_index) {
	RETURN_VALUE_IF_BAD_INDEX(in_index, patches.size(), String());
	return patches[in_index];
}

void EditorExportPreset::remove_patch(int in_index) {
	RETURN_IF_BAD_INDEX(in_index, patches.size());
	patches.remove_at(in_index);
	EditorExport::singleton->save_presets();
}

void EditorExportPreset::set_patches(const Vector<String> &in_patches) {
	patches = in_patches;
}

Vector<String> EditorExportPreset::get_patches() const {
	return patches;
}

void EditorExportPreset::set_patch_delta_encoding_enabled(bool in_enable) {
	patch_delta_encoding_enabled = in_enable;
	EditorExport::singleton->save_presets();
}

bool EditorExportPreset::is_patch_delta_encoding_enabled() const {
	return patch_delta_encoding_enabled;
}

void EditorExportPreset::set_patch_delta_zstd_level(int in_level) {
	patch_delta_zstd_level = in_level;
	EditorExport::singleton->save_presets();
}

int EditorExportPreset::get_patch_delta_zstd_level() const {
	return patch_delta_zstd_level;
}

void EditorExportPreset::set_patch_delta_min_reduction(double in_ratio) {
	patch_delta_min_reduction = in_ratio;
	EditorExport::singleton->save_presets();
}

double EditorExportPreset::get_patch_delta_min_reduction() const {
	return patch_delta_min_reduction;
}

void EditorExportPreset::set_patch_delta_include_filter(const String &in_filter) {
	patch_delta_include_filter = in_filter;
	EditorExport::singleton->save_presets();
}

String EditorExportPreset::get_patch_delta_include_filter() const {
	return patch_delta_include_filter;
}

void EditorExportPreset::set_patch_delta_exclude_filter(const String &in_filter) {
	patch_delta_exclude_filter = in_filter;
	EditorExport::singleton->save_presets();
}

String EditorExportPreset::get_patch_delta_exclude_filter() const {
	return patch_delta_exclude_filter;
}

void EditorExportPreset::set_custom_features(const String &in_custom_features) {
	custom_features = in_custom_features;
	EditorExport::singleton->save_presets();
}

String EditorExportPreset::get_custom_features() const {
	return custom_features;
}

void EditorExportPreset::set_enc_in_filters_str(const String &in_filter) {
	enc_in_filters_str = in_filter;

	enc_in_filters.clear();
	for (const String &filter : enc_in_filters_str.split(",")) {
		String stripped_filter = filter.strip_edges();
		if (!stripped_filter.is_empty()) {
			enc_in_filters.push_back(stripped_filter);
		}
	}

	EditorExport::singleton->save_presets();
}

String EditorExportPreset::get_enc_in_filters_str() const {
	return enc_in_filters_str;
}

Vector<String> EditorExportPreset::get_enc_in_filters() const {
	return enc_in_filters;
}

void EditorExportPreset::set_enc_ex_filters_str(const String &in_filter) {
	enc_ex_filters_str = in_filter;

	enc_ex_filters.clear();
	for (const String &filter : enc_ex_filters_str.split(",")) {
		String stripped_filter = filter.strip_edges();
		if (!stripped_filter.is_empty()) {
			enc_ex_filters.push_back(stripped_filter);
		}
	}

	EditorExport::singleton->save_presets();
}

String EditorExportPreset::get_enc_ex_filters_str() const {
	return enc_ex_filters_str;
}

Vector<String> EditorExportPreset::get_enc_ex_filters() const {
	return enc_ex_filters;
}

void EditorExportPreset::set_seed(uint64_t in_seed) {
	seed = in_seed;
	EditorExport::singleton->save_presets();
}

uint64_t EditorExportPreset::get_seed() const {
	return seed;
}

void EditorExportPreset::set_enc_pck(bool in_enabled) {
	enc_pck = in_enabled;
	EditorExport::singleton->save_presets();
}

bool EditorExportPreset::get_enc_pck() const {
	return enc_pck;
}

void EditorExportPreset::set_enc_directory(bool in_enabled) {
	enc_directory = in_enabled;
	EditorExport::singleton->save_presets();
}

bool EditorExportPreset::get_enc_directory() const {
	return enc_directory;
}

void EditorExportPreset::set_script_encryption_key(const String &in_key) {
	script_key = in_key;
	is_script_key_resolved = false;
	EditorExport::singleton->save_presets();
}

String EditorExportPreset::get_script_encryption_key() const {
	return script_key;
}

Vector<uint8_t> EditorExportPreset::resolve_script_encryption_key() {
	if (is_script_key_resolved) {
		return script_key_resolved;
	}

	String key;
	const String from_env = OS::get_singleton()->get_environment(ENV_SCRIPT_ENCRYPTION_KEY);
	if (!from_env.is_empty()) {
		key = from_env.to_lower();
	} else {
		key = script_key.to_lower();
	}

	script_key_resolved.clear();
	if (key.length() == 64) {
		script_key_resolved.resize(32);
		for (int i = 0; i < 32; i++) {
			int v = 0;
			if (i * 2 < key.length()) {
				char32_t ct = key[i * 2];
				if (is_digit(ct)) {
					ct = ct - '0';
				} else if (ct >= 'a' && ct <= 'f') {
					ct = 10 + ct - 'a';
				}
				v |= ct << 4;
			}

			if (i * 2 + 1 < key.length()) {
				char32_t ct = key[i * 2 + 1];
				if (is_digit(ct)) {
					ct = ct - '0';
				} else if (ct >= 'a' && ct <= 'f') {
					ct = 10 + ct - 'a';
				}
				v |= ct;
			}
			script_key_resolved.write[i] = v;
		}
	}

	is_script_key_resolved = true;

	return script_key_resolved;
}

Variant EditorExportPreset::get_or_env(const StringName &in_name_arg, const String &in_env_var, bool *out_valid) const {
	const String from_env = OS::get_singleton()->get_environment(in_env_var);
	if (!from_env.is_empty()) {
		if (out_valid) {
			*out_valid = true;
		}
		return from_env;
	}
	return get(in_name_arg, out_valid);
}

_FORCE_INLINE_ bool _check_digits(const String &in_str) {
	for (int i = 0; i < in_str.length(); i++) {
		char32_t c = in_str.operator[](i);
		if (!is_digit(c)) {
			return false;
		}
	}
	return true;
}

String EditorExportPreset::get_version(const StringName &in_preset_string, bool in_windows_version) const {
	String result = get(in_preset_string);
	if (result.is_empty()) {
		result = GET_PROJECT_SETTING("application/config/version");

		// Split and validate version number components.
		const PackedStringArray result_split = result.split(".", false);
		bool valid_version = !result_split.is_empty();

		// Android supports non-numeric characters for version name.
		if (!platform->is_class("EditorExportPlatformAndroid")) {
			for (const String &E : result_split) {
				if (!_check_digits(E)) {
					valid_version = false;
					break;
				}
			}
		}

		if (valid_version) {
			if (in_windows_version) {
				// Modify version number to match Windows constraints (version numbers must have 4 components).
				if (result_split.size() == 1) {
					result = result + ".0.0.0";
				} else if (result_split.size() == 2) {
					result = result + ".0.0";
				} else if (result_split.size() == 3) {
					result = result + ".0";
				} else {
					result = vformat("%s.%s.%s.%s", result_split[0], result_split[1], result_split[2], result_split[3]);
				}
			} else {
				result = String(".").join(result_split);
			}
		} else {
			if (!result.is_empty()) {
				PRINT_WARNING(vformat("Invalid version number \"%s\". The version number can only contain numeric characters (0-9) and non-consecutive periods (.).", result));
			}
			if (in_windows_version) {
				result = "1.0.0.0";
			} else {
				result = "1.0.0";
			}
		}
	}

	return result;
}
