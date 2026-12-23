/**************************************************************************/
/*  macos_template_unpack.cpp                                             */

// Fills the bundle from the template zip. Files that depend on the preset are
// rewritten on the way through.

#include "export_plugin.h"
#include "macos_arch.h"
#include "macos_bundle_plist.h"
#include "macos_export_job.h"
#include "macos_icons.h"
#include "macos_liquid_glass.h"
#include "macos_localized_strings.h"
#include "macos_zip_entry.h"

#include "editor/export/apple_embedded_privacy.h"
#include "editor/export/lipo.h"
#include "editor/export/macho.h"

namespace {

// The template holds more than one export needs: both builds, every
// architecture and the ANGLE libraries.
bool _macos_is_left_out(const MacOSUnpack &in_unpack, const String &in_file) {
	if (in_file == "Contents/Frameworks/libEGL.dylib" || in_file == "Contents/Frameworks/libGLESv2.dylib") {
		return !in_unpack.include_angle_libs;
	}
	if (in_file.begins_with("Contents/MacOS/orblit_")) {
		return !macos_is_wanted_template_binary(in_file, in_unpack.job.debug, in_unpack.job.architecture);
	}
	return false;
}

String _macos_template_text(const Vector<uint8_t> &in_data) {
	return String::utf8((const char *)in_data.ptr(), in_data.size());
}

MacOSInfoPlist _macos_info_plist_values(const MacOSExportJob &in_job) {
	const Ref<EditorExportPreset> &preset = in_job.preset;
	MacOSInfoPlist info;
	info.architecture = preset->get("binary_format/architecture");
	info.executable = in_job.pkg_name;
	info.project_name = EditorExportPlatform::get_project_setting(preset, "application/config/name");
	info.bundle_identifier = preset->get("application/bundle_identifier");
	info.short_version = preset->get_version("application/short_version");
	info.version = preset->get_version("application/version");
	info.signature = preset->get("application/signature");
	info.app_category = preset->get("application/app_category");
	info.copyright = preset->get("application/copyright");
	info.high_res = preset->get("display/high_res");
	info.min_version_arm64 = preset->get("application/min_macos_version_arm64");
	info.min_version_x86_64 = preset->get("application/min_macos_version_x86_64");
	info.additional_content = preset->get("application/additional_plist_content");
	info.platform_build = preset->get("xcode/platform_build");
	info.sdk_version = preset->get("xcode/sdk_version");
	info.sdk_name = preset->get("xcode/sdk_name");
	info.sdk_build = preset->get("xcode/sdk_build");
	info.xcode_version = preset->get("xcode/xcode_version");
	info.xcode_build = preset->get("xcode/xcode_build");
	info.usage_descriptions = macos_usage_descriptions(preset);
	return info;
}

// The first of these settings that names a file is the app's icon.
String _macos_icon_path(const Ref<EditorExportPreset> &in_preset) {
	if (in_preset->get("application/icon") != "") {
		return in_preset->get("application/icon");
	}
	if (EditorExportPlatform::get_project_setting(in_preset, "application/config/macos_native_icon") != "") {
		return EditorExportPlatform::get_project_setting(in_preset, "application/config/macos_native_icon");
	}
	return EditorExportPlatform::get_project_setting(in_preset, "application/config/icon");
}

} // namespace

// The template's icon stays when the project's cannot be read.
void EditorExportPlatformMacOS::_replace_icon(const Ref<EditorExportPreset> &in_preset, Vector<uint8_t> &r_data, Error &r_err) const {
	const String path = _macos_icon_path(in_preset);
	if (path.is_empty()) {
		return;
	}
	if (path.get_extension() == "icns") {
		const Ref<FileAccess> icon_file = FileAccess::open(path, FileAccess::READ);
		if (icon_file.is_valid()) {
			r_data.resize(icon_file->get_length());
			icon_file->get_buffer(r_data.ptrw(), r_data.size());
		}
		return;
	}
	const Ref<Image> icon = _load_icon_or_splash_image(path, &r_err);
	if (r_err == OK && icon.is_valid() && !icon->is_empty()) {
		r_data = macos_build_icns(icon, Image::Interpolation(int(in_preset->get("application/icon_interpolation"))));
	}
}

// The two property lists of the template hold placeholders for preset values.
void EditorExportPlatformMacOS::_fill_placeholders(const MacOSExportJob &in_job, const String &in_file, Vector<uint8_t> &r_data) {
	const Ref<EditorExportPreset> &preset = in_job.preset;
	if (in_file == "Contents/Info.plist") {
		const String glass_icon = preset->get("application/liquid_glass_icon");
		bool glass_exported = false;
#ifdef MACOS_ENABLED
		// The plist only names the icon when actool could compile it.
		glass_exported = !glass_icon.is_empty() && macos_export_liquid_glass_icon(*this, in_job.app_path, glass_icon) == OK;
#endif
		MacOSInfoPlist info = _macos_info_plist_values(in_job);
		info.liquid_glass_exported = glass_exported;
		info.liquid_glass_icon = glass_icon.get_file().get_basename();
		r_data = macos_fill_info_plist(_macos_template_text(r_data), info).to_utf8_buffer();
	} else if (in_file == "Contents/Resources/PrivacyInfo.xcprivacy") {
		const String collected = apple_privacy_collected_xml(apple_privacy_collected_data(preset));
		const String tracking = apple_privacy_tracking_xml(preset->get("privacy/tracking_enabled"), preset->get("privacy/tracking_domains"));
		r_data = macos_fill_privacy_manifest(_macos_template_text(r_data), collected, tracking).to_utf8_buffer();
	}
}

// Only hosts with Unix permissions can mark a program executable.
void EditorExportPlatformMacOS::_make_executable(const MacOSExportJob &in_job, const String &in_path, const String &in_shown_name) {
	FileAccess::set_unix_permissions(in_path, 0755);
#ifndef UNIX_ENABLED
	if (in_job.format == "app") {
		add_message(EXPORT_MESSAGE_INFO, TTR("Export"), vformat(TTR("Unable to set Unix permissions for executable \"%s\". Use \"chmod +x\" to set it after transferring the exported .app to macOS or Linux."), in_shown_name));
	}
#endif
}

// A link in the template is stored as the path it points to.
Error EditorExportPlatformMacOS::_place_link(const MacOSExportJob &in_job, const String &in_file, const Vector<uint8_t> &in_data) {
#ifndef UNIX_ENABLED
	add_message(EXPORT_MESSAGE_INFO, TTR("Export"), TTR("Relative symlinks are not supported on this OS, the exported project might be broken!"));
#endif
	const String link = in_job.app_path.path_join(in_file);
	Error err = macos_make_export_dir(*this, in_job.dir, link.get_base_dir());
	if (err != OK) {
		return err;
	}
	const String pointee = _macos_template_text(in_data);
	RETURN_VALUE_IF_MSG(pointee.is_absolute_path() || orblit_unzip_name_escapes(pointee), OK, vformat("Skipping \"%s\": the name leads outside the target folder.", in_file));
	err = in_job.dir->create_link(pointee, link);
	if (err != OK) {
		add_message(EXPORT_MESSAGE_ERROR, TTR("Export"), vformat(TTR("Could not created symlink \"%s\" -> \"%s\"."), pointee, link));
	}
	print_verbose(vformat("ADDING SYMLINK %s => %s\n", link, pointee));
	return err;
}

// Takes one architecture out of a universal binary.
void EditorExportPlatformMacOS::_write_binary_slice(const MacOSExportJob &in_job, const MacOSTemplateFile &in_file, Error &r_err) {
	LipO lip;
	lip.open_buffer(in_file.data);
	const int slice = macos_find_arch_slice(lip, in_job.architecture);
	if (slice == -1) {
		add_message(EXPORT_MESSAGE_ERROR, TTR("Export"), vformat(TTR("Could not find binary for architecture \"%s\" in universal binary \"%s\"."), in_job.architecture, in_file.source));
		r_err = ERR_CANT_CREATE;
	}
	// A missing slice is still asked for, which reports the bad index.
	if (!lip.extract_arch(slice, in_file.target)) {
		add_message(EXPORT_MESSAGE_ERROR, TTR("Export"), vformat(TTR("Could not open \"%s\"."), in_file.target));
		r_err = ERR_CANT_CREATE;
		return;
	}
	print_verbose(vformat("Extracted binary for architecture \"%s\" from universal binary \"%s\" to \"%s\".", in_job.architecture, in_file.source, in_file.target));
	_make_executable(in_job, in_file.target, "Contents/MacOS/" + in_file.target.get_file());
}

// A binary for the wrong processor is reported and still written.
void EditorExportPlatformMacOS::_write_file(const MacOSExportJob &in_job, const MacOSTemplateFile &in_file, Error &r_err) {
	const bool one_arch = in_job.architecture != "universal";
	if (one_arch && MachO::is_macho(in_file.data) && !macos_cputype_fits(MachO::get_cputype(in_file.data), in_job.architecture)) {
		add_message(EXPORT_MESSAGE_ERROR, TTR("Export"), vformat(TTR("Mismatching binary \"%s\" architecture: found \"%s\", expected \"%s\""), in_file.source, MachO::arch_name(MachO::get_cputype(in_file.data)), in_job.architecture));
	}

	Ref<FileAccess> file = FileAccess::open(in_file.target, FileAccess::WRITE);
	if (file.is_null()) {
		add_message(EXPORT_MESSAGE_ERROR, TTR("Export"), vformat(TTR("Could not open \"%s\"."), in_file.target));
		r_err = ERR_CANT_CREATE;
		return;
	}
	file->store_buffer(in_file.data.ptr(), in_file.data.size());
	// Closed so the check below reads the whole file.
	file.unref();
	if (is_executable(in_file.target)) {
		_make_executable(in_job, in_file.target, "Contents/MacOS/" + in_file.target.get_file());
	}
}

// Takes `r_file.target` from a path inside the bundle to the full path. Slices of
// a universal export wait until the whole template is read.
void EditorExportPlatformMacOS::_place_file(MacOSUnpack &r_unpack, MacOSTemplateFile &r_file, Error &r_err) {
	if (r_file.data.is_empty()) {
		return;
	}
	const MacOSExportJob &job = r_unpack.job;
	print_verbose("ADDING: " + r_file.target + " size: " + itos(r_file.data.size()));
	r_file.target = job.app_path.path_join(r_file.target);
	if (r_err == OK) {
		r_err = macos_make_export_dir(*this, job.dir, r_file.target.get_base_dir());
	}
	if (r_err != OK) {
		return;
	}

	const bool universal = job.architecture == "universal";
	if (universal && MachO::is_macho(r_file.data)) {
		r_unpack.universal_binaries[r_file.target].push_back(r_file.data);
	} else if (!universal && LipO::is_lipo(r_file.data)) {
		_write_binary_slice(job, r_file, r_err);
	} else {
		_write_file(job, r_file, r_err);
	}
}

// The binary takes the project's name, and the icon and property lists take
// their content from the project.
void EditorExportPlatformMacOS::_unpack_file(MacOSUnpack &r_unpack, MacOSTemplateFile &r_file, Error &r_err) {
	const MacOSExportJob &job = r_unpack.job;
	if (r_file.target.begins_with("Contents/MacOS/orblit_")) {
		r_unpack.found_binary = true;
		r_file.target = "Contents/MacOS/" + job.pkg_name;
	} else if (r_file.target == "Contents/Resources/icon.icns") {
		_replace_icon(job.preset, r_file.data, r_err);
	} else {
		_fill_placeholders(job, r_file.target, r_file.data);
	}
	_place_file(r_unpack, r_file, r_err);
}

// Joins the slices kept for a universal export, in the order they came.
void EditorExportPlatformMacOS::_join_universal_binaries(const MacOSUnpack &in_unpack, Error &r_err) {
	for (const KeyValue<String, Vector<PackedByteArray>> &binary : in_unpack.universal_binaries) {
		if (!LipO::create_file(binary.key, binary.value)) {
			add_message(EXPORT_MESSAGE_ERROR, TTR("Export"), vformat(TTR("Unable to create universal bninary \"%s\""), binary.key));
			r_err = ERR_CANT_CREATE;
		}
		_make_executable(in_unpack.job, binary.key, "Contents/MacOS/" + binary.key.get_file());
	}
}

// Stops reading at the first entry that fails. The binary may then just not
// have been reached, so it is not reported as missing.
void EditorExportPlatformMacOS::_unpack_template(const MacOSExportJob &in_job, MacOSZipReader &r_zip, Error &r_err) {
	MacOSUnpack unpack = { in_job };
	const int angle = in_job.preset->get("application/export_angle"); // Auto, yes or no.
	unpack.include_angle_libs = angle == 1 || (angle == 0 && String(get_project_setting(in_job.preset, "rendering/gl_compatibility/driver.macos")) == "opengl3_angle");

	MacOSZipEntry entry;
	while (r_err == OK && r_zip.next_entry(entry)) {
		CONTINUE_IF_MSG(orblit_unzip_name_escapes(entry.name), vformat("Skipping \"%s\": the name leads outside the target folder.", entry.name));
		const String file = entry.name.replace_first("macos_template.app/", "");
		if (entry.is_symlink) {
			r_err = _place_link(in_job, file, r_zip.read_current(entry.size));
		} else if (!_macos_is_left_out(unpack, file)) {
			MacOSTemplateFile content = { entry.name, file, r_zip.read_current(entry.size) };
			_unpack_file(unpack, content, r_err);
		}
	}

	_join_universal_binaries(unpack, r_err);
	if (r_err == OK && !unpack.found_binary) {
		add_message(EXPORT_MESSAGE_ERROR, TTR("Export"), vformat(TTR("Requested template binary \"%s\" not found. It might be missing from your template archive."), macos_template_binary_name(in_job.debug, in_job.architecture)));
		r_err = ERR_FILE_NOT_FOUND;
	}
}
