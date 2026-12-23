/**************************************************************************/
/*  macos_export_setup.cpp                                                */

// Finds the template, works out where the export goes and lays out the empty
// bundle.

#include "export_plugin.h"
#include "macos_debug_symbols.h"
#include "macos_export_job.h"

#include "core/io/file_access.h"
#include "editor/file_system/editor_paths.h"

namespace {

// Disk images and installers need tools that only macOS has.
String _macos_export_format(const String &in_path) {
	Vector<String> formats = { "zip", "app" };
#ifdef MACOS_ENABLED
	formats.append_array({ "dmg", "pkg" });
#endif
	for (const String &format : formats) {
		if (in_path.ends_with(format)) {
			return format;
		}
	}
	return String();
}

// An app left by an earlier export would keep files the new one no longer has.
void _macos_clear_previous_export(const MacOSExportJob &in_job) {
	if (FileAccess::exists(in_job.script_path)) {
		DirAccess::remove_file_or_error(in_job.script_path);
	}
	if (!DirAccess::exists(in_job.app_path)) {
		return;
	}
	const String previous = in_job.dir->get_current_dir();
	if (in_job.dir->change_dir(in_job.app_path) == OK) {
		in_job.dir->erase_contents_recursive();
		in_job.dir->change_dir(previous);
	}
}

// Stops at the first folder that cannot be made, or before the first when an
// earlier step failed.
void _macos_make_bundle_folders(EditorExportPlatform &r_platform, const MacOSExportJob &in_job, Error &r_err) {
	Vector<String> folders = { "/Contents/MacOS", "/Contents/Frameworks" };
	if (!in_job.helpers.is_empty()) {
		folders.push_back("/Contents/Helpers");
	}
	folders.push_back("/Contents/Resources");

	for (const String &folder : folders) {
		if (r_err != OK) {
			return;
		}
		const String announcement = "Creating " + in_job.app_path + folder;
		if (folder == "/Contents/Helpers") {
			print_line(announcement);
		} else {
			print_verbose(announcement);
		}
		r_err = macos_make_export_dir(r_platform, in_job.dir, in_job.app_path + folder);
	}
}

} // namespace

Error EditorExportPlatformMacOS::_find_template(MacOSExportJob &r_job) {
	r_job.template_path = r_job.preset->get(r_job.debug ? "custom_template/debug" : "custom_template/release");
	if (!r_job.template_path.is_empty()) {
		return OK;
	}
	String problem;
	r_job.template_path = find_export_template("macos.zip", &problem);
	if (r_job.template_path.is_empty()) {
		add_message(EXPORT_MESSAGE_ERROR, TTR("Prepare Templates"), TTR("Export template not found.") + "\n" + problem);
		return ERR_FILE_NOT_FOUND;
	}
	return OK;
}

// An .app target is built where it was asked for. The other formats are built in
// the temporary folder and wrapped from there.
Error EditorExportPlatformMacOS::_plan_export(MacOSExportJob &r_job) {
	r_job.pkg_name = macos_package_name(r_job.preset);

	r_job.format = _macos_export_format(r_job.path);
	if (r_job.format.is_empty()) {
		add_message(EXPORT_MESSAGE_ERROR, TTR("Export"), TTR("Invalid export format."));
		return ERR_CANT_CREATE;
	}

	if (r_job.format == "app") {
		r_job.base_path = r_job.path.get_base_dir();
		r_job.app_path = r_job.path;
		r_job.script_path = r_job.path.get_basename() + ".command";
		r_job.symbols_name = r_job.path.get_file().get_basename();
	} else {
		r_job.base_path = EditorPaths::get_singleton()->get_temp_dir().path_join(r_job.pkg_name);
		r_job.app_path = r_job.base_path.path_join(r_job.pkg_name + ".app");
		r_job.script_path = r_job.base_path.path_join(r_job.pkg_name + ".command");
		r_job.symbols_name = r_job.pkg_name;
	}
	print_verbose("Exporting to " + r_job.app_path);

	r_job.dir = DirAccess::create_for_path(r_job.base_path);
	if (r_job.dir.is_null()) {
		add_message(EXPORT_MESSAGE_ERROR, TTR("Export"), vformat(TTR("Could not create directory: \"%s\"."), r_job.base_path));
		return ERR_CANT_CREATE;
	}
	return OK;
}

Error EditorExportPlatformMacOS::_prepare_bundle(MacOSExportJob &r_job) {
	_macos_clear_previous_export(r_job);

	Error err = OK;
	r_job.helpers = r_job.preset->get("codesign/entitlements/app_sandbox/helper_executables");
	_macos_make_bundle_folders(*this, r_job, err);

	// The symbols go beside the app, so its parent folder has to exist first.
	if (err == OK && r_job.applies_to_this_build("debug/export_debug_symbols")) {
		const String dsym_path = r_job.app_path + ".dSYM";
		print_verbose("Exporting debug symbols to " + dsym_path);
		macos_export_debug_symbols(*this, r_job.dir, { dsym_path, r_job.template_path, r_job.symbols_name, r_job.debug }, err);
	}
	return err;
}
