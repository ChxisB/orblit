/**************************************************************************/
/*  export_template_manager.cpp                                           */

#include "export_template_manager.h"

#include "core/config/engine.h"
#include "core/error/error_list.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/json.h"
#include "core/io/marshalls.h"
#include "core/io/zip_io.h"
#include "core/object/callable_mp.h"
#include "core/os/os.h"
#include "core/version.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/export/editor_export.h"
#include "editor/file_system/editor_file_system.h"
#include "editor/file_system/editor_paths.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/editor_bottom_panel.h"
#include "editor/widgets/editor_file_dialog.h"
#include "editor/widgets/progress_dialog.h"
#include "scene/resources/texture.h"
#include "scene/ui/box_container.h"
#include "scene/ui/button.h"
#include "scene/ui/item_list.h"
#include "scene/ui/label.h"
#include "scene/ui/link_button.h"
#include "scene/ui/option_button.h"
#include "scene/ui/split_container.h"
#include "scene/ui/tree.h"
#include "systems/display/display_system.h"
#include "systems/rendering/rendering_system.h"

#include "modules/modules_enabled.gen.h" // IWYU pragma: keep. For mono.

void ExportTemplateManager::_request_mirrors() {
	mirrors_list->clear();
	mirrors_empty = true;
	_update_install_button();

	// Downloadable export templates are only available for stable and official alpha/beta/RC builds
	// (which always have a number following their status, e.g. "alpha1").
	// Therefore, don't display download-related features when using a development version
	// (whose builds aren't numbered).
	if (!strcmp(ORBLIT_VERSION_STATUS, "dev") || !strcmp(ORBLIT_VERSION_STATUS, "beta") || !strcmp(ORBLIT_VERSION_STATUS, "rc")) {
		_set_empty_mirror_list();
		mirrors_list->set_tooltip_text(TTRC("Official export templates aren't available for development builds."));
#ifdef REAL_T_IS_DOUBLE
	} else if (true) {
		_set_empty_mirror_list();
		mirrors_list->set_tooltip_text(TTRC("Official export templates aren't available for double-precision builds."));
#endif
	} else if (!_is_online()) {
		mirrors_list->set_tooltip_text(TTRC("Template downloading is disabled in offline mode."));
	} else {
		mirrors_list->set_tooltip_text(String());
	}

	if (mirrors_list->get_tooltip_text().is_empty()) {
		const String mirrors_metadata_url = vformat(ORBLIT_VERSION_WEBSITE "/mirrorlist/%s.json", ORBLIT_VERSION_FULL_CONFIG);
		mirrors_requester->request(mirrors_metadata_url);
	}
}

void ExportTemplateManager::_mirrors_request_completed(int in_result, int in_response_code, const PackedStringArray &in_headers, const PackedByteArray &in_body) {
	mirrors_list->clear();

	if (in_result != HTTPRequest::RESULT_SUCCESS || in_response_code != HTTPClient::RESPONSE_OK) {
		String error = TTR("Error getting the list of mirrors.") + "\n";
		if (in_result == HTTPRequest::RESULT_SUCCESS && in_response_code == HTTPClient::RESPONSE_NOT_FOUND) {
			// Response successful, but wrong address.
			error += TTR("No mirrors found for this version. Template download is only available for official releases.");
		} else {
			error += vformat(TTR("Result: %d\nResponse code: %d"), in_result, in_response_code);
		}
		EditorNode::get_singleton()->show_warning(error);
		_set_empty_mirror_list();
		return;
	}

	String response_json = String::utf8((const char *)in_body.ptr(), in_body.size());

	JSON json;
	Error err = json.parse(response_json);
	if (err != OK) {
		EditorNode::get_singleton()->show_warning(TTR("Error parsing JSON with the list of mirrors. Please report this issue!"));
		_set_empty_mirror_list();
		return;
	}

	bool mirrors_available = false;

	Dictionary mirror_data = json.get_data();
	if (mirror_data.has("mirrors")) {
		Array mirrors = mirror_data["mirrors"];
		for (const Variant &mirror : mirrors) {
			Dictionary m = mirror;
			CONTINUE_IF(!m.has("url") || !m.has("name"));

			mirrors_list->add_item(m["name"]);
			mirrors_list->set_item_metadata(-1, m["url"]);

			mirrors_available = true;
		}
		// Hard-coded for translation. Should match the up-to-date list of mirrors.
		// TTR("Official Releases mirror")
	}
	if (!mirrors_available) {
		_set_empty_mirror_list();
	} else {
		mirrors_list->set_disabled(false);
		open_mirror->set_disabled(false);
		mirrors_empty = false;

		_update_install_button();
		if (!is_downloading()) {
			// Some tree buttons won't show until mirrors are loaded.
			_update_template_tree();
		}
	}
}

void ExportTemplateManager::_set_empty_mirror_list() {
	mirrors_list->add_item(TTRC("No mirrors"));
	mirrors_list->set_disabled(true);
	open_mirror->set_disabled(true);
	mirrors_empty = true;
	_update_install_button();
}

String ExportTemplateManager::_get_current_mirror_url() const {
	return mirrors_list->get_item_metadata(mirrors_list->get_selected());
}

void ExportTemplateManager::_update_online_mode() {
	offline_container->set_visible((int)GET_EDITOR_SETTING("network/connection/network_mode") == EditorSettings::NETWORK_OFFLINE);

	if (_is_online()) {
		_update_install_button();
	} else {
		mirrors_list->clear();
		_set_empty_mirror_list();
	}
}

bool ExportTemplateManager::_is_online() const {
	return !offline_container->is_visible();
}

void ExportTemplateManager::_force_online_mode() {
	EditorSettings::get_singleton()->set_setting("network/connection/network_mode", EditorSettings::NETWORK_ONLINE);
	EditorSettings::get_singleton()->notify_changes();
	EditorSettings::get_singleton()->save();

	_update_online_mode();
	_request_mirrors();
}

void ExportTemplateManager::_open_mirror() {
	OS::get_singleton()->shell_open(_get_current_mirror_url());
}

void ExportTemplateManager::_delete_all() {
	item_to_delete = installed_templates_tree->get_root();
	confirm_delete->set_text(TTRC("Remove all installed template files? (Cannot be undone.)\nDepending on your filesystem configuration, the files will either be moved to the system trash or deleted permanently."));
	confirm_delete->popup_centered();
}

void ExportTemplateManager::_delete_confirmed() {
	_delete_file(item_to_delete);

	const String selected_version = version_list->get_item_text(version_list->get_current());
	if (selected_version != ORBLIT_VERSION_FULL_CONFIG) {
		// Deleting all installed templates removes the version from list.
		_update_version_list();
	}
	_update_template_tree();
	item_to_delete = nullptr;
}

void ExportTemplateManager::_delete_file(const TreeItem *in_item) {
	if (_item_is_file(in_item)) {
		const String selected_version = version_list->get_item_text(version_list->get_current());
		const String full_path = _get_template_folder_path(selected_version).path_join(in_item->get_text(0));

		if (FileAccess::exists(full_path)) {
			OS::get_singleton()->move_to_trash(full_path);
		}
		file_metadata.erase(in_item->get_text(0));
	} else {
		for (TreeItem *child = in_item->get_first_child(); child; child = child->get_next()) {
			_delete_file(child);
		}
	}
}

void ExportTemplateManager::_tpz_file_selected(const String &in_file) {
	Ref<FileAccess> io_fa;
	zlib_filefunc_def io = zipio_create_io(&io_fa);

	unzFile pkg = unzOpen2(in_file.utf8().get_data(), &io);
	if (!pkg) {
		EditorNode::get_singleton()->show_warning(TTR("Can't open the export templates file."));
		return;
	}
	int ret = unzGoToFirstFile(pkg);

	// Count them and find version.
	int fc = 0;
	String version;
	String contents_dir;

	while (ret == UNZ_OK) {
		unz_file_info info;
		char fname[16384];
		ret = unzGetCurrentFileInfo(pkg, &info, fname, 16384, nullptr, 0, nullptr, 0);
		if (ret != UNZ_OK) {
			break;
		}

		String file = String::utf8(fname);

		// Skip the __MACOSX directory created by macOS's built-in file zipper.
		if (file.begins_with("__MACOSX")) {
			ret = unzGoToNextFile(pkg);
			continue;
		}

		if (file.ends_with("version.txt")) {
			Vector<uint8_t> uncomp_data;
			uncomp_data.resize(info.uncompressed_size);

			// Read.
			unzOpenCurrentFile(pkg);
			ret = unzReadCurrentFile(pkg, uncomp_data.ptrw(), uncomp_data.size());
			BREAK_IF_MSG(ret < 0, vformat("An error occurred while attempting to read from file: %s. This file will not be used.", file));
			unzCloseCurrentFile(pkg);

			String data_str = String::utf8((const char *)uncomp_data.ptr(), uncomp_data.size());
			data_str = data_str.strip_edges();

			// Version number should be of the form major.minor[.patch].status[.module_config]
			// so it can in theory have 3 or more slices.
			if (data_str.get_slice_count(".") < 3) {
				EditorNode::get_singleton()->show_warning(vformat(TTR("Invalid version.txt format inside the export templates file: %s."), data_str));
				unzClose(pkg);
				return;
			}

			version = data_str;
			contents_dir = file.get_base_dir().trim_suffix("/").trim_suffix("\\");
		}

		if (file.get_file().size() != 0) {
			fc++;
		}

		ret = unzGoToNextFile(pkg);
	}

	if (version.is_empty()) {
		EditorNode::get_singleton()->show_warning(TTR("No version.txt found inside the export templates file."));
		unzClose(pkg);
		return;
	}

	Ref<DirAccess> d = DirAccess::create(DirAccess::ACCESS_FILESYSTEM);
	String template_path = EditorPaths::get_singleton()->get_export_templates_dir().path_join(version);
	Error err = d->make_dir_recursive(template_path);
	if (err != OK) {
		EditorNode::get_singleton()->show_warning(TTR("Error creating path for extracting templates:") + "\n" + template_path);
		unzClose(pkg);
		return;
	}

	EditorProgress ep("export_tpz", TTR("Extracting Export Templates"), fc);

	fc = 0;
	ret = unzGoToFirstFile(pkg);
	while (ret == UNZ_OK) {
		// Get filename.
		unz_file_info info;
		char fname[16384];
		ret = unzGetCurrentFileInfo(pkg, &info, fname, 16384, nullptr, 0, nullptr, 0);
		if (ret != UNZ_OK) {
			break;
		}

		if (String::utf8(fname).ends_with("/")) {
			// File is a directory, ignore it.
			// Directories will be created when extracting each file.
			ret = unzGoToNextFile(pkg);
			continue;
		}

		String file_path(String::utf8(fname).simplify_path());

		String file = file_path.get_file();

		// Skip the __MACOSX directory created by macOS's built-in file zipper.
		if (file.is_empty() || file.begins_with("__MACOSX")) {
			ret = unzGoToNextFile(pkg);
			continue;
		}

		Vector<uint8_t> uncomp_data;
		uncomp_data.resize(info.uncompressed_size);

		// Read
		unzOpenCurrentFile(pkg);
		ret = unzReadCurrentFile(pkg, uncomp_data.ptrw(), uncomp_data.size());
		BREAK_IF_MSG(ret < 0, vformat("An error occurred while attempting to read from file: %s. This file will not be used.", file));
		unzCloseCurrentFile(pkg);

		String base_dir = file_path.get_base_dir().trim_suffix("/");

		if (base_dir != contents_dir && base_dir.begins_with(contents_dir)) {
			base_dir = base_dir.substr(contents_dir.length(), file_path.length()).trim_prefix("/");
			file = base_dir.path_join(file);

			Ref<DirAccess> da = DirAccess::create(DirAccess::ACCESS_FILESYSTEM);
			CONTINUE_IF(da.is_null());

			String output_dir = template_path.path_join(base_dir);

			if (!DirAccess::exists(output_dir)) {
				Error mkdir_err = da->make_dir_recursive(output_dir);
				CONTINUE_IF(mkdir_err != OK);
			}
		}
		ep.step(TTR("Importing:") + " " + file, fc);

		String to_write = template_path.path_join(file);
		Ref<FileAccess> f = FileAccess::open(to_write, FileAccess::WRITE);

		if (f.is_null()) {
			ret = unzGoToNextFile(pkg);
			fc++;
			CONTINUE_IF_MSG(true, "Can't open file from path '" + String(to_write) + "'.");
		}

		f->store_buffer(uncomp_data.ptr(), uncomp_data.size());
		f.unref(); // close file.
#ifndef WINDOWS_ENABLED
		FileAccess::set_unix_permissions(to_write, (info.external_fa >> 16) & 0x01FF);
#endif

		ret = unzGoToNextFile(pkg);
		fc++;
	}

	unzClose(pkg);

	EditorSettings::get_singleton()->set("_export_template_download_directory", in_file.get_base_dir());

	const String selected_version = version_list->get_item_text(version_list->get_current());
	if (selected_version == version) {
		_update_template_tree();
	}
}

HashMap<ExportTemplateManager::TemplateID, ExportTemplateManager::TemplateInfo> ExportTemplateManager::_make_template_data() {
	HashMap<TemplateID, TemplateInfo> data;
	{
		TemplateInfo info;
		info.name = "Windows x86_32";
		info.description = TTRC("32-bit build for Microsoft Windows, including console wrapper.");
		info.file_list = { "windows_debug_x86_32.exe", "windows_debug_x86_32_console.exe", "windows_release_x86_32.exe", "windows_release_x86_32_console.exe" };
		data[TemplateID::WINDOWS_X86_32] = info;
	}
	{
		TemplateInfo info;
		info.name = "Windows x86_64";
		info.description = TTRC("64-bit build for Microsoft Windows, including console wrapper and Direct3D 12 libraries.");
		info.file_list = { "windows_debug_x86_64.exe", "windows_debug_x86_64_console.exe", "windows_release_x86_64.exe", "windows_release_x86_64_console.exe", "D3D12Core.x86_64.dll", "d3d12SDKLayers.x86_64.dll" };
		data[TemplateID::WINDOWS_X86_64] = info;
	}
	{
		TemplateInfo info;
		info.name = "Windows arm64";
		info.description = TTRC("64-bit build for Microsoft Windows on ARM architecture, including console wrapper.");
		info.file_list = { "windows_debug_arm64.exe", "windows_debug_arm64_console.exe", "windows_release_arm64.exe", "windows_release_arm64_console.exe" };
		data[TemplateID::WINDOWS_ARM64] = info;
	}

	{
		TemplateInfo info;
		info.name = "Linux x86_32";
		info.description = TTRC("32-bit build for Linux systems.");
		info.file_list = { "linux_debug.x86_32", "linux_release.x86_32" };
		data[TemplateID::LINUX_X86_32] = info;
	}
	{
		TemplateInfo info;
		info.name = "Linux x86_64";
		info.description = TTRC("64-bit build for Linux systems.");
		info.file_list = { "linux_debug.x86_64", "linux_release.x86_64" };
		data[TemplateID::LINUX_X86_64] = info;
	}
	{
		TemplateInfo info;
		info.name = "Linux arm32";
		info.description = TTRC("32-bit build for Linux systems on ARM architecture.");
		info.file_list = { "linux_debug.arm32", "linux_release.arm32" };
		data[TemplateID::LINUX_ARM32] = info;
	}
	{
		TemplateInfo info;
		info.name = "Linux arm64";
		info.description = TTRC("64-bit build for Linux systems on ARM architecture.");
		info.file_list = { "linux_debug.arm64", "linux_release.arm64" };
		data[TemplateID::LINUX_ARM64] = info;
	}

	{
		TemplateInfo info;
		info.name = "macOS";
		info.description = TTRC("Universal build for macOS.");
		info.file_list = { "macos.zip" };
		data[TemplateID::MACOS] = info;
	}

	{
		TemplateInfo info;
		info.name = "Web";
		info.description = TTRC("Regular web build with threading support. Threads improve performance, but require \"cross-origin isolated\" website to run.");
		info.file_list = { "web_debug.zip", "web_release.zip" };
		data[TemplateID::WEB] = info;
	}
	{
		TemplateInfo info;
		info.name = TTR("Web with Extensions");
		info.description = TTRC("Web build with support for NativeExtensions. Only useful if you use NativeExtensions, otherwise it only increases build size.");
		info.file_list = { "web_dlink_debug.zip", "web_dlink_release.zip" };
		data[TemplateID::WEB_EXTENSIONS] = info;
	}
	{
		TemplateInfo info;
		info.name = TTR("Web Single-Threaded");
		info.description = TTRC("Web build without threading support.");
		info.file_list = { "web_nothreads_debug.zip", "web_nothreads_release.zip" };
		data[TemplateID::WEB_NOTHREADS] = info;
	}
	{
		TemplateInfo info;
		info.name = TTR("Web with Extensions Single-Threaded");
		info.description = TTRC("Web build with NativeExtension support and no threading support.");
		info.file_list = { "web_dlink_nothreads_debug.zip", "web_dlink_nothreads_release.zip" };
		data[TemplateID::WEB_EXTENSIONS_NOTHREADS] = info;
	}

	{
		TemplateInfo info;
		info.name = "Android";
		info.description = TTRC("Android APK template and source for Gradle builds.");
		info.file_list = { "android_debug.apk", "android_release.apk", "android_source.zip" };
		data[TemplateID::ANDROID] = info;
	}

	{
		TemplateInfo info;
		info.name = "iOS";
		info.description = TTRC("Build for Apple's iOS.");
		info.file_list = { "ios.zip" };
		data[TemplateID::IOS] = info;
	}

	{
		TemplateInfo info;
		info.name = "visionOS";
		info.description = TTRC("Build for Apple's visionOS.");
		info.file_list = { "visionos.zip" };
		data[TemplateID::VISIONOS] = info;
	}

	{
		TemplateInfo info;
		info.name = TTR("ICU Data");
		info.description = TTRC("Line breaking dictionaries for TextServer, used by certain languages.");
		info.file_list = { "icudt_orblit.dat" };
		data[TemplateID::ICU_DATA] = info;
	}
	return data;
}

void ExportTemplateManager::_initialize_template_data() {
	template_data = _make_template_data();

	// Platforms.
	{
		PlatformInfo info;
		info.name = "Windows";
		info.icon = _get_platform_icon("Windows Desktop");
		info.templates = { TemplateID::WINDOWS_X86_32, TemplateID::WINDOWS_X86_64, TemplateID::WINDOWS_ARM64 };
		info.group = TTR("Desktop", "Platform Group");
		platform_map[PlatformID::WINDOWS] = info;
	}
	{
		PlatformInfo info;
		info.name = "Linux";
		info.icon = _get_platform_icon("Linux");
		info.templates = { TemplateID::LINUX_X86_32, TemplateID::LINUX_X86_64, TemplateID::LINUX_ARM32, TemplateID::LINUX_ARM64 };
		info.group = TTR("Desktop", "Platform Group");
		platform_map[PlatformID::LINUX] = info;
	}
	{
		PlatformInfo info;
		info.name = "macOS";
		info.icon = _get_platform_icon("macOS");
		info.templates = { TemplateID::MACOS };
		info.group = TTR("Desktop", "Platform Group");
		platform_map[PlatformID::MACOS] = info;
	}
	{
		PlatformInfo info;
		info.name = "Android";
		info.icon = _get_platform_icon("Android");
		info.templates = { TemplateID::ANDROID };
		info.group = TTR("Mobile", "Platform Group");
		platform_map[PlatformID::ANDROID] = info;
	}
	{
		PlatformInfo info;
		info.name = "iOS";
		info.icon = _get_platform_icon("iOS");
		info.templates = { TemplateID::IOS };
		info.group = TTR("Mobile", "Platform Group");
		platform_map[PlatformID::IOS] = info;
	}
	{
		PlatformInfo info;
		info.name = "visionOS";
		info.icon = _get_platform_icon("visionOS");
#ifndef MODULE_CSHARP_ENABLED
		info.templates = { TemplateID::VISIONOS };
#endif
		info.group = TTR("Mobile", "Platform Group");
		platform_map[PlatformID::VISIONOS] = info;
	}
	{
		PlatformInfo info;
		info.name = "Web";
		info.icon = _get_platform_icon("Web");
#ifndef MODULE_CSHARP_ENABLED
		info.templates = { TemplateID::WEB, TemplateID::WEB_EXTENSIONS, TemplateID::WEB_NOTHREADS, TemplateID::WEB_EXTENSIONS_NOTHREADS };
#endif
		info.group = TTR("Web", "Platform Group");
		platform_map[PlatformID::WEB] = info;
	}
	{
		PlatformInfo info;
		info.name = TTR("Common");
		info.templates = { TemplateID::ICU_DATA };
		platform_map[PlatformID::COMMON] = info;
	}

	// Template directory status.
	DirAccess::make_dir_recursive_absolute(_get_template_folder_path(ORBLIT_VERSION_FULL_CONFIG));
	_update_version_list();
}

void ExportTemplateManager::_update_version_list() {
	String current_selected;
	if (version_list->get_current() > -1) {
		current_selected = version_list->get_item_text(version_list->get_current());
	}
	version_list->clear();

	Ref<DirAccess> templates_dir = DirAccess::open(EditorPaths::get_singleton()->get_export_templates_dir());
	RETURN_IF(templates_dir.is_null());

	int current_version_id = -1;
	for (const String &dir : templates_dir->get_directories()) {
		if (dir == ORBLIT_VERSION_FULL_CONFIG) {
			version_list->add_item(dir);
			version_list->set_item_custom_fg_color(-1, theme_cache.current_version_color);
			current_version_id = version_list->get_item_count() - 1;
		} else {
			bool recognized = false;
			for (const String &file : DirAccess::get_files_at(templates_dir->get_current_dir().path_join(dir))) {
				for (const KeyValue<TemplateID, TemplateInfo> &KV : template_data) {
					if (KV.value.file_list.has(file)) {
						recognized = true;
						break;
					}
				}
				if (recognized) {
					break;
				}
			}
			if (!recognized) {
				continue;
			}
			version_list->add_item(dir);
			if (dir == current_selected) {
				version_list->select(version_list->get_item_count() - 1);
			}
		}
		version_list->set_item_metadata(-1, dir);
	}
	if (version_list->get_current() == -1) {
		version_list->select(current_version_id);
	}
}

void ExportTemplateManager::_update_template_tree() {
	downloading_items.clear();

	const String selected_version = version_list->get_item_text(version_list->get_current());
	Ref<DirAccess> template_directory = DirAccess::open(_get_template_folder_path(selected_version));
	RETURN_IF(template_directory.is_null());

	bool is_current_version = (selected_version == ORBLIT_VERSION_FULL_CONFIG);
	HashMap<TemplateID, LocalVector<String>> installed_template_files;

	for (const KeyValue<PlatformID, PlatformInfo> &KV : platform_map) {
		for (TemplateID id : KV.value.templates) {
			for (const String &file : template_data[id].file_list) {
				if (template_directory->file_exists(file)) {
					installed_template_files[id].push_back(file);
				}
			}
		}
	}

	_fill_template_tree(available_templates_tree, installed_template_files, is_current_version);
	_fill_template_tree(installed_templates_tree, installed_template_files, is_current_version);
}

void ExportTemplateManager::_fill_template_tree(Tree *in_tree_arg, const HashMap<TemplateID, LocalVector<String>> &in_installed_template_files, bool in_is_current_version) {
	bool is_installed_tree = (in_tree_arg == installed_templates_tree);
	bool is_available_tree = !is_installed_tree; // For readability.
	const LocalVector<String> empty_vector;

	if (in_tree_arg->get_root()) {
		_update_folding_cache(in_tree_arg->get_root());
		in_tree_arg->clear();
	}

	TreeItem *platform_parent = in_tree_arg->create_item();
	_setup_item_text(platform_parent, String());

	if (is_available_tree && !in_is_current_version) {
		TreeItem *nodownloadsforyou = platform_parent->create_child();
		nodownloadsforyou->set_text(0, TTR("Downloads are only available for the current Orblit version."));
		nodownloadsforyou->set_custom_color(0, get_theme_color(CACHED_NAME("font_disabled_color"), EditorStringName(Editor)));
		return;
	}

	String current_group;
	for (const KeyValue<PlatformID, PlatformInfo> &KV : platform_map) {
		const PlatformInfo &template_platform = KV.value;

		bool all_installed = true;
		bool any_installed = false;
		for (TemplateID id : template_platform.templates) {
			if (in_installed_template_files.has(id) && !queued_templates.has(template_data[id].name)) {
				any_installed = true;
			} else {
				all_installed = false;
			}

			if (any_installed && !all_installed) {
				// Not going to change anymore.
				break;
			}
		}

		if ((is_available_tree && all_installed) || (is_installed_tree && !any_installed)) {
			continue;
		}

		if (is_available_tree && template_platform.group != current_group) {
			// Use platform groups only for available templates.
			_apply_item_folding(platform_parent);
			current_group = template_platform.group;

			if (current_group.is_empty()) {
				platform_parent = in_tree_arg->get_root();
			} else {
				platform_parent = in_tree_arg->create_item();
				if (!is_downloading()) {
					_set_item_type(platform_parent, TreeItem::CELL_MODE_CHECK);
				}
				_setup_item_text(platform_parent, current_group);
			}
		}

		TreeItem *platform_item = platform_parent->create_child();
		if (is_available_tree && !is_downloading()) {
			_set_item_type(platform_item, TreeItem::CELL_MODE_CHECK);
		}
		_setup_item_text(platform_item, template_platform.name);
		platform_item->set_icon(0, template_platform.icon);
		platform_item->set_icon_max_width(0, theme_cache.icon_width);

		for (TemplateID id : template_platform.templates) {
			TemplateInfo &template_info = template_data[id];

			bool is_template_installed = in_installed_template_files.has(id);
			if (!queued_templates.has(template_info.name)) {
				if (is_template_installed == is_available_tree) {
					continue;
				}
			} else if (is_installed_tree) {
				continue;
			}

			const LocalVector<String> &installed_files = is_template_installed ? in_installed_template_files[id] : empty_vector;

			TreeItem *template_item;
			if (template_platform.templates.size() == 1 && template_info.name == template_platform.name) {
				// Single template with the same name as platform, so it can be skipped.
				template_item = platform_item;
			} else {
				template_item = platform_item->create_child();
			}

			if (is_available_tree) {
				if (queued_templates.has(template_info.name)) {
					_set_item_type(template_item, TreeItem::CELL_MODE_CUSTOM);
					template_item->add_button(0, theme_cache.cancel_icon, (int)ButtonID::CANCEL);
					template_item->set_button_tooltip_text(0, -1, TTR("Cancel downloading this template."));
				} else if (!is_downloading()) {
					_set_item_type(template_item, TreeItem::CELL_MODE_CHECK);
				}
			}
			_setup_item_text(template_item, template_info.name);
			template_item->set_tooltip_text(0, TTR(template_info.description));

			bool any_missing = false;
			bool any_failed = false;
			for (const String &file : template_info.file_list) {
				FileMetadata *meta = _get_file_metadata(file);

				TreeItem *file_item = template_item->create_child();
				file_item->set_meta(FILE_META, true);

				if (meta->download_status == DownloadStatus::FAILED) {
					_add_fail_reason_button(file_item, file);
					any_failed = true;
				}

				if (is_available_tree && !is_downloading()) {
					_set_item_type(file_item, TreeItem::CELL_MODE_CHECK);
				} else if (meta->download_status != DownloadStatus::NONE || queued_files.has(file)) {
					if (!_status_is_finished(meta->download_status)) {
						_set_item_type(file_item, TreeItem::CELL_MODE_CUSTOM);

						file_item->add_button(0, theme_cache.cancel_icon, (int)ButtonID::CANCEL);
						file_item->set_button_tooltip_text(0, -1, TTRC("Cancel downloading this file."));
						downloading_items.push_back(file_item);

						if (meta->download_status == DownloadStatus::NONE) {
							meta->download_status = DownloadStatus::PENDING;
						}
					}
				}
				_setup_item_text(file_item, file);

				if (is_installed_tree) {
					if (installed_files.has(file)) {
						file_item->add_button(0, theme_cache.remove_icon, (int)ButtonID::REMOVE);
						file_item->set_button_tooltip_text(0, -1, TTR("Remove this file."));
					} else {
						file_item->set_custom_color(0, theme_cache.missing_file_color);
						if (in_is_current_version && !is_downloading() && _can_download_templates()) {
							file_item->add_button(0, theme_cache.install_icon, (int)ButtonID::DOWNLOAD);
							file_item->set_button_tooltip_text(0, -1, TTR("Download this missing file."));
						}
						meta->is_missing = true;
						any_missing = true;
					}
				}
			}
			if (any_failed || any_missing) {
				template_item->set_custom_color(0, theme_cache.incomplete_template_color);
				if (any_failed) {
					template_item->add_button(0, theme_cache.failure_icon, (int)ButtonID::NONE);
					template_item->set_button_tooltip_text(0, -1, TTR("Some files have failed to download."));
				}

				if (any_missing && in_is_current_version && !is_downloading() && _can_download_templates()) {
					template_item->add_button(0, theme_cache.repair_icon, (int)ButtonID::REPAIR);
					template_item->set_button_tooltip_text(0, -1, TTR("Download missing template files."));
				}
			}
			if (is_installed_tree) {
				template_item->add_button(0, theme_cache.remove_icon, (int)ButtonID::REMOVE);
				template_item->set_button_tooltip_text(0, -1, TTR("Remove this template."));
			}
			_apply_item_folding(template_item, true);
		}
		_apply_item_folding(platform_item);
	}

	if (is_installed_tree) {
		delete_all_button->set_disabled(in_tree_arg->get_root()->get_child_count() == 0);
	}
	if (in_tree_arg->get_root()->get_child_count() == 0) {
		TreeItem *empty = in_tree_arg->create_item();
		empty->set_text(0, is_available_tree ? TTR("All templates installed.") : TTR("No templates installed."));
		empty->set_custom_color(0, get_theme_color(CACHED_NAME("font_disabled_color"), EditorStringName(Editor)));
	}
}

void ExportTemplateManager::_update_install_button() {
	if (is_downloading()) {
		install_button->set_text(TTRC("Downloading templates..."));
		install_button->set_disabled(true);
		install_button->set_tooltip_text(String());
		return;
	}

	download_all_enabled = true;
	for (TreeItem *item = available_templates_tree->get_root(); item; item = item->get_next_in_tree()) {
		if (item->is_checked(0)) {
			download_all_enabled = false;
			break;
		}
	}
	if (download_all_enabled) {
		install_button->set_text(TTRC("Install All Templates"));
	} else {
		install_button->set_text(TTRC("Install Selected Templates"));
	}

	install_button->set_disabled(!_can_download_templates());
	if (install_button->is_disabled()) {
		if (!_is_online()) {
			install_button->set_tooltip_text(TTRC("Download not available in offline mode."));
		} else if (mirrors_empty) {
			install_button->set_tooltip_text(TTRC("No mirrors available for download."));
		} else {
			install_button->set_tooltip_text(TTRC("Downloads are only available for the current Orblit version."));
		}
	} else {
		install_button->set_tooltip_text(String());
	}
}

bool ExportTemplateManager::_can_download_templates() {
	const String selected_version = version_list->get_item_text(version_list->get_current());
	return !mirrors_empty && _is_online() && selected_version == ORBLIT_VERSION_FULL_CONFIG;
}

void ExportTemplateManager::_update_folding_cache(TreeItem *in_item) {
	folding_cache[_get_item_path(in_item)] = in_item->is_collapsed();
	if (in_item->get_cell_mode(0) == TreeItem::CELL_MODE_CHECK) {
		if (in_item->is_indeterminate(0)) {
			checked_cache[_get_item_path(in_item)] = 1;
		} else {
			checked_cache[_get_item_path(in_item)] = in_item->is_checked(0) ? 2 : 0;
		}
	}
	for (TreeItem *child = in_item->get_first_child(); child; child = child->get_next()) {
		_update_folding_cache(child);
	}
}

String ExportTemplateManager::_get_template_folder_path(const String &in_version_arg) const {
	return EditorPaths::get_singleton()->get_export_templates_dir().path_join(in_version_arg);
}

Ref<Texture2D> ExportTemplateManager::_get_platform_icon(const String &in_platform_name) {
	for (int i = 0; i < EditorExport::get_singleton()->get_export_platform_count(); i++) {
		Ref<EditorExportPlatform> platform = EditorExport::get_singleton()->get_export_platform(i);
		if (platform->get_name() == in_platform_name) {
			return platform->get_logo();
		}
	}
	return Ref<Texture2D>();
}

void ExportTemplateManager::_version_selected() {
	file_metadata.clear();
	_update_template_tree();
	_update_install_button();
}

void ExportTemplateManager::_tree_button_clicked(TreeItem *in_item, int in_column, int in_id_arg, MouseButton in_button) {
	switch ((ButtonID)in_id_arg) {
		case ButtonID::DOWNLOAD: {
			_install_templates(in_item);
		} break;

		case ButtonID::REPAIR: {
			in_item->set_collapsed(false);
			_install_templates(in_item);
		} break;

		case ButtonID::REMOVE: {
			item_to_delete = in_item;
			confirm_delete->set_text(TTRC("Remove the selected template files? (Cannot be undone.)\nDepending on your filesystem configuration, the files will either be moved to the system trash or deleted permanently."));
			confirm_delete->popup_centered();
		} break;

		case ButtonID::CANCEL: {
			if (_item_is_file(in_item)) {
				_cancel_item_download(in_item);
				if (_is_template_download_finished(in_item->get_parent())) {
					queued_templates.erase(in_item->get_parent()->get_text(0));
				}
			} else {
				queued_templates.erase(in_item->get_text(0));
				for (TreeItem *child = in_item->get_first_child(); child; child = child->get_next()) {
					if (_get_file_metadata(child)->download_status != DownloadStatus::NONE) {
						_cancel_item_download(child);
					}
				}
			}
			_process_download_queue();
			_update_template_tree();
		} break;

		case ButtonID::FAIL: {
			FileMetadata *meta = _get_file_metadata(in_item);
			EditorNode::get_singleton()->show_warning(meta->fail_reason + ".", TTR("Download Failed"));
		} break;

		case ButtonID::NONE: {
		} break;
	}
}

void ExportTemplateManager::_tree_item_edited() {
	TreeItem *edited = available_templates_tree->get_edited();
	RETURN_IF_NULL(edited);

	edited->propagate_check(0, false);
	_update_install_button();
}

void ExportTemplateManager::_install_templates(TreeItem *in_files_arg) {
	_queue_download_tree_item(in_files_arg ? in_files_arg : available_templates_tree->get_root());
	download_count = queued_files.size();

	file_metadata.clear();
	_update_template_tree();
	_process_download_queue();
	_update_install_button();

	// Don't allow changing selected version while downloading.
	for (int i = 0; i < version_list->get_item_count(); i++) {
		version_list->set_item_disabled(i, true);
	}

	ProgressIndicator *indicator = EditorNode::get_bottom_panel()->get_progress_indicator();
	indicator->set_tooltip_text(TTRC("Downloading export templates..."));
	indicator->set_value(0);
	indicator->show();
}

void ExportTemplateManager::_open_template_directory() {
	const String selected_version = version_list->get_item_text(version_list->get_current());
	OS::get_singleton()->shell_show_in_file_manager(_get_template_folder_path(selected_version), true);
}

void ExportTemplateManager::_queue_download_tree_item(TreeItem *in_item) {
	if (_item_is_file(in_item)) {
		bool valid;
		bool is_installed_tree = in_item->get_tree() == installed_templates_tree;
		if (is_installed_tree) {
			FileMetadata *meta = _get_file_metadata(in_item);
			valid = meta->is_missing;
		} else {
			valid = download_all_enabled || in_item->is_checked(0);
		}

		if (valid) {
			queued_files.insert(in_item->get_text(0));
			if (!is_installed_tree) {
				queued_templates.insert(in_item->get_parent()->get_text(0));
			}
		}
	} else {
		for (TreeItem *child = in_item->get_first_child(); child; child = child->get_next()) {
			_queue_download_tree_item(child);
		}
	}
}

void ExportTemplateManager::_process_download_queue() {
	queue_update_pending = false;

	int downloader_index = 0;
	bool is_finished = true;
	for (TreeItem *item : downloading_items) {
		FileMetadata *meta = _get_file_metadata(item);

		is_finished = is_finished && _status_is_finished(meta->download_status);
		if (meta->download_status != DownloadStatus::PENDING) {
			continue;
		}

		TemplateDownloader *downloader = _get_available_downloader(&downloader_index);
		if (!downloader) {
			break;
		}
		downloader_index++;

		Error err = downloader->download_template(item->get_text(0), _get_current_mirror_url());
		if (err == OK) {
			meta->download_status = DownloadStatus::IN_PROGRESS;
			meta->downloader = downloader;
		} else {
			_item_download_failed(item, vformat(TTR("Download request failed: %s."), TTR(error_names[err])));
		}
	}

	if (is_finished) {
		// Exit "downloading mode".
		queued_templates.clear();
		downloading_items.clear();
		set_internal_frame_enabled(false);
		_update_install_button();
		EditorNode::get_bottom_panel()->get_progress_indicator()->hide();

		for (int i = 0; i < version_list->get_item_count(); i++) {
			version_list->set_item_disabled(i, false);
		}
	} else {
		set_internal_frame_enabled(true);
	}
}

void ExportTemplateManager::_queue_process_download_queue() {
	if (queue_update_pending) {
		return;
	}
	member_callable(this, &ExportTemplateManager::_process_download_queue).call_deferred();
	queue_update_pending = true;
}

TemplateDownloader *ExportTemplateManager::_get_available_downloader(int *out_from_index) {
	int counter = -1;
	for (TemplateDownloader *downloader : downloaders) {
		counter++;
		if (counter < *out_from_index) {
			continue;
		}
		if (!downloader->is_downloading()) {
			*out_from_index = counter;
			return downloader;
		}
	}
	return nullptr;
}

void ExportTemplateManager::_download_request_completed(const String &in_filename) {
	bool found = false;
	bool template_finished = false;

	queued_files.erase(in_filename);
	for (TreeItem *item : downloading_items) {
		if (item->get_text(0) != in_filename) {
			continue;
		}
		item->clear_buttons();

		FileMetadata *meta = _get_file_metadata(in_filename);
		meta->downloader = nullptr;
		meta->download_status = DownloadStatus::COMPLETED;
		meta->is_missing = false;

		found = true;
		template_finished = _is_template_download_finished(item->get_parent());
		if (template_finished) {
			queued_templates.erase(item->get_parent()->get_text(0));
		}
		break;
	}
	if (!found) {
		RETURN_IF(!found);
	}
	_queue_process_download_queue();

	if (template_finished) {
		_update_template_tree();
	}
}

void ExportTemplateManager::_download_request_failed(const String &in_filename, const String &in_reason) {
	bool found = false;
	bool template_finished = false;

	queued_files.erase(in_filename);
	for (TreeItem *item : downloading_items) {
		if (item->get_text(0) != in_filename) {
			continue;
		}

		FileMetadata *meta = _get_file_metadata(in_filename);
		meta->downloader = nullptr;

		_item_download_failed(item, in_reason);

		found = true;
		template_finished = _is_template_download_finished(item->get_parent());
		if (template_finished) {
			queued_templates.erase(item->get_parent()->get_text(0));
		}
		break;
	}
	if (!found) {
		RETURN_IF(!found);
	}
	_queue_process_download_queue();

	if (template_finished) {
		_update_template_tree();
	}
}

bool ExportTemplateManager::_is_template_download_finished(TreeItem *in_template) {
	for (TreeItem *child = in_template->get_first_child(); child; child = child->get_next()) {
		if (!downloading_items.has(child)) {
			continue;
		}
		FileMetadata *meta = _get_file_metadata(child);
		if (!_status_is_finished(meta->download_status)) {
			return false;
		}
	}
	return true;
}

void ExportTemplateManager::_apply_item_folding(TreeItem *in_item, bool in_default) {
	if (folding_cache.is_empty()) {
		if (in_default) {
			in_item->set_collapsed(true);
		}
	} else {
		bool *cached = folding_cache.getptr(_get_item_path(in_item));
		if (cached) {
			in_item->set_collapsed(*cached);
		} else if (in_default) {
			in_item->set_collapsed(true);
		}
	}
}

void ExportTemplateManager::_cancel_item_download(TreeItem *in_item) {
	_item_download_failed(in_item, TTR("Canceled by the user"));
	queued_files.erase(in_item->get_text(0));

	FileMetadata *meta = _get_file_metadata(in_item);
	if (meta->downloader) {
		meta->downloader->cancel_download();
		meta->downloader = nullptr;
	}
}

void ExportTemplateManager::_item_download_failed(TreeItem *in_item, const String &in_reason) {
	FileMetadata *meta = _get_file_metadata(in_item);
	meta->fail_reason = in_reason;
	meta->download_status = DownloadStatus::FAILED;

	in_item->clear_buttons();
	_add_fail_reason_button(in_item);
}

void ExportTemplateManager::_add_fail_reason_button(TreeItem *in_item, const String &in_filename) {
	FileMetadata *meta = _get_file_metadata(in_filename.is_empty() ? in_item->get_text(0) : in_filename);
	in_item->add_button(0, theme_cache.failure_icon, (int)ButtonID::FAIL);
	in_item->set_button_tooltip_text(0, -1, vformat(TTR("Download failed.\nReason: %s."), meta->fail_reason));
}

void ExportTemplateManager::_set_item_type(TreeItem *in_item, int in_type_arg) {
	switch (in_type_arg) {
		case TreeItem::CELL_MODE_CHECK: {
			in_item->set_cell_mode(0, TreeItem::CELL_MODE_CHECK);
			in_item->set_editable(0, true);
		} break;

		case TreeItem::CELL_MODE_CUSTOM: {
			in_item->set_cell_mode(0, TreeItem::CELL_MODE_CUSTOM);
			in_item->set_custom_draw_callback(0, member_callable(this, &ExportTemplateManager::_draw_item_progress));
		} break;
	}
}

void ExportTemplateManager::_setup_item_text(TreeItem *in_item, const String &in_text) {
	if (in_item == in_item->get_tree()->get_root()) {
		if (in_item->get_tree() == installed_templates_tree) {
			in_item->set_meta(PATH_META, "installed/");
		} else {
			in_item->set_meta(PATH_META, "available/");
		}
	} else {
		in_item->set_text(0, in_text);
		const String path = in_item->get_parent()->get_meta(PATH_META).operator String() + in_text;
		in_item->set_meta(PATH_META, path);

		if (in_item->get_cell_mode(0) == TreeItem::CELL_MODE_CHECK) {
			int *checked = checked_cache.getptr(path);
			if (checked) {
				if (*checked == 1) {
					in_item->set_indeterminate(0, true);
				} else {
					in_item->set_checked(0, *checked == 2);
				}
			}
		}
	}
}

ExportTemplateManager::FileMetadata *ExportTemplateManager::_get_file_metadata(const String &in_text) const {
	FileMetadata *meta = file_metadata.getptr(in_text);
	if (likely(meta)) {
		return meta;
	}
	HashMap<String, FileMetadata>::Iterator it = file_metadata.insert(in_text, FileMetadata());
	return &it->value;
}

ExportTemplateManager::FileMetadata *ExportTemplateManager::_get_file_metadata(const TreeItem *in_item) const {
	return _get_file_metadata(in_item->get_text(0));
}

String ExportTemplateManager::_get_item_path(TreeItem *in_item) const {
	return in_item->get_meta(PATH_META, String());
}

bool ExportTemplateManager::_item_is_file(const TreeItem *in_item) const {
	return in_item->get_meta(FILE_META, false).operator bool();
}

float ExportTemplateManager::_get_download_progress(const TreeItem *in_item) const {
	FileMetadata *meta = _get_file_metadata(in_item);
	switch (meta->download_status) {
		case DownloadStatus::NONE:
		case DownloadStatus::PENDING: {
			return 0.0;
		}

		case DownloadStatus::IN_PROGRESS: {
			if (!meta->downloader) {
				return 0.0;
			}
			return meta->downloader->get_download_progress();
		}

		case DownloadStatus::COMPLETED: {
			return 1.0;
		}

		case DownloadStatus::FAILED: {
			return meta->progress_cache;
		}
	}
	return 0.0;
}

void ExportTemplateManager::_draw_item_progress(TreeItem *in_item, const Rect2 &in_rect_arg) {
	Tree *owning_tree = in_item->get_tree();
	RID ci = owning_tree->get_custom_drawing_canvas_item();
	RS::get_singleton()->canvas_item_add_rect(ci, in_rect_arg, Color(0, 0, 0, 0.5));

	if (!_item_is_file(in_item)) {
		float progress = 0.0;
		int item_count = 0;

		bool has_fail = false;
		for (TreeItem *child = in_item->get_first_child(); child; child = child->get_next()) {
			if (!downloading_items.has(child)) {
				continue;
			}
			item_count++;
			progress += _get_download_progress(child);

			FileMetadata *meta = _get_file_metadata(child);
			has_fail = has_fail || meta->download_status == DownloadStatus::FAILED;
		}
		progress /= item_count;
		RS::get_singleton()->canvas_item_add_rect(ci, Rect2(in_rect_arg.position, Vector2(in_rect_arg.size.x * progress, in_rect_arg.size.y)), has_fail ? theme_cache.download_failed_color : theme_cache.download_progress_color);
		return;
	}

	FileMetadata *meta = _get_file_metadata(in_item);
	switch (meta->download_status) {
		case DownloadStatus::NONE: {
		} break;

		case DownloadStatus::PENDING: {
			uint64_t frame = Engine::get_singleton()->get_frames_drawn();
			const Ref<Texture2D> progress_texture = theme_cache.progress_icons[frame / 4 % 8];
			const Rect2 rect = Rect2(Vector2(in_rect_arg.get_end().x - progress_texture->get_width(), in_rect_arg.position.y + in_rect_arg.size.y * 0.5 - progress_texture->get_height() * 0.5), progress_texture->get_size());
			RS::get_singleton()->canvas_item_add_texture_rect(ci, rect, progress_texture->get_rid());
		} break;

		case DownloadStatus::IN_PROGRESS: {
			float progress = _get_download_progress(in_item);
			meta->progress_cache = progress;
			RS::get_singleton()->canvas_item_add_rect(ci, Rect2(in_rect_arg.position, Vector2(in_rect_arg.size.x * progress, in_rect_arg.size.y)), theme_cache.download_progress_color);
		} break;

		case DownloadStatus::COMPLETED: {
			RS::get_singleton()->canvas_item_add_rect(ci, in_rect_arg, theme_cache.download_progress_color);
		} break;

		case DownloadStatus::FAILED: {
			RS::get_singleton()->canvas_item_add_rect(ci, Rect2(in_rect_arg.position, Vector2(in_rect_arg.size.x * _get_download_progress(in_item), in_rect_arg.size.y)), theme_cache.download_failed_color);
		} break;
	}
}

void ExportTemplateManager::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_START: {
			EditorNode::get_bottom_panel()->get_progress_indicator()->connect("clicked", member_callable(this, &ExportTemplateManager::popup_manager));
		} break;

		case EditorSettings::NOTIFICATION_EDITOR_SETTINGS_CHANGED: {
			if (EditorSettings::get_singleton()->check_changed_settings_in_group("interface/touchscreen")) {
				center_split->set_touch_dragger_enabled(GET_EDITOR_SETTING("interface/touchscreen/enable_touch_optimizations"));
			}
		} break;

		case NOTIFICATION_TRANSLATION_CHANGED: {
			if (template_data.is_empty()) {
				break;
			}
			platform_map[PlatformID::WINDOWS].group = TTR("Desktop", "Platform Group");
			platform_map[PlatformID::LINUX].group = TTR("Desktop", "Platform Group");
			platform_map[PlatformID::MACOS].group = TTR("Desktop", "Platform Group");
			platform_map[PlatformID::WEB].group = TTR("Web", "Platform Group");
			platform_map[PlatformID::ANDROID].group = TTR("Mobile", "Platform Group");
			platform_map[PlatformID::IOS].group = TTR("Mobile", "Platform Group");
			platform_map[PlatformID::VISIONOS].group = TTR("Mobile", "Platform Group");
			platform_map[PlatformID::COMMON].name = TTR("Common");
			template_data[TemplateID::WEB_EXTENSIONS].name = TTR("Web with Extensions");
			template_data[TemplateID::WEB_NOTHREADS].name = TTR("Web Single-Threaded");
			template_data[TemplateID::WEB_EXTENSIONS_NOTHREADS].name = TTR("Web with Extensions Single-Threaded");
			template_data[TemplateID::ICU_DATA].name = TTR("ICU Data");
		} break;

		case NOTIFICATION_THEME_CHANGED: {
			open_folder_button->set_button_icon(get_editor_theme_icon("Folder"));
			install_button->set_button_icon(get_editor_theme_icon("AssetStore"));
			open_mirror->set_button_icon(get_editor_theme_icon("ExternalLink"));
			delete_all_button->set_button_icon(get_editor_theme_icon("Remove"));
			tpz_button->set_button_icon(get_editor_theme_icon("FileBrowse"));

			offline_mode_label->add_theme_color_override(SCENE_NAME(font_color), get_theme_color(CACHED_NAME("warning_color"), EditorStringName(Editor)));

			theme_cache.install_icon = get_editor_theme_icon("AssetStore");
			theme_cache.remove_icon = get_editor_theme_icon("Remove");
			theme_cache.repair_icon = get_editor_theme_icon("Tools");
			theme_cache.failure_icon = get_editor_theme_icon("NodeWarning");
			theme_cache.cancel_icon = get_editor_theme_icon("Close");
			for (int i = 0; i < 8; i++) {
				theme_cache.progress_icons[i] = get_editor_theme_icon("Progress" + itos(i + 1));
			}

			theme_cache.current_version_color = get_theme_color("accent_color", EditorStringName(Editor));
			theme_cache.incomplete_template_color = get_theme_color("warning_color", EditorStringName(Editor));
			theme_cache.missing_file_color = get_theme_color("error_color", EditorStringName(Editor));
			theme_cache.download_progress_color = Color(get_theme_color("success_color", EditorStringName(Editor)), 0.5);
			theme_cache.download_failed_color = Color(theme_cache.missing_file_color, 0.5);

			theme_cache.icon_width = get_theme_constant("class_icon_size", EditorStringName(Editor));
		} break;

		case NOTIFICATION_INTERNAL_FRAME: {
			available_templates_tree->queue_redraw();
			installed_templates_tree->queue_redraw();

			float progress = 0.0;
			int indeterminate_count = download_count;
			for (const TreeItem *item : downloading_items) {
				progress += _get_download_progress(item);
				indeterminate_count--;
			}
			progress += indeterminate_count;
			EditorNode::get_bottom_panel()->get_progress_indicator()->set_value(progress / download_count);
		} break;
	}
}

String ExportTemplateManager::get_android_build_directory(const Ref<EditorExportPreset> &in_preset) {
	if (in_preset.is_valid()) {
		String gradle_build_dir = in_preset->get("gradle_build/gradle_build_directory");
		if (!gradle_build_dir.is_empty()) {
			return gradle_build_dir.path_join("build");
		}
	}
	return "res://android/build";
}

String ExportTemplateManager::get_android_source_zip(const Ref<EditorExportPreset> &in_preset) {
	if (in_preset.is_valid()) {
		String android_source_zip = in_preset->get("gradle_build/android_source_template");
		if (!android_source_zip.is_empty()) {
			return android_source_zip;
		}
	}

	const String templates_dir = EditorPaths::get_singleton()->get_export_templates_dir().path_join(ORBLIT_VERSION_FULL_CONFIG);
	return templates_dir.path_join("android_source.zip");
}

String ExportTemplateManager::get_android_template_identifier(const Ref<EditorExportPreset> &in_preset) {
	// The template identifier is the Orblit version for the default template, and the full path plus md5 hash for custom templates.
	if (in_preset.is_valid()) {
		String android_source_zip = in_preset->get("gradle_build/android_source_template");
		if (!android_source_zip.is_empty()) {
			return android_source_zip + String(" [") + FileAccess::get_md5(android_source_zip) + String("]");
		}
	}
	return ORBLIT_VERSION_FULL_CONFIG;
}

bool ExportTemplateManager::is_android_template_installed(const Ref<EditorExportPreset> &in_preset) {
	return DirAccess::exists(get_android_build_directory(in_preset));
}

bool ExportTemplateManager::is_android_build_version_valid(const Ref<EditorExportPreset> &in_preset) {
	String build_version_path = get_android_build_directory(in_preset).get_base_dir().path_join(".build_version");
	Ref<FileAccess> f = FileAccess::open(build_version_path, FileAccess::READ);
	if (f.is_valid()) {
		String current_version = get_android_template_identifier(in_preset);
		String installed_version = f->get_line().strip_edges();
		if (current_version == installed_version) {
			return true;
		}
	}
	return false;
}

bool ExportTemplateManager::can_install_android_template(const Ref<EditorExportPreset> &in_preset) {
	return FileAccess::exists(get_android_source_zip(in_preset));
}

Error ExportTemplateManager::delete_android_build_directory(const Ref<EditorExportPreset> &in_preset) {
	Ref<DirAccess> da = DirAccess::create(DirAccess::ACCESS_RESOURCES);
	RETURN_VALUE_IF(da.is_null(), ERR_CANT_CREATE);

	String build_dir = get_android_build_directory(in_preset);
	String parent_dir = build_dir.get_base_dir();
	print_verbose("Deleting android build directory " + build_dir);

	ProgressDialog::get_singleton()->add_task("deleting_android_build_dir", TTR("Deleting Android Build Directory"), 1);

	Error err = da->change_dir(parent_dir);
	RETURN_VALUE_IF(err != OK, err);

	err = da->erase_contents_recursive();
	RETURN_VALUE_IF(err != OK, err);

	ProgressDialog::get_singleton()->end_task("deleting_android_build_dir");
	EditorFileSystem::get_singleton()->scan_changes();
	return OK;
}

Error ExportTemplateManager::install_android_template(const Ref<EditorExportPreset> &in_preset) {
	const String source_zip = get_android_source_zip(in_preset);
	RETURN_VALUE_IF(!FileAccess::exists(source_zip), ERR_CANT_OPEN);
	return install_android_template_from_file(source_zip, in_preset);
}

Error ExportTemplateManager::install_android_template_from_file(const String &in_file, const Ref<EditorExportPreset> &in_preset) {
	// To support custom Android builds, we install the Java source code and buildsystem
	// from android_source.zip to the project's res://android folder.

	Ref<DirAccess> da = DirAccess::create(DirAccess::ACCESS_RESOURCES);
	RETURN_VALUE_IF(da.is_null(), ERR_CANT_CREATE);

	String build_dir = get_android_build_directory(in_preset);
	String parent_dir = build_dir.get_base_dir();
	print_verbose("Installing android build directory " + build_dir);

	// Make parent of the build dir (if it does not exist).
	da->make_dir_recursive(parent_dir);
	{
		// Add identifier, to ensure building won't work if the current template doesn't match.
		Ref<FileAccess> f = FileAccess::open(parent_dir.path_join(".build_version"), FileAccess::WRITE);
		RETURN_VALUE_IF(f.is_null(), ERR_CANT_CREATE);
		f->store_line(get_android_template_identifier(in_preset));
	}

	// Create the android build directory.
	Error err = da->make_dir_recursive(build_dir);
	RETURN_VALUE_IF(err != OK, err);
	{
		// Add an empty .oignore file to avoid scan.
		Ref<FileAccess> f = FileAccess::open(build_dir.path_join(".oignore"), FileAccess::WRITE);
		RETURN_VALUE_IF(f.is_null(), ERR_CANT_CREATE);
		f->store_line("");
	}

	// Uncompress source template.

	Ref<FileAccess> io_fa;
	zlib_filefunc_def io = zipio_create_io(&io_fa);

	unzFile pkg = unzOpen2(in_file.utf8().get_data(), &io);
	RETURN_VALUE_IF_NULL_MSG(pkg, ERR_CANT_OPEN, "Android sources not in ZIP format.");

	int ret = unzGoToFirstFile(pkg);
	int total_files = 0;
	// Count files to unzip.
	while (ret == UNZ_OK) {
		total_files++;
		ret = unzGoToNextFile(pkg);
	}
	ret = unzGoToFirstFile(pkg);

	ProgressDialog::get_singleton()->add_task("uncompress_src", TTR("Uncompressing Android Build Sources"), total_files);

	HashSet<String> dirs_tested;
	int idx = 0;
	while (ret == UNZ_OK) {
		// Get file path.
		unz_file_info info;
		char fpath[16384];
		ret = unzGetCurrentFileInfo(pkg, &info, fpath, 16384, nullptr, 0, nullptr, 0);
		if (ret != UNZ_OK) {
			break;
		}

		String path = String::utf8(fpath);
		String base_dir = path.get_base_dir();

		if (!path.ends_with("/")) {
			Vector<uint8_t> uncomp_data;
			uncomp_data.resize(info.uncompressed_size);

			// Read.
			unzOpenCurrentFile(pkg);
			unzReadCurrentFile(pkg, uncomp_data.ptrw(), uncomp_data.size());
			unzCloseCurrentFile(pkg);

			if (!dirs_tested.has(base_dir)) {
				da->make_dir_recursive(build_dir.path_join(base_dir));
				dirs_tested.insert(base_dir);
			}

			String to_write = build_dir.path_join(path);
			Ref<FileAccess> f = FileAccess::open(to_write, FileAccess::WRITE);
			if (f.is_valid()) {
				f->store_buffer(uncomp_data.ptr(), uncomp_data.size());
				f.unref(); // close file.
#ifndef WINDOWS_ENABLED
				FileAccess::set_unix_permissions(to_write, (info.external_fa >> 16) & 0x01FF);
#endif
			} else {
				PRINT_ERROR("Can't uncompress file: " + to_write);
			}
		}

		ProgressDialog::get_singleton()->task_step("uncompress_src", path, idx);

		idx++;
		ret = unzGoToNextFile(pkg);
	}

	ProgressDialog::get_singleton()->end_task("uncompress_src");
	unzClose(pkg);
	EditorFileSystem::get_singleton()->scan_changes();
	return OK;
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

void ExportTemplateManager::popup_manager() {
	if (template_data.is_empty()) {
		_initialize_template_data();
	}
	_update_online_mode();

	if (!is_downloading()) {
		_update_template_tree();
		_request_mirrors();
	}
	popup_centered_clamped(Vector2(640, 700) * EDSCALE);
}

bool ExportTemplateManager::is_downloading() const {
	return !queued_files.is_empty();
}

void ExportTemplateManager::stop_download() {
	for (TreeItem *item : downloading_items) {
		FileMetadata *meta = _get_file_metadata(item);
		if (meta && !_status_is_finished(meta->download_status)) {
			_cancel_item_download(item);
		}
	}
}

ExportTemplateManager::ExportTemplateManager() {
	set_title(TTRC("Export Template Manager"));
	set_ok_button_text(TTRC("Close"));

	VBoxContainer *main_vb = heap_new(VBoxContainer);
	add_child(main_vb);

	HBoxContainer *download_header = heap_new(HBoxContainer);
	download_header->set_alignment(BoxContainer::ALIGNMENT_BEGIN);
	main_vb->add_child(download_header);

	download_header->add_child(heap_new(Label(TTRC("Download from:"))));

	mirrors_list = heap_new(OptionButton);
	mirrors_list->set_accessibility_name(TTRC("Mirror"));
	download_header->add_child(mirrors_list);

	open_mirror = heap_new(Button);
	open_mirror->set_tooltip_text(TTRC("Open in Web Browser"));
	download_header->add_child(open_mirror);
	open_mirror->connect(SCENE_NAME(pressed), member_callable(this, &ExportTemplateManager::_open_mirror));

	install_button = heap_new(Button);
	install_button->set_h_size_flags(Control::SIZE_SHRINK_END | Control::SIZE_EXPAND);
	download_header->add_child(install_button);
	install_button->connect(SCENE_NAME(pressed), member_callable(this, &ExportTemplateManager::_install_templates).bind((TreeItem *)nullptr));

	tpz_button = heap_new(Button);
	tpz_button->set_tooltip_text(TTRC("Install from a TPZ file."));
	download_header->add_child(tpz_button);

	tpz_selection_dialog = heap_new(EditorFileDialog);
	tpz_selection_dialog->set_title(TTRC("Select Template File"));
	tpz_selection_dialog->set_access(FileDialog::ACCESS_FILESYSTEM);
	tpz_selection_dialog->set_file_mode(FileDialog::FILE_MODE_OPEN_FILE);
	tpz_selection_dialog->set_current_dir(DEFINE_EDITOR_SETTING("_export_template_download_directory", ""));
	tpz_selection_dialog->add_filter("*.tpz", TTRC("Orblit Export Templates"));
	tpz_selection_dialog->connect("file_selected", member_callable(this, &ExportTemplateManager::_tpz_file_selected));
	add_child(tpz_selection_dialog);

	tpz_button->connect(SCENE_NAME(pressed), member_callable((FileDialog *)tpz_selection_dialog, &FileDialog::popup_file_dialog));

	HSplitContainer *main_split = heap_new(HSplitContainer);
	main_split->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	main_vb->add_child(main_split);

	VBoxContainer *side_vb = heap_new(VBoxContainer);
	main_split->add_child(side_vb);

	Label *version_header = heap_new(Label(TTRC("Orblit Version")));
	version_header->set_theme_type_variation("HeaderSmall");
	side_vb->add_child(version_header);

	version_list = heap_new(ItemList);
	version_list->set_accessibility_name(TTRC("Orblit Version List"));
	version_list->set_theme_type_variation("ItemListSecondary");
	version_list->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	side_vb->add_child(version_list);
	version_list->connect(SCENE_NAME(item_selected), member_callable(this, &ExportTemplateManager::_version_selected).unbind(1));

	center_split = heap_new(VSplitContainer);
	center_split->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	center_split->set_touch_dragger_enabled(GET_EDITOR_SETTING("interface/touchscreen/enable_touch_optimizations"));
	main_split->add_child(center_split);

	VBoxContainer *available_templates_container = heap_new(VBoxContainer);
	available_templates_container->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	center_split->add_child(available_templates_container);

	Label *template_header2 = heap_new(Label(TTRC("Available Templates")));
	template_header2->set_theme_type_variation("HeaderSmall");
	template_header2->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	available_templates_container->add_child(template_header2);

	available_templates_tree = heap_new(Tree);
	available_templates_tree->set_accessibility_name(TTRC("Available Templates"));
	available_templates_tree->set_hide_root(true);
	available_templates_tree->set_theme_type_variation("TreeSecondary");
	available_templates_tree->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	available_templates_tree->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	available_templates_container->add_child(available_templates_tree);
	available_templates_tree->connect("button_clicked", member_callable(this, &ExportTemplateManager::_tree_button_clicked));
	available_templates_tree->connect("item_edited", member_callable(this, &ExportTemplateManager::_tree_item_edited));

	VBoxContainer *installed_templates_container = heap_new(VBoxContainer);
	installed_templates_container->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	center_split->add_child(installed_templates_container);

	HBoxContainer *installed_header = heap_new(HBoxContainer);
	installed_templates_container->add_child(installed_header);

	Label *template_header = heap_new(Label(TTRC("Installed Templates")));
	template_header->set_theme_type_variation("HeaderSmall");
	installed_header->add_child(template_header);

	open_folder_button = heap_new(Button);
	open_folder_button->set_tooltip_text(TTRC("Open templates directory."));
	open_folder_button->set_h_size_flags(Control::SIZE_EXPAND | Control::SIZE_SHRINK_END);
	installed_header->add_child(open_folder_button);
	open_folder_button->connect(SCENE_NAME(pressed), member_callable(this, &ExportTemplateManager::_open_template_directory));

	delete_all_button = heap_new(Button);
	delete_all_button->set_tooltip_text(TTRC("Remove all installed templates."));
	installed_header->add_child(delete_all_button);
	delete_all_button->connect(SCENE_NAME(pressed), member_callable(this, &ExportTemplateManager::_delete_all));

	installed_templates_tree = heap_new(Tree);
	installed_templates_tree->set_accessibility_name(TTRC("Installed Templates"));
	installed_templates_tree->set_hide_root(true);
	installed_templates_tree->set_theme_type_variation("TreeSecondary");
	installed_templates_tree->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	installed_templates_tree->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	installed_templates_container->add_child(installed_templates_tree);
	installed_templates_tree->connect("button_clicked", member_callable(this, &ExportTemplateManager::_tree_button_clicked));

	offline_container = heap_new(HBoxContainer);
	offline_container->set_alignment(BoxContainer::ALIGNMENT_CENTER);
	offline_container->hide();
	main_vb->add_child(offline_container);

	offline_mode_label = heap_new(Label(TTRC("Offline mode, some functionality is not available.")));
	offline_container->add_child(offline_mode_label);

	LinkButton *enable_online_button = heap_new(LinkButton);
	enable_online_button->set_text(TTRC("Go Online"));
	enable_online_button->set_v_size_flags(Control::SIZE_SHRINK_CENTER);
	offline_container->add_child(enable_online_button);
	enable_online_button->connect(SCENE_NAME(pressed), member_callable(this, &ExportTemplateManager::_force_online_mode));

	confirm_delete = heap_new(ConfirmationDialog);
	confirm_delete->set_flag(Window::FLAG_RESIZE_DISABLED, true);
	add_child(confirm_delete);
	confirm_delete->connect(SCENE_NAME(confirmed), member_callable(this, &ExportTemplateManager::_delete_confirmed));

	mirrors_requester = heap_new(HTTPRequest);
	mirrors_requester->connect("request_completed", member_callable(this, &ExportTemplateManager::_mirrors_request_completed));
	add_child(mirrors_requester);

	const String template_directory = _get_template_folder_path(ORBLIT_VERSION_FULL_CONFIG);
	for (int i = 0; i < 5; i++) {
		TemplateDownloader *downloader = heap_new(TemplateDownloader(template_directory));
		downloader->set_use_threads(true);
		add_child(downloader);
		downloaders.push_back(downloader);
		downloader->connect("download_completed", member_callable(this, &ExportTemplateManager::_download_request_completed));
		downloader->connect("download_failed", member_callable(this, &ExportTemplateManager::_download_request_failed));
	}
}

int TemplateDownloader::_find_sequence_backwards(const PackedByteArray &in_source, const PackedByteArray &in_target) const {
	const int64_t source_size = in_source.size();
	const int64_t target_size = in_target.size();

	if (target_size == 0) {
		return -1;
	}
	if (target_size > source_size) {
		return -1;
	}
	const uint8_t *src_ptr = in_source.ptr();
	const uint8_t *tgt_ptr = in_target.ptr();

	for (int64_t i = source_size - target_size; i >= 0; i--) {
		if (memcmp(&src_ptr[i], tgt_ptr, target_size) == 0) {
			return (int)i;
		}
	}
	return -1;
}

String TemplateDownloader::_get_download_error(int in_result, int in_response_code) const {
	switch (in_result) {
		case HTTPRequest::RESULT_CANT_RESOLVE:
			return TTR("Can't resolve the requested address");
		case HTTPRequest::RESULT_BODY_SIZE_LIMIT_EXCEEDED:
		case HTTPRequest::RESULT_CONNECTION_ERROR:
		case HTTPRequest::RESULT_CHUNKED_BODY_SIZE_MISMATCH:
		case HTTPRequest::RESULT_TLS_HANDSHAKE_ERROR:
		case HTTPRequest::RESULT_CANT_CONNECT:
			return TTR("Can't connect to the mirror");
		case HTTPRequest::RESULT_NO_RESPONSE:
			return TTR("No response from the mirror");
		case HTTPRequest::RESULT_TIMEOUT:
			return TTR("Request timed out");
		case HTTPRequest::RESULT_REQUEST_FAILED:
			return TTR("Request failed");
		case HTTPRequest::RESULT_REDIRECT_LIMIT_REACHED:
			return TTR("Request ended up in a redirect loop");
	}

	switch (in_response_code) {
		case HTTPClient::RESPONSE_FORBIDDEN:
			return TTR("Forbidden");
		case HTTPClient::RESPONSE_NOT_FOUND:
			return TTR("Not found");
		default: // Handle only common errors.
			return vformat(TTR("Response code: %d"), in_response_code);
	}
}

void TemplateDownloader::_request_completed(int in_result, int in_response_code, const PackedStringArray &in_headers, const PackedByteArray &in_body) {
	switch (current_step) {
		case Step::WAITING: {
			_download_failed(String()); // Not really possible to happen, so just fail with empty message.
			RETURN_AFTER_ERROR_MSG("Request completed on wrong step.");
		} break;

		case Step::QUERYING: {
			if (in_result != HTTPRequest::RESULT_SUCCESS || in_response_code != HTTPClient::RESPONSE_OK) {
				_download_failed(_get_download_error(in_result, in_response_code));
				return;
			}
			for (const String &header : in_headers) {
				if (header.to_lower().begins_with("content-length:")) {
					file_size = header.split(":")[1].to_int();
				}
			}

			current_step = Step::SCANNING;
			// Request the last 64 KB of the file to read the Central Directory.
			const String tail_range = vformat("Range: bytes=%d-%d", MAX(0, file_size - 0x10000), file_size - 1);

			Error err = request(url, PackedStringArray{ tail_range }, HTTPClient::METHOD_GET);
			if (err != OK) {
				_download_failed(vformat(TTR("Download request failed: %s."), TTR(error_names[err])));
			}
		} break;

		case Step::SCANNING: {
			if (in_result != HTTPRequest::RESULT_SUCCESS || in_response_code != HTTPClient::RESPONSE_PARTIAL_CONTENT) {
				_download_failed(_get_download_error(in_result, in_response_code));
				return;
			}
			PackedByteArray eocd_sig = { 0x50, 0x4b, 0x05, 0x06 };
			int eocd_pos = _find_sequence_backwards(in_body, eocd_sig);
			if (eocd_pos == -1) {
				_download_failed(TTR("Invalid template archive header."));
				return;
			}
			const uint8_t *tail_data = in_body.ptr();

			int total_entries = decode_uint16(tail_data + eocd_pos + 10);
			int cd_start_offset = decode_uint32(tail_data + eocd_pos + 16);
			int buffer_start_abs = file_size - in_body.size();
			int current_pos = cd_start_offset - buffer_start_abs;
			const String target_path = "templates/" + filename;

			for (int i = 0; i < total_entries; i++) {
				if (decode_uint32(tail_data + current_pos) != 0x02014b50) {
					break;
				}

				int comp_method = decode_uint16(tail_data + current_pos + 10); // 0 = Stored, 8 = Deflated
				int comp_size = decode_uint32(tail_data + current_pos + 20);
				int uncomp_size = decode_uint32(tail_data + current_pos + 24);
				int name_len = decode_uint16(tail_data + current_pos + 28);
				int extra_len = decode_uint16(tail_data + current_pos + 30);
				int comm_len = decode_uint16(tail_data + current_pos + 32);
				int local_offset = decode_uint32(tail_data + current_pos + 42);

				int full_record_len = 46 + name_len + extra_len + comm_len;
				const PackedByteArray raw_record = in_body.slice(current_pos, current_pos + full_record_len);
				const String file_name = String::utf8((const char *)in_body.slice(current_pos + 46, current_pos + 46 + name_len).ptr(), name_len);

				if (file_name == target_path) {
					file_info.offset = local_offset;
					file_info.compressed_size = comp_size;
					file_info.uncompressed_size = uncomp_size;
					file_info.raw_record = raw_record;
					file_info.method = comp_method;
					file_info.name = file_name;
					break;
				}
				current_pos += full_record_len;
			}

			if (file_info.name.is_empty()) {
				_download_failed(TTR("Requested template not found in the archive."));
				return;
			}

			fragment_start_byte = file_info.offset;
			fragment_end_byte = file_info.offset + file_info.compressed_size + file_info.raw_record.size();
			request_start_partial_size = 0;
			retry_count = 0;
			range_restart_attempted = false;
			_clear_partial_download();
			current_step = Step::DOWNLOADING;

			Error err = _request_file_fragment();
			if (err != OK) {
				_download_failed(vformat(TTR("Download request failed: %s."), TTR(error_names[err])));
			}
		} break;

		case Step::DOWNLOADING: {
			if (in_result != HTTPRequest::RESULT_SUCCESS || in_response_code != HTTPClient::RESPONSE_PARTIAL_CONTENT) {
				if (in_result == HTTPRequest::RESULT_SUCCESS && in_response_code == HTTPClient::RESPONSE_REQUESTED_RANGE_NOT_SATISFIABLE && !range_restart_attempted) {
					range_restart_attempted = true;
					retry_count = 0;
					request_start_partial_size = 0;
					_clear_partial_download();

					Error err = _request_file_fragment();
					if (err != OK) {
						_download_failed(vformat(TTR("Download request failed: %s."), TTR(error_names[err])));
					}
					return;
				}

				if (_is_retryable_result(in_result, in_response_code)) {
					if (in_result == HTTPRequest::RESULT_SUCCESS) {
						request_start_partial_size = 0;
						_clear_partial_download();
					}
					_retry_file_fragment(_get_download_error(in_result, in_response_code));
					return;
				}

				_download_failed(_get_download_error(in_result, in_response_code));
				return;
			}
			_download_completed();
		} break;
	}
}

void TemplateDownloader::_download_failed(const String &in_reason) {
	const String failed_file = filename;
	cancel_download();
	emit_signal(CACHED_NAME("download_failed"), failed_file, in_reason);
}

bool TemplateDownloader::_is_retryable_result(int in_result, int in_response_code) const {
	switch (in_result) {
		case HTTPRequest::RESULT_CONNECTION_ERROR:
		case HTTPRequest::RESULT_CHUNKED_BODY_SIZE_MISMATCH:
		case HTTPRequest::RESULT_TLS_HANDSHAKE_ERROR:
		case HTTPRequest::RESULT_CANT_CONNECT:
		case HTTPRequest::RESULT_NO_RESPONSE:
		case HTTPRequest::RESULT_TIMEOUT:
			return true;
	}

	return in_result == HTTPRequest::RESULT_SUCCESS &&
			(in_response_code == HTTPClient::RESPONSE_REQUEST_TIMEOUT ||
					in_response_code == HTTPClient::RESPONSE_TOO_MANY_REQUESTS ||
					in_response_code == HTTPClient::RESPONSE_INTERNAL_SERVER_ERROR ||
					in_response_code == HTTPClient::RESPONSE_BAD_GATEWAY ||
					in_response_code == HTTPClient::RESPONSE_SERVICE_UNAVAILABLE ||
					in_response_code == HTTPClient::RESPONSE_GATEWAY_TIMEOUT);
}

int64_t TemplateDownloader::_get_fragment_download_size() const {
	if (fragment_end_byte < fragment_start_byte) {
		return 0;
	}
	return fragment_end_byte - fragment_start_byte + 1;
}

int64_t TemplateDownloader::_get_partial_download_size() const {
	if (partial_download_path.is_empty() || !FileAccess::exists(partial_download_path)) {
		return 0;
	}

	Ref<FileAccess> f = FileAccess::open(partial_download_path, FileAccess::READ);
	if (f.is_null()) {
		return 0;
	}
	return MIN((int64_t)f->get_length(), _get_fragment_download_size());
}

void TemplateDownloader::_clear_partial_download() {
	if (!partial_download_path.is_empty() && FileAccess::exists(partial_download_path)) {
		DirAccess::remove_absolute(partial_download_path);
	}
}

Error TemplateDownloader::_request_file_fragment() {
	const int64_t fragment_size = _get_fragment_download_size();
	if (fragment_size <= 0) {
		return ERR_INVALID_DATA;
	}

	int64_t partial_size = _get_partial_download_size();
	if (partial_size >= fragment_size) {
		_download_completed();
		return OK;
	}

	request_start_partial_size = partial_size;
	const int64_t request_start_byte = fragment_start_byte + partial_size;
	const String data_range = vformat("Range: bytes=%d-%d", request_start_byte, fragment_end_byte);

	set_download_file(partial_download_path);
	set_keep_partial_download(true);
	set_append_to_download_file(partial_size > 0);
	return request(url, PackedStringArray{ data_range }, HTTPClient::METHOD_GET);
}

bool TemplateDownloader::_retry_file_fragment(const String &in_reason) {
	if (retry_count >= MAX_DOWNLOAD_RETRIES) {
		_download_failed(vformat(TTR("%s. Download failed after %d retries."), in_reason, MAX_DOWNLOAD_RETRIES));
		return false;
	}

	retry_count++;
	Error err = _request_file_fragment();
	if (err != OK) {
		_download_failed(vformat(TTR("Download request failed: %s."), TTR(error_names[err])));
		return false;
	}
	return true;
}

void TemplateDownloader::_download_completed() {
	Ref<FileAccess> fragment_file = FileAccess::open(partial_download_path, FileAccess::READ);
	if (fragment_file.is_null()) {
		_download_failed(TTR("Failed to open downloaded template fragment."));
		return;
	}

	const int64_t fragment_size = fragment_file->get_length();
	PackedByteArray fragment_data;
	fragment_data.resize(fragment_size);
	const uint64_t bytes_read = fragment_file->get_buffer(fragment_data.ptrw(), fragment_data.size());
	fragment_file.unref();
	if (bytes_read != (uint64_t)fragment_size) {
		_download_failed(TTR("Failed to read downloaded template fragment."));
		return;
	}

	const String mini_zip_path = EditorPaths::get_singleton()->get_temp_dir().path_join(filename + ".zip");
	const uint8_t *fragment = fragment_data.ptr();

	const int local_file_header_size = 30;
	if (fragment_data.size() < local_file_header_size) {
		_download_failed(vformat(TTR("Archive fragment too small. Loaded: %d, required: %d."), fragment_data.size(), local_file_header_size));
		return;
	}

	int local_name_len = decode_uint16(fragment + 26);
	int local_extra_len = decode_uint16(fragment + 28);
	int full_file_chunk_size = local_file_header_size + local_name_len + local_extra_len + file_info.compressed_size;

	if (fragment_data.size() < full_file_chunk_size) {
		_download_failed(vformat(TTR("Archive fragment too small. Loaded: %d, required: %d."), fragment_data.size(), full_file_chunk_size));
		return;
	}

	const PackedByteArray clean_fragment = fragment_data.slice(0, full_file_chunk_size);

	PackedByteArray cd_record = file_info.raw_record.duplicate();
	uint8_t *record_write = cd_record.ptrw();
	encode_uint32(0, record_write + 42); // IMPORTANT: Set the offset to 0, as the file is at the very beginning of the mini-ZIP.

	// EOCD (End of Central Directory)
	PackedByteArray eocd;
	eocd.resize_initialized(22);

	uint8_t *eocd_write = eocd.ptrw();
	encode_uint32(0x06054b50, eocd_write); // Signature (4 bytes).
	// Offsets 4-7 remain 0 (disk numbers).
	encode_uint16(1, eocd_write + 8); // Number of entries on this disk (2 bytes).
	encode_uint16(1, eocd_write + 10); // Total number of entries (2 bytes).
	encode_uint32(cd_record.size(), eocd_write + 12); // Central Directory size (4 bytes).
	encode_uint32(clean_fragment.size(), eocd_write + 16); // CD start offset (after file data) (4 bytes).

	// Write Mini-Zip to a file.
	Ref<FileAccess> f = FileAccess::open(mini_zip_path, FileAccess::WRITE);
	if (f.is_null()) {
		_download_failed(TTR("Failed to open mini-ZIP for writing."));
		return;
	}
	f->store_buffer(clean_fragment);
	f->store_buffer(cd_record);
	f->store_buffer(eocd);
	f.unref();

	PackedByteArray extracted_data;
	{
		// Read back the mini-ZIP.
		Ref<FileAccess> zip_access;
		zlib_filefunc_def io = zipio_create_io(&zip_access);
		unzFile uzf = unzOpen2(mini_zip_path.utf8().get_data(), &io);
		if (!uzf) {
			_download_failed(TTR("ZIP reader could not open mini-ZIP."));
			return;
		}

		// IMPORTANT: The path in the ZIP reader must exactly match the one in the CD.

		int err = UNZ_OK;

		// Locate and open the file.
		err = orblit_unzip_locate_file(uzf, file_info.name, true);
		if (err != UNZ_OK) {
			unzClose(uzf);
			_download_failed(TTR("File does not exist in ZIP archive."));
			return;
		}

		err = unzOpenCurrentFile(uzf);
		if (err != UNZ_OK) {
			unzClose(uzf);
			_download_failed(TTR("Could not open file within ZIP archive."));
			return;
		}

		// Read the file info.
		unz_file_info info;
		err = unzGetCurrentFileInfo(uzf, &info, nullptr, 0, nullptr, 0, nullptr, 0);
		if (err != UNZ_OK) {
			unzCloseCurrentFile(uzf);
			unzClose(uzf);
			_download_failed(TTR("Unable to read file information from ZIP archive."));
			return;
		}

		// Read the file data.
		extracted_data.resize(info.uncompressed_size);
		uint8_t *buffer = extracted_data.ptrw();
		int to_read = extracted_data.size();
		while (to_read > 0) {
			int bytes_read_current = unzReadCurrentFile(uzf, buffer, to_read);
			if (bytes_read_current < 0 || (bytes_read_current == UNZ_EOF && to_read != 0)) {
				unzCloseCurrentFile(uzf);
				unzClose(uzf);
				_download_failed(TTR("IO/zlib error reading file from ZIP archive."));
				return;
			}
			buffer += bytes_read_current;
			to_read -= bytes_read_current;
		}

		// Verify the data and return.
		err = unzCloseCurrentFile(uzf);
		if (err != UNZ_OK) {
			unzClose(uzf);
			_download_failed(TTR("CRC error reading file from ZIP archive."));
			return;
		}
		unzClose(uzf);
	}

	if (extracted_data.is_empty()) {
		_download_failed(TTR("Mini-ZIP data was empty."));
		// The mini-ZIP is not deleted for inspection.
		return;
	}

	DirAccess::remove_absolute(mini_zip_path);

	f = FileAccess::open(target_directory.path_join(filename), FileAccess::WRITE);
	if (f.is_null()) {
		_download_failed(TTR("Failed to open template file for writing."));
		return;
	}
	f->store_buffer(extracted_data);
	f.unref();

	const String completed_file = filename;
	_clear_partial_download();
	set_download_file(String());
	set_keep_partial_download(false);
	set_append_to_download_file(false);

	current_step = Step::WAITING;
	filename = String();
	url = String();
	file_size = 0;
	file_info = FileInfo();
	fragment_start_byte = 0;
	fragment_end_byte = 0;
	request_start_partial_size = 0;
	retry_count = 0;
	range_restart_attempted = false;
	partial_download_path = String();

	emit_signal(CACHED_NAME("download_completed"), completed_file);
}

void TemplateDownloader::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_POSTINITIALIZE: {
			connect(CACHED_NAME("request_completed"), member_callable(this, &TemplateDownloader::_request_completed), CONNECT_DEFERRED);
		} break;
	}
}

void TemplateDownloader::register_members() {
	ADD_SIGNAL(MethodInfo("download_completed"));
	ADD_SIGNAL(MethodInfo("download_failed"));
}

Error TemplateDownloader::download_template(const String &in_file_name, const String &in_source) {
	url = in_source;
	filename = in_file_name;
	partial_download_path = EditorPaths::get_singleton()->get_temp_dir().path_join((filename + "-" + url).md5_text() + "-" + filename.validate_filename() + ".part");
	_clear_partial_download();

	set_download_file(String());
	set_keep_partial_download(false);
	set_append_to_download_file(false);
	request_start_partial_size = 0;
	retry_count = 0;
	range_restart_attempted = false;
	current_step = Step::QUERYING;
	return request(in_source, PackedStringArray(), HTTPClient::METHOD_HEAD);
}

void TemplateDownloader::cancel_download() {
	cancel_request();
	_clear_partial_download();

	current_step = Step::WAITING;
	filename = String();
	url = String();
	partial_download_path = String();
	file_size = 0;
	file_info = FileInfo();
	fragment_start_byte = 0;
	fragment_end_byte = 0;
	request_start_partial_size = 0;
	retry_count = 0;
	range_restart_attempted = false;
}

float TemplateDownloader::get_download_progress() const {
	if (current_step == Step::DOWNLOADING) {
		const int64_t fragment_size = _get_fragment_download_size();
		if (fragment_size <= 0) {
			return 0.0f;
		}
		const int64_t downloaded_size = MIN(request_start_partial_size + get_downloaded_bytes(), fragment_size);
		return (float)downloaded_size / (float)fragment_size;
	}
	return 0.0f;
}

String PlatformTemplateDownload::find_first_mirror(const PackedByteArray &in_mirror_list) {
	JSON json;
	if (json.parse(String::utf8((const char *)in_mirror_list.ptr(), in_mirror_list.size())) != OK) {
		return String();
	}

	const Dictionary data = json.get_data();
	const Array mirrors = data.get("mirrors", Array());
	for (const Variant &mirror : mirrors) {
		const Variant url = Dictionary(mirror).get("url", Variant());
		if (url.get_type() == Variant::STRING && !String(url).is_empty()) {
			return url;
		}
	}
	return String();
}

void PlatformTemplateDownload::start(const PackedStringArray &in_files_arg) {
	RETURN_IF(is_downloading());
	RETURN_IF(in_files_arg.is_empty());

	files = in_files_arg;
	next_file = 0;
	const Error err = mirror_request->request(vformat(ORBLIT_VERSION_WEBSITE "/mirrorlist/%s.json", ORBLIT_VERSION_FULL_CONFIG));
	if (err != OK) {
		_fail(vformat(TTR("Mirror list request failed: %s."), TTR(error_names[err])));
	}
}

void PlatformTemplateDownload::cancel() {
	mirror_request->cancel_request();
	downloader->cancel_download();
	files.clear();
}

float PlatformTemplateDownload::get_progress() const {
	if (files.is_empty()) {
		return 0.0f;
	}
	return (next_file + downloader->get_download_progress()) / files.size();
}

// The parameters follow the request_completed signal, so the headers stay unread.
void PlatformTemplateDownload::_mirror_request_completed(int in_result, int in_response_code, const PackedStringArray &in_headers, const PackedByteArray &in_body) {
	if (in_result == HTTPRequest::RESULT_SUCCESS && in_response_code == HTTPClient::RESPONSE_NOT_FOUND) {
		_fail(TTR("This editor version has no templates online. Install them from a TPZ file in Manage Export Templates."));
		return;
	}
	if (in_result != HTTPRequest::RESULT_SUCCESS || in_response_code != HTTPClient::RESPONSE_OK) {
		_fail(vformat(TTR("Could not get the list of mirrors. Result: %d. Response code: %d."), in_result, in_response_code));
		return;
	}

	mirror_url = find_first_mirror(in_body);
	if (mirror_url.is_empty()) {
		_fail(TTR("The list of mirrors has no download for this version."));
		return;
	}
	DirAccess::make_dir_recursive_absolute(EditorPaths::get_singleton()->get_export_templates_dir().path_join(ORBLIT_VERSION_FULL_CONFIG));
	_download_next();
}

void PlatformTemplateDownload::_download_next() {
	// A cancel can land while this call waits a frame.
	if (!is_downloading()) {
		return;
	}
	if (next_file == files.size()) {
		files.clear();
		emit_signal(CACHED_NAME("finished"));
		return;
	}

	const Error err = downloader->download_template(files[next_file], mirror_url);
	if (err != OK) {
		_fail(vformat(TTR("%s: download request failed: %s."), files[next_file], TTR(error_names[err])));
	}
}

void PlatformTemplateDownload::_file_downloaded() {
	next_file++;
	// The downloader emits from inside its own request handler, so the next request waits a frame.
	member_callable(this, &PlatformTemplateDownload::_download_next).call_deferred();
}

void PlatformTemplateDownload::_file_failed(const String &in_file, const String &in_reason) {
	// The downloader's thread can still report a request that a cancel cut short.
	if (!is_downloading()) {
		return;
	}
	_fail(vformat("%s: %s", in_file, in_reason));
}

void PlatformTemplateDownload::_fail(const String &in_reason) {
	files.clear();
	emit_signal(CACHED_NAME("failed"), in_reason);
}

void PlatformTemplateDownload::register_members() {
	ADD_SIGNAL(MethodInfo("finished"));
	ADD_SIGNAL(MethodInfo("failed", PropertyInfo(Variant::STRING, "reason")));
}

PlatformTemplateDownload::PlatformTemplateDownload() {
	mirror_request = heap_new(HTTPRequest);
	add_child(mirror_request);
	mirror_request->connect("request_completed", member_callable(this, &PlatformTemplateDownload::_mirror_request_completed));

	downloader = heap_new(TemplateDownloader(EditorPaths::get_singleton()->get_export_templates_dir().path_join(ORBLIT_VERSION_FULL_CONFIG)));
	downloader->set_use_threads(true);
	add_child(downloader);
	downloader->connect("download_completed", member_callable(this, &PlatformTemplateDownload::_file_downloaded).unbind(1));
	downloader->connect("download_failed", member_callable(this, &PlatformTemplateDownload::_file_failed));
}
