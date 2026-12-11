/**************************************************************************/
/*  apple_embedded_plugins.cpp                                            */

#include "editor/export/apple_embedded_spm.h"
#include "editor/export/editor_export.h"
#include "editor/export/editor_export_platform_apple_embedded.h"

// What plugins add to an export: enabled .gdip files in the project, and
// export plugins that run inside the editor.

namespace {

// The C++ that starts and stops each plugin and module with the app.
struct ApplePluginHooks {
	String declarations;
	String starts;
	String stops;

	void add(const String &in_comment, const String &in_start, const String &in_stop) {
		const String start_call = in_start + "();\n";
		const String stop_call = in_stop + "();\n";
		declarations += in_comment + "\n" + "extern void " + start_call + "extern void " + stop_call + "\n";
		starts += "\t" + start_call;
		stops += "\t" + stop_call;
	}

	[[nodiscard]] String source() const {
		return "\n// Orblit Plugins\n"
			   "void orblit_apple_embedded_plugins_initialize();\n"
			   "void orblit_apple_embedded_plugins_deinitialize();\n"
			   "// Exported Plugins\n\n" +
				declarations +
				"// Use Plugins\n"
				"void orblit_apple_embedded_plugins_initialize() {\n" +
				starts +
				"}\n\n"
				"void orblit_apple_embedded_plugins_deinitialize() {\n" +
				stops +
				"}\n";
	}
};

// Dependency paths, kept once per file name. Two plugins may ship the same one.
class AppleDependencyList final {
	HashSet<String> names;
	Vector<String> paths;

public:
	void add(const Vector<String> &in_paths) {
		for (const String &path : in_paths) {
			const String name = path.get_file();
			if (!names.has(name)) {
				names.insert(name);
				paths.push_back(path);
			}
		}
	}

	[[nodiscard]] const Vector<String> &get_paths() const { return paths; }
};

// Everything the enabled .gdip plugins bring, gathered before any of it is
// written so that duplicates are dropped once.
struct ApplePluginContributions {
	AppleDependencyList linked;
	AppleDependencyList embedded;
	Vector<String> files;
	HashSet<String> linker_flags;
	HashMap<String, String> plist; // A later plugin overrides an earlier value.
	ApplePluginHooks hooks;
};

void apple_add_plugin_plist(const PluginConfigAppleEmbedded &in_plugin, const Ref<EditorExportPreset> &in_preset, HashMap<String, String> &r_plist) {
	for (const KeyValue<String, PluginConfigAppleEmbedded::PlistItem> &entry : in_plugin.plist) {
		String value = entry.value.value;
		if (entry.value.type == PluginConfigAppleEmbedded::PlistItemType::STRING_INPUT) {
			const String typed = in_preset->get("plugins_plist/" + entry.key);
			value = "<string>" + typed + "</string>";
		}
		if (!entry.key.is_empty() && !value.is_empty()) {
			r_plist["<key>" + entry.key + "</key>"] = value;
		}
	}
}

void apple_add_plugin(const PluginConfigAppleEmbedded &in_plugin, const Ref<EditorExportPreset> &in_preset, ApplePluginContributions &r_added, Vector<String> &r_capabilities) {
	r_added.linked.add(in_plugin.linked_dependencies);
	r_added.linked.add(in_plugin.system_dependencies);
	r_added.embedded.add(in_plugin.embedded_dependencies);
	r_added.files.append_array(in_plugin.files_to_copy);

	for (const String &capability : in_plugin.capabilities) {
		if (!r_capabilities.has(capability)) {
			r_capabilities.push_back(capability);
		}
	}
	for (const String &flag : in_plugin.linker_flags) {
		r_added.linker_flags.insert(flag);
	}

	apple_add_plugin_plist(in_plugin, in_preset, r_added.plist);
	r_added.hooks.add("// Plugin: " + in_plugin.name, in_plugin.initialization_method, in_plugin.deinitialization_method);
}

// The leading space separates these from the flags already in the project.
String apple_quoted_linker_flags(const HashSet<String> &in_flags) {
	String joined = " ";
	for (const String &flag : in_flags) {
		if (!flag.is_empty()) {
			joined += " " + flag;
		}
	}
	return joined.replace("\"", "\\\"");
}

AppleSwiftPackages apple_wanted_swift_packages(const Vector<PluginConfigAppleEmbedded> &in_plugins) {
	AppleSwiftPackages wanted;
	for (const PluginConfigAppleEmbedded &plugin : in_plugins) {
		for (const PluginConfigAppleEmbedded::SPMPackage &package : plugin.spm_packages) {
			apple_want_swift_package(wanted, package.url, package.version, package.products);
		}
	}
	// Export plugins ask with add_apple_embedded_platform_spm_package().
	for (const Ref<EditorExportPlugin> &exporter : EditorExport::get_singleton()->get_export_plugins()) {
		for (const EditorExportPlugin::AppleEmbeddedSPMPackage &package : exporter->get_apple_embedded_platform_spm_packages()) {
			apple_want_swift_package(wanted, package.url, package.version, package.products);
		}
	}
	return wanted;
}

} // namespace

Error EditorExportPlatformAppleEmbedded::_export_apple_embedded_plugins(const AppleAssetSink &in_sink, AppleProjectConfig &r_config, const Vector<String> &in_module_libs, bool in_debug) {
	const Vector<PluginConfigAppleEmbedded> enabled = get_enabled_plugins(get_platform_name(), in_sink.preset);
	ApplePluginContributions added;
	Error err;

	for (const PluginConfigAppleEmbedded &plugin : enabled) {
		// Never embedded: a plugin binary is a static library, also when it
		// comes as an .xcframework.
		const String binary_file = plugin.binary.get_file();
		err = _copy_asset(in_sink, PluginConfigAppleEmbedded::get_plugin_main_binary(plugin, in_debug), APPLE_LINKED_FRAMEWORK, &binary_file);
		RETURN_VALUE_IF(err != OK, err);
		apple_add_plugin(plugin, in_sink.preset, added, r_config.capabilities);
	}

	// Modules that ship as their own library are started like plugins.
	for (const String &lib_name : in_module_libs) {
		added.hooks.add("// Module: " + lib_name, "register_" + lib_name + "_external_module", "unregister_" + lib_name + "_external_module");
		in_sink.assets.push_back({ in_sink.out_dir.get_file().get_basename() + "_" + lib_name + ".xcframework", APPLE_LINKED_FRAMEWORK });
	}

	for (const KeyValue<String, String> &entry : added.plist) {
		r_config.plist_content += entry.key + entry.value + "\n";
	}

	err = _export_additional_assets(in_sink, added.linked.get_paths(), APPLE_LINKED_FRAMEWORK);
	RETURN_VALUE_IF(err != OK, err);
	err = _export_additional_assets(in_sink, added.embedded.get_paths(), APPLE_EMBEDDED_FRAMEWORK);
	RETURN_VALUE_IF(err != OK, err);
	err = _export_additional_assets(in_sink, added.files, APPLE_RESOURCE);
	RETURN_VALUE_IF(err != OK, err);

	r_config.cpp_code += added.hooks.source();
	r_config.linker_flags += apple_quoted_linker_flags(added.linker_flags);
	apple_write_swift_packages(apple_wanted_swift_packages(enabled), r_config);
	return OK;
}

Vector<String> EditorExportPlatformAppleEmbedded::list_plugin_config_files(const String &in_path, bool in_check_directories) {
	Vector<String> found;
	const Ref<DirAccess> dir = DirAccess::open(in_path);
	if (dir.is_null()) {
		return found;
	}

	dir->list_dir_begin();
	for (String name = dir->get_next(); !name.is_empty(); name = dir->get_next()) {
		if (name == "." || name == ".." || dir->current_is_hidden()) {
			continue;
		}
		if (!dir->current_is_dir()) {
			if (name.ends_with(PluginConfigAppleEmbedded::PLUGIN_CONFIG_EXT)) {
				found.push_back(name);
			}
		} else if (in_check_directories) {
			// One level only: a plugin is a folder, not a tree of them.
			for (const String &nested : list_plugin_config_files(in_path.path_join(name), false)) {
				found.push_back(name.path_join(nested));
			}
		}
	}
	dir->list_dir_end();
	return found;
}

Vector<PluginConfigAppleEmbedded> EditorExportPlatformAppleEmbedded::get_plugins(const String &in_platform_name) {
	Vector<PluginConfigAppleEmbedded> loaded;
	const String plugins_dir = ProjectSettings::get_singleton()->get_resource_path().path_join(in_platform_name + "/plugins");
	if (!DirAccess::exists(plugins_dir)) {
		return loaded;
	}

	Ref<ConfigFile> config_file;
	config_file.instantiate();
	for (const String &name : list_plugin_config_files(plugins_dir, true)) {
		const PluginConfigAppleEmbedded config = PluginConfigAppleEmbedded::load_plugin_config(config_file, plugins_dir.path_join(name));
		if (config.valid_config) {
			loaded.push_back(config);
		} else {
			print_error("Invalid plugin config file " + name);
		}
	}
	return loaded;
}

Vector<PluginConfigAppleEmbedded> EditorExportPlatformAppleEmbedded::get_enabled_plugins(const String &in_platform_name, const Ref<EditorExportPreset> &in_preset) {
	Vector<PluginConfigAppleEmbedded> enabled;
	for (const PluginConfigAppleEmbedded &plugin : get_plugins(in_platform_name)) {
		if (in_preset->get("plugins/" + plugin.name)) {
			enabled.push_back(plugin);
		}
	}
	return enabled;
}
