/**************************************************************************/
/*  editor_node_cmdline_export.cpp                                        */

#include "core/io/dir_access.h"
#include "editor/editor_node.h"
#include "editor/export/editor_export.h"
#include "editor/export/export_template_manager.h"
#include "editor/file_system/editor_file_system.h"
#include "scene/ui/file_dialog.h"

namespace {

Ref<EditorExportPreset> find_export_preset(const String &in_name) {
	EditorExport *registry = EditorExport::get_singleton();
	for (int i = 0; i < registry->get_export_preset_count(); i++) {
		const Ref<EditorExportPreset> preset = registry->get_export_preset(i);
		if (preset->get_name() == in_name) {
			return preset;
		}
	}
	return Ref<EditorExportPreset>();
}

String describe_missing_preset(const String &in_name) {
	if (!DirAccess::create(DirAccess::ACCESS_RESOURCES)->file_exists("res://export_presets.cfg")) {
		return "This project doesn't have an `export_presets.cfg` file at its root.\nCreate an export preset from the \"Project > Export\" dialog and try again.";
	}
	String message = vformat("Invalid export preset name: %s.\nThe following presets were detected in this project's `export_presets.cfg`:\n\n", in_name);
	EditorExport *registry = EditorExport::get_singleton();
	for (int i = 0; i < registry->get_export_preset_count(); i++) {
		// The name is quoted because a command line needs quotes around a name that has spaces.
		message += vformat("        \"%s\"\n", registry->get_export_preset(i)->get_name());
	}
	return message;
}

} //namespace

Error EditorNode::_export_data_pack(const Ref<EditorExportPlatform> &in_platform, const Ref<EditorExportPreset> &in_preset, const String &in_path) {
	const bool is_zip = in_path.ends_with(".zip");
	if (!is_zip && !in_path.ends_with(".opack")) {
		PRINT_ERROR(vformat("Export path \"%s\" doesn't end with a supported extension.", in_path));
		return FAILED;
	}
	if (export_defer.patch) {
		return is_zip ? in_platform->export_zip_patch(in_preset, export_defer.debug, in_path, export_defer.patches) : in_platform->export_pack_patch(in_preset, export_defer.debug, in_path, export_defer.patches);
	}
	return is_zip ? in_platform->export_zip(in_preset, export_defer.debug, in_path) : in_platform->export_pack(in_preset, export_defer.debug, in_path);
}

Error EditorNode::_export_full_project(const Ref<EditorExportPlatform> &in_platform, const Ref<EditorExportPreset> &in_preset, const String &in_path) {
	if (export_defer.android_build_template) {
		export_template_manager->install_android_template(in_preset);
	}
	String config_error;
	bool missing_templates = false;
	if (!in_platform->can_export(in_preset, config_error, missing_templates, export_defer.debug)) {
		PRINT_ERROR(vformat("Cannot export project with preset \"%s\" due to configuration errors:\n%s", in_preset->get_name(), config_error));
		return missing_templates ? ERR_FILE_NOT_FOUND : ERR_UNCONFIGURED;
	}
	in_platform->clear_messages();
	return in_platform->export_project(in_preset, export_defer.debug, in_path);
}

Error EditorNode::_run_deferred_export(const String &in_preset_name, String &out_message) {
	const Ref<EditorExportPreset> preset = find_export_preset(in_preset_name);
	if (preset.is_null()) {
		out_message = describe_missing_preset(in_preset_name);
		return FAILED;
	}

	const Ref<EditorExportPlatform> platform = preset->get_platform();
	const String path = export_defer.path.is_empty() ? preset->get_export_path() : export_defer.path;
	if (path.is_empty()) {
		out_message = vformat("Export preset \"%s\" doesn't have a default export path, and none was specified.", in_preset_name);
		return FAILED;
	}
	if (platform.is_null()) {
		out_message = vformat("Export preset \"%s\" doesn't have a matching platform.", in_preset_name);
		return FAILED;
	}

	preset->update_value_overrides();
	const Error status = export_defer.pack_only ? _export_data_pack(platform, preset, path) : _export_full_project(platform, preset, path);
	if (status != OK) {
		out_message = vformat("Project export for preset \"%s\" failed.", in_preset_name);
	} else if (platform->get_worst_message_type() >= EditorExportPlatform::EXPORT_MESSAGE_WARNING) {
		out_message = vformat("Project export for preset \"%s\" completed with warnings.", in_preset_name);
	}
	return status;
}

void EditorNode::_fs_changed() {
	for (FileDialog *dialog : file_dialogs) {
		dialog->invalidate();
	}
	_mark_unsaved_scenes();

	// Scripts and resources are only usable once the first scan has finished, so the export waits for it.
	if (export_defer.preset.is_empty() || EditorFileSystem::get_singleton()->is_scanning()) {
		return;
	}

	const String preset_name = export_defer.preset;
	// Cleared first, because the export itself can raise notifications that would start it again.
	export_defer.preset = "";

	String message;
	if (_run_deferred_export(preset_name, message) != OK) {
		PRINT_ERROR(message);
		_exit_editor(EXIT_FAILURE);
		return;
	}
	if (!message.is_empty()) {
		PRINT_WARNING(message);
	}
	_exit_editor(EXIT_SUCCESS);
}
