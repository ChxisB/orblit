/**************************************************************************/
/*  plugin_config_apple_embedded.cpp                                      */

#include "plugin_config_apple_embedded.h"

#include "core/config/project_settings.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"

// The type a plist key names after its colon.
static const struct {
	const char *suffix;
	PluginConfigAppleEmbedded::PlistItemType type;
} PLIST_TYPES[] = {
	{ "string", PluginConfigAppleEmbedded::STRING },
	{ "integer", PluginConfigAppleEmbedded::INTEGER },
	{ "boolean", PluginConfigAppleEmbedded::BOOLEAN },
	{ "raw", PluginConfigAppleEmbedded::RAW },
	{ "string_input", PluginConfigAppleEmbedded::STRING_INPUT },
};

// The build of a library meant for one target, such as "name.debug.a".
static String _variant_path(const String &in_binary, const char *in_target) {
	const String name = in_binary.get_basename().get_file() + "." + in_target + "." + in_binary.get_extension();
	return in_binary.get_base_dir().path_join(name);
}

// A static library is a file and a framework bundle is a folder.
static bool _is_library(const String &in_extension, const String &in_path) {
	return (in_extension == "a" && FileAccess::exists(in_path)) ||
			(in_extension == "xcframework" && DirAccess::exists(in_path));
}

String PluginConfigAppleEmbedded::resolve_local_dependency_path(const String &in_config_dir, const String &in_path) {
	if (in_path.is_empty() || in_path.is_absolute_path()) {
		return in_path;
	}
	const String project_dir = ProjectSettings::get_singleton()->globalize_path("res://");
	return in_config_dir.path_join(in_path).replace(project_dir, "res://");
}

String PluginConfigAppleEmbedded::resolve_system_dependency_path(const String &in_path) {
	if (in_path.is_empty() || in_path.is_absolute_path()) {
		return in_path;
	}
	return String("/System/Library/Frameworks").path_join(in_path);
}

Vector<String> PluginConfigAppleEmbedded::resolve_local_dependencies(const String &in_config_dir, const Vector<String> &in_paths) {
	Vector<String> resolved;
	for (const String &path : in_paths) {
		if (!path.is_empty()) {
			resolved.push_back(resolve_local_dependency_path(in_config_dir, path));
		}
	}
	return resolved;
}

Vector<String> PluginConfigAppleEmbedded::resolve_system_dependencies(const Vector<String> &in_paths) {
	Vector<String> resolved;
	for (const String &path : in_paths) {
		if (!path.is_empty()) {
			resolved.push_back(resolve_system_dependency_path(path));
		}
	}
	return resolved;
}

bool PluginConfigAppleEmbedded::validate_plugin(PluginConfigAppleEmbedded &io_plugin) {
	if (io_plugin.name.is_empty() || io_plugin.binary.is_empty() || io_plugin.initialization_method.is_empty() || io_plugin.deinitialization_method.is_empty()) {
		return false;
	}

	const String extension = io_plugin.binary.get_extension().to_lower();
	if (_is_library(extension, io_plugin.binary)) {
		io_plugin.valid_config = true;
		io_plugin.supports_targets = false;
	} else if (_is_library(extension, _variant_path(io_plugin.binary, "release")) && _is_library(extension, _variant_path(io_plugin.binary, "debug"))) {
		io_plugin.valid_config = true;
		io_plugin.supports_targets = true;
	}
	return io_plugin.valid_config;
}

String PluginConfigAppleEmbedded::get_plugin_main_binary(const PluginConfigAppleEmbedded &in_plugin, bool in_debug) {
	if (!in_plugin.supports_targets) {
		return in_plugin.binary;
	}
	return _variant_path(in_plugin.binary, in_debug ? "debug" : "release");
}

uint64_t PluginConfigAppleEmbedded::get_plugin_modification_time(const PluginConfigAppleEmbedded &in_plugin, const String &in_config_path) {
	const uint64_t config_time = FileAccess::get_modified_time(in_config_path);
	if (!in_plugin.supports_targets) {
		return MAX(config_time, FileAccess::get_modified_time(in_plugin.binary));
	}
	const uint64_t release_time = FileAccess::get_modified_time(_variant_path(in_plugin.binary, "release"));
	const uint64_t debug_time = FileAccess::get_modified_time(_variant_path(in_plugin.binary, "debug"));
	return MAX(config_time, MAX(release_time, debug_time));
}

static PluginConfigAppleEmbedded::SPMPackage _read_package(const Dictionary &in_entry) {
	PluginConfigAppleEmbedded::SPMPackage package;
	package.url = in_entry.get("url", String());
	package.version = in_entry.get("version", String());
	const Array products = in_entry.get("products", Array());
	for (int i = 0; i < products.size(); i++) {
		package.products.push_back(products[i]);
	}
	return package;
}

static void _read_dependencies(const Ref<ConfigFile> &in_file, const String &in_config_dir, PluginConfigAppleEmbedded &r_plugin) {
	const String section = PluginConfigAppleEmbedded::DEPENDENCIES_SECTION;
	if (!in_file->has_section(section)) {
		return;
	}
	auto list = [&](const char *in_key) -> Vector<String> {
		return in_file->get_value(section, in_key, Vector<String>());
	};
	r_plugin.linked_dependencies = PluginConfigAppleEmbedded::resolve_local_dependencies(in_config_dir, list(PluginConfigAppleEmbedded::DEPENDENCIES_LINKED_KEY));
	r_plugin.embedded_dependencies = PluginConfigAppleEmbedded::resolve_local_dependencies(in_config_dir, list(PluginConfigAppleEmbedded::DEPENDENCIES_EMBEDDED_KEY));
	r_plugin.system_dependencies = PluginConfigAppleEmbedded::resolve_system_dependencies(list(PluginConfigAppleEmbedded::DEPENDENCIES_SYSTEM_KEY));
	r_plugin.files_to_copy = PluginConfigAppleEmbedded::resolve_local_dependencies(in_config_dir, list(PluginConfigAppleEmbedded::DEPENDENCIES_FILES_KEY));
	r_plugin.capabilities = list(PluginConfigAppleEmbedded::DEPENDENCIES_CAPABILITIES_KEY);
	r_plugin.linker_flags = list(PluginConfigAppleEmbedded::DEPENDENCIES_LINKER_FLAGS);

	const Array packages = in_file->get_value(section, PluginConfigAppleEmbedded::DEPENDENCIES_SPM_PACKAGES_KEY, Array());
	for (int i = 0; i < packages.size(); i++) {
		r_plugin.spm_packages.push_back(_read_package(packages[i]));
	}
}

// Splits "name" or "name:type". A key without a type holds a string.
static PluginConfigAppleEmbedded::PlistItemType _plist_type(const String &in_key, String &r_name) {
	const Vector<String> parts = in_key.split(":");
	if (parts.size() > 2) {
		return PluginConfigAppleEmbedded::UNKNOWN;
	}
	r_name = parts[0];
	if (parts.size() == 1) {
		return PluginConfigAppleEmbedded::STRING;
	}
	const String suffix = parts[1].to_lower();
	for (const auto &entry : PLIST_TYPES) {
		if (suffix == entry.suffix) {
			return entry.type;
		}
	}
	return PluginConfigAppleEmbedded::UNKNOWN;
}

// The value as it goes into Info.plist. Raw and input values are used as written.
static String _plist_value(const Ref<ConfigFile> &in_file, const String &in_key, PluginConfigAppleEmbedded::PlistItemType in_type) {
	const String section = PluginConfigAppleEmbedded::PLIST_SECTION;
	if (in_type == PluginConfigAppleEmbedded::INTEGER) {
		const int number = in_file->get_value(section, in_key, 0);
		return "<integer>" + itos(number) + "</integer>";
	}
	if (in_type == PluginConfigAppleEmbedded::BOOLEAN) {
		const bool is_on = in_file->get_value(section, in_key, false);
		return is_on ? "<true/>" : "<false/>";
	}
	const String text = in_file->get_value(section, in_key, String());
	return in_type == PluginConfigAppleEmbedded::STRING ? "<string>" + text + "</string>" : text;
}

static void _read_plist(const Ref<ConfigFile> &in_file, PluginConfigAppleEmbedded &r_plugin) {
	const String section = PluginConfigAppleEmbedded::PLIST_SECTION;
	if (!in_file->has_section(section)) {
		return;
	}
	for (const String &key : in_file->get_section_keys(section)) {
		String name;
		const PluginConfigAppleEmbedded::PlistItemType type = _plist_type(key, name);
		if (!name.is_empty() && type != PluginConfigAppleEmbedded::UNKNOWN) {
			r_plugin.plist[name] = PluginConfigAppleEmbedded::PlistItem{ type, _plist_value(in_file, key, type) };
		}
	}
}

PluginConfigAppleEmbedded PluginConfigAppleEmbedded::load_plugin_config(const Ref<ConfigFile> &in_file, const String &in_path) {
	PluginConfigAppleEmbedded plugin;
	if (in_file.is_null()) {
		return plugin;
	}
	in_file->clear();
	if (in_file->load(in_path) != OK) {
		return plugin;
	}

	const String config_dir = in_path.get_base_dir();
	plugin.name = in_file->get_value(CONFIG_SECTION, CONFIG_NAME_KEY, String());
	plugin.initialization_method = in_file->get_value(CONFIG_SECTION, CONFIG_INITIALIZE_KEY, String());
	plugin.deinitialization_method = in_file->get_value(CONFIG_SECTION, CONFIG_DEINITIALIZE_KEY, String());
	plugin.binary = resolve_local_dependency_path(config_dir, in_file->get_value(CONFIG_SECTION, CONFIG_BINARY_KEY, String()));
	_read_dependencies(in_file, config_dir, plugin);
	_read_plist(in_file, plugin);

	if (validate_plugin(plugin)) {
		plugin.last_updated = get_plugin_modification_time(plugin, in_path);
	}
	return plugin;
}
