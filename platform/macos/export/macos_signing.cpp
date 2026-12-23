/**************************************************************************/
/*  macos_signing.cpp                                                     */

#include "export_plugin.h"
#include "macos_arch.h"
#include "macos_tool_args.h"

#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/os/os.h"
#include "editor/export/codesign.h"
#include "editor/export/macho.h"
#include "editor/settings/editor_settings.h"

namespace {

// One run of a program that signs a file.
struct MacOSSignRun {
	String program;
	const char *log_name = nullptr;
	List<String> args;
	String start_error; // Translated.
};

void _macos_run_sign_tool(EditorExportPlatform &r_platform, const MacOSSignRun &in_run, const String &in_path) {
	String output;
	int exit_code = 0;
	if (OS::get_singleton()->execute(in_run.program, in_run.args, &output, &exit_code, true) != OK) {
		r_platform.add_message(EditorExportPlatform::EXPORT_MESSAGE_WARNING, TTR("Code Signing"), in_run.start_error);
		return;
	}
	const String log = String(in_run.log_name) + " (" + in_path + "):\n" + output;
	if (exit_code != 0) {
		print_line(log);
		r_platform.add_message(EditorExportPlatform::EXPORT_MESSAGE_WARNING, TTR("Code Signing"), TTR("Code signing failed, see editor log for details."));
	} else {
		print_verbose(log);
	}
}

void _macos_sign_built_in(EditorExportPlatform &r_platform, const MacOSSignRequest &in_request) {
	print_verbose("using built-in codesign...");
	String problem;
	if (CodeSign::codesign(false, true, in_request.path, in_request.entitlements_path, problem) != OK) {
		r_platform.add_message(EditorExportPlatform::EXPORT_MESSAGE_WARNING, TTR("Code Signing"), vformat(TTR("Built-in CodeSign failed with error \"%s\"."), problem));
	}
}

void _macos_sign_with_rcodesign(EditorExportPlatform &r_platform, const EditorExportPreset &in_preset, const MacOSSignRequest &in_request) {
	print_verbose("using rcodesign codesign...");
	MacOSSignRun run;
	run.program = GET_EDITOR_SETTING("export/macos/rcodesign").operator String();
	if (run.program.is_empty()) {
		r_platform.add_message(EditorExportPlatform::EXPORT_MESSAGE_ERROR, TTR("Code Signing"), TTR("Xrcodesign path is not set. Configure rcodesign path in the Editor Settings (Export > macOS > rcodesign)."));
		return;
	}
	run.log_name = "rcodesign";
	run.args = macos_rcodesign_sign_args(in_request,
			in_preset.get_or_env("codesign/certificate_file", ENV_MAC_CODESIGN_CERT_FILE),
			in_preset.get_or_env("codesign/certificate_password", ENV_MAC_CODESIGN_CERT_PASS));
	run.start_error = TTR("Could not start rcodesign executable.");
	_macos_run_sign_tool(r_platform, run, in_request.path);
}

#ifdef MACOS_ENABLED
void _macos_sign_with_codesign(EditorExportPlatform &r_platform, const EditorExportPreset &in_preset, const MacOSSignRequest &in_request) {
	print_verbose("using xcode codesign...");
	if (!FileAccess::exists("/usr/bin/codesign") && !FileAccess::exists("/bin/codesign")) {
		r_platform.add_message(EditorExportPlatform::EXPORT_MESSAGE_ERROR, TTR("Code Signing"), TTR("Xcode command line tools are not installed."));
		return;
	}
	MacOSSignRun run;
	run.program = "codesign";
	run.log_name = "codesign";
	run.args = macos_codesign_args(in_request, in_preset.get("codesign/identity"), in_preset.get("codesign/custom_options"));
	run.start_error = TTR("Could not start codesign executable, make sure Xcode command line tools are installed.");
	_macos_run_sign_tool(r_platform, run, in_request.path);
}
#endif

MacOSNotaryCredentials _macos_notary_credentials(const EditorExportPreset &in_preset) {
	MacOSNotaryCredentials credentials;
	credentials.apple_id = in_preset.get_or_env("notarization/apple_id_name", ENV_MAC_NOTARIZATION_APPLE_ID);
	credentials.apple_password = in_preset.get_or_env("notarization/apple_id_password", ENV_MAC_NOTARIZATION_APPLE_PASS);
	credentials.issuer_uuid = in_preset.get_or_env("notarization/api_uuid", ENV_MAC_NOTARIZATION_UUID);
	credentials.key_file = in_preset.get_or_env("notarization/api_key", ENV_MAC_NOTARIZATION_KEY);
	credentials.key_id = in_preset.get_or_env("notarization/api_key_id", ENV_MAC_NOTARIZATION_KEY_ID);
	credentials.team_id = in_preset.get("codesign/apple_team_id");
	return credentials;
}

// One upload to Apple's notary service.
struct MacOSNotaryRun {
	String program;
	const char *log_name = nullptr;
	const char *id_marker = nullptr; // What precedes the request ID in the output.
	List<String> args;
	String start_error; // Translated.
};

// Fills `r_id` only when the file was accepted.
Error _macos_submit_for_notary(EditorExportPlatform &r_platform, const MacOSNotaryRun &in_run, const String &in_path, String *r_id) {
	String output;
	int exit_code = 0;
	const Error err = OS::get_singleton()->execute(in_run.program, in_run.args, &output, &exit_code, true);
	if (err != OK) {
		r_platform.add_message(EditorExportPlatform::EXPORT_MESSAGE_WARNING, TTR("Notarization"), in_run.start_error);
		return err;
	}
	const String log = String(in_run.log_name) + " (" + in_path + "):\n" + output;
	if (exit_code != 0 || !macos_find_notary_request_id(output, in_run.id_marker, r_id)) {
		print_line(log);
		r_platform.add_message(EditorExportPlatform::EXPORT_MESSAGE_WARNING, TTR("Notarization"), TTR("Notarization failed, see editor log for details."));
		return FAILED;
	}
	print_verbose(log);
	return OK;
}

void _macos_add_notary_notes(EditorExportPlatform &r_platform, const Vector<String> &in_notes) {
	for (const String &note : in_notes) {
		r_platform.add_message(EditorExportPlatform::EXPORT_MESSAGE_INFO, TTR("Notarization"), note);
	}
}

Error _macos_notarize_with_rcodesign(EditorExportPlatform &r_platform, const MacOSNotaryCredentials &in_credentials, const String &in_path) {
	print_verbose("using rcodesign notarization...");
	MacOSNotaryRun run;
	run.program = GET_EDITOR_SETTING("export/macos/rcodesign").operator String();
	if (run.program.is_empty()) {
		r_platform.add_message(EditorExportPlatform::EXPORT_MESSAGE_ERROR, TTR("Notarization"), TTR("rcodesign path is not set. Configure rcodesign path in the Editor Settings (Export > macOS > rcodesign)."));
		return FAILED;
	}
	const MacOSNotaryCommand command = macos_rcodesign_notary_command(in_credentials, in_path);
	if (!command.error.is_empty()) {
		r_platform.add_message(EditorExportPlatform::EXPORT_MESSAGE_ERROR, TTR("Notarization"), command.error);
		return FAILED;
	}
	run.log_name = "rcodesign";
	run.id_marker = "created submission ID:";
	run.args = command.args;
	run.start_error = TTR("Could not start rcodesign executable.");

	String request_id;
	const Error err = _macos_submit_for_notary(r_platform, run, in_path, &request_id);
	if (err != OK) {
		return err;
	}
	_macos_add_notary_notes(r_platform, {
												vformat(TTR("Notarization request UUID: \"%s\""), request_id),
												TTR("The notarization process generally takes less than an hour."),
												"\t" + TTR("You can check the progress manually by opening a Terminal and running the following command:"),
												"\t\t\"rcodesign notary-log --api-issuer <API UUID> --api-key <API key> <request UUID>\"",
												"\t" + TTR("Run the following command to staple the notarization ticket to the exported application (optional):"),
												"\t\t\"rcodesign staple <app path>\"",
										});
	return OK;
}

#ifdef MACOS_ENABLED
Error _macos_notarize_with_notarytool(EditorExportPlatform &r_platform, const MacOSNotaryCredentials &in_credentials, const String &in_path) {
	print_verbose("using notarytool notarization...");
	if (!FileAccess::exists("/usr/bin/xcrun") && !FileAccess::exists("/bin/xcrun")) {
		r_platform.add_message(EditorExportPlatform::EXPORT_MESSAGE_ERROR, TTR("Notarization"), TTR("Xcode command line tools are not installed."));
		return FAILED;
	}
	const MacOSNotaryCommand command = macos_notarytool_command(in_credentials, in_path);
	if (!command.error.is_empty()) {
		r_platform.add_message(EditorExportPlatform::EXPORT_MESSAGE_ERROR, TTR("Notarization"), command.error);
		return FAILED;
	}
	MacOSNotaryRun run;
	run.program = "xcrun";
	run.log_name = "notarytool";
	run.id_marker = "id:";
	run.args = command.args;
	run.start_error = TTR("Could not start xcrun executable.");

	String request_id;
	const Error err = _macos_submit_for_notary(r_platform, run, in_path, &request_id);
	if (err != OK) {
		return err;
	}
	_macos_add_notary_notes(r_platform, {
												vformat(TTR("Notarization request UUID: \"%s\""), request_id),
												TTR("The notarization process generally takes less than an hour."),
												TTR("See instructions on finding your team ID: https://developer.apple.com/help/glossary/team-id"),
												"\t" + TTR("You can check the progress manually by opening a Terminal and running the following command:"),
												"\t\t\"xcrun notarytool log <request UUID> --issuer <API UUID> --key-id <API key ID> --key <API key path>\" or",
												"\t\t\"xcrun notarytool log <request UUID> --team-id <team ID> --apple-id <your email> --password <app-specific password>\"",
												"\t" + TTR("Run the following command to staple the notarization ticket to the exported application (optional):"),
												"\t\t\"xcrun stapler staple <app path>\"",
										});
	return OK;
}
#endif

} // namespace

bool EditorExportPlatformMacOS::_signs_ad_hoc(const EditorExportPreset &in_preset) {
	switch (int(in_preset.get("codesign/codesign"))) {
		case 1: // The built-in signer takes no certificate.
			return true;
		case 2: // rcodesign needs both halves of one.
			return in_preset.get_or_env("codesign/certificate_file", ENV_MAC_CODESIGN_CERT_FILE).operator String().is_empty() ||
					in_preset.get_or_env("codesign/certificate_password", ENV_MAC_CODESIGN_CERT_PASS).operator String().is_empty();
#ifdef MACOS_ENABLED
		case 3:
			return macos_is_ad_hoc_identity(in_preset.get("codesign/identity"));
#endif
		default:
			return false;
	}
}

void EditorExportPlatformMacOS::_code_sign(const Ref<EditorExportPreset> &in_preset, const String &in_path, const String &in_ent_path, bool in_set_id) {
	MacOSSignRequest request;
	request.path = in_path;
	request.entitlements_path = in_ent_path;
	request.override_identifier = in_set_id;
	request.bundle_identifier = in_preset->get("application/bundle_identifier");

	switch (int(in_preset->get("codesign/codesign"))) {
		case 1:
			_macos_sign_built_in(*this, request);
			break;
		case 2:
			_macos_sign_with_rcodesign(*this, **in_preset, request);
			break;
#ifdef MACOS_ENABLED
		case 3:
			_macos_sign_with_codesign(*this, **in_preset, request);
			break;
#endif
		default:
			break;
	}
}

// Executables and preloads inside a sandboxed app inherit its sandbox. They
// sign with the helper entitlements, under the app's identifier.
void EditorExportPlatformMacOS::_code_sign_library(const Ref<EditorExportPreset> &in_preset, const String &in_path, const String &in_helper_ent_path) {
	bool inherits = false;
	const bool sandbox = in_preset->get("codesign/entitlements/app_sandbox/enabled");
	if (sandbox && FileAccess::exists(in_path)) {
		const int type = MachO::get_filetype(in_path);
		inherits = type == 2 || type == 5; // MH_EXECUTE or MH_PRELOAD.
	}
	_code_sign(in_preset, in_path, inherits ? in_helper_ent_path : String(), inherits);
}

void EditorExportPlatformMacOS::_code_sign_directory(const Ref<EditorExportPreset> &in_preset, const String &in_path, const String &in_helper_ent_path, bool in_should_error) {
	Error open_error;
	Ref<DirAccess> dir = DirAccess::open(in_path, &open_error);
	if (open_error != OK) {
		add_message(EXPORT_MESSAGE_WARNING, TTR("Code Signing"), vformat(TTR("Cannot sign directory %s."), in_path));
		return;
	}

	dir->list_dir_begin();
	for (String name = dir->get_next(); !name.is_empty(); name = dir->get_next()) {
		if (name == "." || name == "..") {
			continue;
		}
		const String path = in_path.path_join(name);
		// Anything named like code is signed whole, folders included.
		if (macos_is_signable_extension(name.get_extension())) {
			_code_sign_library(in_preset, path, in_helper_ent_path);
			if (is_executable(path)) {
				FileAccess::set_unix_permissions(path, 0755);
			}
		} else if (dir->current_is_dir()) {
			_code_sign_directory(in_preset, path, in_helper_ent_path, in_should_error);
		} else if (in_should_error) {
			add_message(EXPORT_MESSAGE_WARNING, TTR("Code Signing"), vformat(TTR("Cannot sign file %s."), name));
		}
	}
}

Error EditorExportPlatformMacOS::_notarize(const Ref<EditorExportPreset> &in_preset, const String &in_path) {
	const MacOSNotaryCredentials credentials = _macos_notary_credentials(**in_preset);
	switch (int(in_preset->get("notarization/notarization"))) {
		case 1:
			return _macos_notarize_with_rcodesign(*this, credentials, in_path);
#ifdef MACOS_ENABLED
		case 2:
			return _macos_notarize_with_notarytool(*this, credentials, in_path);
#endif
		default:
			return OK;
	}
}
