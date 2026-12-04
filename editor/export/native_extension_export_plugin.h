/**************************************************************************/
/*  native_extension_export_plugin.h                                      */

#pragma once

#include "core/native_extension/native_extension_library_loader.h"
#include "editor/export/editor_export_plugin.h"

class NativeExtensionExportPlugin : public EditorExportPlugin {
	ORBLIT_SOFTCLASS(NativeExtensionExportPlugin, EditorExportPlugin);

protected:
	virtual void _export_file(const String &in_path, const String &in_type_arg, const HashSet<String> &in_features) override;
	virtual String get_name() const override { return "NativeExtension"; }
};

void NativeExtensionExportPlugin::_export_file(const String &in_path, const String &in_type_arg, const HashSet<String> &in_features) {
	if (in_type_arg != "NativeExtension") {
		return;
	}

	Ref<ConfigFile> config;
	config.instantiate();

	Error err = config->load(in_path);
	RETURN_IF_MSG(err, "Failed to load NativeExtension file: " + in_path);

	// Check whether this NativeExtension should be exported.
	bool android_aar_plugin = config->get_value("configuration", "android_aar_plugin", false);
	if (android_aar_plugin && in_features.has("android")) {
		// The native_extension configuration and Android .so files will be provided by the Android aar
		// plugin it's part of, so we abort here.
		skip();
		return;
	}

	PackedStringArray include_tags = config->get_value("configuration", "include_tags", PackedStringArray());
	PackedStringArray exclude_tags = config->get_value("configuration", "exclude_tags", PackedStringArray());
	std::function<bool(String)> has_tag = [in_features](const String &in_feature) {
		return in_features.has(in_feature);
	};
	if (include_tags.size()) {
		bool matches = false;
		for (const String &tag : include_tags) {
			if (!NativeExtensionLibraryLoader::match_all_tags(tag.split(".", false), has_tag)) {
				continue;
			}
			matches = true;
			break;
		}
		if (!matches) {
			return; // We can't skip() since the .oext file is referenced in the project settings.
		}
	}
	if (exclude_tags.size()) {
		for (const String &tag : exclude_tags) {
			if (NativeExtensionLibraryLoader::match_all_tags(tag.split(".", false), has_tag)) {
				return; // We can't skip() since the .oext file is referenced in the project settings.
			}
		}
	}

	RETURN_IF_MSG(!config->has_section_key("configuration", "entry_symbol"), "Failed to export NativeExtension file, missing entry symbol: " + in_path);

	String entry_symbol = config->get_value("configuration", "entry_symbol");

	HashSet<String> all_archs;
	all_archs.insert("x86_32");
	all_archs.insert("x86_64");
	all_archs.insert("arm32");
	all_archs.insert("arm64");
	all_archs.insert("rv64");
	all_archs.insert("ppc64");
	all_archs.insert("wasm32");
	all_archs.insert("loongarch64");
	all_archs.insert("universal");

	HashSet<String> archs;
	HashSet<String> features_wo_arch;
	Vector<String> features_vector;
	for (const String &tag : in_features) {
		if (all_archs.has(tag)) {
			archs.insert(tag);
		} else {
			features_wo_arch.insert(tag);
		}
		features_vector.append(tag);
	}

	if (archs.is_empty()) {
		archs.insert("unknown_arch"); // Not archs specified, still try to match.
	}

	HashSet<String> libs_added;
	struct FoundLibInfo {
		int count = 0;
		Vector<String> libs;
	};
	HashMap<String, FoundLibInfo> libs_found;
	for (const String &arch_tag : archs) {
		if (arch_tag != "universal") {
			libs_found[arch_tag] = FoundLibInfo();
		}
	}

	for (const String &arch_tag : archs) {
		PackedStringArray tags;
		String library_path = NativeExtensionLibraryLoader::find_extension_library(
				in_path, config, [features_wo_arch, arch_tag](const String &in_feature) { return features_wo_arch.has(in_feature) || (in_feature == arch_tag); }, &tags);

		if (libs_added.has(library_path)) {
			continue; // Universal library, already added for another arch, do not duplicate.
		}
		if (!library_path.is_empty()) {
			libs_added.insert(library_path);
			add_shared_object(library_path, tags);

			if (in_features.has("apple_embedded") && (library_path.ends_with(".a") || library_path.ends_with(".xcframework"))) {
				String additional_code = "extern void register_dynamic_symbol(char *name, void *address);\n"
										 "extern void add_apple_embedded_platform_init_callback(void (*cb)());\n"
										 "\n"
										 "extern \"C\" void $ENTRY();\n"
										 "void $ENTRY_init() {\n"
										 "  if (&$ENTRY) register_dynamic_symbol((char *)\"$ENTRY\", (void *)$ENTRY);\n"
										 "}\n"
										 "struct $ENTRY_struct {\n"
										 "  $ENTRY_struct() {\n"
										 "    add_apple_embedded_platform_init_callback($ENTRY_init);\n"
										 "  }\n"
										 "};\n"
										 "$ENTRY_struct $ENTRY_struct_instance;\n\n";
				additional_code = additional_code.replace("$ENTRY", entry_symbol);
				add_apple_embedded_platform_cpp_code(additional_code);

				String linker_flags = "-Wl,-U,_" + entry_symbol;
				add_apple_embedded_platform_linker_flags(linker_flags);
			}

			// Update found library info.
			if (arch_tag == "universal") {
				for (const String &sub_arch_tag : archs) {
					if (sub_arch_tag != "universal") {
						libs_found[sub_arch_tag].count++;
						libs_found[sub_arch_tag].libs.push_back(library_path);
					}
				}
			} else {
				libs_found[arch_tag].count++;
				libs_found[arch_tag].libs.push_back(library_path);
			}
		}

		Vector<SharedObject> dependencies_shared_objects = NativeExtensionLibraryLoader::find_extension_dependencies(
				in_path, config, [features_wo_arch, arch_tag](String in_feature) { return features_wo_arch.has(in_feature) || (in_feature == arch_tag); });
		for (const SharedObject &shared_object : dependencies_shared_objects) {
			_add_shared_object(shared_object);
		}
	}

	for (const KeyValue<String, FoundLibInfo> &E : libs_found) {
		if (E.value.count == 0) {
			if (get_export_platform().is_valid()) {
				get_export_platform()->add_message(EditorExportPlatform::EXPORT_MESSAGE_WARNING, TTR("NativeExtension"), vformat(TTR("No \"%s\" library found for NativeExtension: \"%s\". Possible feature flags for your platform: %s"), E.key, in_path, String(", ").join(features_vector)));
			}
		} else if (E.value.count > 1) {
			if (get_export_platform().is_valid()) {
				get_export_platform()->add_message(EditorExportPlatform::EXPORT_MESSAGE_WARNING, TTR("NativeExtension"), vformat(TTR("Multiple \"%s\" libraries found for NativeExtension: \"%s\": \"%s\"."), E.key, in_path, String(", ").join(E.value.libs)));
			}
		}
	}
}
