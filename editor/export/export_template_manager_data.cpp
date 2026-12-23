/**************************************************************************/
/*  export_template_manager_data.cpp                                      */

#include "core/io/dir_access.h"
#include "core/version.h"
#include "editor/export/editor_export.h"
#include "editor/export/export_template_manager.h"
#include "editor/export/export_template_rules.h"
#include "editor/file_system/editor_paths.h"
#include "scene/resources/texture.h"
#include "scene/ui/item_list.h"

HashMap<ExportTemplateManager::TemplateID, ExportTemplateManager::TemplateInfo> ExportTemplateManager::_make_template_data() {
	// One row for each template. The description is only marked for translation here. The tree translates it.
	struct Row {
		TemplateID id;
		String name;
		String description;
		PackedStringArray files;
	};
	const Row rows[] = {
		{ TemplateID::WINDOWS_X86_32, "Windows x86_32", TTRC("32-bit build for Microsoft Windows, including console wrapper."), { "windows_debug_x86_32.exe", "windows_debug_x86_32_console.exe", "windows_release_x86_32.exe", "windows_release_x86_32_console.exe" } },
		{ TemplateID::WINDOWS_X86_64, "Windows x86_64", TTRC("64-bit build for Microsoft Windows, including console wrapper and Direct3D 12 libraries."), { "windows_debug_x86_64.exe", "windows_debug_x86_64_console.exe", "windows_release_x86_64.exe", "windows_release_x86_64_console.exe", "D3D12Core.x86_64.dll", "d3d12SDKLayers.x86_64.dll" } },
		{ TemplateID::WINDOWS_ARM64, "Windows arm64", TTRC("64-bit build for Microsoft Windows on ARM architecture, including console wrapper."), { "windows_debug_arm64.exe", "windows_debug_arm64_console.exe", "windows_release_arm64.exe", "windows_release_arm64_console.exe" } },

		{ TemplateID::LINUX_X86_32, "Linux x86_32", TTRC("32-bit build for Linux systems."), { "linux_debug.x86_32", "linux_release.x86_32" } },
		{ TemplateID::LINUX_X86_64, "Linux x86_64", TTRC("64-bit build for Linux systems."), { "linux_debug.x86_64", "linux_release.x86_64" } },
		{ TemplateID::LINUX_ARM32, "Linux arm32", TTRC("32-bit build for Linux systems on ARM architecture."), { "linux_debug.arm32", "linux_release.arm32" } },
		{ TemplateID::LINUX_ARM64, "Linux arm64", TTRC("64-bit build for Linux systems on ARM architecture."), { "linux_debug.arm64", "linux_release.arm64" } },

		{ TemplateID::MACOS, "macOS", TTRC("Universal build for macOS."), { "macos.zip" } },

		{ TemplateID::WEB, "Web", TTRC("Regular web build with threading support. Threads improve performance, but require \"cross-origin isolated\" website to run."), { "web_debug.zip", "web_release.zip" } },
		{ TemplateID::WEB_EXTENSIONS, TTR("Web with Extensions"), TTRC("Web build with support for NativeExtensions. Only useful if you use NativeExtensions, otherwise it only increases build size."), { "web_dlink_debug.zip", "web_dlink_release.zip" } },
		{ TemplateID::WEB_NOTHREADS, TTR("Web Single-Threaded"), TTRC("Web build without threading support."), { "web_nothreads_debug.zip", "web_nothreads_release.zip" } },
		{ TemplateID::WEB_EXTENSIONS_NOTHREADS, TTR("Web with Extensions Single-Threaded"), TTRC("Web build with NativeExtension support and no threading support."), { "web_dlink_nothreads_debug.zip", "web_dlink_nothreads_release.zip" } },

		{ TemplateID::ANDROID, "Android", TTRC("Android APK template and source for Gradle builds."), { "android_debug.apk", "android_release.apk", "android_source.zip" } },

		{ TemplateID::IOS, "iOS", TTRC("Build for Apple's iOS."), { "ios.zip" } },
		{ TemplateID::VISIONOS, "visionOS", TTRC("Build for Apple's visionOS."), { "visionos.zip" } },

		{ TemplateID::ICU_DATA, TTR("ICU Data"), TTRC("Line breaking dictionaries for TextServer, used by certain languages."), { "icudt_orblit.dat" } },
	};

	HashMap<TemplateID, TemplateInfo> data;
	for (const Row &row : rows) {
		data[row.id] = TemplateInfo{ row.name, row.description, row.files };
	}
	return data;
}

void ExportTemplateManager::_initialize_template_data() {
	template_data = _make_template_data();

	// A platform lists its templates in the order they appear in the tree. Only the desktop,
	// mobile and web platforms have a group. The common files sit in no group and have no icon.
	struct Row {
		PlatformID id;
		String name;
		const char *icon_name;
		HashSet<TemplateID> templates;
		String group;
	};
	const Row rows[] = {
		{ PlatformID::WINDOWS, "Windows", "Windows Desktop", { TemplateID::WINDOWS_X86_32, TemplateID::WINDOWS_X86_64, TemplateID::WINDOWS_ARM64 }, TTR("Desktop", "Platform Group") },
		{ PlatformID::LINUX, "Linux", "Linux", { TemplateID::LINUX_X86_32, TemplateID::LINUX_X86_64, TemplateID::LINUX_ARM32, TemplateID::LINUX_ARM64 }, TTR("Desktop", "Platform Group") },
		{ PlatformID::MACOS, "macOS", "macOS", { TemplateID::MACOS }, TTR("Desktop", "Platform Group") },
		{ PlatformID::ANDROID, "Android", "Android", { TemplateID::ANDROID }, TTR("Mobile", "Platform Group") },
		{ PlatformID::IOS, "iOS", "iOS", { TemplateID::IOS }, TTR("Mobile", "Platform Group") },
		{ PlatformID::VISIONOS, "visionOS", "visionOS", { TemplateID::VISIONOS }, TTR("Mobile", "Platform Group") },
		{ PlatformID::WEB, "Web", "Web", { TemplateID::WEB, TemplateID::WEB_EXTENSIONS, TemplateID::WEB_NOTHREADS, TemplateID::WEB_EXTENSIONS_NOTHREADS }, TTR("Web", "Platform Group") },
		{ PlatformID::COMMON, TTR("Common"), nullptr, { TemplateID::ICU_DATA }, String() },
	};
	for (const Row &row : rows) {
		PlatformInfo info;
		info.name = row.name;
		if (row.icon_name) {
			info.icon = _get_platform_icon(row.icon_name);
		}
		info.templates = row.templates;
		info.group = row.group;
		platform_map[row.id] = info;
	}

	// The folder of this version exists from the start, so the list always shows it.
	DirAccess::make_dir_recursive_absolute(_get_template_folder_path(ORBLIT_VERSION_FULL_CONFIG));
	_update_version_list();
}

bool ExportTemplateManager::_is_template_folder(const String &in_folder) const {
	HashSet<String> known;
	for (const KeyValue<TemplateID, TemplateInfo> &entry : template_data) {
		for (const String &file : entry.value.file_list) {
			known.insert(file);
		}
	}
	return ExportTemplateRules::has_known_file(DirAccess::get_files_at(in_folder), known);
}

void ExportTemplateManager::_update_version_list() {
	String selected_before;
	if (version_list->get_current() > -1) {
		selected_before = version_list->get_item_text(version_list->get_current());
	}
	version_list->clear();

	Ref<DirAccess> templates_dir = DirAccess::open(EditorPaths::get_singleton()->get_export_templates_dir());
	RETURN_IF(templates_dir.is_null());

	// The version of this editor is always listed, and is chosen when nothing else was.
	int current_index = -1;
	for (const String &dir : templates_dir->get_directories()) {
		const bool is_current = dir == ORBLIT_VERSION_FULL_CONFIG;
		// Folders that hold no known template file are not versions of the editor.
		if (!is_current && !_is_template_folder(templates_dir->get_current_dir().path_join(dir))) {
			continue;
		}

		const int index = version_list->add_item(dir);
		version_list->set_item_metadata(index, dir);
		if (is_current) {
			version_list->set_item_custom_fg_color(index, theme_cache.current_version_color);
			current_index = index;
		} else if (dir == selected_before) {
			version_list->select(index);
		}
	}
	if (version_list->get_current() == -1) {
		version_list->select(current_index);
	}
}

String ExportTemplateManager::_get_template_folder_path(const String &in_version_arg) const {
	return EditorPaths::get_singleton()->get_export_templates_dir().path_join(in_version_arg);
}

Ref<Texture2D> ExportTemplateManager::_get_platform_icon(const String &in_platform_name) {
	EditorExport *exports = EditorExport::get_singleton();
	for (int i = 0; i < exports->get_export_platform_count(); i++) {
		Ref<EditorExportPlatform> platform = exports->get_export_platform(i);
		if (platform->get_name() == in_platform_name) {
			return platform->get_logo();
		}
	}
	return Ref<Texture2D>();
}

PackedStringArray ExportTemplateManager::get_template_files(const String &in_platform_name, const String &in_architecture) {
	// Only the templates the release archive holds. The key is the platform name, then the
	// preset's architecture where the file names depend on it.
	static const HashMap<String, TemplateID> template_ids = {
		{ "Windows Desktop/x86_64", TemplateID::WINDOWS_X86_64 },
		{ "Linux/x86_64", TemplateID::LINUX_X86_64 },
		{ "macOS", TemplateID::MACOS },
	};
	static const HashMap<TemplateID, TemplateInfo> data = _make_template_data();

	const TemplateID *id = template_ids.getptr(in_platform_name + "/" + in_architecture);
	if (!id) {
		id = template_ids.getptr(in_platform_name);
	}
	return id ? data[*id].file_list : PackedStringArray();
}
