/**************************************************************************/
/*  export_preset_header.h                                                */

#pragma once

#include "editor/export/editor_export_preset.h"
#include "scene/ui/panel_container.h"

class CheckButton;
class EditorPropertyPath;
class ExportDialogHost;
class LineEdit;
class VBoxContainer;

// The settings every preset has, shown above the tabs.
class ExportPresetHeader final : public PanelContainer {
	ORBLIT_CLASS(ExportPresetHeader, PanelContainer);

	ExportDialogHost *host = nullptr;
	LineEdit *name_edit = nullptr;
	CheckButton *advanced_options = nullptr;
	CheckButton *runnable = nullptr;
	EditorPropertyPath *export_path = nullptr;

	void _build_name_row(VBoxContainer *in_rows);
	void _build_toggle_row(VBoxContainer *in_rows);
	void _build_export_path(VBoxContainer *in_rows, Object *in_path_owner);

	void _name_changed(const String &in_name);
	void _name_editing_finished();
	void _restore_name(const Ref<EditorExportPreset> &in_preset, const String &in_reason);
	void _runnable_pressed();
	void _advanced_options_pressed();
	void _export_path_changed(const StringName &in_property, const Variant &in_value, const String &in_field, bool in_changing);

public:
	void show_preset(const Ref<EditorExportPreset> &in_preset);
	// A search also looks through the advanced options, so they stay on.
	void set_search_active(bool in_active);

	// The export path editor reads and writes the "export_path" of in_path_owner.
	ExportPresetHeader(ExportDialogHost *in_host, Object *in_path_owner);
};
