/**************************************************************************/
/*  export_plugin.cpp                                                     */

#include "export_plugin.h"

#include "logo_svg.gen.h"
#include "pe_fixups.h"
#include "pe_image.h"
#include "run_icon_svg.gen.h"
#include "template_modifier.h"
#include "windows_companion_libs.h"
#include "windows_ico.h"

#include "core/config/project_settings.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/zip_io.h"
#include "core/os/os.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/export/editor_export.h"
#include "editor/file_system/editor_paths.h"
#include "editor/themes/editor_scale.h"
#include "scene/resources/image_texture.h"

#include "modules/image_formats/svg/image_loader_svg.h"

#ifdef WINDOWS_ENABLED
#include "shlobj.h"

namespace {

// Converts long path to Windows UNC format.
String fix_path(const String &in_path) {
	String path = in_path;
	if (in_path.is_relative_path()) {
		Char16String current_dir_name;
		size_t str_len = GetCurrentDirectoryW(0, nullptr);
		current_dir_name.resize_uninitialized(str_len + 1);
		GetCurrentDirectoryW(current_dir_name.size(), (LPWSTR)current_dir_name.ptrw());
		path = String::utf16((const char16_t *)current_dir_name.get_data()).trim_prefix(R"(\\?\)").replace_char('\\', '/').path_join(path);
	}
	path = path.simplify_path();
	path = path.replace_char('/', '\\');
	if (path.size() >= MAX_PATH && !path.is_network_share_path() && !path.begins_with(R"(\\?\)")) {
		path = R"(\\?\)" + path;
	}
	return path;
}

void notify_shell_item(const String &in_path) {
	const String windows_path = fix_path(in_path);
	SHChangeNotify(SHCNE_UPDATEITEM, SHCNF_PATH, (LPCWSTR)windows_path.utf16().get_data(), nullptr);
}

// Updates the icon cache of the shell for the new files.
void notify_shell_of_export(const String &in_path) {
	notify_shell_item(in_path);

	const String wrapper_path = in_path.get_basename() + ".console.exe";
	if (FileAccess::exists(wrapper_path)) {
		notify_shell_item(wrapper_path);
	}

	notify_shell_item(in_path.get_base_dir());
	SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
}

} // namespace

#endif // WINDOWS_ENABLED

Error EditorExportPlatformWindows::_process_icon(const Ref<EditorExportPreset> &in_preset, const String &in_src_path, const String &in_dst_path) {
	WindowsIconImages images;
	if (in_src_path.get_extension() == "ico") {
		RETURN_IF_ERROR(windows_ico_read(in_src_path, images));
	} else {
		Error err;
		const Ref<Image> source = _load_icon_or_splash_image(in_src_path, &err);
		RETURN_VALUE_IF(err != OK || source.is_null() || source->is_empty(), ERR_CANT_OPEN);
		const int interpolation = in_preset->get("application/icon_interpolation");
		RETURN_IF_ERROR(windows_ico_render(source, Image::Interpolation(interpolation), images));
	}

	for (const int size : windows_ico_missing_sizes(images)) {
		add_message(EXPORT_MESSAGE_WARNING, TTR("Resources Modification"), vformat(TTR("Icon size \"%d\" is missing."), size));
	}
	return windows_ico_write(in_dst_path, images);
}

String EditorExportPlatformWindows::_icon_path_for(const Ref<EditorExportPreset> &in_preset, bool in_console_icon) const {
	String icon_path;
	if (in_preset->get("application/icon") != "") {
		icon_path = in_preset->get("application/icon");
	} else if (get_project_setting(in_preset, "application/config/windows_native_icon") != "") {
		icon_path = get_project_setting(in_preset, "application/config/windows_native_icon");
	} else {
		icon_path = get_project_setting(in_preset, "application/config/icon");
	}
	icon_path = ProjectSettings::get_singleton()->globalize_path(icon_path);

	if (in_console_icon) {
		const String console_icon_path = ProjectSettings::get_singleton()->globalize_path(in_preset->get("application/console_wrapper_icon"));
		if (!console_icon_path.is_empty() && FileAccess::exists(console_icon_path)) {
			icon_path = console_icon_path;
		}
	}
	return icon_path;
}

Error EditorExportPlatformWindows::_add_data(const Ref<EditorExportPreset> &in_preset, const String &in_path, bool in_console_icon) {
	const String icon_path = _icon_path_for(in_preset, in_console_icon);
	const String temporary_icon = EditorPaths::get_singleton()->get_temp_dir().path_join("_tmp.ico");
	if (!icon_path.is_empty() && _process_icon(in_preset, icon_path, temporary_icon) != OK) {
		add_message(EXPORT_MESSAGE_WARNING, TTR("Resources Modification"), vformat(TTR("Invalid icon file \"%s\"."), icon_path));
	}

	// A missing temporary icon makes the template modifier fall back to the blue icon.
	TemplateModifier::modify(in_preset, in_path, temporary_icon);

	if (FileAccess::exists(temporary_icon)) {
		DirAccess::remove_file_or_error(temporary_icon);
	}
	return OK;
}

Error EditorExportPlatformWindows::modify_template(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path, BitField<EditorExportPlatform::DebugFlags> in_flags_arg) {
	if (in_preset->get("application/modify_resources")) {
		_add_data(in_preset, in_path, false);
		const String wrapper_path = in_path.get_basename() + ".console.exe";
		if (FileAccess::exists(wrapper_path)) {
			_add_data(in_preset, wrapper_path, true);
		}
	}
	return OK;
}

Error EditorExportPlatformWindows::sign_shared_object(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path) {
	return in_preset->get("codesign/enable") ? _code_sign(in_preset, in_path) : OK;
}

Error EditorExportPlatformWindows::_resolve_template(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_arch, String &out_template_path) {
	const String custom = in_preset->get(in_debug ? "custom_template/debug" : "custom_template/release");
	out_template_path = custom.strip_edges();
	if (out_template_path.is_empty()) {
		out_template_path = find_export_template(get_template_file_name(in_debug ? "debug" : "release", in_arch));
		return OK;
	}

	const String template_arch = pe_file_architecture(out_template_path);
	if (in_arch != template_arch) {
		add_message(EXPORT_MESSAGE_ERROR, TTR("Prepare Templates"), vformat(TTR("Mismatching custom export template executable architecture: found \"%s\", expected \"%s\"."), template_arch, in_arch));
		return ERR_CANT_CREATE;
	}
	return OK;
}

Error EditorExportPlatformWindows::_stage_zip_folder(const String &in_folder) {
	const Ref<DirAccess> folder = DirAccess::create_for_path(in_folder);
	if (folder.is_null()) {
		add_message(EXPORT_MESSAGE_ERROR, TTR("Prepare Templates"), vformat(TTR("Could not create and open the directory: \"%s\""), in_folder));
		return ERR_CANT_CREATE;
	}
	if (DirAccess::exists(in_folder) && folder->change_dir(in_folder) == OK) {
		folder->erase_contents_recursive();
	}
	folder->make_dir_recursive(in_folder);
	return OK;
}

void EditorExportPlatformWindows::_copy_companion_libraries(const Ref<EditorExportPreset> &in_preset, const String &in_template_path, const String &in_output_path, const String &in_arch) {
	// Auto means the libraries are needed when the project picks the driver that uses them.
	const bool uses_angle = String(get_project_setting(in_preset, "rendering/gl_compatibility/driver.windows")) == "opengl3_angle" && String(get_project_setting(in_preset, "rendering/renderer/rendering_method")) == "gl_compatibility";
	const bool uses_d3d12 = String(get_project_setting(in_preset, "rendering/rendering_device/driver.windows")) == "d3d12" && String(get_project_setting(in_preset, "rendering/renderer/rendering_method")) != "gl_compatibility";

	WindowsLibrarySelection selection;
	selection.angle = windows_choice_includes(in_preset->get("application/export_angle"), uses_angle);
	selection.d3d12 = windows_choice_includes(in_preset->get("application/export_d3d12"), uses_d3d12);
	selection.d3d12_in_architecture_folder = in_preset->get("application/d3d12_agility_sdk_multiarch");

	const Ref<DirAccess> files = DirAccess::create(DirAccess::ACCESS_FILESYSTEM);
	const String source_folder = in_template_path.get_base_dir();
	const String target_folder = in_output_path.get_base_dir();
	for (const WindowsLibraryCopy &copy : windows_companion_libraries(in_arch, selection)) {
		const String source = source_folder.path_join(copy.source);
		if (!files->file_exists(source)) {
			continue;
		}
		if (!copy.target.get_base_dir().is_empty()) {
			files->make_dir_recursive(target_folder.path_join(copy.target.get_base_dir()));
		}
		files->copy(source, target_folder.path_join(copy.target), get_chmod_flags());
	}
}

void EditorExportPlatformWindows::_sign_outputs(const Ref<EditorExportPreset> &in_preset, const String &in_path, const String &in_pack_path) {
	if (!in_preset->get("codesign/enable")) {
		return;
	}
	_code_sign(in_preset, in_pack_path);
	const String wrapper_path = in_path.get_basename() + ".console.exe";
	if (FileAccess::exists(wrapper_path)) {
		_code_sign(in_preset, wrapper_path);
	}
}

void EditorExportPlatformWindows::_write_zip(const String &in_zip_path, const String &in_folder, const String &in_package_name) {
	if (FileAccess::exists(in_zip_path)) {
		OS::get_singleton()->move_to_trash(in_zip_path);
	}

	Ref<FileAccess> zip_stream;
	zlib_filefunc_def zip_io = zipio_create_io(&zip_stream);
	zipFile zip = zipOpen2(in_zip_path.utf8().get_data(), APPEND_STATUS_CREATE, nullptr, &zip_io);
	zip_folder_recursive(zip, in_folder, "", in_package_name);
	zipClose(zip, nullptr);

	const Ref<DirAccess> folder = DirAccess::create_for_path(in_folder);
	if (folder->change_dir(in_folder) == OK) {
		folder->erase_contents_recursive();
		folder->change_dir("..");
		folder->remove(in_package_name);
	}
}

Error EditorExportPlatformWindows::export_project(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path, BitField<EditorExportPlatform::DebugFlags> in_flags_arg, bool in_notify) {
	const String arch = in_preset->get("binary_format/architecture");
	String template_path;
	RETURN_IF_ERROR(_resolve_template(in_preset, in_debug, arch, template_path));

	const bool export_as_zip = in_path.ends_with("zip");
	const bool embedded = in_preset->get("binary_format/embed_pck");

	const String project_name = get_project_setting(in_preset, "application/config/name");
	const String package_name = OS::get_singleton()->get_safe_dir_name(project_name.is_empty() ? "Unnamed" : project_name);
	const String staging_folder = EditorPaths::get_singleton()->get_temp_dir().path_join(package_name);

	String path = in_path;
	if (export_as_zip) {
		RETURN_IF_ERROR(_stage_zip_folder(staging_folder));
		path = staging_folder.path_join(in_path.get_file().get_basename() + ".exe");
	}
	_copy_companion_libraries(in_preset, template_path, path, arch);

	// The pack goes into a temporary file first when it is embedded, and the executable is replaced at the end.
	const String pck_path = embedded ? path.get_basename() + ".tmp" : path;
	ExportNotifier notifier(*this, in_preset, in_debug, in_path, in_flags_arg, export_as_zip);
	Error err = EditorExportPlatformPC::export_project(in_preset, in_debug, pck_path, in_flags_arg, !export_as_zip);
	if (err != OK) {
		// The base class has reported the problem.
		return err;
	}

	_sign_outputs(in_preset, path, pck_path);
	if (embedded) {
		err = DirAccess::create_for_path(path.get_base_dir())->rename(pck_path, path);
		if (err != OK) {
			add_message(EXPORT_MESSAGE_ERROR, TTR("PCK Embedding"), vformat(TTR("Failed to rename temporary file \"%s\"."), pck_path));
		}
	}

	if (export_as_zip) {
		_write_zip(in_path, staging_folder, package_name);
	}
#ifdef WINDOWS_ENABLED
	else {
		notify_shell_of_export(path);
	}
#endif
	return err;
}

String EditorExportPlatformWindows::get_template_file_name(const String &in_target, const String &in_arch) const {
	return "windows_" + in_target + "_" + in_arch + ".exe";
}

List<String> EditorExportPlatformWindows::get_binary_extensions(const Ref<EditorExportPreset> &in_preset) const {
	List<String> list;
	list.push_back("exe");
	list.push_back("zip");
	return list;
}

String EditorExportPlatformWindows::_custom_template_arch_error(const String &in_template_path, const String &in_arch, bool in_debug) const {
	const String custom = in_template_path.strip_edges();
	if (custom.is_empty() || !FileAccess::exists(custom)) {
		return String();
	}
	const String template_arch = pe_file_architecture(custom);
	if (in_arch == template_arch) {
		return String();
	}
	const String format = in_debug ? TTR("Mismatching custom debug export template executable architecture: found \"%s\", expected \"%s\".") : TTR("Mismatching custom release export template executable architecture: found \"%s\", expected \"%s\".");
	return vformat(format, template_arch, in_arch) + "\n";
}

bool EditorExportPlatformWindows::has_valid_export_configuration(const Ref<EditorExportPreset> &in_preset, String &out_error_arg, bool &out_missing_templates, bool in_debug) const {
	String err;
	const bool valid = EditorExportPlatformPC::has_valid_export_configuration(in_preset, err, out_missing_templates, in_debug);

	const String arch = in_preset->get("binary_format/architecture");
	err += _custom_template_arch_error(in_preset->get("custom_template/debug"), arch, true);
	err += _custom_template_arch_error(in_preset->get("custom_template/release"), arch, false);

	if (!err.is_empty()) {
		out_error_arg = err;
	}
	return valid;
}

Error EditorExportPlatformWindows::fixup_debug_symbol_link(const String &in_path, const String &in_symbol_file) {
	switch (pe_point_debug_link(in_path, in_symbol_file)) {
		case PeFixupStatus::CANNOT_OPEN:
			add_message(EXPORT_MESSAGE_ERROR, TTR("Debug Symbols Link"), vformat(TTR("Failed to open executable file \"%s\"."), in_path));
			return ERR_CANT_OPEN;
		case PeFixupStatus::BAD_HEADER:
			add_message(EXPORT_MESSAGE_ERROR, TTR("Debug Symbols Link"), TTR("Executable file header corrupted."));
			return ERR_FILE_CORRUPT;
		case PeFixupStatus::NO_STRING_TABLE:
			add_message(EXPORT_MESSAGE_ERROR, TTR("Debug Symbols Link"), TTR("String table missing."));
			return ERR_FILE_CORRUPT;
		case PeFixupStatus::OUT_OF_MEMORY:
			return ERR_OUT_OF_MEMORY;
		case PeFixupStatus::SECTION_MISSING:
			add_message(EXPORT_MESSAGE_WARNING, TTR("Debug Symbols Link"), TTR("Executable \".gnu_debuglink\" section not found."));
			return ERR_FILE_CORRUPT;
		case PeFixupStatus::OK:
			break;
	}
	return OK;
}

Error EditorExportPlatformWindows::fixup_embedded_pck(const String &in_path, int64_t in_embedded_start, int64_t in_embedded_size) {
	// Section offsets are 32 bit, so the whole executable has to fit in 4 GiB.
	if (in_embedded_size + in_embedded_start >= 0x100000000) {
		add_message(EXPORT_MESSAGE_ERROR, TTR("PCK Embedding"), TTR("Windows executables cannot be >= 4 GiB."));
		return ERR_INVALID_DATA;
	}

	switch (pe_embed_pck_section(in_path, in_embedded_start, in_embedded_size)) {
		case PeFixupStatus::CANNOT_OPEN:
			add_message(EXPORT_MESSAGE_ERROR, TTR("PCK Embedding"), vformat(TTR("Failed to open executable file \"%s\"."), in_path));
			return ERR_CANT_OPEN;
		case PeFixupStatus::BAD_HEADER:
			add_message(EXPORT_MESSAGE_ERROR, TTR("PCK Embedding"), TTR("Executable file header corrupted."));
			return ERR_FILE_CORRUPT;
		case PeFixupStatus::SECTION_MISSING:
			add_message(EXPORT_MESSAGE_ERROR, TTR("PCK Embedding"), TTR("Executable \"pck\" section not found."));
			return ERR_FILE_CORRUPT;
		default:
			return OK;
	}
}

void EditorExportPlatformWindows::get_platform_features(List<String> *out_features) const {
	EditorExportPlatformPC::get_platform_features(out_features);
	out_features->push_back("windows");
}

Ref<Texture2D> EditorExportPlatformWindows::get_run_icon() const {
	return run_icon;
}

void EditorExportPlatformWindows::initialize() {
	if (EditorNode::get_singleton()) {
		Ref<Image> img = heap_new(Image);
		const bool upsample = !Math::is_equal_approx(Math::round(EDSCALE), EDSCALE);

		ImageLoaderSVG::create_image_from_string(img, _windows_logo_svg, EDSCALE, upsample, HashMap<Color, Color>());
		set_logo(ImageTexture::create_from_image(img));

		ImageLoaderSVG::create_image_from_string(img, _windows_run_icon_svg, EDSCALE, upsample, HashMap<Color, Color>());
		run_icon = ImageTexture::create_from_image(img);

		Ref<Theme> theme = EditorNode::get_singleton()->get_editor_theme();
		if (theme.is_valid()) {
			stop_icon = theme->get_icon(CACHED_NAME("Stop"), EditorStringName(EditorIcons));
		} else {
			stop_icon.instantiate();
		}
	}
}
