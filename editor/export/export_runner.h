/**************************************************************************/
/*  export_runner.h                                                       */

#pragma once

#include "editor/export/editor_export_preset.h"
#include "scene/stage/entity.h"

class AcceptDialog;
class ConfirmationDialog;
class EditorFileDialog;
class ExportDialogHost;
class RichTextLabel;
class VBoxContainer;
class Window;

// Asks where an export goes, runs it and reports what the platform said.
class ExportRunner final : public Entity {
	ExportDialogHost *host = nullptr;
	ConfirmationDialog *export_all_dialog = nullptr;
	EditorFileDialog *pack_save_dialog = nullptr;
	EditorFileDialog *project_save_dialog = nullptr;
	AcceptDialog *result_dialog = nullptr;
	RichTextLabel *result_log = nullptr;
	// The file name offered for a preset that has no export path yet.
	String default_filename;
	bool exporting = false;

	void _build_export_all_dialog(Window *in_dialog);
	void _build_pack_save_dialog(Window *in_dialog);
	void _build_result_dialog(VBoxContainer *in_column);
	void _build_project_save_dialog(Window *in_dialog);

	void _pack_path_picked(const String &in_path);
	void _project_path_picked(const String &in_path);
	void _export_project(const Ref<EditorExportPreset> &in_preset, const Ref<EditorExportPlatform> &in_platform);
	void _export_all_mode_picked(const String &in_mode);
	void _export_all(bool in_debug);
	// r_show_result stays false when the run stops before the last preset.
	void _run_every_preset(bool in_debug, bool &r_show_result);
	void _show_result();

public:
	// The file for a PCK or ZIP of the current preset.
	void choose_pack_path();
	// The file for a playable export of the current preset.
	void choose_project_path();
	// Debug or release, then every preset to its own export path.
	void ask_export_all();
	[[nodiscard]] bool is_exporting() const;

	// Popups go on in_dialog. The result dialog goes in in_column.
	ExportRunner(ExportDialogHost *in_host, Window *in_dialog, VBoxContainer *in_column);
};
