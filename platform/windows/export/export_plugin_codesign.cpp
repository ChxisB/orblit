/**************************************************************************/
/*  export_plugin_codesign.cpp                                            */

#include "export_plugin.h"
#include "windows_codesign.h"

#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/os/os.h"
#include "editor/export/editor_export_preset.h"
#include "editor/settings/editor_settings.h"

namespace {

WindowsSignOptions sign_options(const Ref<EditorExportPreset> &in_preset, const String &in_path) {
	WindowsSignOptions options;
#ifdef WINDOWS_ENABLED
	options.signtool_syntax = true;
	options.identity_type = in_preset->get_or_env("codesign/identity_type", ENV_WIN_CODESIGN_ID_TYPE);
#endif
	options.identity = String(in_preset->get_or_env("codesign/identity", ENV_WIN_CODESIGN_ID));
	options.password = String(in_preset->get_or_env("codesign/password", ENV_WIN_CODESIGN_PASS));
	options.timestamp = in_preset->get("codesign/timestamp");
	options.timestamp_url = String(in_preset->get("codesign/timestamp_server_url"));
	options.digest_algorithm = in_preset->get("codesign/digest_algorithm");
	options.description = String(in_preset->get("codesign/description"));
	options.custom_options = in_preset->get("codesign/custom_options");
	options.path = in_path;
	return options;
}

} // namespace

Error EditorExportPlatformWindows::_find_sign_tool(String &out_tool) {
#ifdef WINDOWS_ENABLED
	out_tool = GET_EDITOR_SETTING("export/windows/signtool");
	if (!out_tool.is_empty() && !FileAccess::exists(out_tool)) {
		add_message(EXPORT_MESSAGE_WARNING, TTR("Code Signing"), vformat(TTR("Could not find signtool executable at \"%s\"."), out_tool));
		return ERR_FILE_NOT_FOUND;
	}
	if (out_tool.is_empty()) {
		// Run signtool from the PATH.
		out_tool = "signtool";
	}
#else
	out_tool = GET_EDITOR_SETTING("export/windows/osslsigncode");
	if (!out_tool.is_empty() && !FileAccess::exists(out_tool)) {
		add_message(EXPORT_MESSAGE_WARNING, TTR("Code Signing"), vformat(TTR("Could not find osslsigncode executable at \"%s\"."), out_tool));
		return ERR_FILE_NOT_FOUND;
	}
	if (out_tool.is_empty()) {
		// Run osslsigncode from the PATH.
		out_tool = "osslsigncode";
	}
#endif
	return OK;
}

// osslsigncode cannot sign in place. It writes a copy, which then takes the place of the file.
Error EditorExportPlatformWindows::_replace_with_signed_copy(const String &in_path) {
#ifdef WINDOWS_ENABLED
	return OK;
#else
	const Ref<DirAccess> folder = DirAccess::create_for_path(in_path.get_base_dir());
	const String signed_path = windows_signed_copy_path(in_path);

	Error err = folder->remove(in_path);
	if (err != OK) {
		add_message(EXPORT_MESSAGE_WARNING, TTR("Code Signing"), vformat(TTR("Failed to remove temporary file \"%s\"."), in_path));
		return err;
	}

	err = folder->rename(signed_path, in_path);
	if (err != OK) {
		add_message(EXPORT_MESSAGE_WARNING, TTR("Code Signing"), vformat(TTR("Failed to rename temporary file \"%s\"."), signed_path));
	}
	return err;
#endif
}

Error EditorExportPlatformWindows::_code_sign(const Ref<EditorExportPreset> &in_preset, const String &in_path) {
	String tool;
	RETURN_IF_ERROR(_find_sign_tool(tool));

	const WindowsSignArguments sign = windows_sign_arguments(sign_options(in_preset, in_path));
	if (sign.problem == WindowsSignProblem::NO_IDENTITY) {
		add_message(EXPORT_MESSAGE_WARNING, TTR("Code Signing"), TTR("No identity found."));
		return FAILED;
	}
	if (sign.problem == WindowsSignProblem::INVALID_IDENTITY_TYPE) {
		add_message(EXPORT_MESSAGE_WARNING, TTR("Code Signing"), TTR("Invalid identity type."));
		return FAILED;
	}

	String output;
	const Error err = OS::get_singleton()->execute(tool, sign.arguments, &output, nullptr, true);
	if (err != OK || output.contains("not found") || output.contains("not recognized")) {
#ifdef WINDOWS_ENABLED
		add_message(EXPORT_MESSAGE_WARNING, TTR("Code Signing"), TTR("Could not start signtool executable. Configure signtool path in the Editor Settings (Export > Windows > signtool), or disable \"Codesign\" in the export preset."));
#else
		add_message(EXPORT_MESSAGE_WARNING, TTR("Code Signing"), TTR("Could not start osslsigncode executable. Configure signtool path in the Editor Settings (Export > Windows > osslsigncode), or disable \"Codesign\" in the export preset."));
#endif
		return err;
	}

	print_line("codesign (" + in_path + "): " + output);
#ifdef WINDOWS_ENABLED
	const bool failed = output.contains("Failed");
#else
	const bool failed = output.contains("SignTool Error");
#endif
	if (failed) {
		add_message(EXPORT_MESSAGE_WARNING, TTR("Code Signing"), vformat(TTR("Signtool failed to sign executable: %s."), output));
		return FAILED;
	}
	return _replace_with_signed_copy(in_path);
}
