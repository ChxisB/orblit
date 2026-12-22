/**************************************************************************/
/*  export_plugin.cpp                                                     */

// The platform as the export dialog sees it, and the export from start to end.
// The steps are in the macos_*.cpp files beside this one.

#include "export_plugin.h"

#include "logo_svg.gen.h"
#include "macos_localized_strings.h"
#include "macos_zip_entry.h"
#include "run_icon_svg.gen.h"

#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/themes/editor_scale.h"

#include "modules/image_formats/svg/image_loader_svg.h"

namespace {

// Draws an icon at the editor's scale. A fractional scale needs upsampling.
Ref<ImageTexture> _macos_editor_icon(const char *in_svg) {
	Ref<Image> image = heap_new(Image);
	const bool upsample = !Math::is_equal_approx(Math::round(EDSCALE), EDSCALE);
	ImageLoaderSVG::create_image_from_string(image, in_svg, EDSCALE, upsample, HashMap<Color, Color>());
	return ImageTexture::create_from_image(image);
}

} // namespace

void EditorExportPlatformMacOS::initialize() {
	EditorNode *editor = EditorNode::get_singleton();
	if (!editor) {
		return;
	}
	logo = _macos_editor_icon(_macos_logo_svg);
	run_icon = _macos_editor_icon(_macos_run_icon_svg);

	const Ref<Theme> theme = editor->get_editor_theme();
	if (theme.is_valid()) {
		stop_icon = theme->get_icon(CACHED_NAME("Stop"), EditorStringName(EditorIcons));
	} else {
		stop_icon.instantiate();
	}
}

// The texture formats follow the processor. A universal build also answers to
// the name of each processor it runs on.
void EditorExportPlatformMacOS::get_preset_features(const Ref<EditorExportPreset> &in_preset, List<String> *out_features) const {
	const String architecture = in_preset->get("binary_format/architecture");
	out_features->push_back(architecture);

	if (architecture == "universal" || architecture == "x86_64") {
		out_features->push_back("s3tc");
		out_features->push_back("bptc");
	} else if (architecture == "arm64") {
		out_features->push_back("etc2");
		out_features->push_back("astc");
	} else {
		PRINT_ERROR("Invalid architecture");
	}

	// A dedicated server renders nothing, so it has no shaders to bake.
	if (!in_preset->is_dedicated_server() && in_preset->get("shader_baker/enabled")) {
		out_features->push_back("shader_baker");
	}

	if (architecture == "universal") {
		out_features->push_back("x86_64");
		out_features->push_back("arm64");
	}
}

// The App Store takes an installer. Other distribution takes a disk image, a zip
// or the bare app. Only macOS can make images and installers.
List<String> EditorExportPlatformMacOS::get_binary_extensions(const Ref<EditorExportPreset> &in_preset) const {
	List<String> extensions;
	if (in_preset.is_null()) {
		return extensions;
	}

	const int distribution = in_preset->get("export/distribution_type");
	if (distribution == 0 || distribution == 1) {
#ifdef MACOS_ENABLED
		extensions.push_back("dmg");
#endif
		extensions.push_back("zip");
		extensions.push_back("app");
	} else if (distribution == 2) {
#ifdef MACOS_ENABLED
		extensions.push_back("pkg");
#endif
	}
	return extensions;
}

// Makes the app folder from the template. The project is not in it yet.
Error EditorExportPlatformMacOS::_build_bundle(MacOSExportJob &r_job, EditorProgress &r_progress) {
	Error err = _find_template(r_job);
	if (err != OK) {
		return err;
	}
	if (r_progress.step(TTR("Creating app bundle"), 0)) {
		return ERR_SKIP;
	}
	MacOSZipReader zip(r_job.template_path);
	if (!zip.is_open()) {
		add_message(EXPORT_MESSAGE_ERROR, TTR("Prepare Templates"), vformat(TTR("Could not find template app to export: \"%s\"."), r_job.template_path));
		return ERR_FILE_NOT_FOUND;
	}

	err = _plan_export(r_job);
	if (err != OK) {
		return err;
	}
	// The template is unpacked even after a failure, to report what else is
	// wrong with it.
	err = _prepare_bundle(r_job);
	macos_write_localized_strings(r_job.preset, r_job.dir, r_job.app_path);
	_unpack_template(r_job, zip, err);
	_add_console_wrapper(r_job, err);
	return err;
}

Error EditorExportPlatformMacOS::export_project(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path, BitField<EditorExportPlatform::DebugFlags> in_flags_arg, bool in_notify) {
	ExportNotifier notifier(*this, in_preset, in_debug, in_path, in_flags_arg, in_notify);

	const String target_dir = in_path.get_base_dir();
	if (!DirAccess::exists(target_dir)) {
		add_message(EXPORT_MESSAGE_ERROR, TTR("Export"), vformat(TTR("Target folder does not exist or is inaccessible: \"%s\""), target_dir));
		return ERR_FILE_BAD_PATH;
	}

	EditorProgress progress("export", TTR("Exporting for macOS"), 3, true);
	MacOSExportJob job;
	job.preset = in_preset;
	job.debug = in_debug;
	job.path = in_path;
	job.architecture = in_preset->get("binary_format/architecture");

	const Error err = _build_bundle(job, progress);
	return err == OK ? _finish_export(job, progress) : err;
}
