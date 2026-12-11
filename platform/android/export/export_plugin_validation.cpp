/**************************************************************************/
/*  export_plugin_validation.cpp                                          */

#include "android_keystore.h"
#include "android_package_names.h"
#include "export_plugin.h"

#include "core/config/project_settings.h"
#include "core/io/file_access.h"
#include "core/os/os.h"
#include "core/version.h"
#include "editor/editor_node.h"
#include "editor/export/android_sdk_manager.h"
#include "editor/export/export_template_manager.h"
#include "editor/import/resource_importer_texture_settings.h"
#include "editor/settings/editor_settings.h"

namespace {

struct KeystoreVerdict {
	bool usable = true;
	bool consistent = true;
	String problems;
};

// True when keytool accepts the user and password for the keystore.
bool keytool_accepts(const AndroidKeystore &in_keystore, String &out_error, const String &in_kind) {
	List<String> args;
	args.push_back("-list");
	args.push_back("-keystore");
	args.push_back(in_keystore.path);
	args.push_back("-storepass");
	args.push_back(in_keystore.password);
	args.push_back("-alias");
	args.push_back(in_keystore.user);

	String output;
	const Error status = OS::get_singleton()->execute(AndroidSDKManager::get_keytool_path(), args, &output, nullptr, true);
	out_error = "";
	if (status != OK) {
		out_error = TTR("Error: There was a problem validating the keystore username and password");
		return false;
	}
	if (output.begins_with("keytool error:")) {
		out_error = TTR(in_kind + " Username and/or Password is invalid for the given " + in_kind + " Keystore");
		return false;
	}
	return true;
}

KeystoreVerdict check_keystore_setup(const AndroidKeystore &in_keystore, bool in_debug) {
	KeystoreVerdict verdict;
	if (in_keystore.is_partial()) {
		verdict.consistent = false;
		verdict.problems += (in_debug ? TTR("Either Debug Keystore, Debug User AND Debug Password settings must be configured OR none of them.") : TTR("Either Release Keystore, Release User AND Release Password settings must be configured OR none of them.")) + "\n";
	}

	if (in_keystore.path.is_empty()) {
		// Only a debug keystore can come from the editor settings.
		const String fallback = in_debug ? String(GET_EDITOR_SETTING("export/android/debug_keystore")) : String();
		verdict.usable = !fallback.is_empty() && FileAccess::exists(fallback);
		if (in_debug && !verdict.usable) {
			verdict.problems += TTR("Debug keystore not configured in the Editor Settings nor in the preset.") + "\n";
		}
	} else if (!FileAccess::exists(in_keystore.path)) {
		verdict.usable = false;
		verdict.problems += (in_debug ? TTR("Debug keystore incorrectly configured in the export preset.") : TTR("Release keystore incorrectly configured in the export preset.")) + "\n";
	}
	return verdict;
}

#ifndef ANDROID_ENABLED
// Appends what is wrong with the SDK setup to the errors. Returns whether the tools are usable.
bool check_sdk_tools(const Ref<EditorExportPreset> &in_preset, String &io_errors) {
	bool usable = AndroidSDKManager::is_java_sdk_setup(&io_errors);
	if (!AndroidSDKManager::is_android_sdk_setup(&io_errors)) {
		return false;
	}
	String target_sdk = in_preset->get("gradle_build/target_sdk");
	if (!target_sdk.is_valid_int()) {
		target_sdk = itos(AndroidSDKManager::DEFAULT_TARGET_SDK_VERSION);
	}
	if (!FileAccess::exists(AndroidSDKManager::get_apksigner_path(target_sdk.to_int()))) {
		io_errors += TTR("Unable to find Android SDK build-tools' apksigner command.") + " " + TTR("Please check in the Android SDK directory specified in Editor Settings.") + "\n";
		usable = false;
	}
	return usable;
}
#endif // ANDROID_ENABLED

} // namespace

String EditorExportPlatformAndroid::get_project_name(const Ref<EditorExportPreset> &in_preset, const String &in_name_arg) const {
	const String name = in_name_arg.is_empty() ? String(get_project_setting(in_preset, "application/config/name")) : in_name_arg;
	return name.is_empty() ? String(ORBLIT_VERSION_NAME) : name;
}

String EditorExportPlatformAndroid::get_package_name(const Ref<EditorExportPreset> &in_preset, const String &in_package) const {
	return in_package.replace("$genname", get_valid_basename(in_preset));
}

String EditorExportPlatformAndroid::get_valid_basename(const Ref<EditorExportPreset> &in_preset) const {
	return android_package_basename(get_project_setting(in_preset, "application/config/name"));
}

bool EditorExportPlatformAndroid::is_project_name_valid(const Ref<EditorExportPreset> &in_preset) const {
	const String project_name = get_project_setting(in_preset, "application/config/name");
	return project_name.to_lower() == get_valid_basename(in_preset);
}

bool EditorExportPlatformAndroid::is_package_name_valid(const Ref<EditorExportPreset> &in_preset, const String &in_package, String *out_error_arg) const {
	const AndroidPackageCheck check = android_check_package_name(get_package_name(in_preset, in_package));
	if (check.problem == AndroidPackageProblem::NONE) {
		return true;
	}
	if (!out_error_arg) {
		return false;
	}

	const String character = String::chr(check.character);
	switch (check.problem) {
		case AndroidPackageProblem::MISSING:
			*out_error_arg = TTR("Package name is missing.");
			break;
		case AndroidPackageProblem::EMPTY_SEGMENT:
			*out_error_arg = TTR("Package segments must be of non-zero length.");
			break;
		case AndroidPackageProblem::BAD_CHARACTER:
			*out_error_arg = vformat(TTR("The character '%s' is not allowed in Android application package names."), character);
			break;
		case AndroidPackageProblem::DIGIT_FIRST:
			*out_error_arg = TTR("A digit cannot be the first character in a package segment.");
			break;
		case AndroidPackageProblem::UNDERSCORE_FIRST:
			*out_error_arg = vformat(TTR("The character '%s' cannot be the first character in a package segment."), character);
			break;
		case AndroidPackageProblem::NO_SEPARATOR:
			*out_error_arg = TTR("The package must have at least one '.' separator.");
			break;
		case AndroidPackageProblem::NONE:
			break;
	}
	return false;
}

bool EditorExportPlatformAndroid::has_valid_username_and_password(const Ref<EditorExportPreset> &in_preset, String &out_error_arg) {
	bool valid = true;
	for (const bool debug : { true, false }) {
		const AndroidKeystore keystore = android_preset_keystore(in_preset, debug);
		if (!keystore.is_complete()) {
			continue;
		}
		String problem;
		// The check comes first, so a bad debug keystore still reports the release one.
		valid = keytool_accepts(keystore, problem, debug ? "Debug" : "Release") && valid;
		out_error_arg += problem;
	}
	return valid;
}

bool EditorExportPlatformAndroid::_has_valid_apk_templates(const Ref<EditorExportPreset> &in_preset, String &io_errors, bool &out_missing_templates) const {
	String problems;
	bool found_default = false;
	bool found_custom = false;
	for (const bool debug : { true, false }) {
		const String custom = in_preset->get(debug ? "custom_template/debug" : "custom_template/release");
		if (custom.is_empty()) {
			found_default |= exists_export_template(debug ? "android_debug.apk" : "android_release.apk", &problems);
			continue;
		}
		const bool exists = FileAccess::exists(custom);
		if (!exists) {
			problems += (debug ? TTR("Custom debug template not found.") : TTR("Custom release template not found.")) + "\n";
		}
		found_custom |= exists;
	}

	out_missing_templates = !found_default && !found_custom;
	const bool valid = found_default || found_custom;
	if (!valid) {
		io_errors += problems;
	}
	return valid;
}

bool EditorExportPlatformAndroid::_has_valid_gradle_template(const Ref<EditorExportPreset> &in_preset, String &io_errors, bool &out_missing_templates) const {
	out_missing_templates = false;
	bool valid = true;
	bool template_ready = false;
	if (ExportTemplateManager::is_android_template_installed(in_preset)) {
		template_ready = ExportTemplateManager::is_android_build_version_valid(in_preset);
		if (!template_ready && !bool(GET_EDITOR_SETTING("export/android/build/automatically_delete_build_directory"))) {
			// The user has to remove the stale directory by hand.
			io_errors += vformat(TTR("Invalid build directory. Manually delete \"%s\" or enable automatic deletion in the Editor Settings (Export > Android > Build > Automatically Delete Build Directory)."), ExportTemplateManager::get_android_build_directory(in_preset)) + "\n";
			valid = false;
		}
	}
	if (template_ready) {
		return valid;
	}

	const String custom_source = in_preset->get("gradle_build/android_source_template");
	if (custom_source.is_empty()) {
		valid = exists_export_template("android_source.zip", &io_errors);
		out_missing_templates = !valid;
	} else if (!FileAccess::exists(custom_source)) {
		io_errors += TTR("Custom Android source template not found.") + "\n";
		valid = false;
	}
	return valid;
}

bool EditorExportPlatformAndroid::has_valid_export_configuration(const Ref<EditorExportPreset> &in_preset, String &out_error_arg, bool &out_missing_templates, bool in_debug) const {
	String errors;
	const bool use_gradle = in_preset->get("gradle_build/use_gradle_build");
	bool valid = use_gradle ? _has_valid_gradle_template(in_preset, errors, out_missing_templates) : _has_valid_apk_templates(in_preset, errors, out_missing_templates);

	const KeystoreVerdict debug_keystore = check_keystore_setup(android_preset_keystore(in_preset, true), true);
	const KeystoreVerdict release_keystore = check_keystore_setup(android_preset_keystore(in_preset, false), false);
	errors += debug_keystore.problems + release_keystore.problems;
	valid = valid && debug_keystore.consistent && release_keystore.consistent;
	// One working keystore is enough to export.
	valid = valid && (debug_keystore.usable || release_keystore.usable);

#ifndef ANDROID_ENABLED
	valid = check_sdk_tools(in_preset, errors) && valid;
#endif

	if (!errors.is_empty()) {
		out_error_arg = errors;
	}
	return valid;
}

String EditorExportPlatformAndroid::_get_configuration_advice(const Ref<EditorExportPreset> &in_preset) const {
	String advice;
	const bool use_gradle = in_preset->get("gradle_build/use_gradle_build");
	if (!use_gradle && _is_transparency_allowed(in_preset)) {
		advice += TTR("\"Use Gradle Build\" is required for transparent background on Android") + "\n";
	}

	const String target_sdk = in_preset->get("gradle_build/target_sdk");
	if (target_sdk.is_valid_int() && target_sdk.to_int() > AndroidSDKManager::DEFAULT_TARGET_SDK_VERSION) {
		advice += vformat(TTR("\"Target SDK\" %d is higher than the default version %d. This may work, but wasn't tested and may be unstable."), target_sdk.to_int(), AndroidSDKManager::DEFAULT_TARGET_SDK_VERSION) + "\n";
	}

	const String renderer = get_project_setting(in_preset, "rendering/renderer/rendering_method.mobile");
	if (renderer == "forward_plus") {
		advice += vformat(TTR("The \"%s\" renderer is designed for Desktop devices, and is not suitable for Android devices."), renderer) + "\n";
	}

	const String min_sdk = in_preset->get("gradle_build/min_sdk");
	const int min_sdk_value = min_sdk.is_valid_int() ? min_sdk.to_int() : AndroidSDKManager::VULKAN_MIN_SDK_VERSION;
	if (_uses_vulkan(in_preset) && min_sdk_value < AndroidSDKManager::VULKAN_MIN_SDK_VERSION && !bool(GET_PROJECT_SETTING("rendering/rendering_device/fallback_to_opengl3"))) {
		advice += vformat(TTR("\"Min SDK\" should be greater or equal to %d for the \"%s\" renderer."), AndroidSDKManager::VULKAN_MIN_SDK_VERSION, renderer) + "\n";
	}

	const String package_name = in_preset->get("package/unique_name");
	if (package_name.contains("$genname") && !is_project_name_valid(in_preset)) {
		advice += vformat(TTR("The project name does not meet the requirement for the package name format and will be updated to \"%s\". Please explicitly specify the package name if needed."), get_valid_basename(in_preset)) + "\n";
	}
	return advice;
}

bool EditorExportPlatformAndroid::has_valid_project_configuration(const Ref<EditorExportPreset> &in_preset, String &out_error_arg) const {
	String report;
	bool valid = true;

	List<ExportOption> options;
	get_export_options(&options);
	for (const ExportOption &option : options) {
		if (!get_export_option_visibility(in_preset.ptr(), option.option.name)) {
			continue;
		}
		const String warning = get_export_option_warning(in_preset.ptr(), option.option.name);
		if (!warning.is_empty()) {
			report += warning + "\n";
			valid = valid && !option.required;
		}
	}

	if (!ResourceImporterTextureSettings::should_import_etc2_astc()) {
		valid = false;
		if (EditorNode::is_cmdline_mode()) {
			report += TTR("ETC2/ASTC texture compression is required for Android export. In the Project Settings, search for 'ETC2' in the search field, or enable 'Advanced Settings', and go to Rendering > Textures > VRAM Compression to enable 'Import ETC2 ASTC'.") + "\n";
		}
	}

	out_error_arg = report + _get_configuration_advice(in_preset);
	return valid;
}
