/**************************************************************************/
/*  export_plugin_options.cpp                                             */

#include "android_launcher_icons.h"
#include "android_permissions.h"
#include "export_plugin.h"

#include "core/config/project_settings.h"
#include "core/os/os.h"
#include "editor/export/android_sdk_manager.h"
#include "editor/settings/editor_settings.h"

namespace {

using Option = EditorExportPlatform::ExportOption;

constexpr PropertyUsageFlags SECRET_USAGE = PropertyUsageFlags(PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_SECRET);
const char *const IMAGE_FILTER = "*.png,*.webp,*.svg";

// Options that are valid only for a Gradle build, with the message for a build that is not.
struct GradleOnlyRule {
	const char *option;
	const char *message;
	// True when the option warns while it is set, false when it warns while it is cleared.
	bool warns_when_set;
};

const GradleOnlyRule GRADLE_ONLY_RULES[] = {
	{ "gesture/swipe_to_dismiss", TTRC("\"Use Gradle Build\" is required to enable \"Swipe to dismiss\"."), true },
	{ "gradle_build/compress_native_libraries", TTRC("\"Compress Native Libraries\" is only valid when \"Use Gradle Build\" is enabled."), true },
	{ "gradle_build/minification", TTRC("\"Minification\" is only valid when \"Use Gradle Build\" is enabled."), true },
	{ "gradle_build/custom_theme_attributes", TTRC("\"Use Gradle Build\" is required to add custom theme attributes."), true },
	{ "package/show_in_android_tv", TTRC("\"Use Gradle Build\" must be enabled to enable \"Show In Android Tv\"."), true },
	{ "package/show_as_launcher_app", TTRC("\"Use Gradle Build\" must be enabled to enable \"Show As Launcher App\"."), true },
	{ "package/show_in_app_library", TTRC("\"Use Gradle Build\" must be enabled to disable \"Show In App Library\"."), false },
};

// Options that only show when the advanced mode is on.
const char *const ADVANCED_OPTIONS[] = {
	"graphics/opengl_debug",
	"gradle_build/custom_theme_attributes",
	"command_line/extra_args",
	"permissions/custom_permissions",
	"keystore/debug",
	"keystore/debug_user",
	"keystore/debug_password",
	"package/retain_data_on_uninstall",
	"package/exclude_from_recents",
	"package/show_in_app_library",
	"package/show_as_launcher_app",
	"gesture/swipe_to_dismiss",
	ANDROID_OPTION_DISABLE_ENGINE_SPLASH,
	ANDROID_OPTION_SPLASH_ICON,
	ANDROID_OPTION_SPLASH_BACKGROUND,
	ANDROID_OPTION_SPLASH_BRANDING,
};

bool is_advanced_option(const String &in_option) {
	for (const char *name : ADVANCED_OPTIONS) {
		if (in_option == name) {
			return true;
		}
	}
	return false;
}

String min_sdk_warning(const EditorExportPreset &in_preset) {
	const String min_sdk = in_preset.get("gradle_build/min_sdk");
	if (min_sdk.is_empty()) {
		return String();
	}
	if (!bool(in_preset.get("gradle_build/use_gradle_build"))) {
		return TTR("\"Min SDK\" can only be overridden when \"Use Gradle Build\" is enabled.");
	}
	if (!min_sdk.is_valid_int()) {
		return vformat(TTR("\"Min SDK\" should be a valid integer, but got \"%s\" which is invalid."), min_sdk);
	}
	if (min_sdk.to_int() < AndroidSDKManager::DEFAULT_MIN_SDK_VERSION) {
		return vformat(TTR("\"Min SDK\" cannot be lower than %d, which is the version needed by the Orblit library."), AndroidSDKManager::DEFAULT_MIN_SDK_VERSION);
	}
	return String();
}

String target_sdk_warning(const EditorExportPreset &in_preset, int in_default_min_sdk) {
	const String target_sdk = in_preset.get("gradle_build/target_sdk");
	if (target_sdk.is_empty()) {
		return String();
	}
	if (!bool(in_preset.get("gradle_build/use_gradle_build"))) {
		return TTR("\"Target SDK\" can only be overridden when \"Use Gradle Build\" is enabled.");
	}
	if (!target_sdk.is_valid_int()) {
		return vformat(TTR("\"Target SDK\" should be a valid integer, but got \"%s\" which is invalid."), target_sdk);
	}
	const String min_sdk = in_preset.get("gradle_build/min_sdk");
	const int min_value = min_sdk.is_valid_int() ? min_sdk.to_int() : in_default_min_sdk;
	if (target_sdk.to_int() < min_value) {
		return TTR("\"Target SDK\" version must be greater or equal to \"Min SDK\" version.");
	}
	return String();
}

String export_format_warning(const EditorExportPreset &in_preset) {
	if (bool(in_preset.get("gradle_build/use_gradle_build"))) {
		return String();
	}
	switch (int(in_preset.get("gradle_build/export_format"))) {
		case EXPORT_FORMAT_AAB:
			return TTR("\"Export AAB\" is only valid when \"Use Gradle Build\" is enabled.");
		case EXPORT_FORMAT_AAR:
			return TTR("\"Export AAR\" is only valid when \"Use Gradle Build\" is enabled.");
		default:
			return String();
	}
}

String shader_baker_warning() {
	const String current = OS::get_singleton()->get_current_rendering_method();
	if (current == "gl_compatibility") {
		return TTR("\"Shader Baker\" is not supported when using the Compatibility renderer.");
	}
	const String target = GET_PROJECT_SETTING("rendering/renderer/rendering_method.mobile");
	if (current != target) {
		return vformat(TTR("The editor is currently using a different renderer than what the target platform will use. \"Shader Baker\" won't be able to include core shaders. Switch to the \"%s\" renderer temporarily to fix this."), target);
	}
	return String();
}

void add_option(List<Option> *out_options, const PropertyInfo &in_info, const Variant &in_default, bool in_updates_visibility = false, bool in_required = false) {
	out_options->push_back(Option(in_info, in_default, in_updates_visibility, in_required));
}

void add_text(List<Option> *out_options, const String &in_name, PropertyHint in_hint = PROPERTY_HINT_NONE, const String &in_hint_text = "") {
	add_option(out_options, PropertyInfo(Variant::STRING, in_name, in_hint, in_hint_text), "");
}

void add_flag(List<Option> *out_options, const String &in_name, bool in_default) {
	add_option(out_options, PropertyInfo(Variant::BOOL, in_name), in_default);
}

void add_gradle_options(List<Option> *out_options, const String &in_min_sdk_hint) {
	add_text(out_options, "custom_template/debug", PROPERTY_HINT_GLOBAL_FILE, "*.apk");
	add_text(out_options, "custom_template/release", PROPERTY_HINT_GLOBAL_FILE, "*.apk");
	add_option(out_options, PropertyInfo(Variant::BOOL, "gradle_build/use_gradle_build"), false, true);
	add_option(out_options, PropertyInfo(Variant::STRING, "gradle_build/gradle_build_directory", PROPERTY_HINT_PLACEHOLDER_TEXT, "res://android"), "");
	add_text(out_options, "gradle_build/android_source_template", PROPERTY_HINT_GLOBAL_FILE, "*.zip");
	add_option(out_options, PropertyInfo(Variant::BOOL, "gradle_build/compress_native_libraries"), false, false, true);
	add_option(out_options, PropertyInfo(Variant::BOOL, "gradle_build/minification"), false, false, true);
	add_option(out_options, PropertyInfo(Variant::INT, "gradle_build/export_format", PROPERTY_HINT_ENUM, "Export APK,Export AAB,Export AAR"), EXPORT_FORMAT_APK, false, true);
	// These are strings so that an empty value means no override. The text field shows the default as a placeholder (see GH-62465), so the value has to be checked as an integer.
	add_option(out_options, PropertyInfo(Variant::STRING, "gradle_build/min_sdk", PROPERTY_HINT_PLACEHOLDER_TEXT, in_min_sdk_hint), "", false, true);
	add_option(out_options, PropertyInfo(Variant::STRING, "gradle_build/target_sdk", PROPERTY_HINT_PLACEHOLDER_TEXT, vformat("%d (default)", AndroidSDKManager::DEFAULT_TARGET_SDK_VERSION)), "", false, true);
	add_option(out_options, PropertyInfo(Variant::DICTIONARY, "gradle_build/custom_theme_attributes", PROPERTY_HINT_DICTIONARY_TYPE, "String;String"), Dictionary());
}

void add_keystore_options(List<Option> *out_options) {
	for (const char *kind : { "debug", "release" }) {
		const String prefix = String("keystore/") + kind;
		add_option(out_options, PropertyInfo(Variant::STRING, prefix, PROPERTY_HINT_GLOBAL_FILE, "*.keystore,*.jks", SECRET_USAGE), "");
		add_option(out_options, PropertyInfo(Variant::STRING, prefix + "_user", PROPERTY_HINT_NONE, "", SECRET_USAGE), "");
		add_option(out_options, PropertyInfo(Variant::STRING, prefix + "_password", PROPERTY_HINT_PASSWORD, "", SECRET_USAGE), "");
	}
}

void add_package_options(List<Option> *out_options) {
	add_option(out_options, PropertyInfo(Variant::INT, "version/code", PROPERTY_HINT_RANGE, "1,4096,1,or_greater"), 1);
	add_text(out_options, "version/name", PROPERTY_HINT_PLACEHOLDER_TEXT, "Leave empty to use project version");
	add_option(out_options, PropertyInfo(Variant::STRING, "package/unique_name", PROPERTY_HINT_PLACEHOLDER_TEXT, "ext.domain.name"), "com.example.$genname", false, true);
	add_text(out_options, "package/name", PROPERTY_HINT_PLACEHOLDER_TEXT, "Game Name [default if blank]");
	add_flag(out_options, "package/signed", true);
	add_option(out_options, PropertyInfo(Variant::INT, "package/app_category", PROPERTY_HINT_ENUM, "Accessibility,Audio,Game,Image,Maps,News,Productivity,Social,Video,Undefined"), APP_CATEGORY_GAME);
	add_flag(out_options, "package/retain_data_on_uninstall", false);
	add_flag(out_options, "package/exclude_from_recents", false);
	add_flag(out_options, "package/show_in_android_tv", false);
	add_flag(out_options, "package/show_in_app_library", true);
	add_flag(out_options, "package/show_as_launcher_app", false);
}

void add_image_options(List<Option> *out_options) {
	for (const char *name : { ANDROID_OPTION_LAUNCHER_ICON, ANDROID_OPTION_ICON_FOREGROUND, ANDROID_OPTION_ICON_BACKGROUND, ANDROID_OPTION_ICON_MONOCHROME }) {
		add_text(out_options, name, PROPERTY_HINT_FILE, IMAGE_FILTER);
	}
}

void add_screen_options(List<Option> *out_options) {
	add_flag(out_options, "gesture/swipe_to_dismiss", false);
	add_flag(out_options, "screen/immersive_mode", true);
	add_flag(out_options, "screen/edge_to_edge", false);
	for (const char *size : { "small", "normal", "large", "xlarge" }) {
		add_flag(out_options, String("screen/support_") + size, true);
	}
	add_option(out_options, PropertyInfo(Variant::COLOR, "screen/background_color", PROPERTY_HINT_COLOR_NO_ALPHA), Color());

	add_flag(out_options, ANDROID_OPTION_DISABLE_ENGINE_SPLASH, false);
	add_text(out_options, ANDROID_OPTION_SPLASH_ICON, PROPERTY_HINT_FILE, "*.png,*.webp,*.svg,*.xml");
	add_text(out_options, ANDROID_OPTION_SPLASH_BRANDING, PROPERTY_HINT_FILE, IMAGE_FILTER);
	add_option(out_options, PropertyInfo(Variant::COLOR, ANDROID_OPTION_SPLASH_BACKGROUND, PROPERTY_HINT_COLOR_NO_ALPHA), Color());
}

} // namespace

void EditorExportPlatformAndroid::get_export_options(List<ExportOption> *out_options) const {
	const bool vulkan = _uses_vulkan(nullptr);
	const int default_min_sdk = vulkan ? AndroidSDKManager::VULKAN_MIN_SDK_VERSION : AndroidSDKManager::DEFAULT_MIN_SDK_VERSION;
	add_gradle_options(out_options, vformat(vulkan ? "%d (Vulkan default)" : "%d (default)", default_min_sdk));

	// An app bundle can hold several architectures, so each one is a check box in the export dialog.
	// Every Android device with Vulkan is 64 bit, so only arm64 starts out enabled.
	for (const ABI &abi : get_abis()) {
		add_option(out_options, PropertyInfo(Variant::BOOL, vformat("%s/%s", PNAME("architectures"), abi.abi)), abi.abi == "arm64-v8a");
	}

	add_keystore_options(out_options);
	add_package_options(out_options);
	add_image_options(out_options);
	add_flag(out_options, "graphics/opengl_debug", false);
	add_flag(out_options, "shader_baker/enabled", false);
#ifndef XR_DISABLED
	add_option(out_options, PropertyInfo(Variant::INT, "xr_features/xr_mode", PROPERTY_HINT_ENUM, "Regular,OpenXR"), XR_MODE_REGULAR, false, true);
#endif // XR_DISABLED
	add_screen_options(out_options);
	add_flag(out_options, "user_data_backup/allow", false);
	add_text(out_options, "command_line/extra_args", PROPERTY_HINT_NONE, "monospace");
	add_option(out_options, PropertyInfo(Variant::PACKED_STRING_ARRAY, "permissions/custom_permissions"), PackedStringArray());

	for (const String &name : android_known_permissions()) {
		add_option(out_options, PropertyInfo(Variant::BOOL, vformat("%s/%s", PNAME("permissions"), name.to_lower())), false);
	}
}

bool EditorExportPlatformAndroid::get_export_option_visibility(const EditorExportPreset *in_preset, const String &in_option) const {
	if (!in_preset) {
		return true;
	}
	const bool advanced = in_preset->are_advanced_options_enabled();
	const bool use_gradle = in_preset->get("gradle_build/use_gradle_build");
	if (is_advanced_option(in_option)) {
		return advanced;
	}
	if (in_option == "gradle_build/gradle_build_directory" || in_option == "gradle_build/android_source_template") {
		return advanced && use_gradle;
	}
	if (in_option == "custom_template/debug" || in_option == "custom_template/release") {
		// The APK templates are ignored when the Gradle build is on.
		return advanced && !use_gradle;
	}
	return true;
}

String EditorExportPlatformAndroid::get_export_option_warning(const EditorExportPreset *in_preset, const StringName &in_name_arg) const {
	if (!in_preset) {
		return String();
	}
	const Ref<EditorExportPreset> preset = Ref<EditorExportPreset>(in_preset);
	if (in_name_arg == "package/unique_name") {
		String problem;
		if (!is_package_name_valid(preset, in_preset->get("package/unique_name"), &problem)) {
			return TTR("Invalid package name:") + " " + problem;
		}
	} else if (in_name_arg == "gradle_build/use_gradle_build") {
		const bool plugins_need_gradle = !_get_deprecated_plugins_names(preset).is_empty();
		return plugins_need_gradle && !bool(in_preset->get("gradle_build/use_gradle_build")) ? TTR("\"Use Gradle Build\" must be enabled to use the plugins.") : String();
	} else if (in_name_arg == "gradle_build/export_format") {
		return export_format_warning(*in_preset);
	} else if (in_name_arg == "gradle_build/min_sdk") {
		return min_sdk_warning(*in_preset);
	} else if (in_name_arg == "gradle_build/target_sdk") {
		return target_sdk_warning(*in_preset, _uses_vulkan(preset) ? AndroidSDKManager::VULKAN_MIN_SDK_VERSION : AndroidSDKManager::DEFAULT_MIN_SDK_VERSION);
	} else if (in_name_arg == "shader_baker/enabled" && bool(in_preset->get("shader_baker/enabled"))) {
		return shader_baker_warning();
	}

	if (bool(in_preset->get("gradle_build/use_gradle_build"))) {
		return String();
	}
	for (const GradleOnlyRule &rule : GRADLE_ONLY_RULES) {
		if (in_name_arg == rule.option && bool(in_preset->get(rule.option)) == rule.warns_when_set) {
			return TTR(rule.message);
		}
	}
	return String();
}
