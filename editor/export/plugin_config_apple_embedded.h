/**************************************************************************/
/*  plugin_config_apple_embedded.h                                        */

#pragma once

#include "core/io/config_file.h"
#include "core/string/ustring.h"

// What a .gdip file says about a plugin for Apple embedded platforms.
//
// [config] is required: name, binary, initialization and deinitialization.
// The binary is a .a library or an .xcframework. It may instead exist as a
// .release and a .debug build.
// [dependencies] is optional. linked libraries are linked, embedded ones are also
// copied into the app, system ones come from the OS. files are copied into the
// app. capabilities go to UIRequiredDeviceCapabilities in Info.plist. spm_packages
// lists Swift packages as url, version and products.
// [plist] is optional. Each "name:type" key is added to Info.plist. The types are
// string, integer, boolean, raw and string_input.
struct PluginConfigAppleEmbedded {
	inline static const char *PLUGIN_CONFIG_EXT = ".gdip";

	inline static const char *CONFIG_SECTION = "config";
	inline static const char *CONFIG_NAME_KEY = "name";
	inline static const char *CONFIG_BINARY_KEY = "binary";
	inline static const char *CONFIG_INITIALIZE_KEY = "initialization";
	inline static const char *CONFIG_DEINITIALIZE_KEY = "deinitialization";

	inline static const char *DEPENDENCIES_SECTION = "dependencies";
	inline static const char *DEPENDENCIES_LINKED_KEY = "linked";
	inline static const char *DEPENDENCIES_EMBEDDED_KEY = "embedded";
	inline static const char *DEPENDENCIES_SYSTEM_KEY = "system";
	inline static const char *DEPENDENCIES_CAPABILITIES_KEY = "capabilities";
	inline static const char *DEPENDENCIES_FILES_KEY = "files";
	inline static const char *DEPENDENCIES_LINKER_FLAGS = "linker_flags";
	inline static const char *DEPENDENCIES_SPM_PACKAGES_KEY = "spm_packages";

	inline static const char *PLIST_SECTION = "plist";

	enum PlistItemType {
		UNKNOWN,
		STRING,
		INTEGER,
		BOOLEAN,
		RAW,
		STRING_INPUT,
	};

	struct PlistItem {
		PlistItemType type;
		String value;
	};

	struct SPMPackage {
		String url;
		String version;
		Vector<String> products;
	};

	// Set to true when the config file is properly loaded.
	bool valid_config = false;
	bool supports_targets = false;
	// Unix timestamp of last change to this plugin.
	uint64_t last_updated = 0;

	// Required config section
	String name;
	String binary;
	String initialization_method;
	String deinitialization_method;

	// Optional dependencies section
	Vector<String> linked_dependencies;
	Vector<String> embedded_dependencies;
	Vector<String> system_dependencies;

	Vector<String> files_to_copy;
	Vector<String> capabilities;

	Vector<String> linker_flags;

	// Optional spm_dependencies section.
	Vector<SPMPackage> spm_packages;

	// Optional plist section
	// String value is default value.
	// Currently supports `string`, `boolean`, `integer`, `raw`, `string_input` types
	// <name>:<type> = <value>
	HashMap<String, PlistItem> plist;

	// Relative paths are taken from the config's folder, and written as res:// paths
	// when they lie inside the project.
	static String resolve_local_dependency_path(const String &in_config_dir, const String &in_path);
	// Relative paths are system frameworks.
	static String resolve_system_dependency_path(const String &in_path);
	// The list forms drop empty entries.
	static Vector<String> resolve_local_dependencies(const String &in_config_dir, const Vector<String> &in_paths);
	static Vector<String> resolve_system_dependencies(const Vector<String> &in_paths);

	// Marks the plugin valid when its names are set and its binary exists.
	static bool validate_plugin(PluginConfigAppleEmbedded &io_plugin);
	static String get_plugin_main_binary(const PluginConfigAppleEmbedded &in_plugin, bool in_debug);
	// The newest of the config and its binaries, as a Unix time.
	static uint64_t get_plugin_modification_time(const PluginConfigAppleEmbedded &in_plugin, const String &in_config_path);
	static PluginConfigAppleEmbedded load_plugin_config(const Ref<ConfigFile> &in_file, const String &in_path);
};
