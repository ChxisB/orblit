/**************************************************************************/
/*  macos_packaging.cpp                                                   */

#include "export_plugin.h"
#include "macos_export_job.h"

#include "core/io/file_access.h"
#include "core/os/os.h"
#include "editor/export/lipo.h"
#include "editor/export/macho.h"

// The containers an exported app is shipped in, and the script beside it.

namespace {

// Neither packaging program overwrites, so an older file is moved away first.
void _macos_trash_old_file(const String &in_path) {
	if (FileAccess::exists(in_path)) {
		OS::get_singleton()->move_to_trash(in_path);
	}
}

} // namespace

Error EditorExportPlatformMacOS::_create_pkg(const Ref<EditorExportPreset> &in_preset, const String &in_pkg_path, const String &in_app_path_name) {
	_macos_trash_old_file(in_pkg_path);

	List<String> args = { "productbuild", "--component", in_app_path_name, "/Applications" };
	const String identity = in_preset->get("codesign/installer_identity");
	if (!identity.is_empty()) {
		args.push_back("--timestamp");
		args.push_back("--sign");
		args.push_back(identity);
	}
	args.push_back("--quiet");
	args.push_back(in_pkg_path);

	String output;
	const Error err = OS::get_singleton()->execute("xcrun", args, &output, nullptr, true);
	if (err != OK) {
		add_message(EXPORT_MESSAGE_ERROR, TTR("PKG Creation"), TTR("Could not start productbuild executable."));
		return err;
	}

	// The exit code is not read, so the output is the only sign of failure.
	print_verbose("productbuild returned: " + output);
	if (output.contains("productbuild: error:")) {
		add_message(EXPORT_MESSAGE_ERROR, TTR("PKG Creation"), TTR("`productbuild` failed."));
		return FAILED;
	}
	return OK;
}

Error EditorExportPlatformMacOS::_create_dmg(const String &in_dmg_path, const String &in_pkg_name, const String &in_app_path_name) {
	_macos_trash_old_file(in_dmg_path);

	const List<String> args = { "create", in_dmg_path, "-volname", in_pkg_name, "-fs", "HFS+", "-srcfolder", in_app_path_name };
	String output;
	const Error err = OS::get_singleton()->execute("hdiutil", args, &output, nullptr, true);
	if (err != OK) {
		add_message(EXPORT_MESSAGE_ERROR, TTR("DMG Creation"), TTR("Could not start hdiutil executable."));
		return err;
	}

	print_verbose("hdiutil returned: " + output);
	if (!output.contains("create failed")) {
		return OK;
	}
	const String problem = output.contains("File exists") ? TTR("`hdiutil create` failed - file exists.") : TTR("`hdiutil create` failed.");
	add_message(EXPORT_MESSAGE_ERROR, TTR("DMG Creation"), problem);
	return FAILED;
}

// Clears the terminal, names its window after the app and starts the binary
// found beside the script.
Error EditorExportPlatformMacOS::_export_debug_script(const Ref<EditorExportPreset> &in_preset, const String &in_app_name, const String &in_pkg_name, const String &in_path) {
	Ref<FileAccess> script = FileAccess::open(in_path, FileAccess::WRITE);
	if (script.is_null()) {
		add_message(EXPORT_MESSAGE_ERROR, TTR("Debug Script Export"), vformat(TTR("Could not open file \"%s\"."), in_path));
		return ERR_CANT_CREATE;
	}

	const String lines[] = {
		"#!/bin/sh",
		"printf '\\033c\\033]0;%s\\a' " + in_app_name,
		"",
		"function app_realpath() {",
		"    SOURCE=$1",
		"    while [ -h \"$SOURCE\" ]; do",
		"        DIR=$(dirname \"$SOURCE\")",
		"        SOURCE=$(readlink \"$SOURCE\")",
		"        [[ $SOURCE != /* ]] && SOURCE=$DIR/$SOURCE",
		"    done",
		"    echo \"$( cd -P \"$( dirname \"$SOURCE\" )\" >/dev/null 2>&1 && pwd )\"",
		"}",
		"",
		"BASE_PATH=\"$(app_realpath \"${BASH_SOURCE[0]}\")\"",
		"\"$BASE_PATH/" + in_pkg_name + "\" \"$@\"",
		"",
	};
	for (const String &line : lines) {
		script->store_line(line);
	}
	return OK;
}

// A debug export can ship a script that runs the app from a terminal.
void EditorExportPlatformMacOS::_add_console_wrapper(const MacOSExportJob &in_job, Error &r_err) {
	if (r_err != OK || !in_job.applies_to_this_build("debug/export_console_wrapper")) {
		return;
	}
	const String binary = in_job.app_path.get_file() + "/Contents/MacOS/" + in_job.pkg_name;
	r_err = _export_debug_script(in_job.preset, in_job.pkg_name, binary, in_job.script_path);
	_make_executable(in_job, in_job.script_path, in_job.script_path.get_file());
	if (r_err != OK) {
		add_message(EXPORT_MESSAGE_ERROR, TTR("Export"), TTR("Could not create console wrapper."));
	}
}

bool EditorExportPlatformMacOS::is_shebang(const String &in_path) const {
	Ref<FileAccess> fb = FileAccess::open(in_path, FileAccess::READ);
	RETURN_VALUE_IF_MSG(fb.is_null(), false, vformat("Can't open file: \"%s\".", in_path));
	return fb->get_16() == 0x2123; // "#!"
}

bool EditorExportPlatformMacOS::is_executable(const String &in_path) const {
	return MachO::is_macho(in_path) || LipO::is_lipo(in_path) || is_shebang(in_path);
}
