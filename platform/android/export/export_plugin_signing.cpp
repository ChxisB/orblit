/**************************************************************************/
/*  export_plugin_signing.cpp                                             */

#include "android_keystore.h"
#include "export_plugin.h"

#include "core/config/project_settings.h"
#include "core/io/file_access.h"
#include "core/os/os.h"
#include "editor/editor_node.h"
#include "editor/export/android_sdk_manager.h"
#include "editor/export/editor_export.h"
#include "editor/settings/editor_settings.h"

#ifdef ANDROID_ENABLED
#include "../os_android.h"
#endif

namespace {

struct SigningJob {
	EditorExportPlatform *platform = nullptr;
	AndroidKeystore keystore;
	String apk_path;
	bool debug = false;
};

void warn(const SigningJob &in_job, const String &in_text) {
	in_job.platform->add_message(EditorExportPlatform::EXPORT_MESSAGE_WARNING, TTR("Code Signing"), in_text);
}

#ifdef ANDROID_ENABLED

Error sign_package(const SigningJob &in_job) {
	const Error err = OS_Android::get_singleton()->sign_apk(in_job.apk_path, in_job.apk_path, in_job.keystore.path, in_job.keystore.user, in_job.keystore.password);
	if (err != OK) {
		in_job.platform->add_message(EditorExportPlatform::EXPORT_MESSAGE_ERROR, TTR("Code Signing"), TTR("Unable to sign apk."));
	}
	return err;
}

Error verify_package(const SigningJob &in_job) {
	const Error err = OS_Android::get_singleton()->verify_apk(in_job.apk_path);
	if (err != OK) {
		in_job.platform->add_message(EditorExportPlatform::EXPORT_MESSAGE_ERROR, TTR("Code Signing"), TTR("Unable to verify signed apk."));
	}
	return err;
}

void offer_install(const SigningJob &in_job) {
	if (GET_EDITOR_SETTING("export/android/install_exported_apk")) {
		OS_Android::get_singleton()->shell_open(in_job.apk_path);
	}
}

#else // ANDROID_ENABLED

String target_sdk_of(const Ref<EditorExportPreset> &in_preset) {
	const String configured = in_preset->get("gradle_build/target_sdk");
	return configured.is_valid_int() ? configured : itos(AndroidSDKManager::DEFAULT_TARGET_SDK_VERSION);
}

String command_text(const String &in_tool, const List<String> &in_args) {
	return in_tool + " " + EditorExportPlatformAndroid::join_list(in_args, " ");
}

struct SignerRun {
	Error error = OK;
	int exit_code = 0;
	String output;
};

SignerRun run_apksigner(const String &in_apksigner, const List<String> &in_args) {
	SignerRun run;
	run.error = OS::get_singleton()->execute(in_apksigner, in_args, &run.output, &run.exit_code, true);
	return run;
}

// Warns about a failed run. The result is the error to return, or OK when the run was fine.
Error report_run(const SigningJob &in_job, const SignerRun &in_run, const String &in_failure) {
	if (in_run.error != OK) {
		warn(in_job, TTR("Could not start apksigner executable."));
		return in_run.error;
	}
	if (in_run.exit_code == 0) {
		return OK;
	}
	warn(in_job, in_failure.is_empty() ? vformat(TTR("'apksigner' returned with error #%d"), in_run.exit_code) : in_failure);
	warn(in_job, vformat(TTR("output: \n%s"), in_run.output));
	return ERR_CANT_CREATE;
}

List<String> sign_arguments(const SigningJob &in_job, bool in_redacted) {
	const AndroidKeystore &keystore = in_job.keystore;
	List<String> args;
	args.push_back("sign");
	args.push_back("--verbose");
	args.push_back("--ks");
	args.push_back(in_redacted ? "<REDACTED>" : keystore.path);
	args.push_back("--ks-pass");
	args.push_back(in_redacted ? "pass:<REDACTED>" : "pass:" + keystore.password);
	args.push_back("--ks-key-alias");
	args.push_back(in_redacted ? "<REDACTED>" : keystore.user);
	args.push_back(in_job.apk_path);
	return args;
}

Error sign_package(const SigningJob &in_job, const String &in_apksigner) {
	if (OS::get_singleton()->is_stdout_verbose() && in_job.debug) {
		// Only debug builds log the credentials, so release keystore secrets never reach a shared log.
		print_verbose("Signing debug binary using: " + String("\n") + command_text(in_apksigner, sign_arguments(in_job, false)));
	} else {
		print_line("Signing binary using: " + String("\n") + command_text(in_apksigner, sign_arguments(in_job, true)));
	}
	const SignerRun run = run_apksigner(in_apksigner, sign_arguments(in_job, false));
	if (run.error == OK) {
		print_line(run.output);
	}
	return report_run(in_job, run, String());
}

Error verify_package(const SigningJob &in_job, const String &in_apksigner) {
	List<String> args;
	args.push_back("verify");
	args.push_back("--verbose");
	args.push_back(in_job.apk_path);
	if (in_job.debug) {
		print_verbose("Verifying signed build using: " + String("\n") + command_text(in_apksigner, args));
	}
	const SignerRun run = run_apksigner(in_apksigner, args);
	if (run.error == OK) {
		print_verbose(run.output);
	}
	return report_run(in_job, run, TTR("'apksigner' verification of APK failed."));
}

#endif // ANDROID_ENABLED

} // namespace

Error EditorExportPlatformAndroid::sign_apk(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &export_path, EditorProgress &ep) {
	if (int(in_preset->get("gradle_build/export_format")) != EXPORT_FORMAT_APK) {
		add_message(EXPORT_MESSAGE_ERROR, TTR("Code Signing"), TTR("Only APK signing is supported"));
		return FAILED;
	}

	SigningJob job;
	job.platform = this;
	job.debug = in_debug;
	job.keystore = android_signing_keystore(in_preset, in_debug);
	if (ep.step(in_debug ? TTR("Signing debug APK...") : TTR("Signing release APK..."), 104)) {
		return ERR_SKIP;
	}
	if (!FileAccess::exists(job.keystore.path)) {
		warn(job, in_debug ? TTR("Could not find debug keystore, unable to export.") : TTR("Could not find release keystore, unable to export."));
		return ERR_FILE_CANT_OPEN;
	}

	const String apk_path = export_path.is_relative_path() ? OS::get_singleton()->get_resource_dir().path_join(export_path) : export_path;
	job.apk_path = ProjectSettings::get_singleton()->globalize_path(apk_path).simplify_path();

#ifdef ANDROID_ENABLED
	RETURN_IF_ERROR(sign_package(job));
	if (ep.step(TTR("Verifying APK..."), 105)) {
		return ERR_SKIP;
	}
	RETURN_IF_ERROR(verify_package(job));
	print_verbose("Successfully completed signing build.");
	offer_install(job);
#else
	const String apksigner = AndroidSDKManager::get_apksigner_path(target_sdk_of(in_preset).to_int(), true);
	print_verbose("Starting signing of the APK binary using " + apksigner);
	if (apksigner == "<FAILED>") {
		warn(job, TTR("All 'apksigner' tools located in Android SDK 'build-tools' directory failed to execute. Please check that you have the correct version installed for your target sdk version. The resulting APK is unsigned."));
		return OK;
	}
	if (!FileAccess::exists(apksigner)) {
		warn(job, TTR("'apksigner' could not be found. Please check that the command is available in the Android SDK build-tools directory. The resulting APK is unsigned."));
		return OK;
	}
	RETURN_IF_ERROR(sign_package(job, apksigner));
	if (ep.step(TTR("Verifying APK..."), 105)) {
		return ERR_SKIP;
	}
	RETURN_IF_ERROR(verify_package(job, apksigner));
	print_verbose("Successfully completed signing build.");
#endif
	return OK;
}
