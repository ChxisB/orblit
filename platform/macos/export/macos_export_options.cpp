/**************************************************************************/
/*  macos_export_options.cpp                                              */

// The options of the macOS export preset, in the order the dialog shows them,
// and which of them are shown.

#include "export_plugin.h"
#include "macos_bundle_plist.h"
#include "macos_entitlements.h"

#include "editor/export/apple_embedded_privacy.h"

namespace {

using MacOSOptionList = List<EditorExportPlatform::ExportOption>;

constexpr const char *MACOS_DEBUG_CHOICES = "No,Debug Only,Debug and Release";
constexpr const char *MACOS_APP_CATEGORIES = "Business,Developer-tools,Education,Entertainment,Finance,Games,Action-games,Adventure-games,Arcade-games,Board-games,Card-games,Casino-games,Dice-games,Educational-games,Family-games,Kids-games,Music-games,Puzzle-games,Racing-games,Role-playing-games,Simulation-games,Sports-games,Strategy-games,Trivia-games,Word-games,Graphics-design,Healthcare-fitness,Lifestyle,Medical,Music,News,Photography,Productivity,Reference,Social-networking,Sports,Travel,Utilities,Video,Weather";

struct MacOSStamp {
	const char *name;
	const char *value;
};

// What Xcode would leave on an app. Metal may need a newer SDK than this.
constexpr MacOSStamp MACOS_XCODE_STAMPS[] = {
	{ "xcode/platform_build", "14C18" },
	{ "xcode/sdk_version", "13.1" },
	{ "xcode/sdk_build", "22C55" },
	{ "xcode/sdk_name", "macosx13.1" },
	{ "xcode/xcode_version", "1420" },
	{ "xcode/xcode_build", "14C18" },
};

// A credential. The preset keeps it out of the file that gets committed.
struct MacOSSecretField {
	const char *name;
	PropertyHint hint;
	const char *hint_string;
};

constexpr MacOSSecretField MACOS_NOTARY_FIELDS[] = {
	{ "notarization/apple_id_name", PROPERTY_HINT_PLACEHOLDER_TEXT, "Apple ID email" },
	{ "notarization/apple_id_password", PROPERTY_HINT_PASSWORD, "Enable two-factor authentication and provide app-specific password" },
	{ "notarization/api_uuid", PROPERTY_HINT_PLACEHOLDER_TEXT, "App Store Connect issuer ID UUID" },
	{ "notarization/api_key", PROPERTY_HINT_GLOBAL_FILE, "*.p8" },
	{ "notarization/api_key_id", PROPERTY_HINT_PLACEHOLDER_TEXT, "App Store Connect API key ID" },
};

// Runs on the remote Mac after the archive is copied there.
constexpr const char *MACOS_REMOTE_RUN_SCRIPT = "#!/usr/bin/env bash\n"
												"unzip -o -q \"{temp_dir}/{archive_name}\" -d \"{temp_dir}\"\n"
												"open \"{temp_dir}/{exe_name}.app\" --args {cmd_args}";

constexpr const char *MACOS_REMOTE_CLEANUP_SCRIPT = "#!/usr/bin/env bash\n"
													"pkill -x -f \"{temp_dir}/{exe_name}.app/Contents/MacOS/{exe_name} {cmd_args}\"\n"
													"rm -rf \"{temp_dir}\"";

void _macos_add_flag(MacOSOptionList *out_options, const String &in_name, bool in_default = false) {
	out_options->push_back({ PropertyInfo(Variant::BOOL, in_name), in_default });
}

void _macos_add_choice(MacOSOptionList *out_options, const String &in_name, const char *in_choices, int in_default) {
	out_options->push_back({ PropertyInfo(Variant::INT, in_name, PROPERTY_HINT_ENUM, in_choices), in_default });
}

// A choice that changes which other options are shown.
void _macos_add_mode(MacOSOptionList *out_options, const String &in_name, const char *in_choices, int in_default) {
	out_options->push_back({ PropertyInfo(Variant::INT, in_name, PROPERTY_HINT_ENUM, in_choices), in_default, true });
}

void _macos_add_text(MacOSOptionList *out_options, const String &in_name, const char *in_default) {
	out_options->push_back({ PropertyInfo(Variant::STRING, in_name), in_default });
}

// An empty field with a hint. A required one blocks the export when it warns.
void _macos_add_prompt(MacOSOptionList *out_options, const String &in_name, const String &in_placeholder, bool in_required) {
	out_options->push_back({ PropertyInfo(Variant::STRING, in_name, PROPERTY_HINT_PLACEHOLDER_TEXT, in_placeholder), "", false, in_required });
}

void _macos_add_script(MacOSOptionList *out_options, const String &in_name, const char *in_default) {
	out_options->push_back({ PropertyInfo(Variant::STRING, in_name, PROPERTY_HINT_MULTILINE_TEXT, "monospace,no_wrap"), in_default });
}

void _macos_add_file(MacOSOptionList *out_options, const String &in_name, PropertyHint in_hint, const char *in_filter) {
	out_options->push_back({ PropertyInfo(Variant::STRING, in_name, in_hint, in_filter), "" });
}

void _macos_add_secret(MacOSOptionList *out_options, const MacOSSecretField &in_field, bool in_required) {
	out_options->push_back({ PropertyInfo(Variant::STRING, in_field.name, in_field.hint, in_field.hint_string, PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_SECRET), "", false, in_required });
}

void _macos_add_localized(MacOSOptionList *out_options, const String &in_name) {
	out_options->push_back({ PropertyInfo(Variant::DICTIONARY, in_name, PROPERTY_HINT_LOCALIZABLE_STRING), Dictionary() });
}

void _macos_add_build_options(MacOSOptionList *out_options) {
#ifdef MACOS_ENABLED
	_macos_add_mode(out_options, "export/distribution_type", "Testing,Distribution,App Store", 1);
#else
	_macos_add_mode(out_options, "export/distribution_type", "Testing,Distribution", 1);
#endif
	out_options->push_back({ PropertyInfo(Variant::STRING, "binary_format/architecture", PROPERTY_HINT_ENUM, "universal,arm64,x86_64"), "universal" });
	_macos_add_file(out_options, "custom_template/debug", PROPERTY_HINT_GLOBAL_FILE, "*.zip");
	_macos_add_file(out_options, "custom_template/release", PROPERTY_HINT_GLOBAL_FILE, "*.zip");
	_macos_add_choice(out_options, "debug/export_console_wrapper", MACOS_DEBUG_CHOICES, 1);
	_macos_add_choice(out_options, "debug/export_debug_symbols", MACOS_DEBUG_CHOICES, 1);
}

void _macos_add_bundle_options(MacOSOptionList *out_options) {
	_macos_add_file(out_options, "application/liquid_glass_icon", PROPERTY_HINT_FILE, "*.icon");
	_macos_add_file(out_options, "application/icon", PROPERTY_HINT_FILE, "*.icns,*.png,*.webp,*.svg");
	_macos_add_choice(out_options, "application/icon_interpolation", "Nearest neighbor,Bilinear,Cubic,Trilinear,Lanczos", 4);
	_macos_add_prompt(out_options, "application/bundle_identifier", "com.example.game", true);
	_macos_add_text(out_options, "application/signature", "");
	out_options->push_back({ PropertyInfo(Variant::STRING, "application/app_category", PROPERTY_HINT_ENUM, MACOS_APP_CATEGORIES), "Games" });
	_macos_add_prompt(out_options, "application/short_version", "Leave empty to use project version", false);
	_macos_add_prompt(out_options, "application/version", "Leave empty to use project version", false);
	_macos_add_text(out_options, "application/copyright", "");
	_macos_add_localized(out_options, "application/copyright_localized");
	_macos_add_text(out_options, "application/min_macos_version_x86_64", "11.00");
	_macos_add_text(out_options, "application/min_macos_version_arm64", "13.00");
	_macos_add_mode(out_options, "application/export_angle", "Auto,Yes,No", 0);
	_macos_add_flag(out_options, "display/high_res", true);
	_macos_add_flag(out_options, "shader_baker/enabled");
	_macos_add_script(out_options, "application/additional_plist_content", "");
	for (const MacOSStamp &stamp : MACOS_XCODE_STAMPS) {
		_macos_add_text(out_options, stamp.name, stamp.value);
	}
}

void _macos_add_signing_options(MacOSOptionList *out_options) {
#ifdef MACOS_ENABLED
	_macos_add_mode(out_options, "codesign/codesign", "Disabled,Built-in (ad-hoc only),rcodesign,Xcode codesign", 3);
#else
	out_options->push_back({ PropertyInfo(Variant::INT, "codesign/codesign", PROPERTY_HINT_ENUM, "Disabled,Built-in (ad-hoc only),rcodesign"), 1, true, true });
#endif
	_macos_add_prompt(out_options, "codesign/installer_identity", "3rd Party Mac Developer Installer: (ID)", true);
	_macos_add_prompt(out_options, "codesign/apple_team_id", "ID", true);
	// Only Xcode's codesign signs with a keychain identity.
	_macos_add_prompt(out_options, "codesign/identity", "Type: Name (ID)", false);
	// Only rcodesign signs with a certificate file.
	_macos_add_secret(out_options, { "codesign/certificate_file", PROPERTY_HINT_GLOBAL_FILE, "*.pfx,*.p12" }, false);
	_macos_add_secret(out_options, { "codesign/certificate_password", PROPERTY_HINT_PASSWORD, "" }, false);
	_macos_add_secret(out_options, { "codesign/provisioning_profile", PROPERTY_HINT_GLOBAL_FILE, "*.provisionprofile" }, true);
}

void _macos_add_entitlement_options(MacOSOptionList *out_options) {
	const String prefix = "codesign/entitlements/";
	out_options->push_back({ PropertyInfo(Variant::STRING, prefix + "custom_file", PROPERTY_HINT_GLOBAL_FILE, "*.plist"), "", true });
	for (const String &name : macos_app_right_options()) {
		_macos_add_flag(out_options, prefix + name);
	}
	out_options->push_back({ PropertyInfo(Variant::BOOL, prefix + "app_sandbox/enabled"), false, true, true });
	for (const String &name : macos_sandbox_right_options()) {
		_macos_add_flag(out_options, prefix + name);
	}
	for (const String &name : macos_sandbox_folder_options()) {
		_macos_add_choice(out_options, prefix + name, "No,Read-only,Read-write", 0);
	}
	const String file_array_hint = itos(Variant::STRING) + "/" + itos(PROPERTY_HINT_GLOBAL_FILE) + ":";
	out_options->push_back({ PropertyInfo(Variant::ARRAY, prefix + "app_sandbox/helper_executables", PROPERTY_HINT_ARRAY_TYPE, file_array_hint), Array() });
	_macos_add_script(out_options, prefix + "additional", "");
	out_options->push_back({ PropertyInfo(Variant::PACKED_STRING_ARRAY, "codesign/custom_options"), PackedStringArray() });
}

void _macos_add_notarization_options(MacOSOptionList *out_options) {
#ifdef MACOS_ENABLED
	_macos_add_mode(out_options, "notarization/notarization", "Disabled,rcodesign,Xcode notarytool", 0);
#else
	_macos_add_mode(out_options, "notarization/notarization", "Disabled,rcodesign", 0);
#endif
	for (const MacOSSecretField &field : MACOS_NOTARY_FIELDS) {
		_macos_add_secret(out_options, field, true);
	}
}

void _macos_add_privacy_options(MacOSOptionList *out_options) {
	for (const MacOSPrivacyUse &use : MACOS_PRIVACY_USES) {
		const String name = vformat("privacy/%s_usage_description", use.option);
		_macos_add_prompt(out_options, name, vformat("Provide a message if you need to use %s", use.subject), true);
		_macos_add_localized(out_options, name + "_localized");
	}
	apple_privacy_add_collection_options(out_options);
}

void _macos_add_remote_deploy_options(MacOSOptionList *out_options) {
	out_options->push_back({ PropertyInfo(Variant::BOOL, "ssh_remote_deploy/enabled"), false, true });
	_macos_add_text(out_options, "ssh_remote_deploy/host", "user@host_ip");
	_macos_add_text(out_options, "ssh_remote_deploy/port", "22");
	_macos_add_script(out_options, "ssh_remote_deploy/extra_args_ssh", "");
	_macos_add_script(out_options, "ssh_remote_deploy/extra_args_scp", "");
	_macos_add_script(out_options, "ssh_remote_deploy/run_script", MACOS_REMOTE_RUN_SCRIPT);
	_macos_add_script(out_options, "ssh_remote_deploy/cleanup_script", MACOS_REMOTE_CLEANUP_SCRIPT);
}

template <size_t N>
bool _macos_is_listed(const String &in_option, const char *const (&in_names)[N]) {
	for (const char *name : in_names) {
		if (in_option == name) {
			return true;
		}
	}
	return false;
}

// The signing options that the chosen tool has no use for.
bool _macos_sign_tool_hides(int in_tool, const String &in_option) {
	static constexpr const char *CREDENTIALS[] = { "codesign/identity", "codesign/certificate_file", "codesign/certificate_password", "codesign/custom_options", "codesign/team_id" };
	switch (in_tool) {
		case 1: // The built-in signer takes no credentials.
			return _macos_is_listed(in_option, CREDENTIALS);
		case 2: // rcodesign reads a certificate file, not a keychain identity.
			return in_option == "codesign/identity";
#ifdef MACOS_ENABLED
		case 3: // codesign reads a keychain identity, not a certificate file.
			return in_option == "codesign/certificate_file" || in_option == "codesign/certificate_password";
#endif
		default: // Nothing is signed.
			return _macos_is_listed(in_option, CREDENTIALS) || in_option.begins_with("codesign/entitlements");
	}
}

// The options that depend on how the app is handed out, and on this computer.
bool _macos_distribution_hides(int in_dist_type, const String &in_option) {
#ifndef MACOS_ENABLED
	// Only Apple's tools can build a liquid glass icon.
	if (in_option == "application/liquid_glass_icon") {
		return true;
	}
#endif
	if (in_dist_type == 2) {
		return in_option.begins_with("notarization/");
	}
	return in_option == "codesign/installer_identity" || in_option == "codesign/provisioning_profile";
}

// A custom entitlements file replaces every other entitlement option. Without
// the sandbox its own rights mean nothing.
bool _macos_entitlements_hide(const EditorExportPreset &in_preset, const String &in_option) {
	const String custom_file = in_preset.get("codesign/entitlements/custom_file");
	if (!custom_file.is_empty() && in_option != "codesign/entitlements/custom_file" && in_option.begins_with("codesign/entitlements/")) {
		return true;
	}
	const bool sandbox = in_preset.get("codesign/entitlements/app_sandbox/enabled");
	return !sandbox && in_option != "codesign/entitlements/app_sandbox/enabled" && in_option.begins_with("codesign/entitlements/app_sandbox/");
}

bool _macos_remote_deploy_hides(const EditorExportPreset &in_preset, const String &in_option) {
	const bool enabled = in_preset.get("ssh_remote_deploy/enabled");
	return !enabled && in_option != "ssh_remote_deploy/enabled" && in_option.begins_with("ssh_remote_deploy/");
}

// The credentials the chosen notarization tool does not read.
bool _macos_notary_tool_hides(int in_tool, const String &in_option) {
	static constexpr const char *APPLE_ID[] = { "notarization/apple_id_name", "notarization/apple_id_password" };
	static constexpr const char *API_KEY[] = { "notarization/api_uuid", "notarization/api_key", "notarization/api_key_id" };
	if (in_tool == 2) {
		return false;
	}
	if (_macos_is_listed(in_option, APPLE_ID)) {
		return true;
	}
	return in_tool != 1 && _macos_is_listed(in_option, API_KEY);
}

// Options that most projects never change.
bool _macos_is_advanced_option(const String &in_option) {
	static constexpr const char *ADVANCED[] = {
		"codesign/entitlements/additional",
		"custom_template/debug",
		"custom_template/release",
		"application/additional_plist_content",
		"application/export_angle",
		"application/icon_interpolation",
		"application/signature",
		"display/high_res",
		"xcode/platform_build",
		"xcode/sdk_build",
		"xcode/sdk_name",
		"xcode/sdk_version",
		"xcode/xcode_build",
		"xcode/xcode_version",
	};
	return in_option.begins_with("privacy") || _macos_is_listed(in_option, ADVANCED);
}

} // namespace

void EditorExportPlatformMacOS::get_export_options(List<ExportOption> *out_options) const {
	_macos_add_build_options(out_options);
	_macos_add_bundle_options(out_options);
	_macos_add_signing_options(out_options);
	_macos_add_entitlement_options(out_options);
	_macos_add_notarization_options(out_options);
	_macos_add_privacy_options(out_options);
	_macos_add_remote_deploy_options(out_options);
}

bool EditorExportPlatformMacOS::get_export_option_visibility(const EditorExportPreset *in_preset, const String &in_option) const {
	if (!in_preset) {
		return true;
	}
	if (_macos_sign_tool_hides(in_preset->get("codesign/codesign"), in_option) ||
			_macos_distribution_hides(in_preset->get("export/distribution_type"), in_option) ||
			_macos_entitlements_hide(*in_preset, in_option) ||
			_macos_remote_deploy_hides(*in_preset, in_option) ||
			_macos_notary_tool_hides(in_preset->get("notarization/notarization"), in_option)) {
		return false;
	}
	return !_macos_is_advanced_option(in_option) || in_preset->are_advanced_options_enabled();
}
