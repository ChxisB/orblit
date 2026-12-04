/**************************************************************************/
/*  export_features_page.cpp                                              */

#include "export_features_page.h"

#include "core/object/callable_mp.h"
#include "editor/export/editor_export_platform.h"
#include "editor/export/export_dialog_host.h"
#include "editor/export/export_preset_rules.h"
#include "editor/themes/editor_scale.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/rich_text_label.h"

ExportFeaturesPage::ExportFeaturesPage(ExportDialogHost *in_host) {
	host = in_host;
	set_name(TTRC("Features"));
	set_h_size_flags(Control::SIZE_EXPAND_FILL);

	custom_features = heap_new(LineEdit);
	custom_features->connect(SCENE_NAME(text_changed), member_callable(this, &ExportFeaturesPage::_custom_features_changed));
	add_margin_child(TTRC("Custom (comma-separated):"), custom_features);

	feature_list = heap_new(RichTextLabel);
	feature_list->set_custom_minimum_size(Size2(1, 75 * EDSCALE));
	feature_list->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	add_margin_child(TTRC("Feature List:"), feature_list, true);
}

void ExportFeaturesPage::show_preset(const Ref<EditorExportPreset> &in_preset) {
	custom_features->set_text(in_preset->get_custom_features());
	refresh();
}

void ExportFeaturesPage::refresh() {
	const Ref<EditorExportPreset> current = host->get_current_preset();
	RETURN_IF(current.is_null());

	List<String> platform_features;
	current->get_platform()->get_platform_features(&platform_features);
	current->get_platform()->get_preset_features(current, &platform_features);
	features = export_preset_rules::collect_features(platform_features, current->get_custom_features());

	feature_list->clear();
	feature_list->add_text(export_preset_rules::joined_features(features));
}

bool ExportFeaturesPage::has_feature(const String &in_name) const {
	return features.has(in_name);
}

void ExportFeaturesPage::_custom_features_changed(const String &in_text) {
	if (host->is_filling()) {
		return;
	}
	const Ref<EditorExportPreset> current = host->get_current_preset();
	RETURN_IF(current.is_null());

	current->set_custom_features(in_text);
	refresh();
}
