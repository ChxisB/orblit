/**************************************************************************/
/*  export_runner.cpp                                                     */

#include "export_runner.h"

#include "core/config/project_settings.h"
#include "core/object/callable_mp.h"
#include "editor/editor_node.h"
#include "editor/export/editor_export.h"
#include "editor/export/export_dialog_host.h"
#include "editor/export/export_preset_rules.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/editor_file_dialog.h"
#include "scene/ui/box_container.h"
#include "scene/ui/button.h"
#include "scene/ui/dialogs.h"
#include "scene/ui/rich_text_label.h"

static Variant _remembered_option(const String &in_key) {
	return EditorSettings::get_singleton()->get_project_metadata("export_options", in_key, true);
}

static void _remember_option(const String &in_key, const Variant &in_value) {
	EditorSettings::get_singleton()->set_project_metadata("export_options", in_key, in_value);
}

static String _initial_filename() {
	String stem = EditorSettings::get_singleton()->get_project_metadata("export_options", "default_filename", "");
	if (stem.is_empty()) {
		stem = GET_PROJECT_SETTING("application/config/name");
	}
	return stem.is_empty() ? String("UnnamedProject") : stem;
}

ExportRunner::ExportRunner(ExportDialogHost *in_host, Window *in_dialog, VBoxContainer *in_column) {
	host = in_host;
	_build_export_all_dialog(in_dialog);
	_build_pack_save_dialog(in_dialog);
	_build_result_dialog(in_column);
	_build_project_save_dialog(in_dialog);
	default_filename = _initial_filename();
}

void ExportRunner::_build_export_all_dialog(Window *in_dialog) {
	export_all_dialog = heap_new(ConfirmationDialog);
	export_all_dialog->set_flag(Window::FLAG_RESIZE_DISABLED, true);
	in_dialog->add_child(export_all_dialog);
	export_all_dialog->set_title(TTRC("Export All"));
	export_all_dialog->set_text(TTRC("Choose an export mode:"));
	export_all_dialog->get_ok_button()->hide();
	export_all_dialog->add_button(TTRC("Debug"), true, "debug");
	export_all_dialog->add_button(TTRC("Release"), true, "release");
	export_all_dialog->connect("custom_action", member_callable(this, &ExportRunner::_export_all_mode_picked));
}

void ExportRunner::_build_pack_save_dialog(Window *in_dialog) {
	pack_save_dialog = heap_new(EditorFileDialog);
	pack_save_dialog->add_filter("*.zip", TTRC("ZIP File"));
	pack_save_dialog->add_filter("*.opack", TTRC("Orblit Project Pack"));
	pack_save_dialog->set_access(EditorFileDialog::ACCESS_FILESYSTEM);
	pack_save_dialog->set_file_mode(EditorFileDialog::FILE_MODE_SAVE_FILE);
	in_dialog->add_child(pack_save_dialog);
	pack_save_dialog->connect("file_selected", member_callable(this, &ExportRunner::_pack_path_picked));

	pack_save_dialog->add_option(TTRC("Export With Debug"), Vector<String>(), _remembered_option("export_debug"));
	pack_save_dialog->add_option(TTRC("Export As Patch"), Vector<String>(), _remembered_option("export_as_patch"));
}

void ExportRunner::_build_result_dialog(VBoxContainer *in_column) {
	result_dialog = heap_new(AcceptDialog);
	result_dialog->set_title(TTRC("Project Export"));
	result_log = heap_new(RichTextLabel);
	result_log->set_custom_minimum_size(Size2(300, 80) * EDSCALE);
	result_dialog->add_child(result_log);

	in_column->add_child(result_dialog);
	result_dialog->hide();
}

void ExportRunner::_build_project_save_dialog(Window *in_dialog) {
	project_save_dialog = heap_new(EditorFileDialog);
	project_save_dialog->set_access(EditorFileDialog::ACCESS_FILESYSTEM);
	in_dialog->add_child(project_save_dialog);
	project_save_dialog->connect("file_selected", member_callable(this, &ExportRunner::_project_path_picked));
	project_save_dialog->add_option(TTRC("Export With Debug"), Vector<String>(), _remembered_option("export_debug"));
}

void ExportRunner::choose_pack_path() {
	const Ref<EditorExportPreset> current = host->get_current_preset();
	RETURN_IF(current.is_null());

	pack_save_dialog->set_current_dir(current->get_export_path().get_base_dir());
	pack_save_dialog->popup_file_dialog();
}

void ExportRunner::choose_project_path() {
	const Ref<EditorExportPreset> current = host->get_current_preset();
	RETURN_IF(current.is_null());
	const Ref<EditorExportPlatform> platform = current->get_platform();
	RETURN_IF(platform.is_null());

	project_save_dialog->set_access(EditorFileDialog::ACCESS_FILESYSTEM);
	project_save_dialog->clear_filters();

	const List<String> extensions = platform->get_binary_extensions(current);
	for (const String &extension : extensions) {
		// TRANSLATORS: This is the name of a project export file format. %s will be replaced by the platform name.
		project_save_dialog->add_filter("*." + extension, vformat(TTR("%s Export"), platform->get_name()));
	}

	const String path = current->get_export_path();
	if (path.is_empty()) {
		project_save_dialog->set_current_file(export_preset_rules::default_file_name(default_filename, extensions));
	} else {
		project_save_dialog->set_current_path(export_preset_rules::keep_listed_extension(path, extensions));
	}
	project_save_dialog->set_file_mode(EditorFileDialog::FILE_MODE_SAVE_FILE);
	project_save_dialog->popup_file_dialog();
}

void ExportRunner::ask_export_all() {
	export_all_dialog->show();
	export_all_dialog->popup_centered(Size2(300, 80));
}

bool ExportRunner::is_exporting() const {
	return exporting;
}

void ExportRunner::_pack_path_picked(const String &in_path) {
	const Ref<EditorExportPreset> current = host->get_current_preset();
	RETURN_IF(current.is_null());
	const Ref<EditorExportPlatform> platform = current->get_platform();
	RETURN_IF(platform.is_null());

	const Dictionary &options = pack_save_dialog->get_selected_options();
	const bool debug = options.get(TTRC("Export With Debug"), true);
	const bool as_patch = options.get(TTRC("Export As Patch"), true);
	_remember_option("export_debug", debug);
	_remember_option("export_as_patch", as_patch);

	if (in_path.ends_with(".zip")) {
		if (as_patch) {
			platform->export_zip_patch(current, debug, in_path);
		} else {
			platform->export_zip(current, debug, in_path);
		}
	} else if (in_path.ends_with(".opack")) {
		if (as_patch) {
			platform->export_pack_patch(current, debug, in_path);
		} else {
			platform->export_pack(current, debug, in_path);
		}
	} else {
		RETURN_AFTER_ERROR_MSG("Path must end with .opack or .zip");
	}
}

void ExportRunner::_project_path_picked(const String &in_path) {
	// Offered again by later exports, without the extension.
	default_filename = in_path.get_file().get_basename();
	_remember_option("default_filename", default_filename);

	const Ref<EditorExportPreset> current = host->get_current_preset();
	RETURN_IF_MSG(current.is_null(), "Failed to start the export: current preset is invalid.");
	const Ref<EditorExportPlatform> platform = current->get_platform();
	RETURN_IF_MSG(platform.is_null(), "Failed to start the export: current preset has no valid platform.");
	current->set_export_path(in_path);
	_export_project(current, platform);
}

void ExportRunner::_export_project(const Ref<EditorExportPreset> &in_preset, const Ref<EditorExportPlatform> &in_platform) {
	const ExportScopedFlag running(exporting);

	in_platform->clear_messages();
	in_preset->update_value_overrides();
	const Dictionary options = project_save_dialog->get_selected_options();
	const bool debug = options.get(TTRC("Export With Debug"), true);
	_remember_option("export_debug", debug);

	const Error err = in_platform->export_project(in_preset, debug, in_preset->get_export_path(), 0);
	result_log->clear();
	if (err != ERR_SKIP && in_platform->fill_log_messages(result_log, err)) {
		_show_result();
	}
}

void ExportRunner::_export_all_mode_picked(const String &in_mode) {
	export_all_dialog->hide();
	_export_all(in_mode != "release");
}

void ExportRunner::_export_all(bool in_debug) {
	const ExportScopedFlag running(exporting);
	bool show_result = false;
	_run_every_preset(in_debug, show_result);
	if (show_result) {
		_show_result();
	}
}

void ExportRunner::_run_every_preset(bool in_debug, bool &r_show_result) {
	// The progress window closes on return, before any result is shown.
	const String target = in_debug ? TTR("Debug") : TTR("Release");
	EditorProgress progress("exportall", TTR("Exporting All") + " " + target, EditorExport::get_singleton()->get_export_preset_count(), true);

	bool has_messages = false;
	result_log->clear();
	for (int i = 0; i < EditorExport::get_singleton()->get_export_preset_count(); i++) {
		const Ref<EditorExportPreset> preset = EditorExport::get_singleton()->get_export_preset(i);
		if (preset.is_null()) {
			RETURN_AFTER_ERROR_MSG("Failed to start the export: one of the presets is invalid.");
		}
		const Ref<EditorExportPlatform> platform = preset->get_platform();
		if (platform.is_null()) {
			RETURN_AFTER_ERROR_MSG("Failed to start the export: one of the presets has no valid platform.");
		}

		progress.step(preset->get_name(), i);

		platform->clear_messages();
		preset->update_value_overrides();
		const Error err = platform->export_project(preset, in_debug, preset->get_export_path(), 0);
		if (err == ERR_SKIP) {
			return;
		}
		const bool logged = platform->fill_log_messages(result_log, err);
		has_messages = has_messages || logged;
	}
	r_show_result = has_messages;
}

void ExportRunner::_show_result() {
	result_dialog->popup_centered_ratio(0.5);
}
