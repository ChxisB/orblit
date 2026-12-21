/**************************************************************************/
/*  export_plugin.cpp                                                     */

#include "export_plugin.h"

#include "android_gradle_args.h"
#include "export_plugin_job.h"
#include "logo_svg.gen.h"
#include "run_icon_svg.gen.h"

#include "core/io/dir_access.h"
#include "editor/editor_node.h"
#include "editor/export/android_sdk_manager.h"
#include "editor/export/editor_export.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "scene/resources/image_texture.h"

#include "modules/image_formats/svg/image_loader_svg.h"

#ifdef ANDROID_ENABLED
#include "../os_android.h"
#include "android_editor_gradle_runner.h"
#else
#include "core/object/callable_mp.h"
#endif

namespace {

Ref<ImageTexture> render_svg_icon(const char *in_svg) {
	Ref<Image> image = heap_new(Image);
	const bool upsample = !Math::is_equal_approx(Math::round(EDSCALE), EDSCALE);
	ImageLoaderSVG::create_image_from_string(image, in_svg, EDSCALE, upsample, HashMap<Color, Color>());
	return ImageTexture::create_from_image(image);
}

} // namespace

void EditorExportPlatformAndroid::_notification(int in_what) {
#ifndef ANDROID_ENABLED
	if (in_what == NOTIFICATION_POSTINITIALIZE && EditorExport::get_singleton()) {
		EditorExport::get_singleton()->connect_presets_runnable_updated(member_callable(this, &EditorExportPlatformAndroid::_update_preset_status));
	}
	if (in_what == EditorSettings::NOTIFICATION_EDITOR_SETTINGS_CHANGED && EditorSettings::get_singleton()->check_changed_settings_in_group("export/android")) {
		AndroidSDKManager::create_editor_debug_keystore_if_needed();
	}
#endif
}

Ref<Texture2D> EditorExportPlatformAndroid::get_logo() const {
	return logo;
}

String EditorExportPlatformAndroid::get_os_name() const {
	return get_name();
}

Ref<Texture2D> EditorExportPlatformAndroid::get_run_icon() const {
	return run_icon;
}

String EditorExportPlatformAndroid::get_name() const {
	return "Android";
}

bool EditorExportPlatformAndroid::should_update_export_options() {
	return false;
}

List<String> EditorExportPlatformAndroid::get_binary_extensions(const Ref<EditorExportPreset> &in_preset) const {
	List<String> extensions;
	extensions.push_back(android_export_extension(int(in_preset->get("gradle_build/export_format"))));
	return extensions;
}

void EditorExportPlatformAndroid::get_preset_features(const Ref<EditorExportPreset> &in_preset, List<String> *out_features) const {
	// A dedicated server renders nothing, so it has no shaders to bake.
	const bool bakes_shaders = !in_preset->is_dedicated_server() && bool(in_preset->get("shader_baker/enabled"));
	for (const char *texture_format : { "etc2", "astc" }) {
		out_features->push_back(texture_format);
	}
	if (bakes_shaders) {
		out_features->push_back("shader_baker");
	}
	for (const ABI &abi : get_enabled_abis(in_preset)) {
		out_features->push_back(abi.arch);
	}
}

void EditorExportPlatformAndroid::get_platform_features(List<String> *out_features) const {
	for (const char *feature : { "mobile", "android" }) {
		out_features->push_back(feature);
	}
}

void EditorExportPlatformAndroid::resolve_platform_feature_priorities(const Ref<EditorExportPreset> &in_preset, HashSet<String> &in_features) {
}

Error EditorExportPlatformAndroid::export_project(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path, BitField<EditorExportPlatform::DebugFlags> in_flags_arg, bool in_notify) {
	const int format = int(in_preset->get("gradle_build/export_format"));
	return export_project_helper(in_preset, in_debug, in_path, format, bool(in_preset->get("package/signed")), in_flags_arg);
}

void EditorExportPlatformAndroid::_log_export_settings(const ExportJob &in_job) {
	const Ref<EditorExportPreset> &preset = in_job.preset;
	const String settings[] = {
		"debug build: " + bool_to_string(in_job.debug),
		"export path: " + in_job.path,
		"export format: " + itos(in_job.format),
		"sign build: " + bool_to_string(in_job.sign),
		"gradle build enabled: " + bool_to_string(preset->get("gradle_build/use_gradle_build")),
		"enabled abis: " + join_abis(in_job.abis, ",", false),
		"export filter: " + itos(preset->get_export_filter()),
		"include filter: " + preset->get_include_filter(),
		"exclude filter: " + preset->get_exclude_filter(),
	};
	print_verbose("Exporting for Android...");
	for (const String &setting : settings) {
		print_verbose("- " + setting);
	}
}

Error EditorExportPlatformAndroid::_check_export_target(const ExportJob &in_job) {
	const struct {
		int format;
		const char *suffix;
		const char *message;
	} required_suffixes[] = {
		{ EXPORT_FORMAT_AAB, ".aab", TTRC("Invalid filename! Android App Bundle requires the *.aab extension.") },
		{ EXPORT_FORMAT_APK, ".apk", TTRC("Invalid filename! Android APK requires the *.apk extension.") },
		{ EXPORT_FORMAT_AAR, ".aar", TTRC("Invalid filename! Android Archive requires the *.aar extension.") },
	};
	for (const auto &rule : required_suffixes) {
		if (in_job.format == rule.format && !in_job.path.ends_with(rule.suffix)) {
			add_message(EXPORT_MESSAGE_ERROR, TTR("Export"), TTR(rule.message));
			return ERR_UNCONFIGURED;
		}
	}
	String problem;
	if (in_job.format > EXPORT_FORMAT_AAR || in_job.format < EXPORT_FORMAT_APK) {
		problem = TTR("Unsupported export format!");
	} else if (!has_valid_username_and_password(in_job.preset, problem)) {
		problem = TTR(problem);
	}
	if (problem.is_empty()) {
		return OK;
	}
	add_message(EXPORT_MESSAGE_ERROR, TTR("Export"), problem);
	return ERR_UNCONFIGURED;
}

Error EditorExportPlatformAndroid::export_project_helper(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path, int export_format, bool should_sign, BitField<EditorExportPlatform::DebugFlags> in_flags_arg) {
	ExportJob job;
	job.preset = in_preset;
	job.path = in_path;
	job.format = export_format;
	job.flags = in_flags_arg;
	job.sign = should_sign;
	job.debug = in_debug;
	if (export_format == EXPORT_FORMAT_AAR) {
		// An archive is neither signed nor built as a debug variant.
		if (job.sign) {
			PRINT_WARNING("Signing AAR is not supported.");
			job.sign = false;
		}
		if (job.debug) {
			PRINT_WARNING("Exporting a debug AAR is not supported.");
			job.debug = false;
		}
	}

	ExportNotifier notifier(*this, in_preset, job.debug, in_path, in_flags_arg);

	const String base_dir = in_path.get_base_dir();
	if (!DirAccess::exists(base_dir)) {
		const String message = vformat(TTR("Target folder does not exist or is inaccessible: \"%s\""), base_dir);
		add_message(EXPORT_MESSAGE_ERROR, TTR("Export"), message);
		return ERR_FILE_BAD_PATH;
	}

	EditorProgress progress("export", TTR("Exporting for Android"), 105, true);
	job.progress = &progress;
	job.abis = get_enabled_abis(in_preset);
	_log_export_settings(job);
	job.images = load_icon_refs(in_preset);
	get_command_line_flags(in_preset, in_path, in_flags_arg, job.command_line);
	RETURN_IF_ERROR(_check_export_target(job));

	if (bool(in_preset->get("gradle_build/use_gradle_build"))) {
		return _export_gradle_project(job);
	}
	return _export_template_apk(job);
}

void EditorExportPlatformAndroid::initialize() {
	if (!EditorNode::get_singleton()) {
		return;
	}
	logo = render_svg_icon(_android_logo_svg);
	run_icon = render_svg_icon(_android_run_icon_svg);
#ifdef ANDROID_ENABLED
	android_editor_gradle_runner = heap_new(AndroidEditorGradleRunner);
#else
	use_scrcpy = EditorSettings::get_singleton()->get_project_metadata("android", "use_scrcpy", false);
	AndroidSDKManager::create_editor_debug_keystore_if_needed();
	devices_changed.set();
	_update_preset_status();
#endif
}

EditorExportPlatformAndroid::~EditorExportPlatformAndroid() {
#ifdef ANDROID_ENABLED
	heap_delete(android_editor_gradle_runner);
#else
	_stop_check_for_changes_poll_thread();
#endif
}
