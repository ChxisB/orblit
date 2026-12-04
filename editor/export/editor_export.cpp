/**************************************************************************/
/*  editor_export.cpp                                                     */

#include "editor_export.h"

#include "core/io/config_file.h"
#include "core/object/callable_mp.h"
#include "editor/settings/editor_settings.h"
#include "scene/stage/timer.h"

EditorExport *EditorExport::singleton = nullptr;

void EditorExport::_save() {
	Ref<ConfigFile> config;
	Ref<ConfigFile> credentials;
	config.instantiate();
	credentials.instantiate();

	for (const KeyValue<Ref<EditorExportPlatform>, Ref<EditorExportPreset>> &E : runnable_presets) {
		config->set_value(RUNNABLE_SECTION_NAME, E.key->get_name(), E.value->get_name());
	}

	for (int i = 0; i < export_presets.size(); i++) {
		Ref<EditorExportPreset> preset = export_presets[i];
		String section = "preset." + itos(i);

		config->set_value(section, "name", preset->get_name());
		config->set_value(section, "platform", preset->get_platform()->get_name());
		config->set_value(section, "dedicated_server", preset->is_dedicated_server());
		config->set_value(section, "custom_features", preset->get_custom_features());

		bool save_files = false;
		switch (preset->get_export_filter()) {
			case EditorExportPreset::EXPORT_ALL_RESOURCES: {
				config->set_value(section, "export_filter", "all_resources");
			} break;
			case EditorExportPreset::EXPORT_SELECTED_SCENES: {
				config->set_value(section, "export_filter", "scenes");
				save_files = true;
			} break;
			case EditorExportPreset::EXPORT_SELECTED_RESOURCES: {
				config->set_value(section, "export_filter", "resources");
				save_files = true;
			} break;
			case EditorExportPreset::EXCLUDE_SELECTED_RESOURCES: {
				config->set_value(section, "export_filter", "exclude");
				save_files = true;
			} break;
			case EditorExportPreset::EXPORT_CUSTOMIZED: {
				config->set_value(section, "export_filter", "customized");
				config->set_value(section, "customized_files", preset->get_customized_files());
				save_files = false;
			};
		}

		if (save_files) {
			Vector<String> export_files = preset->get_files_to_export();
			config->set_value(section, "export_files", export_files);
		}
		config->set_value(section, "include_filter", preset->get_include_filter());
		config->set_value(section, "exclude_filter", preset->get_exclude_filter());
		config->set_value(section, "export_path", preset->get_export_path());

		config->set_value(section, "patches", preset->get_patches());
		config->set_value(section, "patch_delta_encoding", preset->is_patch_delta_encoding_enabled());
		config->set_value(section, "patch_delta_compression_level_zstd", preset->get_patch_delta_zstd_level());
		config->set_value(section, "patch_delta_min_reduction", preset->get_patch_delta_min_reduction());
		config->set_value(section, "patch_delta_include_filters", preset->get_patch_delta_include_filter());
		config->set_value(section, "patch_delta_exclude_filters", preset->get_patch_delta_exclude_filter());

		config->set_value(section, "encryption_include_filters", preset->get_enc_in_filters_str());
		config->set_value(section, "encryption_exclude_filters", preset->get_enc_ex_filters_str());
		config->set_value(section, "seed", preset->get_seed());

		config->set_value(section, "encrypt_pck", preset->get_enc_pck());
		config->set_value(section, "encrypt_directory", preset->get_enc_directory());
		credentials->set_value(section, "script_encryption_key", preset->get_script_encryption_key());

		String option_section = "preset." + itos(i) + ".options";

		for (const KeyValue<StringName, Variant> &E : preset->values) {
			PropertyInfo *prop = preset->properties.getptr(E.key);
			if (prop && prop->usage & PROPERTY_USAGE_SECRET && prop->usage & PROPERTY_USAGE_STORAGE) {
				credentials->set_value(option_section, E.key, E.value);
			} else if (prop && prop->usage & PROPERTY_USAGE_STORAGE) {
				config->set_value(option_section, E.key, E.value);
			}
		}
	}

	config->save("res://export_presets.cfg");
	credentials->save("res://.orblit/export_credentials.cfg");
}

void EditorExport::save_presets() {
	if (block_save) {
		return;
	}
	save_timer->start();
}

void EditorExport::emit_presets_runnable_changed() {
	emit_signal(_export_presets_runnable_updated);
}

void EditorExport::register_members() {
	ADD_SIGNAL(MethodInfo(_export_presets_updated));
	ADD_SIGNAL(MethodInfo(_export_presets_runnable_updated));
}

void EditorExport::add_export_platform(const Ref<EditorExportPlatform> &in_platform) {
	in_platform->initialize();
	export_platforms.push_back(in_platform);

	should_update_presets = true;
	should_reload_presets = true;
}

void EditorExport::remove_export_platform(const Ref<EditorExportPlatform> &in_platform) {
	export_platforms.erase(in_platform);
	in_platform->cleanup();

	should_update_presets = true;
	should_reload_presets = true;
}

int EditorExport::get_export_platform_count() const {
	return export_platforms.size();
}

int EditorExport::get_export_platform_index_by_name(const String &in_name_arg) {
	for (int j = 0; j < get_export_platform_count(); j++) {
		Ref<EditorExportPlatform> plat = get_export_platform(j);
		if (!plat.is_null() && plat->get_name().nocasecmp_to(in_name_arg) == 0) {
			return j;
		}
	}
	return -1;
}

bool EditorExport::has_preset_with_name(const String &in_name_arg, int in_exclude_index) const {
	for (int i = 0; i < export_presets.size(); i++) {
		if (i == in_exclude_index) {
			continue;
		}
		if (export_presets[i]->get_name() == in_name_arg) {
			return true;
		}
	}

	return false;
}

Ref<EditorExportPlatform> EditorExport::get_export_platform(int in_idx_arg) {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, export_platforms.size(), Ref<EditorExportPlatform>());

	return export_platforms[in_idx_arg];
}

void EditorExport::add_export_preset(const Ref<EditorExportPreset> &in_preset, int in_at_pos) {
	if (in_at_pos < 0) {
		export_presets.push_back(in_preset);
	} else {
		export_presets.insert(in_at_pos, in_preset);
	}
	emit_presets_runnable_changed();
}

int EditorExport::get_export_preset_count() const {
	return export_presets.size();
}

Ref<EditorExportPreset> EditorExport::get_export_preset(int in_idx_arg) {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, export_presets.size(), Ref<EditorExportPreset>());
	return export_presets[in_idx_arg];
}

void EditorExport::remove_export_preset(int in_idx_arg) {
	export_presets.remove_at(in_idx_arg);
	save_presets();
	emit_presets_runnable_changed();
}

void EditorExport::add_export_plugin(const Ref<EditorExportPlugin> &in_plugin) {
	if (!export_plugins.has(in_plugin)) {
		export_plugins.push_back(in_plugin);
		should_update_presets = true;
	}
}

void EditorExport::remove_export_plugin(const Ref<EditorExportPlugin> &in_plugin) {
	export_plugins.erase(in_plugin);
	should_update_presets = true;
}

Vector<Ref<EditorExportPlugin>> EditorExport::get_export_plugins() {
	return export_plugins;
}

void EditorExport::set_runnable_preset(const Ref<EditorExportPreset> &in_preset) {
	runnable_presets[in_preset->get_platform()] = in_preset;
	emit_presets_runnable_changed();
	save_presets();
}

void EditorExport::unset_runnable_preset(const Ref<EditorExportPreset> &in_preset) {
	const Ref<EditorExportPreset> *current = runnable_presets.getptr(in_preset->get_platform());
	if (current && *current == in_preset) {
		runnable_presets.erase(in_preset->get_platform());
		emit_presets_runnable_changed();
		save_presets();
	}
}

Ref<EditorExportPreset> EditorExport::get_runnable_preset_for_platform(const Ref<EditorExportPlatform> &in_for_platform) const {
	const Ref<EditorExportPreset> *preset = runnable_presets.getptr(in_for_platform);
	return preset ? *preset : Ref<EditorExportPreset>();
}

void EditorExport::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ENTER_STAGE: {
			load_config();
		} break;

		case NOTIFICATION_FRAME: {
			update_export_presets();
		} break;

		case NOTIFICATION_EXIT_STAGE: {
			for (int i = 0; i < export_platforms.size(); i++) {
				export_platforms.write[i]->cleanup();
			}
		} break;

		case EditorSettings::NOTIFICATION_EDITOR_SETTINGS_CHANGED: {
			for (int i = 0; i < export_platforms.size(); i++) {
				export_platforms.write[i]->notification(in_what);
			}
		} break;
	}
}

void EditorExport::load_config() {
	Ref<ConfigFile> config;
	config.instantiate();
	Error err = config->load("res://export_presets.cfg");
	if (err != OK) {
		return;
	}

	Ref<ConfigFile> credentials;
	credentials.instantiate();
	err = credentials->load("res://.orblit/export_credentials.cfg");
	if (!(err == OK || err == ERR_FILE_NOT_FOUND)) {
		return;
	}

	HashMap<String, String> runnable_loading;
	if (config->has_section(RUNNABLE_SECTION_NAME)) {
		for (const String &platform_name : config->get_section_keys(RUNNABLE_SECTION_NAME)) {
			runnable_loading[platform_name] = config->get_value(RUNNABLE_SECTION_NAME, platform_name);
		}
	}

	block_save = true;

	int index = 0;
	while (true) {
		String section = "preset." + itos(index);
		if (!config->has_section(section)) {
			break;
		}

		String platform = config->get_value(section, "platform");

		Ref<EditorExportPreset> preset;

		for (Ref<EditorExportPlatform> &export_platform : export_platforms) {
			if (export_platform->get_name() == platform) {
				preset = export_platform->create_preset();

				const String preset_name = config->get_value(section, "name");
				preset->set_name(preset_name);

				const String *runnable_preset = runnable_loading.getptr(export_platform->get_name());
				if (runnable_preset && *runnable_preset == preset_name) {
					runnable_presets[export_platform] = preset;
				}
				break;
			}
		}

		if (preset.is_null()) {
			index++;
			continue; // Unknown platform, skip without error (platform might be loaded later).
		}

		preset->set_dedicated_server(config->get_value(section, "dedicated_server", false));

		if (config->has_section_key(section, "custom_features")) {
			preset->set_custom_features(config->get_value(section, "custom_features"));
		}

		String export_filter = config->get_value(section, "export_filter");

		bool get_files = false;

		if (export_filter == "all_resources") {
			preset->set_export_filter(EditorExportPreset::EXPORT_ALL_RESOURCES);
		} else if (export_filter == "scenes") {
			preset->set_export_filter(EditorExportPreset::EXPORT_SELECTED_SCENES);
			get_files = true;
		} else if (export_filter == "resources") {
			preset->set_export_filter(EditorExportPreset::EXPORT_SELECTED_RESOURCES);
			get_files = true;
		} else if (export_filter == "exclude") {
			preset->set_export_filter(EditorExportPreset::EXCLUDE_SELECTED_RESOURCES);
			get_files = true;
		} else if (export_filter == "customized") {
			preset->set_export_filter(EditorExportPreset::EXPORT_CUSTOMIZED);
			preset->set_customized_files(config->get_value(section, "customized_files", Dictionary()));
			get_files = false;
		}

		if (get_files) {
			Vector<String> files = config->get_value(section, "export_files");

			for (int i = 0; i < files.size(); i++) {
				if (!FileAccess::exists(files[i])) {
					preset->remove_export_file(files[i]);
				} else {
					preset->add_export_file(files[i]);
				}
			}
		}

		preset->set_include_filter(config->get_value(section, "include_filter"));
		preset->set_exclude_filter(config->get_value(section, "exclude_filter"));
		preset->set_export_path(config->get_value(section, "export_path", ""));
		preset->set_patches(config->get_value(section, "patches", Vector<String>()));

		if (config->has_section_key(section, "patch_delta_encoding")) {
			preset->set_patch_delta_encoding_enabled(config->get_value(section, "patch_delta_encoding"));
		}
		if (config->has_section_key(section, "patch_delta_compression_level_zstd")) {
			preset->set_patch_delta_zstd_level(config->get_value(section, "patch_delta_compression_level_zstd"));
		}
		if (config->has_section_key(section, "patch_delta_min_reduction")) {
			preset->set_patch_delta_min_reduction(config->get_value(section, "patch_delta_min_reduction"));
		}
		if (config->has_section_key(section, "patch_delta_include_filters")) {
			preset->set_patch_delta_include_filter(config->get_value(section, "patch_delta_include_filters"));
		}
		if (config->has_section_key(section, "patch_delta_exclude_filters")) {
			preset->set_patch_delta_exclude_filter(config->get_value(section, "patch_delta_exclude_filters"));
		}

		if (config->has_section_key(section, "seed")) {
			preset->set_seed(config->get_value(section, "seed"));
		}
		if (config->has_section_key(section, "encrypt_pck")) {
			preset->set_enc_pck(config->get_value(section, "encrypt_pck"));
		}
		if (config->has_section_key(section, "encrypt_directory")) {
			preset->set_enc_directory(config->get_value(section, "encrypt_directory"));
		}
		if (config->has_section_key(section, "encryption_include_filters")) {
			preset->set_enc_in_filters_str(config->get_value(section, "encryption_include_filters"));
		}
		if (config->has_section_key(section, "encryption_exclude_filters")) {
			preset->set_enc_ex_filters_str(config->get_value(section, "encryption_exclude_filters"));
		}
		if (credentials->has_section_key(section, "script_encryption_key")) {
			preset->set_script_encryption_key(credentials->get_value(section, "script_encryption_key"));
		}

		String option_section = "preset." + itos(index) + ".options";

		Vector<String> options = config->get_section_keys(option_section);

		for (const String &E : options) {
			Variant value = config->get_value(option_section, E);
			preset->set(E, value);
		}

		if (credentials->has_section(option_section)) {
			options = credentials->get_section_keys(option_section);

			for (const String &E : options) {
				// Drop values for secret properties that no longer exist, or during the next save they would end up in the regular config file.
				if (preset->get_properties().has(E)) {
					Variant value = credentials->get_value(option_section, E);
					preset->set(E, value);
				}
			}
		}

		add_export_preset(preset);
		index++;
	}

	block_save = false;
}

void EditorExport::update_export_presets() {
	HashMap<StringName, List<EditorExportPlatform::ExportOption>> platform_options;

	if (should_reload_presets) {
		should_reload_presets = false;
		export_presets.clear();
		load_config();
	}

	for (int i = 0; i < export_platforms.size(); i++) {
		Ref<EditorExportPlatform> platform = export_platforms[i];

		bool should_update = should_update_presets;
		should_update |= platform->should_update_export_options();
		for (int j = 0; j < export_plugins.size(); j++) {
			should_update |= export_plugins.write[j]->_should_update_export_options(platform);
		}

		if (should_update) {
			List<EditorExportPlatform::ExportOption> options;
			platform->get_export_options(&options);

			for (int j = 0; j < export_plugins.size(); j++) {
				export_plugins[j]->_get_export_options(platform, &options);
			}

			platform_options[platform->get_name()] = options;
		}
	}
	should_update_presets = false;

	bool export_presets_updated = false;
	for (int i = 0; i < export_presets.size(); i++) {
		Ref<EditorExportPreset> preset = export_presets[i];
		if (platform_options.has(preset->get_platform()->get_name())) {
			export_presets_updated = true;

			bool update_value_overrides = false;
			List<EditorExportPlatform::ExportOption> options(platform_options[preset->get_platform()->get_name()]);

			// Clear the preset properties prior to reloading, keep the values to preserve options from plugins that may be currently disabled.
			preset->properties.clear();
			preset->update_visibility.clear();

			for (const EditorExportPlatform::ExportOption &E : options) {
				StringName option_name = E.option.name;
				preset->properties[option_name] = E.option;
				if (!preset->has(option_name)) {
					preset->values[option_name] = E.default_value;
				}
				preset->update_visibility[option_name] = E.update_visibility;
				if (E.update_visibility) {
					update_value_overrides = true;
				}
			}

			if (update_value_overrides) {
				preset->update_value_overrides();
			}
		}
	}

	if (export_presets_updated) {
		emit_signal(_export_presets_updated);
	}
}

bool EditorExport::poll_export_platforms() {
	bool changed = false;
	for (int i = 0; i < export_platforms.size(); i++) {
		if (export_platforms.write[i]->poll_export()) {
			changed = true;
		}
	}

	return changed;
}

void EditorExport::connect_presets_runnable_updated(const Callable &in_target) {
	connect(_export_presets_runnable_updated, in_target);
}

EditorExport::EditorExport() {
	save_timer = heap_new(Timer);
	add_child(save_timer);
	save_timer->set_wait_time(0.8);
	save_timer->set_one_shot(true);
	save_timer->connect("timeout", member_callable(this, &EditorExport::_save));

	_export_presets_updated = StringName("export_presets_updated", true);
	_export_presets_runnable_updated = StringName("export_presets_runnable_updated", true);

	singleton = this;
	set_frame_enabled(true);
}
