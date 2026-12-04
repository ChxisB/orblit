/**************************************************************************/
/*  export_options_page.h                                                 */

#pragma once

#include "editor/export/editor_export_preset.h"
#include "scene/ui/box_container.h"

class EditorInspector;
class ExportDialogHost;
class ExportPresetHeader;
class LineEdit;

// The "Options" tab: the platform's own properties, with a filter over them.
class ExportOptionsPage final : public VBoxContainer {
	ORBLIT_CLASS(ExportOptionsPage, VBoxContainer);

	ExportDialogHost *host = nullptr;
	ExportPresetHeader *header = nullptr;
	LineEdit *filter_edit = nullptr;
	EditorInspector *inspector = nullptr;

	void _filter_changed(const String &in_filter);
	// Editing one option can change which others are shown.
	void _property_edited(const String &in_property);

protected:
	void _notification(int in_what);

public:
	void show_preset(const Ref<EditorExportPreset> &in_preset);
	void clear();
	// Applies the filter text to the preset now being edited.
	void apply_filter();
	void focus_filter();

	ExportOptionsPage(ExportDialogHost *in_host, ExportPresetHeader *in_header);
};
