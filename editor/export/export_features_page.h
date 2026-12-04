/**************************************************************************/
/*  export_features_page.h                                                */

#pragma once

#include "core/containers/rb_set.h"
#include "editor/export/editor_export_preset.h"
#include "scene/ui/box_container.h"

class ExportDialogHost;
class LineEdit;
class RichTextLabel;

// The "Features" tab: the custom feature tags and every tag the export gets.
class ExportFeaturesPage final : public VBoxContainer {
	ExportDialogHost *host = nullptr;
	LineEdit *custom_features = nullptr;
	RichTextLabel *feature_list = nullptr;
	RBSet<String> features;

	void _custom_features_changed(const String &in_text);

public:
	void show_preset(const Ref<EditorExportPreset> &in_preset);
	// Reads the tags of the current preset again.
	void refresh();
	[[nodiscard]] bool has_feature(const String &in_name) const;

	ExportFeaturesPage(ExportDialogHost *in_host);
};
