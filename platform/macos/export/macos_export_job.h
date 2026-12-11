/**************************************************************************/
/*  macos_export_job.h                                                    */

#pragma once

#include "core/containers/hash_map.h"
#include "core/io/dir_access.h"
#include "core/os/os.h"
#include "editor/export/editor_export_platform.h"

// What the export signs with. The paths are empty when nothing needs them.
struct MacOSSigning {
	bool enabled = false;
	bool ad_hoc = false;
	String entitlements_path;
	String helper_entitlements_path;
};

// One macOS export, worked out before the bundle is filled.
struct MacOSExportJob {
	Ref<EditorExportPreset> preset;
	bool debug = false;
	String path; // The file the user asked for.
	String format; // "zip", "app", "dmg" or "pkg".
	String architecture; // "universal", "arm64" or "x86_64".
	String template_path;
	String pkg_name; // The project name, safe for a file.
	String base_path; // The folder the bundle is built in.
	String app_path; // The .app folder.
	String script_path; // The console wrapper.
	String symbols_name; // What the debug symbols are renamed to.
	Ref<DirAccess> dir;
	Array helpers;
	MacOSSigning signing;

	// For options that offer never, debug exports only or always.
	[[nodiscard]] bool applies_to_this_build(const String &in_option) const {
		const int mode = preset->get(in_option);
		return (mode == 1 && debug) || mode == 2;
	}
};

// What filling the bundle from the template has found so far.
struct MacOSUnpack {
	const MacOSExportJob &job;
	bool include_angle_libs = false;
	bool found_binary = false;
	// Universal exports join these slices once the whole template is read.
	HashMap<String, Vector<PackedByteArray>> universal_binaries{};
};

// One file on its way from the template to the bundle.
struct MacOSTemplateFile {
	String source; // The name in the template zip.
	String target; // Where it goes in the bundle.
	Vector<uint8_t> data;
};

// Where a run over SSH goes.
struct MacOSRemote {
	String host;
	String port;
	Vector<String> ssh_args;
	Vector<String> scp_args;
};

// The project's name, made safe for a file or folder.
[[nodiscard]] inline String macos_package_name(const Ref<EditorExportPreset> &in_preset) {
	const String name = EditorExportPlatform::get_project_setting(in_preset, "application/config/name");
	return OS::get_singleton()->get_safe_dir_name(name.is_empty() ? String("Unnamed") : name);
}

// A file or framework to place in the bundle.
struct MacOSBundleFile {
	String from;
	String to;
	bool should_error_on_non_code = false;
};

// Makes a folder of the bundle and reports when it cannot.
inline Error macos_make_export_dir(EditorExportPlatform &in_platform, const Ref<DirAccess> &in_dir, const String &in_path) {
	const Error err = in_dir->make_dir_recursive(in_path);
	if (err != OK) {
		in_platform.add_message(EditorExportPlatform::EXPORT_MESSAGE_ERROR, TTR("Export"), vformat(TTR("Could not create directory \"%s\"."), in_path));
	}
	return err;
}
