/**************************************************************************/
/*  macos_export_validation.cpp                                           */

// What is wrong with a preset: the warning under each option, and whether the
// project can be exported at all.

#include "export_plugin.h"
#include "macos_bundle_plist.h"

#include "core/config/project_settings.h"
#include "core/io/file_access.h"
#include "core/io/plist.h"
#include "core/os/os.h"
#include "editor/editor_node.h"
#include "editor/import/resource_importer_texture_settings.h"
#include "editor/settings/editor_settings.h"

namespace {

struct MacOSCustomTemplate {
	const char *option;
	const char *missing;
};

constexpr MacOSCustomTemplate MACOS_CUSTOM_TEMPLATES[] = {
	{ "custom_template/debug", TTRC("Custom debug template not found.") },
	{ "custom_template/release", TTRC("Custom release template not found.") },
};

// The shader baker compiles for the renderer the editor runs on.
String _macos_shader_baker_warning(const EditorExportPreset &in_preset) {
	if (!bool(in_preset.get("shader_baker/enabled"))) {
		return String();
	}
	const String target = GET_PROJECT_SETTING("rendering/renderer/rendering_method");
	const String current = OS::get_singleton()->get_current_rendering_method();
	if (current == "gl_compatibility") {
		return TTR("\"Shader Baker\" is not supported when using the Compatibility renderer.");
	}
	if (current != target) {
		return vformat(TTR("The editor is currently using a different renderer than what the target platform will use. \"Shader Baker\" won't be able to include core shaders. Switch to the \"%s\" renderer temporarily to fix this."), target);
	}
	return String();
}

// The choice of signing tool, against what the upload or notary service needs.
String _macos_tool_warning(int in_tool, bool in_app_store, bool in_notarized) {
	if (!in_app_store && !in_notarized) {
		return String();
	}
	if (in_tool == 0) {
		return in_app_store ? TTR("Code signing is required for App Store distribution.") : TTR("Code signing is required for notarization.");
	}
	if (in_tool == 1) {
		return in_app_store ? TTR("App Store distribution with ad-hoc code signing is not supported.") : TTR("Notarization with an ad-hoc signature is not supported.");
	}
	return String();
}

// The fields an App Store upload cannot do without.
String _macos_app_store_warning(const EditorExportPreset &in_preset, const String &in_option) {
	if (in_option == "codesign/provisioning_profile") {
		const String profile = in_preset.get_or_env(in_option, ENV_MAC_CODESIGN_PROFILE);
		return profile.is_empty() ? TTR("Provisioning profile is required for App Store distribution.") : String();
	}
	if (in_option == "codesign/installer_identity") {
		const String identity = in_preset.get(in_option);
		return identity.is_empty() ? TTR("Installer signing identity is required for App Store distribution.") : String();
	}
	if (in_option == "codesign/entitlements/app_sandbox/enabled" && !bool(in_preset.get(in_option))) {
		return TTR("App sandbox is required for App Store distribution.");
	}
	return String();
}

// Why a signing option does not fit the way the app is handed out.
String _macos_signing_warning(const EditorExportPreset &in_preset, const String &in_option, bool in_ad_hoc) {
	const bool app_store = int(in_preset.get("export/distribution_type")) == 2;
	const bool notarized = int(in_preset.get("notarization/notarization")) > 0;

	if (in_option == "codesign/certificate_file" || in_option == "codesign/certificate_password" || in_option == "codesign/identity") {
		if (!in_ad_hoc) {
			return String();
		}
		if (app_store) {
			return TTR("App Store distribution with ad-hoc code signing is not supported.");
		}
		return notarized ? TTR("Notarization with an ad-hoc signature is not supported.") : String();
	}
	if (in_option == "codesign/apple_team_id") {
		const String team_id = in_preset.get(in_option);
		if (!team_id.is_empty()) {
			return String();
		}
		if (app_store) {
			return TTR("Apple Team ID is required for App Store distribution.");
		}
		return notarized ? TTR("Apple Team ID is required for notarization.") : String();
	}
	if (in_option == "codesign/codesign") {
		return _macos_tool_warning(in_preset.get(in_option), app_store, notarized);
	}
	return app_store ? _macos_app_store_warning(in_preset, in_option) : String();
}

// notarytool logs in with an Apple ID or with an API key, never both.
String _macos_notarytool_warning(const EditorExportPreset &in_preset, const String &in_option) {
	const String apple_id = in_preset.get_or_env("notarization/apple_id_name", ENV_MAC_NOTARIZATION_APPLE_ID);
	const String api_uuid = in_preset.get_or_env("notarization/api_uuid", ENV_MAC_NOTARIZATION_UUID);
	if (in_option == "notarization/apple_id_name" || in_option == "notarization/api_uuid") {
		if (apple_id.is_empty() && api_uuid.is_empty()) {
			return TTR("Neither Apple ID name nor App Store Connect issuer ID name not specified.");
		}
		if (!apple_id.is_empty() && !api_uuid.is_empty()) {
			return TTR("Both Apple ID name and App Store Connect issuer ID name are specified, only one should be set at the same time.");
		}
	}
	if (in_option == "notarization/apple_id_password") {
		const String password = in_preset.get_or_env(in_option, ENV_MAC_NOTARIZATION_APPLE_PASS);
		if (!apple_id.is_empty() && password.is_empty()) {
			return TTR("Apple ID password not specified.");
		}
	}
	if (in_option == "notarization/api_key_id") {
		const String key_id = in_preset.get_or_env(in_option, ENV_MAC_NOTARIZATION_KEY_ID);
		if (!api_uuid.is_empty() && key_id.is_empty()) {
			return TTR("App Store Connect API key ID not specified.");
		}
	}
	return String();
}

// rcodesign only logs in with an API key.
String _macos_rcodesign_notary_warning(const EditorExportPreset &in_preset, const String &in_option) {
	if (in_option == "notarization/api_uuid") {
		const String api_uuid = in_preset.get_or_env(in_option, ENV_MAC_NOTARIZATION_UUID);
		return api_uuid.is_empty() ? TTR("App Store Connect issuer ID name not specified.") : String();
	}
	if (in_option == "notarization/api_key_id") {
		const String key_id = in_preset.get_or_env(in_option, ENV_MAC_NOTARIZATION_KEY_ID);
		return key_id.is_empty() ? TTR("App Store Connect API key ID not specified.") : String();
	}
	return String();
}

String _macos_notarization_warning(const EditorExportPreset &in_preset, const String &in_option) {
	const int tool = in_preset.get("notarization/notarization");
	if (tool == 2 || tool == 3) {
		return _macos_notarytool_warning(in_preset, in_option);
	}
	return tool == 1 ? _macos_rcodesign_notary_warning(in_preset, in_option) : String();
}

// A right that the entitlements ask for needs a sentence that says why.
String _macos_privacy_warning(const EditorExportPreset &in_preset, const String &in_option) {
	if (int(in_preset.get("codesign/codesign")) <= 0 || !in_option.ends_with("_usage_description")) {
		return String();
	}
	const String subject = in_option.trim_prefix("privacy/").trim_suffix("_usage_description");
	for (const MacOSPrivacyUse &use : MACOS_PRIVACY_USES) {
		if (use.entitlement && subject == use.option) {
			const String text = in_preset.get(in_option);
			const bool granted = in_preset.get(String("codesign/entitlements/") + use.entitlement);
			return granted && text.is_empty() ? TTR(use.warning) : String();
		}
	}
	return String();
}

// The preset's extra keys are pasted into Info.plist, so they must parse there.
bool _macos_check_extra_plist(const String &in_content, String &r_errors) {
	if (in_content.is_empty()) {
		return true;
	}
	const String document = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">"
							"<plist version=\"1.0\"><dict>\n" +
			in_content + "\n</dict>\n</plist>\n";
	Ref<PList> parser;
	parser.instantiate();
	String problem;
	if (parser->load_string(document, problem)) {
		return true;
	}
	r_errors += TTR("Invalid additional PList content: ") + problem + "\n";
	return false;
}

// An export that Gatekeeper would refuse is allowed, with a warning.
bool _macos_check_notarization(const EditorExportPreset &in_preset, String &r_errors) {
	const int tool = in_preset.get("notarization/notarization");
	if (tool <= 0) {
		r_errors += TTR("Warning: Notarization is disabled. The exported project will be blocked by Gatekeeper if it's downloaded from an unknown source.") + "\n";
		if (int(in_preset.get("codesign/codesign")) == 0) {
			r_errors += TTR("Code signing is disabled. The exported project will not run on Macs with enabled Gatekeeper and Apple Silicon powered Macs.") + "\n";
		}
		return true;
	}
	if ((tool == 2 || tool == 3) && !FileAccess::exists("/usr/bin/xcrun") && !FileAccess::exists("/bin/xcrun")) {
		r_errors += TTR("Notarization: Xcode command line tools are not installed.") + "\n";
		return false;
	}
	if (tool == 1 && GET_EDITOR_SETTING("export/macos/rcodesign").operator String().is_empty()) {
		r_errors += TTR("Notarization: rcodesign path is not set. Configure rcodesign path in the Editor Settings (Export > macOS > rcodesign).") + "\n";
		return false;
	}
	return true;
}

bool _macos_check_code_signing(const EditorExportPreset &in_preset, bool in_ad_hoc, String &r_errors) {
	const int tool = in_preset.get("codesign/codesign");
	if (tool <= 0) {
		return true;
	}
	if (in_ad_hoc) {
		r_errors += TTR("Code signing: Using ad-hoc signature. The exported project will be blocked by Gatekeeper") + "\n";
	}
	if (tool == 3 && !FileAccess::exists("/usr/bin/codesign") && !FileAccess::exists("/bin/codesign")) {
		r_errors += TTR("Code signing: Xcode command line tools are not installed.") + "\n";
		return false;
	}
	if (tool == 2 && GET_EDITOR_SETTING("export/macos/rcodesign").operator String().is_empty()) {
		r_errors += TTR("Code signing: rcodesign path is not set. Configure rcodesign path in the Editor Settings (Export > macOS > rcodesign).") + "\n";
		return false;
	}
	return true;
}

// A universal build is checked for the x86_64 formats only.
bool _macos_check_texture_formats(const String &in_architecture, String &r_errors) {
	if (in_architecture == "universal" || in_architecture == "x86_64") {
		if (ResourceImporterTextureSettings::should_import_s3tc_bptc()) {
			return true;
		}
		if (EditorNode::is_cmdline_mode()) {
			r_errors += TTR("Cannot export for universal or x86_64 if S3TC BPTC texture format is disabled. Enable it in the Project Settings (Rendering > Textures > VRAM Compression > Import S3TC BPTC).") + "\n";
		}
		return false;
	}
	if (in_architecture != "arm64" || ResourceImporterTextureSettings::should_import_etc2_astc()) {
		return true;
	}
	if (EditorNode::is_cmdline_mode()) {
		r_errors += TTR("Cannot export for universal or arm64 if ETC2 ASTC texture format is disabled. Enable it in the Project Settings (Rendering > Textures > VRAM Compression > Import ETC2 ASTC).") + "\n";
	}
	return false;
}

} // namespace

bool EditorExportPlatformMacOS::is_package_name_valid(const String &in_package, String *out_error_arg) const {
	String problem;
	if (in_package.is_empty()) {
		problem = TTR("Identifier is missing.");
	}
	for (int i = 0; i < in_package.length() && problem.is_empty(); i++) {
		const char32_t c = in_package[i];
		if (!is_ascii_alphanumeric_char(c) && c != '-' && c != '.') {
			problem = vformat(TTR("The character '%s' is not allowed in Identifier."), String::chr(c));
		}
	}
	if (problem.is_empty()) {
		return true;
	}
	if (out_error_arg) {
		*out_error_arg = problem;
	}
	return false;
}

String EditorExportPlatformMacOS::get_export_option_warning(const EditorExportPreset *in_preset, const StringName &in_name_arg) const {
	if (!in_preset) {
		return String();
	}
	const String option = in_name_arg;
	if (option == "application/bundle_identifier") {
		String problem;
		return is_package_name_valid(in_preset->get(option), &problem) ? String() : TTR("Invalid bundle identifier:") + " " + problem;
	}
	if (option == "shader_baker/enabled") {
		return _macos_shader_baker_warning(*in_preset);
	}
	if (option.begins_with("codesign/")) {
		return _macos_signing_warning(*in_preset, option, _signs_ad_hoc(*in_preset));
	}
	if (option.begins_with("privacy/")) {
		return _macos_privacy_warning(*in_preset, option);
	}
	return option.begins_with("notarization/") ? _macos_notarization_warning(*in_preset, option) : String();
}

bool EditorExportPlatformMacOS::has_valid_export_configuration(const Ref<EditorExportPreset> &in_preset, String &out_error_arg, bool &out_missing_templates, bool in_debug) const {
	String errors;
	// The installed archive holds both templates. A custom path replaces one.
	const bool installed = exists_export_template("macos.zip", &errors);
	bool valid = false;
	for (const MacOSCustomTemplate &custom : MACOS_CUSTOM_TEMPLATES) {
		bool usable = installed;
		if (in_preset->get(custom.option) != "") {
			usable = FileAccess::exists(in_preset->get(custom.option));
			if (!usable) {
				errors += TTR(custom.missing) + "\n";
			}
		}
		valid = valid || usable;
	}
	out_missing_templates = !valid;

	const String architecture = in_preset->get("binary_format/architecture");
	valid = _macos_check_texture_formats(architecture, errors) && valid;
	if (architecture != "universal" && architecture != "x86_64" && architecture != "arm64") {
		PRINT_ERROR("Invalid architecture");
	}

	if (!errors.is_empty()) {
		out_error_arg = errors;
	}
	return valid;
}

bool EditorExportPlatformMacOS::has_valid_project_configuration(const Ref<EditorExportPreset> &in_preset, String &out_error_arg) const {
	String errors;
	bool valid = _macos_check_extra_plist(in_preset->get("application/additional_plist_content"), errors);

	List<ExportOption> options;
	get_export_options(&options);
	for (const ExportOption &entry : options) {
		if (!get_export_option_visibility(in_preset.ptr(), entry.option.name)) {
			continue;
		}
		const String warning = get_export_option_warning(in_preset.ptr(), entry.option.name);
		if (!warning.is_empty()) {
			errors += warning + "\n";
			valid = valid && !entry.required;
		}
	}

	// An App Store upload is not notarized.
	if (int(in_preset->get("export/distribution_type")) != 2) {
		valid = _macos_check_notarization(**in_preset, errors) && valid;
	}
	valid = _macos_check_code_signing(**in_preset, _signs_ad_hoc(**in_preset), errors) && valid;

	if (!errors.is_empty()) {
		out_error_arg = errors;
	}
	return valid;
}
