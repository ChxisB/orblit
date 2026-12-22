/**************************************************************************/
/*  apple_embedded_template.cpp                                           */

#include "apple_embedded_template.h"

#include "core/io/resource_loader.h"
#include "core/string/translation.h"
#include "editor/export/apple_embedded_privacy.h"

namespace {

using Context = AppleTemplateContext;

constexpr const char *APPLE_EXPORT_METHODS[] = { "app-store", "development", "ad-hoc", "enterprise" };
constexpr const char *APPLE_DEVICE_FAMILIES[] = { "1", "2", "1,2" }; // iPhone, iPad, both.

// Fixed object ids, so that the project always references AccessKit the same way.
constexpr const char *APPLE_ACCESSKIT_BUILDFILE = "34E718094B1805BD1139E86C /* AccessKit.xcframework in Frameworks */ = {isa = PBXBuildFile; fileRef = A06DCD3FADF513A489D6CE0C /* AccessKit.xcframework */; };";
constexpr const char *APPLE_ACCESSKIT_FILEREF = "A06DCD3FADF513A489D6CE0C /* AccessKit.xcframework */ = {isa = PBXFileReference; lastKnownFileType = wrapper.xcframework; name = AccessKit; path = AccessKit.xcframework; sourceTree = \"<group>\"; };";
constexpr const char *APPLE_ACCESSKIT_BUILDPHASE = "34E718094B1805BD1139E86C /* AccessKit.xcframework in Frameworks */,";
constexpr const char *APPLE_ACCESSKIT_BUILDGRP = "A06DCD3FADF513A489D6CE0C /* AccessKit.xcframework */,";

String apple_locale_id(int in_index) {
	return "D0BCFE4518AEBDA2004A" + itos(in_index).pad_zeros(4);
}

// English is the development language of the template, so it needs no reference.
Vector<String> apple_project_languages(const Ref<EditorExportPreset> &in_preset) {
	const Vector<String> translations = EditorExportPlatform::get_project_setting(in_preset, "internationalization/locale/translations");
	HashSet<String> seen;
	Vector<String> languages;
	for (const String &path : translations) {
		const Ref<Translation> translation = ResourceLoader::load(path);
		if (translation.is_null() || translation->get_locale() == "en") {
			continue;
		}
		if (!seen.has(translation->get_locale())) {
			seen.insert(translation->get_locale());
			languages.push_back(translation->get_locale());
		}
	}
	return languages;
}

String apple_string_elements(const Vector<String> &in_values) {
	String xml;
	for (const String &value : in_values) {
		xml += "<string>" + value + "</string>\n";
	}
	return xml;
}

String apple_orientations_from_project(const Context &in_context, bool in_ipad) {
	const int orientation = EditorExportPlatform::get_project_setting(in_context.preset, "display/window/handheld/orientation");
	return apple_orientation_xml(DisplaySystemEnums::ScreenOrientation(orientation), in_ipad);
}

String apple_usage_text(const Context &in_context, const char *in_option) {
	const String text = in_context.preset->get(in_option);
	return text.xml_escape(true);
}

String apple_if_accesskit(const Context &in_context, const char *in_value) {
	return in_context.config.has_accesskit ? in_value : "";
}

String apple_boolean(const Context &in_context, const char *in_option) {
	return bool(in_context.preset->get(in_option)) ? "<true/>" : "<false/>";
}

String apple_sign_style(const AppleSigningSetup &in_setup) {
	return in_setup.is_manual() ? "Manual" : "Automatic";
}

String apple_export_method(const Context &in_context) {
	const int method = in_context.preset->get(in_context.debug ? "application/export_method_debug" : "application/export_method_release");
	// A hand edited preset can hold any number.
	return method >= 0 && method < int(std_size(APPLE_EXPORT_METHODS)) ? APPLE_EXPORT_METHODS[method] : "";
}

String apple_device_family(const Context &in_context) {
	const int family = in_context.preset->get("application/targeted_device_family");
	return family >= 0 && family < int(std_size(APPLE_DEVICE_FAMILIES)) ? APPLE_DEVICE_FAMILIES[family] : "";
}

// Xcode takes the profile name where no UUID was given.
String apple_profile_reference(const Context &in_context) {
	const AppleSigningSetup &setup = in_context.signing.for_build(in_context.debug);
	return setup.profile_uuid.is_empty() ? setup.profile_specifier : setup.profile_uuid;
}

String apple_required_capabilities(const Context &in_context) {
	const PackedStringArray additional = in_context.preset->get("capabilities/additional");
	return apple_string_elements(in_context.capabilities) + apple_string_elements(Vector<String>(additional));
}

// Order is priority. A token that starts with another token comes first.
const ApplePlaceholder APPLE_PLACEHOLDERS[] = {
	{ "$application_supports_multiple_scenes", [](const Context &) { return String("<false/>"); } },
	{ "$binary", [](const Context &c) { return c.config.binary_name; } },
	{ "$modules_buildfile", [](const Context &c) { return c.config.modules_buildfile; } },
	{ "$modules_fileref", [](const Context &c) { return c.config.modules_fileref; } },
	{ "$modules_buildphase", [](const Context &c) { return c.config.modules_buildphase; } },
	{ "$modules_buildgrp", [](const Context &c) { return c.config.modules_buildgrp; } },
	{ "$spm_packages", [](const Context &c) { return c.config.spm_packages; } },
	{ "$spm_package_refs", [](const Context &c) { return c.config.spm_package_refs; } },
	{ "$spm_package_products", [](const Context &c) { return c.config.spm_package_products; } },
	{ "$name", [](const Context &c) { return c.config.pkg_name; } },
	{ "$bundle_identifier", [](const Context &c) { return String(c.preset->get("application/bundle_identifier")); } },
	{ "$short_version", [](const Context &c) { return c.preset->get_version("application/short_version"); } },
	{ "$version", [](const Context &c) { return c.preset->get_version("application/version"); } },
	{ "$signature", [](const Context &c) { return String(c.preset->get("application/signature")); } },
	{ "$team_id", [](const Context &c) { return String(c.preset->get("application/app_store_team_id")); } },
	{ "$default_build_config", [](const Context &c) { return String(c.debug ? "Debug" : "Release"); } },
	{ "$export_method", apple_export_method },
	{ "$provisioning_profile_specifier_debug", [](const Context &c) { return c.signing.debug.profile_specifier; } },
	{ "$provisioning_profile_specifier_release", [](const Context &c) { return c.signing.release.profile_specifier; } },
	{ "$provisioning_profile_specifier", [](const Context &c) { return c.signing.for_build(c.debug).profile_specifier; } },
	{ "$provisioning_profile_uuid_release", [](const Context &c) { return c.signing.release.profile_uuid; } },
	{ "$provisioning_profile_uuid_debug", [](const Context &c) { return c.signing.debug.profile_uuid; } },
	{ "$code_sign_style_debug", [](const Context &c) { return apple_sign_style(c.signing.debug); } },
	{ "$code_sign_style_release", [](const Context &c) { return apple_sign_style(c.signing.release); } },
	{ "$provisioning_profile_uuid", apple_profile_reference },
	{ "$code_sign_identity_debug", [](const Context &c) { return c.signing.debug.identity; } },
	{ "$code_sign_identity_release", [](const Context &c) { return c.signing.release.identity; } },
	{ "$additional_plist_content", [](const Context &c) { return c.config.plist_content; } },
	{ "$orblit_archs", [](const Context &c) { return c.config.architectures; } },
	{ "$linker_flags", [](const Context &c) { return c.config.linker_flags; } },
	{ "$targeted_device_family", apple_device_family },
	{ "$cpp_code", [](const Context &c) { return c.config.cpp_code; } },
	{ "$docs_in_place", [](const Context &c) { return apple_boolean(c, "user_data/accessible_from_files_app"); } },
	{ "$docs_sharing", [](const Context &c) { return apple_boolean(c, "user_data/accessible_from_itunes_sharing"); } },
	{ "$entitlements_full", [](const Context &c) { return apple_entitlements_xml(c.preset); }, ApplePlaceholder::INLINE },
	{ "$required_device_capabilities", apple_required_capabilities, ApplePlaceholder::INLINE, true },
	{ "$interface_orientations", [](const Context &c) { return apple_orientations_from_project(c, false); }, ApplePlaceholder::INLINE },
	{ "$ipad_interface_orientations", [](const Context &c) { return apple_orientations_from_project(c, true); }, ApplePlaceholder::INLINE },
	{ "$camera_usage_description", [](const Context &c) { return apple_usage_text(c, "privacy/camera_usage_description"); } },
	{ "$microphone_usage_description", [](const Context &c) { return apple_usage_text(c, "privacy/microphone_usage_description"); } },
	{ "$photolibrary_usage_description", [](const Context &c) { return apple_usage_text(c, "privacy/photolibrary_usage_description"); } },
	{ "$pbx_locale_file_reference", [](const Context &c) { return apple_locale_file_references(apple_project_languages(c.preset)); }, ApplePlaceholder::INLINE },
	{ "$pbx_locale_build_reference", [](const Context &c) { return apple_locale_build_references(apple_project_languages(c.preset)); }, ApplePlaceholder::INLINE },
	{ "$priv_collection", [](const Context &c) { return apple_privacy_collected_xml(apple_privacy_collected_data(c.preset)); }, ApplePlaceholder::WHOLE_LINE },
	{ "$priv_tracking", [](const Context &c) { return apple_privacy_tracking_xml(c.preset->get("privacy/tracking_enabled"), c.preset->get("privacy/tracking_domains")); }, ApplePlaceholder::WHOLE_LINE },
	{ "$priv_api_types", [](const Context &c) { return apple_privacy_api_xml(apple_privacy_accessed_apis(c.preset)); }, ApplePlaceholder::WHOLE_LINE },
	{ "$accesskit_buildfile", [](const Context &c) { return apple_if_accesskit(c, APPLE_ACCESSKIT_BUILDFILE); } },
	{ "$accesskit_fileref", [](const Context &c) { return apple_if_accesskit(c, APPLE_ACCESSKIT_FILEREF); } },
	{ "$accesskit_buildphase", [](const Context &c) { return apple_if_accesskit(c, APPLE_ACCESSKIT_BUILDPHASE); } },
	{ "$accesskit_buildgrp", [](const Context &c) { return apple_if_accesskit(c, APPLE_ACCESSKIT_BUILDGRP); } },
	{ "$sdkroot", [](const Context &c) { return c.sdk_name; } },
};

} // namespace

bool apple_is_identifier_char(char32_t in_char) {
	return is_ascii_alphanumeric_char(in_char) || in_char == '.' || in_char == '-';
}

String apple_framework_info_plist(const String &in_bundle_id, const String &in_name, const String &in_sdk, const String &in_min_version) {
	String clean_name = in_name;
	for (int i = 0; i < clean_name.length(); i++) {
		if (!apple_is_identifier_char(clean_name[i])) {
			clean_name[i] = '-';
		}
	}

	const String entries[][2] = {
		{ "CFBundleShortVersionString", "1.0" },
		{ "CFBundleIdentifier", "$id.framework.$cl_name" },
		{ "CFBundleName", "$name" },
		{ "CFBundleExecutable", "$name" },
		{ "DTPlatformName", in_sdk },
		{ "CFBundleInfoDictionaryVersion", "6.0" },
		{ "CFBundleVersion", "1" },
		{ "CFBundlePackageType", "FMWK" },
		{ "MinimumOSVersion", in_min_version },
	};
	String plist = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
				   "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
				   "<plist version=\"1.0\">\n"
				   "  <dict>\n";
	for (const String(&entry)[2] : entries) {
		plist += "    <key>" + entry[0] + "</key>\n    <string>" + entry[1] + "</string>\n";
	}
	plist += "  </dict>\n</plist>";
	return plist.replace("$id", in_bundle_id).replace("$name", in_name).replace("$cl_name", clean_name);
}

String apple_icon_catalog_entry(const AppleIcon &in_icon, const char *in_appearance, const String &in_platform, const String &in_file_name) {
	String entry = "{";
	if (in_appearance) {
		entry += "\"appearances\":[{\"appearance\":\"luminosity\",\"value\":\"" + String(in_appearance) + "\"}],";
	}
	entry += "\"idiom\":\"" + String(in_icon.idiom) + "\",";
	entry += "\"platform\":\"" + in_platform + "\",";
	entry += "\"size\":\"" + String(in_icon.unscaled_size) + "\",";
	if (String(in_icon.scale) != "1x") {
		entry += "\"scale\":\"" + String(in_icon.scale) + "\",";
	}
	return entry + "\"filename\":\"" + in_file_name + "\"}";
}

const ApplePlaceholder *apple_find_placeholder(const String &in_line) {
	// Most lines of a project file hold no token at all.
	if (!in_line.contains("$")) {
		return nullptr;
	}
	for (const ApplePlaceholder &placeholder : APPLE_PLACEHOLDERS) {
		if (in_line.contains(placeholder.token)) {
			return &placeholder;
		}
	}
	return nullptr;
}

String apple_expand_placeholder(const ApplePlaceholder &in_placeholder, const String &in_line, const AppleTemplateContext &in_context) {
	const String value = in_placeholder.value(in_context);
	switch (in_placeholder.output) {
		case ApplePlaceholder::LINE:
			return in_line.replace(in_placeholder.token, value) + "\n";
		case ApplePlaceholder::INLINE:
			return in_line.replace(in_placeholder.token, value);
		case ApplePlaceholder::WHOLE_LINE:
			break;
	}
	return value;
}

String apple_orientation_xml(DisplaySystemEnums::ScreenOrientation in_orientation, bool in_ipad) {
	constexpr int LEFT = 1;
	constexpr int RIGHT = 2;
	constexpr int UPRIGHT = 4;
	constexpr int UPSIDE_DOWN = 8;
	// In the order of DisplaySystemEnums::ScreenOrientation.
	constexpr int ALLOWED[] = { LEFT, UPRIGHT, RIGHT, UPSIDE_DOWN, LEFT | RIGHT, UPRIGHT | UPSIDE_DOWN, LEFT | RIGHT | UPRIGHT | UPSIDE_DOWN };
	constexpr const char *NAMES[] = { "LandscapeLeft", "LandscapeRight", "Portrait", "PortraitUpsideDown" };

	const int index = in_orientation;
	if (index < 0 || index >= int(std_size(ALLOWED))) {
		return String();
	}

	int allowed = ALLOWED[index];
	// The iPad template names the two fixed landscape orientations the other way round.
	if (in_ipad && (allowed == LEFT || allowed == RIGHT)) {
		allowed ^= LEFT | RIGHT;
	}

	String xml;
	for (int i = 0; i < int(std_size(NAMES)); i++) {
		if (allowed & (1 << i)) {
			xml += "<string>UIInterfaceOrientation" + String(NAMES[i]) + "</string>\n";
		}
	}
	return xml;
}

String apple_entitlements_xml(const Ref<EditorExportPreset> &in_preset) {
	String xml;
	const String push = in_preset->get("entitlements/push_notifications");
	if (push != "Disabled") {
		xml += "<key>aps-environment</key>\n<string>" + push.to_lower() + "</string>\n";
	}
	if (bool(in_preset->get("entitlements/game_center"))) {
		xml += "<key>com.apple.developer.game-center</key>\n<true/>\n";
	}
	if (bool(in_preset->get("entitlements/increased_memory_limit"))) {
		xml += "<key>com.apple.developer.kernel.increased-memory-limit</key>\n<true/>\n";
	}
	return xml + String(in_preset->get("entitlements/additional")) + "\n";
}

String apple_locale_file_references(const Vector<String> &in_languages) {
	String references;
	for (int i = 0; i < in_languages.size(); i++) {
		const String &lang = in_languages[i];
		references += apple_locale_id(i) + " /* " + lang + " */ = {isa = PBXFileReference; lastKnownFileType = text.plist.strings; name = " + lang + "; path = " + lang + ".lproj/InfoPlist.strings; sourceTree = \"<group>\"; };\n";
	}
	return references;
}

String apple_locale_build_references(const Vector<String> &in_languages) {
	String references;
	for (int i = 0; i < in_languages.size(); i++) {
		references += apple_locale_id(i) + " /* " + in_languages[i] + " */,\n";
	}
	return references;
}
