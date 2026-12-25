/**************************************************************************/
/*  export_plugin_manifest.cpp                                            */

#include "android_arsc.h"
#include "android_axml.h"
#include "android_launcher_icons.h"
#include "android_permissions.h"
#include "android_theme_xml.h"
#include "export_plugin.h"

#include "core/config/project_settings.h"
#include "core/io/file_access.h"
#include "core/string/translation_system.h"
#include "core/version.h"
#include "editor/export/editor_export.h"
#include "editor/export/editor_export_plugin.h"
#include "editor/export/export_template_manager.h"

namespace {

constexpr const char *PERMISSION_PREFIX = "android.permission.";
constexpr const char *PROJECT_NAME_MARKER = "orblit-project-name";

bool has_sdk_limit(const String &in_permission, bool in_manages_storage) {
	if (in_permission == "android.permission.WRITE_EXTERNAL_STORAGE") {
		return true;
	}
	return in_manages_storage && in_permission == "android.permission.READ_EXTERNAL_STORAGE";
}

// The text for one language of the project name, as stored in the resource table.
String localized_project_name(const String &in_marked, const String &in_name, const Dictionary &in_names, const Ref<TranslationDomain> &in_domain) {
	const String language = in_marked.substr(in_marked.rfind_char('-') + 1).replace_char('-', '_');
	if (!in_names.is_empty()) {
		return in_names.get(language, in_name);
	}
	in_domain->set_locale_override(language);
	return in_domain->translate(in_name, String());
}

void report_manifest_problem(AndroidAxmlStatus in_status) {
	switch (in_status) {
		case AndroidAxmlStatus::UTF8_POOL:
			PRINT_ERROR("Unimplemented, can't read UTF-8 string table.");
			break;
		case AndroidAxmlStatus::NO_NAME_ATTRIBUTE:
			PRINT_ERROR("Template does not have 'name' attribute.");
			break;
		case AndroidAxmlStatus::TRUNCATED:
			PRINT_ERROR("The Android manifest of the template is truncated.");
			break;
		case AndroidAxmlStatus::OK:
			break;
	}
}

Dictionary default_main_theme(const Ref<EditorExportPreset> &in_preset, bool in_transparent) {
	Dictionary theme;
	theme["android:windowSwipeToDismiss"] = bool_to_string(in_preset->get("gesture/swipe_to_dismiss"));
	theme["android:windowIsTranslucent"] = bool_to_string(in_transparent);
	if (in_transparent) {
		theme["android:windowBackground"] = "@android:color/transparent";
	} else {
		const Color background = in_preset->get("screen/background_color");
		theme["android:windowBackground"] = "#" + background.to_html(false);
	}
	return theme;
}

} // namespace

bool EditorExportPlatformAndroid::_uses_vulkan(const Ref<EditorExportPreset> &in_preset) const {
	const String driver = get_project_setting(in_preset, "rendering/rendering_device/driver.android");
	if (driver != "vulkan") {
		return false;
	}
	const String method = get_project_setting(in_preset, "rendering/renderer/rendering_method.mobile");
	return method == "forward_plus" || method == "mobile";
}

bool EditorExportPlatformAndroid::_is_transparency_allowed(const Ref<EditorExportPreset> &in_preset) const {
	return (bool)get_project_setting(in_preset, "display/window/per_pixel_transparency/allowed");
}

bool EditorExportPlatformAndroid::_has_read_write_storage_permission(const Vector<String> &in_permissions) {
	const String prefix = PERMISSION_PREFIX;
	return in_permissions.has(prefix + "WRITE_EXTERNAL_STORAGE") || in_permissions.has(prefix + "READ_EXTERNAL_STORAGE");
}

bool EditorExportPlatformAndroid::_has_manage_external_storage_permission(const Vector<String> &in_permissions) {
	return in_permissions.has(String(PERMISSION_PREFIX) + "MANAGE_EXTERNAL_STORAGE");
}

void EditorExportPlatformAndroid::_get_manifest_info(const Ref<EditorExportPreset> &in_preset, bool in_give_internet, Vector<String> &out_permissions, Vector<FeatureInfo> &out_features, Vector<MetadataInfo> &out_metadata) {
	for (const String &name : android_known_permissions()) {
		if (bool(in_preset->get("permissions/" + name.to_lower()))) {
			out_permissions.push_back(PERMISSION_PREFIX + name);
		}
	}
	const PackedStringArray custom_permissions = in_preset->get("permissions/custom_permissions");
	for (const String &entry : custom_permissions) {
		const String permission = entry.strip_edges();
		if (!permission.is_empty()) {
			out_permissions.push_back(permission);
		}
	}
	const String internet = String(PERMISSION_PREFIX) + "INTERNET";
	if (in_give_internet && !out_permissions.has(internet)) {
		out_permissions.push_back(internet);
	}

	if (_uses_vulkan(in_preset)) {
		// Level 1 is optional. Version 1.1 is needed only when there is no OpenGL fallback.
		const bool has_fallback = GET_PROJECT_SETTING("rendering/rendering_device/fallback_to_opengl3");
		out_features.push_back({ "android.hardware.vulkan.level", false, "1" });
		out_features.push_back({ "android.hardware.vulkan.version", !has_fallback, "0x401000" });
	}

	out_metadata.push_back({ "org.orblitengine.rendering.method", in_preset->get_project_setting("rendering/renderer/rendering_method.mobile") });
	out_metadata.push_back({ "org.orblitengine.editor.version", String(ORBLIT_VERSION_FULL_CONFIG) });
}

void EditorExportPlatformAndroid::_write_tmp_manifest(const Ref<EditorExportPreset> &in_preset, const String &in_export_src_dir, bool in_give_internet, int in_export_format, bool in_debug) {
	print_verbose("Building temporary manifest...");
	Vector<String> permissions;
	Vector<FeatureInfo> features;
	Vector<MetadataInfo> manifest_metadata;
	_get_manifest_info(in_preset, in_give_internet, permissions, features, manifest_metadata);
	const bool manages_storage = _has_manage_external_storage_permission(permissions);

	String manifest = "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n<manifest xmlns:android=\"http://schemas.android.com/apk/res/android\"\n    xmlns:tools=\"http://schemas.android.com/tools\">\n";
	manifest += _get_screen_sizes_tag(in_preset) + _get_gles_tag();
	for (const String &permission : permissions) {
		const String limit = has_sdk_limit(permission, manages_storage) ? " android:maxSdkVersion=\"29\"" : "";
		manifest += vformat("    <uses-permission android:name=\"%s\"%s />\n", permission, limit);
	}
	for (const FeatureInfo &feature : features) {
		manifest += vformat("    <uses-feature tools:node=\"replace\" android:name=\"%s\" android:required=\"%s\" android:version=\"%s\" />\n", feature.name, feature.required, feature.version);
	}

	const Ref<EditorExportPlatform> self = Ref<EditorExportPlatform>(this);
	for (const Ref<EditorExportPlugin> &plugin : EditorExport::get_singleton()->get_export_plugins()) {
		const String contents = plugin->supports_platform(self) ? plugin->get_android_manifest_element_contents(self, in_debug) : String();
		if (contents.is_empty()) {
			continue;
		}
		const String name = plugin->get_name();
		manifest += "<!-- Start of manifest element contents from " + name + " -->\n" + contents + "\n";
		manifest += "<!-- End of manifest element contents from " + name + " -->\n";
	}

	manifest += _get_application_tag(self, in_preset, in_export_format, _has_read_write_storage_permission(permissions), in_debug, manifest_metadata);
	manifest += "</manifest>\n";

	const String manifest_path = in_export_src_dir.path_join("AndroidManifest.xml");
	print_verbose("Storing manifest into " + manifest_path + ": " + "\n" + manifest);
	store_string_at_path(manifest_path, manifest);
}

void EditorExportPlatformAndroid::_fix_themes_xml(const Ref<EditorExportPreset> &in_preset, const String &in_export_src_dir) {
	const String template_path = ExportTemplateManager::get_android_build_directory(in_preset).path_join("dataLib/src/main/res/values/themes.xml");
	if (!FileAccess::exists(template_path)) {
		print_error("res/values/themes.xml does not exist.");
		return;
	}

	const bool transparent = _is_transparency_allowed(in_preset);
	AndroidThemeAttributes attributes;
	attributes.main_theme = default_main_theme(in_preset, transparent);

	const Color splash_background = in_preset->get(ANDROID_OPTION_SPLASH_BACKGROUND);
	Dictionary &splash = attributes.splash_theme;
	splash["android:windowSplashScreenBackground"] = splash_background == Color() ? String("@mipmap/icon_background") : "#" + splash_background.to_html(false);
	splash["windowSplashScreenAnimatedIcon"] = "@drawable/splash_icon";
	const String vector_icon = in_preset->get(ANDROID_OPTION_SPLASH_ICON);
	if (vector_icon.get_extension() == "xml") {
		store_file_at_path(in_export_src_dir.path_join("res/drawable/splash_icon_vector.xml"), FileAccess::get_file_as_bytes(vector_icon));
		splash["windowSplashScreenAnimatedIcon"] = "@drawable/splash_icon_vector";
	}
	if (!String(in_preset->get(ANDROID_OPTION_SPLASH_BRANDING)).is_empty()) {
		splash["android:windowSplashScreenBrandingImage"] = "@drawable/splash_branding_image";
	}
	splash["postSplashScreenTheme"] = "@style/OrblitAppMainTheme";
	splash["android:windowIsTranslucent"] = bool_to_string(transparent);
	android_add_custom_theme_attributes(in_preset->get("gradle_build/custom_theme_attributes"), attributes);

	const Ref<FileAccess> source = FileAccess::open(template_path, FileAccess::READ);
	const PackedStringArray lines = android_inject_theme_items(source->get_as_text().split("\n"), attributes);
	const String xml = String("\n").join(lines);
	store_string_at_path(in_export_src_dir.path_join("res/values/themes.xml"), xml);
	print_verbose("Successfully modified " + template_path + ": " + "\n" + xml);
}

void EditorExportPlatformAndroid::_fix_manifest(const Ref<EditorExportPreset> &in_preset, Vector<uint8_t> &in_manifest, bool in_give_internet) {
	Vector<FeatureInfo> features;
	AndroidManifestPatch patch;
	_get_manifest_info(in_preset, in_give_internet, patch.permissions, features, patch.metadata);
	for (const FeatureInfo &feature : features) {
		patch.features.push_back({ feature.name, feature.required, feature.version });
	}

	const int category = in_preset->get("package/app_category");
	const int orientation = int(get_project_setting(in_preset, "display/window/handheld/orientation"));
	patch.package_name = get_package_name(in_preset, in_preset->get("package/unique_name"));
	patch.version_name = in_preset->get_version("version/name");
	patch.version_code = in_preset->get("version/code");
	patch.screen_orientation = _get_android_orientation_value(DisplaySystemEnums::ScreenOrientation(orientation));
	patch.app_category_value = _get_app_category_value(category);
	patch.is_game = category == APP_CATEGORY_GAME;
	patch.allow_backup = in_preset->get("user_data_backup/allow");
	patch.retain_data_on_uninstall = in_preset->get("package/retain_data_on_uninstall");
	patch.exclude_from_recents = in_preset->get("package/exclude_from_recents");
	patch.resizeable = bool(get_project_setting(in_preset, "display/window/size/resizable"));
	patch.legacy_external_storage = _has_read_write_storage_permission(patch.permissions);
	patch.support_small = in_preset->get("screen/support_small");
	patch.support_normal = in_preset->get("screen/support_normal");
	patch.support_large = in_preset->get("screen/support_large");
	patch.support_xlarge = in_preset->get("screen/support_xlarge");

	report_manifest_problem(android_patch_manifest(in_manifest, patch));
}

void EditorExportPlatformAndroid::_fix_resources(const Ref<EditorExportPreset> &in_preset, Vector<uint8_t> &out_manifest_arg) {
	Vector<String> strings;
	if (android_arsc_read_strings(out_manifest_arg, strings) != AndroidArscStatus::OK) {
		PRINT_ERROR("The string table of resources.arsc is truncated.");
		return;
	}

	const String project_name = get_project_name(in_preset, in_preset->get("package/name"));
	const Dictionary localized_names = get_project_setting(in_preset, "application/config/name_localized");
	const StringName domain_name = "orblit.project_name_localization";
	TranslationSystem *translations = TranslationSystem::get_singleton();
	const Ref<TranslationDomain> domain = translations->get_or_add_domain(domain_name);
	translations->load_project_translations(domain);

	for (String &text : strings) {
		if (text == PROJECT_NAME_MARKER) {
			text = project_name;
		} else if (text.begins_with(PROJECT_NAME_MARKER)) {
			text = localized_project_name(text, project_name, localized_names, domain);
		}
	}
	translations->remove_domain(domain_name);

	if (android_arsc_replace_strings(out_manifest_arg, strings) != AndroidArscStatus::OK) {
		PRINT_ERROR("The string table of resources.arsc cannot be rewritten.");
	}
}
