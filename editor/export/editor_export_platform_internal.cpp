/**************************************************************************/
/*  editor_export_platform_internal.cpp                                   */

// Files an export carries without the preset choosing them.

#include "core/config/project_settings.h"
#include "core/io/file_access.h"
#include "core/io/resource_loader.h"
#include "core/io/resource_uid.h"
#include "core/native_extension/native_extension.h"
#include "core/string/translation.h"
#include "core/version.h"
#include "editor/export/editor_export_platform.h"
#include "editor/file_system/editor_paths.h"
#include "systems/text/text_system.h"

namespace {

// Translations in complex scripts need the text server's data, and so can the fallback.
bool needs_text_data(const Ref<EditorExportPreset> &in_preset) {
	if (EditorExportPlatform::get_project_setting(in_preset, "internationalization/locale/include_text_system_data")) {
		return true;
	}
	const Vector<String> translations = EditorExportPlatform::get_project_setting(in_preset, "internationalization/locale/translations");
	for (const String &path : translations) {
		const Ref<Translation> translation = ResourceLoader::load(path);
		if (translation.is_valid() && TS->is_locale_using_support_data(translation->get_locale())) {
			return true;
		}
	}
	return TS->is_locale_using_support_data(EditorExportPlatform::get_project_setting(in_preset, "internationalization/locale/fallback"));
}

// The folder of the export template that will run the game.
String template_folder(const Ref<EditorExportPreset> &in_preset, bool in_debug) {
	const StringName option = in_debug ? "custom_template/debug" : "custom_template/release";
	if (in_preset.is_valid() && in_preset->has(option) && in_preset->get(option) != "") {
		return String(in_preset->get(option)).get_base_dir();
	}
	return EditorPaths::get_singleton()->get_export_templates_dir().path_join(ORBLIT_VERSION_FULL_CONFIG);
}

// The project's own data file wins, then the one beside the export template,
// then the editor's. Empty when the chosen one has nothing in it.
Vector<uint8_t> find_text_data(EditorExportPlatform &in_platform, const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_name) {
	const String own_file = "res://" + in_name;
	if (FileAccess::exists(own_file)) {
		const Vector<uint8_t> data = FileAccess::get_file_as_bytes(own_file);
		if (!data.is_empty()) {
			in_platform.add_message(EditorExportPlatform::EXPORT_MESSAGE_INFO, TTR("Export"), TTR("Using user provided text server data, text display in the exported project might be broken if export template was built with different ICU version!"));
		}
		return data;
	}

	const String beside_template = template_folder(in_preset, in_debug).path_join(in_name);
	if (FileAccess::exists(beside_template)) {
		const Vector<uint8_t> data = FileAccess::get_file_as_bytes(beside_template);
		if (!data.is_empty()) {
			print_line("Using text server data from export templates.");
		}
		return data;
	}

	const Vector<uint8_t> data = TS->get_support_data();
	if (!data.is_empty()) {
		in_platform.add_message(EditorExportPlatform::EXPORT_MESSAGE_INFO, TTR("Export"), TTR("Using editor embedded text server data, text display in the exported project might be broken if export template was built with different ICU version!"));
	}
	return data;
}

} // namespace

Dictionary EditorExportPlatform::get_internal_export_files(const Ref<EditorExportPreset> &in_preset, bool in_debug) {
	Dictionary files;
	if (!TS->has_feature(TextSystem::FEATURE_USE_SUPPORT_DATA) || !needs_text_data(in_preset)) {
		return files;
	}
	const String name = TS->get_support_data_filename();
	if (name.is_empty()) {
		return files;
	}

	const Vector<uint8_t> data = find_text_data(*this, in_preset, in_debug, name);
	if (data.is_empty()) {
		add_message(EXPORT_MESSAGE_WARNING, TTR("Export"), TTR("Missing text server data, text display in the exported project might be broken!"));
	} else {
		files["res://" + name] = data;
	}
	return files;
}

Vector<String> EditorExportPlatform::get_forced_export_files(const Ref<EditorExportPreset> &in_preset) {
	Vector<String> files = { ProjectSettings::get_singleton()->get_global_class_list_path() };

	// The boot code reads these two by path.
	for (const char *setting : { "application/config/icon", "application/boot_splash/image" }) {
		const String image = ResourceUID::ensure_path(get_project_setting(in_preset, setting));
		if (!image.is_empty() && FileAccess::exists(image) && !files.has(image)) {
			files.push_back(image);
		}
	}

	const String extension_list = NativeExtension::get_extension_list_config_file();
	if (FileAccess::exists(extension_list)) {
		files.push_back(extension_list);
	}
	return files;
}
