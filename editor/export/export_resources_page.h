/**************************************************************************/
/*  export_resources_page.h                                               */

#pragma once

#include "editor/export/editor_export_preset.h"
#include "scene/ui/scroll_container.h"

class ExportDialogHost;
class ExportResourceTree;
class Label;
class LineEdit;
class MarginContainer;
class OptionButton;
class VBoxContainer;

// The "Resources" tab: which files go into the export.
class ExportResourcesPage final : public ScrollContainer {
	ExportDialogHost *host = nullptr;
	OptionButton *export_filter = nullptr;
	Label *list_header = nullptr;
	MarginContainer *list_frame = nullptr;
	ExportResourceTree *tree = nullptr;
	Label *strip_message = nullptr;
	LineEdit *include_filters = nullptr;
	LineEdit *exclude_filters = nullptr;

	void _build_mode_picker(VBoxContainer *in_column);
	void _build_tree(VBoxContainer *in_column);
	void _build_filters(VBoxContainer *in_column);

	void _show_filter(const Ref<EditorExportPreset> &in_preset);
	void _show_tree();
	void _export_type_changed(int in_index);
	void _filter_text_changed(const String &in_text);

public:
	void show_preset(const Ref<EditorExportPreset> &in_preset);

	ExportResourcesPage(ExportDialogHost *in_host);
};
