/**************************************************************************/
/*  apple_embedded_options.cpp                                            */

#include "core/io/file_access.h"
#include "core/io/plist.h"
#include "core/os/os.h"
#include "editor/editor_node.h"
#include "editor/export/apple_embedded_privacy.h"
#include "editor/export/apple_embedded_template.h"
#include "editor/export/editor_export_platform_apple_embedded.h"
#include "editor/import/resource_importer_texture_settings.h"

namespace {

using ExportOption = EditorExportPlatform::ExportOption;

constexpr const char *APPLE_EXPORT_METHOD_HINT = "App Store,Development,Ad-Hoc,Enterprise";

void apple_add_bool_option(List<ExportOption> *r_options, const String &in_name) {
	r_options->push_back(ExportOption(PropertyInfo(Variant::BOOL, in_name), false));
}

void apple_add_placeholder_option(List<ExportOption> *r_options, const String &in_name, const String &in_placeholder) {
	r_options->push_back(ExportOption(PropertyInfo(Variant::STRING, in_name, PROPERTY_HINT_PLACEHOLDER_TEXT, in_placeholder), ""));
}

void apple_add_file_option(List<ExportOption> *r_options, const String &in_name, const char *in_filter) {
	r_options->push_back(ExportOption(PropertyInfo(Variant::STRING, in_name, PROPERTY_HINT_FILE_PATH, in_filter), ""));
}

void apple_add_build_options(List<ExportOption> *r_options) {
	r_options->push_back(ExportOption(PropertyInfo(Variant::STRING, "custom_template/debug", PROPERTY_HINT_GLOBAL_FILE, "*.zip"), ""));
	r_options->push_back(ExportOption(PropertyInfo(Variant::STRING, "custom_template/release", PROPERTY_HINT_GLOBAL_FILE, "*.zip"), ""));
	for (const AppleArchitecture &architecture : APPLE_EMBEDDED_ARCHITECTURES) {
		r_options->push_back(ExportOption(PropertyInfo(Variant::BOOL, vformat("%s/%s", PNAME("architectures"), architecture.name)), architecture.enabled_by_default));
	}
	r_options->push_back(ExportOption(PropertyInfo(Variant::STRING, "application/app_store_team_id"), "", false, true));
}

void apple_add_signing_options(List<ExportOption> *r_options) {
	r_options->push_back(ExportOption(PropertyInfo(Variant::INT, "application/export_method_debug", PROPERTY_HINT_ENUM, APPLE_EXPORT_METHOD_HINT), 1));
	apple_add_placeholder_option(r_options, "application/code_sign_identity_debug", "Apple Development");
	apple_add_placeholder_option(r_options, "application/code_sign_identity_release", "Apple Distribution");
	for (const char *name : { "application/provisioning_profile_uuid_debug", "application/provisioning_profile_uuid_release" }) {
		r_options->push_back(ExportOption(PropertyInfo(Variant::STRING, name, PROPERTY_HINT_NONE, "", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_SECRET), ""));
	}
	apple_add_placeholder_option(r_options, "application/provisioning_profile_specifier_debug", "");
	apple_add_placeholder_option(r_options, "application/provisioning_profile_specifier_release", "");
	r_options->push_back(ExportOption(PropertyInfo(Variant::INT, "application/export_method_release", PROPERTY_HINT_ENUM, APPLE_EXPORT_METHOD_HINT), 0));
}

void apple_add_application_options(List<ExportOption> *r_options) {
	r_options->push_back(ExportOption(PropertyInfo(Variant::STRING, "application/bundle_identifier", PROPERTY_HINT_PLACEHOLDER_TEXT, "com.example.game"), "", false, true));
	r_options->push_back(ExportOption(PropertyInfo(Variant::STRING, "application/signature"), ""));
	apple_add_placeholder_option(r_options, "application/short_version", "Leave empty to use project version");
	apple_add_placeholder_option(r_options, "application/version", "Leave empty to use project version");
	r_options->push_back(ExportOption(PropertyInfo(Variant::STRING, "application/additional_plist_content", PROPERTY_HINT_MULTILINE_TEXT, "monospace,no_wrap"), ""));
	r_options->push_back(ExportOption(PropertyInfo(Variant::INT, "application/icon_interpolation", PROPERTY_HINT_ENUM, "Nearest neighbor,Bilinear,Cubic,Trilinear,Lanczos"), 4));
	apple_add_bool_option(r_options, "application/export_project_only");
	apple_add_bool_option(r_options, "application/delete_old_export_files_unconditionally");
	apple_add_bool_option(r_options, "modules/camera");
}

// One checkbox per plugin, then the plist values they ask the user to fill in.
void apple_add_plugin_options(const Vector<PluginConfigAppleEmbedded> &in_plugins, List<ExportOption> *r_options) {
	for (const PluginConfigAppleEmbedded &plugin : in_plugins) {
		apple_add_bool_option(r_options, vformat("%s/%s", PNAME("plugins"), plugin.name));
	}
	HashSet<String> asked;
	for (const PluginConfigAppleEmbedded &plugin : in_plugins) {
		for (const KeyValue<String, PluginConfigAppleEmbedded::PlistItem> &item : plugin.plist) {
			const String name = "plugins_plist/" + item.key;
			if (item.value.type != PluginConfigAppleEmbedded::PlistItemType::STRING_INPUT || asked.has(name)) {
				continue;
			}
			asked.insert(name);
			r_options->push_back(ExportOption(PropertyInfo(Variant::STRING, name), item.value.value));
		}
	}
}

void apple_add_capability_options(List<ExportOption> *r_options) {
	apple_add_bool_option(r_options, "entitlements/increased_memory_limit");
	apple_add_bool_option(r_options, "entitlements/game_center");
	r_options->push_back(ExportOption(PropertyInfo(Variant::STRING, "entitlements/push_notifications", PROPERTY_HINT_ENUM, "Disabled,Production,Development"), "Disabled"));
	r_options->push_back(ExportOption(PropertyInfo(Variant::STRING, "entitlements/additional", PROPERTY_HINT_MULTILINE_TEXT, "monospace,no_wrap"), ""));
	apple_add_bool_option(r_options, "capabilities/access_wifi");
	r_options->push_back(ExportOption(PropertyInfo(Variant::PACKED_STRING_ARRAY, "capabilities/additional"), PackedStringArray()));
	apple_add_bool_option(r_options, "shader_baker/enabled");
	apple_add_bool_option(r_options, "user_data/accessible_from_files_app");
	apple_add_bool_option(r_options, "user_data/accessible_from_itunes_sharing");
}

void apple_add_usage_options(const List<AppleUsageText> &in_texts, List<ExportOption> *r_options) {
	for (const AppleUsageText &text : in_texts) {
		apple_add_placeholder_option(r_options, text.preset_key, text.placeholder);
		r_options->push_back(ExportOption(PropertyInfo(Variant::DICTIONARY, text.preset_key + "_localized", PROPERTY_HINT_LOCALIZABLE_STRING), Dictionary()));
	}
}

void apple_add_icon_options(const Vector<AppleIcon> &in_icons, List<ExportOption> *r_options) {
	for (const AppleIconLook &look : APPLE_ICON_LOOKS) {
		apple_add_file_option(r_options, String("icons/icon_1024x1024") + look.suffix, "*.svg,*.png,*.webp,*.jpg,*.jpeg");
	}
	// Several slots can read the same option.
	HashSet<String> added;
	for (const AppleIcon &icon : in_icons) {
		const String key = icon.preset_key;
		if (added.has(key)) {
			continue;
		}
		added.insert(key);
		for (const AppleIconLook &look : APPLE_ICON_LOOKS) {
			apple_add_file_option(r_options, key + look.suffix, "*.png,*.jpg,*.jpeg");
		}
	}
}

String apple_shader_baker_warning() {
	const String export_renderer = GET_PROJECT_SETTING("rendering/renderer/rendering_method.mobile");
	const String current_renderer = OS::get_singleton()->get_current_rendering_method();
	if (current_renderer == "gl_compatibility") {
		return TTR("\"Shader Baker\" doesn't work with the Compatibility renderer.");
	}
	if (current_renderer != export_renderer) {
		return vformat(TTR("The editor is currently using a different renderer than what the target platform will use. \"Shader Baker\" won't be able to include core shaders. Switch to the \"%s\" renderer temporarily to fix this."), export_renderer);
	}
	return String();
}

// The store rejects an app that uses one of these APIs without giving a reason.
String apple_access_reason_warning(const EditorExportPreset &in_preset, const StringName &in_name) {
	String warning;
	if (in_name == "privacy/file_timestamp_access_reasons") {
		warning = TTR("At least one file timestamp access reason should be selected.");
	} else if (in_name == "privacy/disk_space_access_reasons") {
		warning = TTR("At least one disk space access reason should be selected.");
	} else if (in_name == "privacy/system_boot_time_access_reasons") {
		warning = TTR("At least one system boot time access reason should be selected.");
	} else {
		return String();
	}
	return int(in_preset.get(in_name)) == 0 ? warning : String();
}

// Options that only advanced mode shows.
bool apple_is_advanced_option(const String &in_option) {
	if (in_option.begins_with("privacy")) {
		return true;
	}
	if (in_option.begins_with("icons/")) {
		return !in_option.begins_with("icons/icon") && !in_option.begins_with("icons/app_store");
	}
	static constexpr const char *ADVANCED[] = {
		"custom_template/debug",
		"custom_template/release",
		"application/additional_plist_content",
		"application/delete_old_export_files_unconditionally",
		"application/icon_interpolation",
		"application/signature",
	};
	for (const char *name : ADVANCED) {
		if (in_option == name) {
			return true;
		}
	}
	return false;
}

// A custom template replaces the installed one, so only its file matters.
bool apple_has_template(const Ref<EditorExportPreset> &in_preset, const String &in_option, const String &in_missing, String &r_errors) {
	const bool found = FileAccess::exists(in_preset->get(in_option));
	if (!found) {
		r_errors += in_missing + "\n";
	}
	return found;
}

// Empty when the extra entries parse as part of a property list.
String apple_plist_content_error(const String &in_content) {
	const String document = vformat("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
									"<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">"
									"<plist version=\"1.0\">"
									"<dict>\n"
									"%s\n"
									"</dict>\n"
									"</plist>\n",
			in_content);
	String reason;
	Ref<PList> parser;
	parser.instantiate();
	if (parser->load_string(document, reason)) {
		return String();
	}
	return TTR("Invalid additional PList content: ") + reason + "\n";
}

} // namespace

void EditorExportPlatformAppleEmbedded::get_preset_features(const Ref<EditorExportPreset> &in_preset, List<String> *out_features) const {
	// Vulkan and OpenGL ES 3.0 both mandate ETC2 support.
	out_features->push_back("etc2");
	out_features->push_back("astc");

	// A dedicated server renders nothing, so it has no use for baked shaders.
	if (!in_preset->is_dedicated_server() && in_preset->get("shader_baker/enabled")) {
		out_features->push_back("shader_baker");
	}

	for (const String &architecture : _get_preset_architectures(in_preset)) {
		out_features->push_back(architecture);
	}
}

Vector<String> EditorExportPlatformAppleEmbedded::_get_preset_architectures(const Ref<EditorExportPreset> &in_preset) const {
	Vector<String> enabled;
	for (const AppleArchitecture &architecture : APPLE_EMBEDDED_ARCHITECTURES) {
		const String name = architecture.name;
		if (in_preset->get("architectures/" + name)) {
			enabled.push_back(name);
		}
	}
	return enabled;
}

String EditorExportPlatformAppleEmbedded::get_export_option_warning(const EditorExportPreset *in_preset, const StringName &in_name_arg) const {
	if (!in_preset) {
		return String();
	}
	if (in_name_arg == "application/app_store_team_id") {
		const String team_id = in_preset->get("application/app_store_team_id");
		return team_id.is_empty() ? TTR("App Store Team ID not specified.") + "\n" : String();
	}
	if (in_name_arg == "application/bundle_identifier") {
		String reason;
		if (is_package_name_valid(in_preset->get("application/bundle_identifier"), &reason)) {
			return String();
		}
		return TTR("Invalid Identifier:") + " " + reason;
	}
	if (in_name_arg == "shader_baker/enabled") {
		return bool(in_preset->get("shader_baker/enabled")) ? apple_shader_baker_warning() : String();
	}
	return apple_access_reason_warning(*in_preset, in_name_arg);
}

void EditorExportPlatformAppleEmbedded::get_usage_descriptions(List<EditorExportPlatformAppleEmbedded::UsageDescription> *out_descriptions) const {
	out_descriptions->push_back({ "privacy/camera_usage_description", "NSCameraUsageDescription", "Provide a message if you need to use the camera" });
	out_descriptions->push_back({ "privacy/microphone_usage_description", "NSMicrophoneUsageDescription", "Provide a message if you need to use the microphone" });
	out_descriptions->push_back({ "privacy/photolibrary_usage_description", "NSPhotoLibraryUsageDescription", "Provide a message if you need access to the photo library" });
}

// Required capabilities restrict who can install the app. They enable nothing.
void EditorExportPlatformAppleEmbedded::get_required_device_capabilities(const Ref<EditorExportPreset> &in_preset, Vector<String> &out_capabilities) const {
	if ((bool)in_preset->get("capabilities/access_wifi") && !out_capabilities.has("wifi")) {
		out_capabilities.push_back("wifi");
	}
}

bool EditorExportPlatformAppleEmbedded::get_export_option_visibility(const EditorExportPreset *in_preset, const String &in_option) const {
	if (in_preset == nullptr) {
		return true;
	}
	return in_preset->are_advanced_options_enabled() || !apple_is_advanced_option(in_option);
}

void EditorExportPlatformAppleEmbedded::get_export_options(List<EditorExportPlatform::ExportOption> *out_options) const {
	apple_add_build_options(out_options);
	apple_add_signing_options(out_options);
	apple_add_application_options(out_options);

	// Listing the options is also when the editor picks up plugin changes.
	const Vector<PluginConfigAppleEmbedded> found_plugins = get_plugins(get_platform_name());
	apple_add_plugin_options(found_plugins, out_options);
	plugins_changed.clear();
	plugins = found_plugins;

	apple_add_capability_options(out_options);

	List<UsageDescription> usage_descriptions;
	get_usage_descriptions(&usage_descriptions);
	apple_add_usage_options(usage_descriptions, out_options);

	apple_privacy_add_options(out_options);
	apple_add_icon_options(get_icon_infos(), out_options);
}

bool EditorExportPlatformAppleEmbedded::is_package_name_valid(const String &in_package, String *out_error_arg) const {
	if (in_package.is_empty()) {
		if (out_error_arg) {
			*out_error_arg = TTR("Identifier is missing.");
		}
		return false;
	}

	for (int i = 0; i < in_package.length(); i++) {
		const char32_t character = in_package[i];
		if (!apple_is_identifier_char(character)) {
			if (out_error_arg) {
				*out_error_arg = vformat(TTR("The character '%s' is not allowed in Identifier."), String::chr(character));
			}
			return false;
		}
	}

	return true;
}

bool EditorExportPlatformAppleEmbedded::has_valid_export_configuration(const Ref<EditorExportPreset> &in_preset, String &out_error_arg, bool &out_missing_templates, bool in_debug) const {
	String err;

	// One installed archive holds both the debug and the release template.
	bool has_debug = exists_export_template(get_platform_name() + ".zip", &err);
	bool has_release = has_debug;
	if (in_preset->get("custom_template/debug") != "") {
		has_debug = apple_has_template(in_preset, "custom_template/debug", TTR("Custom debug template not found."), err);
	}
	if (in_preset->get("custom_template/release") != "") {
		has_release = apple_has_template(in_preset, "custom_template/release", TTR("Custom release template not found."), err);
	}

	bool valid = has_debug || has_release;
	out_missing_templates = !valid;

	if (in_preset->get("modules/camera").operator bool() && String(in_preset->get("privacy/camera_usage_description")).is_empty()) {
		valid = false;
		err += TTR("Camera module enabled, but camera usage description is not set.") + "\n";
	}

	const String additional_plist_content = in_preset->get("application/additional_plist_content");
	if (!additional_plist_content.is_empty()) {
		const String plist_error = apple_plist_content_error(additional_plist_content);
		if (!plist_error.is_empty()) {
			err += plist_error;
			valid = false;
		}
	}

	if (!err.is_empty()) {
		out_error_arg = err;
	}

	return valid;
}

bool EditorExportPlatformAppleEmbedded::has_valid_project_configuration(const Ref<EditorExportPreset> &in_preset, String &out_error_arg) const {
	String err;
	bool valid = true;

	List<ExportOption> options;
	get_export_options(&options);
	for (const ExportOption &entry : options) {
		if (!get_export_option_visibility(in_preset.ptr(), entry.option.name)) {
			continue;
		}
		const String warning = get_export_option_warning(in_preset.ptr(), entry.option.name);
		if (!warning.is_empty()) {
			err += warning + "\n";
			valid = valid && !entry.required;
		}
	}

	if (!ResourceImporterTextureSettings::should_import_etc2_astc()) {
		if (EditorNode::is_cmdline_mode()) {
			err += vformat(TTR("ETC2/ASTC texture compression is required for %s export. In the Project Settings, search for 'ETC2' in the search field, or enable 'Advanced Settings', and go to Rendering > Textures > VRAM Compression to enable 'Import ETC2 ASTC'."), get_name()) + "\n";
		}
		valid = false;
	}

	if (!err.is_empty()) {
		out_error_arg = err;
	}

	return valid;
}
