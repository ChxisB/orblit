/**************************************************************************/
/*  editor_export_platform.cpp                                            */

// Presets, feature tags, templates and the entry points that start an export.
// The other editor_export_platform_*.cpp files do the work behind them.

#include "editor_export_platform.h"

#include "core/config/project_settings.h"
#include "core/io/file_access.h"
#include "core/io/image.h"
#include "core/io/image_loader.h"
#include "core/io/resource_loader.h"
#include "core/io/resource_uid.h"
#include "core/string/translation.h"
#include "core/version.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/export/editor_export.h"
#include "editor/export/editor_export_plugin.h"
#include "editor/export/export_rules.h"
#include "editor/file_system/editor_paths.h"
#include "scene/resources/texture.h"

namespace {

// Loads through the importer, so the import settings apply. Null when the file
// is not an imported texture.
Ref<Image> imported_image(const String &in_path, Error *out_error_arg) {
	if (in_path.is_empty() || !ResourceLoader::exists(in_path) || ResourceLoader::get_resource_type(in_path).is_empty()) {
		return Ref<Image>();
	}
	const Ref<Texture2D> texture = ResourceLoader::load(in_path, "", ResourceFormatLoader::CACHE_MODE_IGNORE, out_error_arg);
	if (texture.is_null()) {
		return Ref<Image>();
	}
	Ref<Image> image = texture->get_image();
	if (image.is_valid() && image->is_compressed()) {
		image->decompress();
	}
	return image;
}

} // namespace

Ref<Image> EditorExportPlatform::_load_icon_or_splash_image(const String &in_path, Error *out_error_arg) const {
	Ref<Image> image = imported_image(in_path, out_error_arg);
	if (image.is_valid()) {
		return image;
	}
	// Anything else is read as an image file.
	image.instantiate();
	const Error err = ImageLoader::load_image(in_path, image);
	if (out_error_arg) {
		*out_error_arg = err;
	}
	return image;
}

Ref<EditorExportPreset> EditorExportPlatform::create_preset() {
	// The platform's options first, then those of the export plugins.
	const Ref<EditorExportPlatform> self(this);
	List<ExportOption> options;
	get_export_options(&options);
	for (const Ref<EditorExportPlugin> &plugin : EditorExport::get_singleton()->get_export_plugins()) {
		plugin->_get_export_options(self, &options);
	}

	Ref<EditorExportPreset> preset;
	preset.instantiate();
	preset->platform = self;
	for (const ExportOption &entry : options) {
		const StringName name = entry.option.name;
		preset->properties[name] = entry.option;
		preset->values[name] = entry.default_value;
		preset->update_visibility[name] = entry.update_visibility;
	}
	return preset;
}

Array EditorExportPlatform::get_current_presets() const {
	Array presets;
	EditorExport *exports = EditorExport::get_singleton();
	for (int i = 0; i < exports->get_export_preset_count(); i++) {
		const Ref<EditorExportPreset> preset = exports->get_export_preset(i);
		if (preset->get_platform() == this) {
			presets.push_back(preset);
		}
	}
	return presets;
}

HashSet<String> EditorExportPlatform::get_features(const Ref<EditorExportPreset> &in_preset, bool in_debug) const {
	const Ref<EditorExportPlatform> platform = in_preset->get_platform();
	List<String> named;
	platform->get_platform_features(&named);
	platform->get_preset_features(in_preset, &named);

	// Plugins see these in insertion order.
	HashSet<String> features;
	for (const String &feature : named) {
		features.insert(feature);
	}
	features.insert("template");
	features.insert(in_debug ? "debug" : "release");
	features.insert(in_debug ? "template_debug" : "template_release");
#ifdef REAL_T_IS_DOUBLE
	features.insert("double");
#else
	features.insert("single");
#endif // REAL_T_IS_DOUBLE
	for (const String &feature : ExportRules::split_list(in_preset->get_custom_features())) {
		features.insert(feature);
	}
	return features;
}

EditorExportPlatform::ExportNotifier::ExportNotifier(EditorExportPlatform &in_platform, const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path, BitField<EditorExportPlatform::DebugFlags> in_flags_arg, bool in_enabled) :
		enabled(in_enabled) {
	if (!enabled) {
		return;
	}
	const HashSet<String> features = in_platform.get_features(in_preset, in_debug);
	Vector<String> feature_list;
	for (const String &feature : features) {
		feature_list.push_back(feature);
	}

	for (const Ref<EditorExportPlugin> &plugin : EditorExport::get_singleton()->get_export_plugins()) {
		plugin->set_export_preset(in_preset);
		if (ORBLIT_VIRTUAL_IS_OVERRIDDEN_PTR(plugin, _export_begin)) {
			plugin->_export_begin_script(feature_list, in_debug, in_path, in_flags_arg);
		} else {
			plugin->_export_begin(features, in_debug, in_path, in_flags_arg);
		}
	}
}

EditorExportPlatform::ExportNotifier::~ExportNotifier() {
	if (!enabled) {
		return;
	}
	for (const Ref<EditorExportPlugin> &plugin : EditorExport::get_singleton()->get_export_plugins()) {
		if (ORBLIT_VIRTUAL_IS_OVERRIDDEN_PTR(plugin, _export_end)) {
			plugin->_export_end_script();
		} else {
			plugin->_export_end();
		}
		// Nothing a plugin queued may leak into the next export.
		plugin->_export_end_clear();
		plugin->set_export_preset(Ref<EditorExportPreset>());
	}
}

Error EditorExportPlatform::export_pack(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path, BitField<EditorExportPlatform::DebugFlags> in_flags_arg) {
	const ExportNotifier notifier(*this, in_preset, in_debug, in_path, in_flags_arg);
	return save_pack(in_preset, in_debug, in_path);
}

Error EditorExportPlatform::export_zip(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path, BitField<EditorExportPlatform::DebugFlags> in_flags_arg) {
	const ExportNotifier notifier(*this, in_preset, in_debug, in_path, in_flags_arg);
	return save_zip(in_preset, in_debug, in_path);
}

Error EditorExportPlatform::export_pack_patch(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path, const Vector<String> &in_patches, BitField<EditorExportPlatform::DebugFlags> in_flags_arg) {
	const ExportNotifier notifier(*this, in_preset, in_debug, in_path, in_flags_arg);
	// An empty list means the patches the preset names.
	RETURN_IF_ERROR(_load_patches(in_preset, in_patches.is_empty() ? in_preset->get_patches() : in_patches));
	const Error err = save_pack_patch(in_preset, in_debug, in_path);
	_unload_patches();
	return err;
}

Error EditorExportPlatform::export_zip_patch(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path, const Vector<String> &in_patches, BitField<EditorExportPlatform::DebugFlags> in_flags_arg) {
	const ExportNotifier notifier(*this, in_preset, in_debug, in_path, in_flags_arg);
	RETURN_IF_ERROR(_load_patches(in_preset, in_patches.is_empty() ? in_preset->get_patches() : in_patches));
	const Error err = save_zip_patch(in_preset, in_debug, in_path);
	_unload_patches();
	return err;
}

bool EditorExportPlatform::can_export(const Ref<EditorExportPreset> &in_preset, String &out_error_arg, bool &out_missing_templates, bool in_debug) const {
	String problem;
	bool valid = has_valid_export_configuration(in_preset, problem, out_missing_templates, in_debug);
	out_error_arg += problem;

	for (const Ref<EditorExportPlugin> &plugin : EditorExport::get_singleton()->get_export_plugins()) {
		const Ref<EditorExportPlatform> self = Ref<EditorExportPlatform>(this);
		if (plugin->supports_platform(self)) {
			out_error_arg += plugin->_has_valid_export_configuration(self, in_preset);
		}
	}

	// The project is only checked once the preset itself holds up.
	if (valid) {
		String project_problem;
		valid = has_valid_project_configuration(in_preset, project_problem);
		out_error_arg += project_problem;
	}
	return valid;
}

Ref<Texture2D> EditorExportPlatform::get_option_icon(int in_index) const {
	Ref<Theme> theme = EditorNode::get_singleton()->get_editor_theme();
	RETURN_VALUE_IF(theme.is_null(), Ref<Texture2D>());
	return theme->get_icon(CACHED_NAME("Play"), EditorStringName(EditorIcons));
}

String EditorExportPlatform::find_export_template(const String &in_template_file_name, String *out_err) const {
	const String installed = EditorPaths::get_singleton()->get_export_templates_dir().path_join(ORBLIT_VERSION_FULL_CONFIG);
	const String path = installed.path_join(in_template_file_name);
	if (FileAccess::exists(path)) {
		return path;
	}
	if (out_err) {
		*out_err += TTR("No export template found at the expected path:") + "\n" + path + "\n";
	}
	return String();
}

bool EditorExportPlatform::exists_export_template(const String &in_template_file_name, String *out_err) const {
	return !find_export_template(in_template_file_name, out_err).is_empty();
}

Dictionary EditorExportPlatform::_find_export_template(const String &in_template_file_name) const {
	String error;
	const String path = find_export_template(in_template_file_name, &error);

	Dictionary result;
	result["result"] = (error.is_empty() && !path.is_empty()) ? OK : FAILED;
	result["path"] = path;
	result["error_string"] = error;
	return result;
}

String EditorExportPlatform::simplify_path(const String &in_path) {
	if (!in_path.begins_with("uid://")) {
		return in_path.simplify_path();
	}
	const String path = ResourceUID::uid_to_path(in_path);
	print_verbose(vformat(R"(UID-referenced exported file name "%s" was replaced with "%s".)", in_path, path));
	return path.simplify_path();
}

Variant EditorExportPlatform::get_project_setting(const Ref<EditorExportPreset> &in_preset, const StringName &in_name_arg) {
	// Without a preset there are no platform overrides to apply.
	return in_preset.is_valid() ? in_preset->get_project_setting(in_name_arg) : GET_PROJECT_SETTING(in_name_arg);
}
