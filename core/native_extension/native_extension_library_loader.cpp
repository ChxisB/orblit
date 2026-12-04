/**************************************************************************/
/*  native_extension_library_loader.cpp                                   */

#include "native_extension_library_loader.h"

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/io/dir_access.h"
#include "core/native_extension/native_extension.h"
#include "core/os/os.h"
#include "core/version.h"

Vector<SharedObject> NativeExtensionLibraryLoader::find_extension_dependencies(const String &in_path, Ref<ConfigFile> in_config, std::function<bool(String)> in_has_feature) {
	Vector<SharedObject> dependencies_shared_objects;
	if (in_config->has_section("dependencies")) {
		Vector<String> config_dependencies = in_config->get_section_keys("dependencies");

		for (const String &dependency : config_dependencies) {
			Vector<String> dependency_tags = dependency.split(".");
			bool all_tags_met = true;
			for (int i = 0; i < dependency_tags.size(); i++) {
				String tag = dependency_tags[i].strip_edges();
				if (!in_has_feature(tag)) {
					all_tags_met = false;
					break;
				}
			}

			if (all_tags_met) {
				Dictionary dependency_value = in_config->get_value("dependencies", dependency);
				for (const Variant *key = dependency_value.next(nullptr); key; key = dependency_value.next(key)) {
					String dependency_path = *key;
					String target_path = dependency_value[*key];
					if (dependency_path.is_relative_path()) {
						dependency_path = in_path.get_base_dir().path_join(dependency_path);
					}
					dependencies_shared_objects.push_back(SharedObject(dependency_path, dependency_tags, target_path));
				}
				break;
			}
		}
	}

	return dependencies_shared_objects;
}

bool NativeExtensionLibraryLoader::match_all_tags(PackedStringArray in_tags, std::function<bool(String)> in_has_feature) {
	for (const String &tag : in_tags) {
		if (!in_has_feature(tag)) {
			return false;
		}
	}
	return true;
}

String NativeExtensionLibraryLoader::find_extension_library(const String &in_path, Ref<ConfigFile> in_config, std::function<bool(String)> in_has_feature, PackedStringArray *out_tags) {
	// First, check the explicit libraries.
	if (in_config->has_section("libraries")) {
		Vector<String> libraries = in_config->get_section_keys("libraries");

		// Iterate the libraries, finding the best matching tags.
		String best_library_path;
		Vector<String> best_library_tags;
		for (const String &E : libraries) {
			Vector<String> tags = E.split(".");
			bool all_tags_met = true;
			for (int i = 0; i < tags.size(); i++) {
				String tag = tags[i].strip_edges();
				if (!in_has_feature(tag)) {
					all_tags_met = false;
					break;
				}
			}

			if (all_tags_met && tags.size() > best_library_tags.size()) {
				best_library_path = in_config->get_value("libraries", E);
				best_library_tags = tags;
			}
		}

		if (!best_library_path.is_empty()) {
			if (best_library_path.is_relative_path()) {
				best_library_path = in_path.get_base_dir().path_join(best_library_path);
			}
			if (out_tags != nullptr) {
				out_tags->append_array(best_library_tags);
			}
			return best_library_path;
		}
	}

	// Second, try to autodetect.
	String autodetect_library_prefix;
	if (in_config->has_section_key("configuration", "autodetect_library_prefix")) {
		autodetect_library_prefix = in_config->get_value("configuration", "autodetect_library_prefix");
	}
	if (!autodetect_library_prefix.is_empty()) {
		String autodetect_path = autodetect_library_prefix;
		if (autodetect_path.is_relative_path()) {
			autodetect_path = in_path.get_base_dir().path_join(autodetect_path);
		}

		// Find the folder and file parts of the prefix.
		String folder;
		String file_prefix;
		if (DirAccess::dir_exists_absolute(autodetect_path)) {
			folder = autodetect_path;
		} else if (DirAccess::dir_exists_absolute(autodetect_path.get_base_dir())) {
			folder = autodetect_path.get_base_dir();
			file_prefix = autodetect_path.get_file();
		} else {
			RETURN_VALUE_AFTER_ERROR_MSG(String(), vformat("Error in extension: %s. Could not find folder for automatic detection of libraries files. autodetect_library_prefix=\"%s\"", in_path, autodetect_library_prefix));
		}

		// Open the folder.
		Ref<DirAccess> dir = DirAccess::open(folder);
		RETURN_VALUE_IF_MSG(dir.is_null(), String(), vformat("Error in extension: %s. Could not open folder for automatic detection of libraries files. autodetect_library_prefix=\"%s\"", in_path, autodetect_library_prefix));

		// Iterate the files and check the prefixes, finding the best matching file.
		String best_file;
		Vector<String> best_file_tags;
		dir->list_dir_begin();
		String file_name = dir->_get_next();
		while (file_name != "") {
			if (!dir->current_is_dir() && file_name.begins_with(file_prefix)) {
				// Check if the files matches all requested feature tags.
				String tags_str = file_name.trim_prefix(file_prefix);
				tags_str = tags_str.trim_suffix(tags_str.get_extension());

				Vector<String> tags = tags_str.split(".", false);
				bool all_tags_met = true;
				for (int i = 0; i < tags.size(); i++) {
					String tag = tags[i].strip_edges();
					if (!in_has_feature(tag)) {
						all_tags_met = false;
						break;
					}
				}

				// If all tags are found in the feature list, and we found more tags than before, use this file.
				if (all_tags_met && tags.size() > best_file_tags.size()) {
					best_file_tags = tags;
					best_file = file_name;
				}
			}
			file_name = dir->_get_next();
		}

		if (!best_file.is_empty()) {
			String library_path = folder.path_join(best_file);
			if (out_tags != nullptr) {
				out_tags->append_array(best_file_tags);
			}
			return library_path;
		}
	}
	return String();
}

Error NativeExtensionLibraryLoader::open_library(const String &in_path) {
	RETURN_IF_ERROR(parse_native_extension_file(in_path));

	String abs_path = ProjectSettings::get_singleton()->globalize_path(library_path);

	Vector<String> abs_dependencies_paths;
	if (!library_dependencies.is_empty()) {
		for (const SharedObject &dependency : library_dependencies) {
			abs_dependencies_paths.push_back(ProjectSettings::get_singleton()->globalize_path(dependency.path));
		}
	}

	OS::NativeExtensionData data = {
		true, // also_set_library_path
		&library_path, // out_resolved_path
		Engine::get_singleton()->is_editor_hint(), // generate_temp_files
		&abs_dependencies_paths, // library_dependencies
	};

	// Apple has a complex lookup system which goes beyond looking up the filename, so we try that first.
	Error err = OS::get_singleton()->open_dynamic_library(abs_path, library, &data);
	if (err != OK) {
#ifdef APPLE_EMBEDDED_ENABLED
		err = OS::get_singleton()->open_dynamic_library(String(), library, &data);
#endif

		if (err != OK) {
			return err;
		}
	}

	return OK;
}

Error NativeExtensionLibraryLoader::initialize(NativeExtensionInterfaceGetProcAddress in_get_proc_address, const Ref<NativeExtension> &in_extension, NativeExtensionInitialization *out_initialization) {
#ifdef TOOLS_ENABLED
	in_extension->set_reloadable(is_reloadable && Engine::get_singleton()->is_extension_reloading_enabled());
#endif

	for (const KeyValue<String, String> &icon : class_icon_paths) {
		in_extension->class_icon_paths[icon.key] = icon.value;
	}

	void *entry_funcptr = nullptr;

	Error err = OS::get_singleton()->get_dynamic_library_symbol_handle(library, entry_symbol, entry_funcptr, false);

	if (err != OK) {
		PRINT_ERROR(vformat("NativeExtension entry point '%s' not found in library %s.", entry_symbol, library_path));
		return err;
	}

	NativeExtensionInitializationFunction initialization_function = (NativeExtensionInitializationFunction)entry_funcptr;

	NativeExtensionBool ret = initialization_function(in_get_proc_address, in_extension.ptr(), out_initialization);

	if (ret) {
		return OK;
	} else {
		PRINT_ERROR(vformat("NativeExtension initialization function '%s' returned an error.", entry_symbol));
		return FAILED;
	}
}

void NativeExtensionLibraryLoader::close_library() {
	OS::get_singleton()->close_dynamic_library(library);
	library = nullptr;
}

bool NativeExtensionLibraryLoader::is_library_open() const {
	return library != nullptr;
}

bool NativeExtensionLibraryLoader::has_library_changed() const {
#ifdef TOOLS_ENABLED
	// Check only that the last modified time is different (rather than checking
	// that it's newer) since some OS's (namely Windows) will preserve the modified
	// time by default when copying files.
	if (FileAccess::get_modified_time(resource_path) != resource_last_modified_time) {
		return true;
	}
	if (FileAccess::get_modified_time(library_path) != library_last_modified_time) {
		return true;
	}
#endif
	return false;
}

bool NativeExtensionLibraryLoader::library_exists() const {
	return FileAccess::exists(resource_path);
}

Error NativeExtensionLibraryLoader::parse_native_extension_file(const String &in_path) {
	resource_path = in_path;

	Ref<ConfigFile> config;
	config.instantiate();

	Error err = config->load(in_path);

	if (err != OK) {
		PRINT_ERROR(vformat("Error loading NativeExtension configuration file: '%s'.", in_path));
		return err;
	}

	PackedStringArray include_tags = config->get_value("configuration", "include_tags", PackedStringArray());
	PackedStringArray exclude_tags = config->get_value("configuration", "exclude_tags", PackedStringArray());
	std::function<bool(String)> has_tag = [](const String &in_feature) {
		return OS::get_singleton()->has_feature(in_feature);
	};
	if (include_tags.size()) {
		bool matches = false;
		for (const String &tag : include_tags) {
			matches = match_all_tags(tag.split(".", false), has_tag);
			if (matches) {
				break;
			}
		}
		if (!matches) {
			return ERR_SKIP;
		}
	}
	if (exclude_tags.size()) {
		for (const String &tag : exclude_tags) {
			if (match_all_tags(tag.split(".", false), has_tag)) {
				return ERR_SKIP;
			}
		}
	}

	if (!config->has_section_key("configuration", "entry_symbol")) {
		PRINT_ERROR(vformat("NativeExtension configuration file must contain a \"configuration/entry_symbol\" key: '%s'.", in_path));
		return ERR_INVALID_DATA;
	}

	entry_symbol = config->get_value("configuration", "entry_symbol");

	uint32_t compatibility_minimum[3] = { 0, 0, 0 };
	if (config->has_section_key("configuration", "compatibility_minimum")) {
		String compat_string = config->get_value("configuration", "compatibility_minimum");
		Vector<int> parts = compat_string.split_ints(".");
		for (int i = 0; i < parts.size(); i++) {
			if (i >= 3) {
				break;
			}
			if (parts[i] >= 0) {
				compatibility_minimum[i] = parts[i];
			}
		}
	} else {
		PRINT_ERROR(vformat("NativeExtension configuration file must contain a \"configuration/compatibility_minimum\" key: '%s'.", in_path));
		return ERR_INVALID_DATA;
	}

	if (compatibility_minimum[0] < 4 || (compatibility_minimum[0] == 4 && compatibility_minimum[1] == 0)) {
		PRINT_ERROR(vformat("NativeExtension's compatibility_minimum (%d.%d.%d) must be at least 4.1.0: %s", compatibility_minimum[0], compatibility_minimum[1], compatibility_minimum[2], in_path));
		return ERR_INVALID_DATA;
	}

	bool compatible = true;
	// Check version lexicographically.
	if (ORBLIT_VERSION_MAJOR != compatibility_minimum[0]) {
		compatible = ORBLIT_VERSION_MAJOR > compatibility_minimum[0];
	} else if (ORBLIT_VERSION_MINOR != compatibility_minimum[1]) {
#if ORBLIT_VERSION_MINOR
		compatible = ORBLIT_VERSION_MINOR > compatibility_minimum[1];
#else
		// An unsigned minimum is never below zero. This avoids a -Wtype-limits warning.
		compatible = false;
#endif
	} else {
		compatible = ORBLIT_VERSION_PATCH >= compatibility_minimum[2];
	}
	if (!compatible) {
		PRINT_ERROR(vformat("NativeExtension only compatible with Orblit version %d.%d.%d or later: %s, but your Orblit version is %d.%d.%d",
				compatibility_minimum[0], compatibility_minimum[1], compatibility_minimum[2], in_path,
				ORBLIT_VERSION_MAJOR, ORBLIT_VERSION_MINOR, ORBLIT_VERSION_PATCH));
		return ERR_INVALID_DATA;
	}

	// Optionally check maximum compatibility.
	if (config->has_section_key("configuration", "compatibility_maximum")) {
		uint32_t compatibility_maximum[3] = { 0, 0, 0 };
		String compat_string = config->get_value("configuration", "compatibility_maximum");
		Vector<int> parts = compat_string.split_ints(".");
		for (int i = 0; i < 3; i++) {
			if (i < parts.size() && parts[i] >= 0) {
				compatibility_maximum[i] = parts[i];
			} else {
				// If a version part is missing, set the maximum to an arbitrary high value.
				compatibility_maximum[i] = 9999;
			}
		}

		compatible = true;
		if (ORBLIT_VERSION_MAJOR != compatibility_maximum[0]) {
			compatible = ORBLIT_VERSION_MAJOR < compatibility_maximum[0];
		} else if (ORBLIT_VERSION_MINOR != compatibility_maximum[1]) {
			compatible = ORBLIT_VERSION_MINOR < compatibility_maximum[1];
		}
#if ORBLIT_VERSION_PATCH
		// #if check to avoid -Wtype-limits warning when 0.
		else {
			compatible = ORBLIT_VERSION_PATCH <= compatibility_maximum[2];
		}
#endif

		if (!compatible) {
			PRINT_ERROR(vformat("NativeExtension only compatible with Orblit version %s or earlier: %s, but your Orblit version is %d.%d.%d",
					compat_string, in_path, ORBLIT_VERSION_MAJOR, ORBLIT_VERSION_MINOR, ORBLIT_VERSION_PATCH));
			return ERR_INVALID_DATA;
		}
	}

	library_path = find_extension_library(in_path, config, has_tag);

	if (library_path.is_empty()) {
		const String os_arch = OS::get_singleton()->get_name().to_lower() + "." + Engine::get_singleton()->get_architecture_name();
		PRINT_ERROR(vformat("No NativeExtension library found for current OS and architecture (%s) in configuration file: %s", os_arch, in_path));
		return ERR_FILE_NOT_FOUND;
	}

	if (!library_path.is_resource_file() && !library_path.is_absolute_path()) {
		library_path = in_path.get_base_dir().path_join(library_path);
	}

#ifdef TOOLS_ENABLED
	is_reloadable = config->get_value("configuration", "reloadable", false);

	update_last_modified_time(
			FileAccess::get_modified_time(resource_path),
			FileAccess::get_modified_time(library_path));
#endif

	library_dependencies = find_extension_dependencies(in_path, config, [](const String &in_feature) { return OS::get_singleton()->has_feature(in_feature); });

	// Handle icons if any are specified.
	if (config->has_section("icons")) {
		Vector<String> keys = config->get_section_keys("icons");
		for (const String &key : keys) {
			String icon_path = config->get_value("icons", key);
			if (icon_path.is_relative_path()) {
				icon_path = in_path.get_base_dir().path_join(icon_path);
			}

			class_icon_paths[key] = icon_path;
		}
	}

	return OK;
}
