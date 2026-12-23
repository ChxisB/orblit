/**************************************************************************/
/*  export_resources_page.cpp                                             */

#include "export_resources_page.h"

#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "editor/export/export_dialog_host.h"
#include "editor/export/export_resource_tree.h"
#include "editor/export/export_widgets.h"
#include "editor/themes/editor_scale.h"
#include "scene/ui/box_container.h"
#include "scene/ui/label.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/margin_container.h"
#include "scene/ui/option_button.h"

// Names every resource that "Strip Visuals" swaps for a placeholder.
static String _strip_visuals_message() {
	LocalVector<StringName> resource_names;
	ClassRegistry::get_inheriters_from_class("Resource", resource_names);

	PackedStringArray strippable;
	for (const StringName &resource_name : resource_names) {
		if (ClassRegistry::has_method(resource_name, "create_placeholder", true)) {
			strippable.push_back(resource_name);
		}
	}
	strippable.sort();

	const String intro = TTRC("\"Strip Visuals\" will replace the following resources with placeholders:");
	return intro + " " + String(", ").join(strippable);
}

static String _list_header_text(EditorExportPreset::ExportFilter in_filter) {
	switch (in_filter) {
		case EditorExportPreset::EXCLUDE_SELECTED_RESOURCES:
			return TTRC("Resources to exclude:");
		case EditorExportPreset::EXPORT_CUSTOMIZED:
			return TTRC("Resources to override export behavior:");
		default:
			return TTRC("Resources to export:");
	}
}

ExportResourcesPage::ExportResourcesPage(ExportDialogHost *in_host) {
	host = in_host;
	set_name(TTRC("Resources"));
	VBoxContainer *column = export_widgets::add_scroll_column(this);
	column->set_v_size_flags(Control::SIZE_EXPAND_FILL);

	_build_mode_picker(column);
	_build_tree(column);
	_build_filters(column);
}

void ExportResourcesPage::_build_mode_picker(VBoxContainer *in_column) {
	export_filter = heap_new(OptionButton);
	export_filter->set_accessibility_name(TTRC("Export Mode"));
	// In the order of EditorExportPreset::ExportFilter.
	export_filter->add_item(TTRC("Export all resources in the project"));
	export_filter->add_item(TTRC("Export selected scenes (and dependencies)"));
	export_filter->add_item(TTRC("Export selected resources (and dependencies)"));
	export_filter->add_item(TTRC("Export all resources in the project except resources checked below"));
	export_filter->add_item(TTRC("Export as dedicated server"));
	in_column->add_margin_child(TTRC("Export Mode:"), export_filter);
	export_filter->connect(SCENE_NAME(item_selected), member_callable(this, &ExportResourcesPage::_export_type_changed));
}

void ExportResourcesPage::_build_tree(VBoxContainer *in_column) {
	list_header = heap_new(Label);
	list_header->set_text(TTRC("Resources to export:"));
	in_column->add_child(list_header);

	list_frame = heap_new(MarginContainer);
	list_frame->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	in_column->add_child(list_frame);

	tree = heap_new(ExportResourceTree(host));
	// File names stay untranslated. Not for the constructor: this redraws the tree, and its
	// theme cache only exists once construction has finished.
	tree->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	list_frame->add_child(tree);

	strip_message = export_widgets::make_focusable_label();
	strip_message->set_visible(false);
	strip_message->set_autowrap_mode(TextSystem::AUTOWRAP_WORD_SMART);
	strip_message->set_custom_minimum_size(Size2(300 * EDSCALE, 1));
	strip_message->set_text(_strip_visuals_message());
	in_column->add_child(strip_message);
}

void ExportResourcesPage::_build_filters(VBoxContainer *in_column) {
	include_filters = export_widgets::make_named_line_edit(TTRC("Include Filters"));
	in_column->add_margin_child(TTRC("Filters to export non-resource files/folders\n(comma-separated, e.g: *.cfg, *.txt, docs/*)"), include_filters);
	include_filters->connect(SCENE_NAME(text_changed), member_callable(this, &ExportResourcesPage::_filter_text_changed));

	exclude_filters = export_widgets::make_named_line_edit(TTRC("Exclude Filters"));
	in_column->add_margin_child(TTRC("Filters to exclude files/folders from project\n(comma-separated, e.g: *.cfg, *.txt, docs/*)"), exclude_filters);
	exclude_filters->connect(SCENE_NAME(text_changed), member_callable(this, &ExportResourcesPage::_filter_text_changed));
}

void ExportResourcesPage::_show_filter(const Ref<EditorExportPreset> &in_preset) {
	const EditorExportPreset::ExportFilter filter = in_preset->get_export_filter();
	list_header->set_text(_list_header_text(filter));
	strip_message->set_visible(filter == EditorExportPreset::EXPORT_CUSTOMIZED);
}

void ExportResourcesPage::show_preset(const Ref<EditorExportPreset> &in_preset) {
	export_filter->select(in_preset->get_export_filter());
	include_filters->set_text(in_preset->get_include_filter());
	exclude_filters->set_text(in_preset->get_exclude_filter());
	_show_filter(in_preset);
	_show_tree();
}

void ExportResourcesPage::_show_tree() {
	tree->clear();
	list_header->hide();
	list_frame->hide();

	const Ref<EditorExportPreset> current = host->get_current_preset();
	if (current.is_null() || current->get_export_filter() == EditorExportPreset::EXPORT_ALL_RESOURCES) {
		return;
	}
	list_header->show();
	list_frame->show();
	tree->fill_unwatched(current);
}

void ExportResourcesPage::_export_type_changed(int in_index) {
	if (host->is_filling()) {
		return;
	}
	const Ref<EditorExportPreset> current = host->get_current_preset();
	if (current.is_null()) {
		return;
	}

	const EditorExportPreset::ExportFilter filter = (EditorExportPreset::ExportFilter)in_index;
	current->set_export_filter(filter);
	current->set_dedicated_server(filter == EditorExportPreset::EXPORT_CUSTOMIZED);
	// A first switch to a server build strips everything.
	if (filter == EditorExportPreset::EXPORT_CUSTOMIZED && current->get_customized_files_count() == 0) {
		current->set_file_export_mode("res://", EditorExportPreset::MODE_FILE_STRIP);
	}

	_show_filter(current);
	_show_tree();
}

void ExportResourcesPage::_filter_text_changed(const String &in_text) {
	if (host->is_filling()) {
		return;
	}
	const Ref<EditorExportPreset> current = host->get_current_preset();
	if (current.is_null()) {
		return;
	}

	current->set_include_filter(include_filters->get_text());
	current->set_exclude_filter(exclude_filters->get_text());
}
