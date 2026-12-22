/**************************************************************************/
/*  macos_liquid_glass.cpp                                                */

#include "macos_liquid_glass.h"

#include "core/config/project_settings.h"
#include "core/io/plist.h"
#include "core/os/os.h"
#include "editor/file_system/editor_paths.h"
#include "editor/settings/editor_settings.h"

namespace {

void _macos_warn_liquid_glass(EditorExportPlatform &in_platform, const String &in_message) {
	in_platform.add_message(EditorExportPlatform::EXPORT_MESSAGE_WARNING, TTR("Liquid Glass Icons"), in_message);
}

// False when `actool --version` output carries no version at all.
bool _macos_find_actool_version(PList &in_plist, float &r_version) {
	const Ref<PListNode> root = in_plist.get_root();
	if (root->data_type != PList::PLNodeType::PL_NODE_TYPE_DICT || !root->data_dict.has("com.apple.actool.version")) {
		return false;
	}
	const Ref<PListNode> dict = root->data_dict["com.apple.actool.version"];
	if (dict->data_type != PList::PLNodeType::PL_NODE_TYPE_DICT || !dict->data_dict.has("short-bundle-version")) {
		return false;
	}
	r_version = String::utf8(dict->data_dict["short-bundle-version"]->data_string.get_data()).to_float();
	return true;
}

// Sets `r_usable` when the icon should be compiled. Otherwise the result is
// what the export reports, which is OK for unreadable version output.
Error _macos_check_actool(EditorExportPlatform &in_platform, const String &in_actool, bool &r_usable) {
	r_usable = false;
	const List<String> args = { "--version" };
	String output;
	int exit_code = 0;
	const Error err = OS::get_singleton()->execute(in_actool, args, &output, &exit_code, true);
	if (err != OK) {
		_macos_warn_liquid_glass(in_platform, TTR("Could not start 'actool' executable."));
		return err;
	}

	PList info;
	String parse_error;
	if (!info.load_string(output, parse_error)) {
		print_verbose(output);
		_macos_warn_liquid_glass(in_platform, TTR("Could not read 'actool' version."));
		return err;
	}
	float version = 0;
	if (_macos_find_actool_version(info, version) && version < 26.0) {
		_macos_warn_liquid_glass(in_platform, vformat(TTR("At least version 26.0 of 'actool' is required (version %f found)."), version));
		return ERR_UNAVAILABLE;
	}
	r_usable = true;
	return OK;
}

Error _macos_compile_icon(EditorExportPlatform &in_platform, const String &in_actool, const String &in_app_path, const String &in_icon_path) {
	const String resources = in_app_path + "/Contents/Resources/";
	const String partial_plist = EditorPaths::get_singleton()->get_temp_dir().path_join("assetcatalog.plist");
	const List<String> args = {
		ProjectSettings::get_singleton()->globalize_path(in_icon_path),
		"--compile",
		resources,
		"--output-format",
		"human-readable-text",
		"--lightweight-asset-runtime-mode",
		"enabled",
		"--app-icon",
		in_icon_path.get_file().get_basename(),
		"--include-all-app-icons",
		"--enable-on-demand-resources",
		"NO",
		"--development-region",
		"en",
		"--target-device",
		"mac",
		"--minimum-deployment-target",
		"26",
		"--platform",
		"macosx",
		"--output-partial-info-plist",
		partial_plist,
	};

	String output;
	int exit_code = 0;
	const Error err = OS::get_singleton()->execute(in_actool, args, &output, &exit_code, true);
	if (err != OK || output.contains("error:") || !FileAccess::exists(resources + "Assets.car") || !FileAccess::exists(partial_plist)) {
		print_verbose(output);
		_macos_warn_liquid_glass(in_platform, TTR("Could not export liquid glass icon:") + "\n" + output);
		return err;
	}
	return OK;
}

} // namespace

Error macos_export_liquid_glass_icon(EditorExportPlatform &in_platform, const String &in_app_path, const String &in_icon_path) {
	String actool = GET_EDITOR_SETTING("export/macos/actool").operator String();
	if (actool.is_empty()) {
		actool = "actool";
	}

	bool usable = false;
	const Error err = _macos_check_actool(in_platform, actool, usable);
	if (!usable) {
		return err;
	}
	return _macos_compile_icon(in_platform, actool, in_app_path, in_icon_path);
}
