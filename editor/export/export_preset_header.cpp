/**************************************************************************/
/*  export_preset_header.cpp                                              */

#include "export_preset_header.h"

#include "core/object/callable_mp.h"
#include "editor/editor_node.h"
#include "editor/export/editor_export.h"
#include "editor/export/export_dialog_host.h"
#include "editor/export/export_widgets.h"
#include "editor/inspector/editor_properties.h"
#include "editor/settings/editor_settings.h"
#include "scene/ui/box_container.h"
#include "scene/ui/check_button.h"
#include "scene/ui/label.h"
#include "scene/ui/line_edit.h"

ExportPresetHeader::ExportPresetHeader(ExportDialogHost *in_host, Object *in_path_owner) {
	host = in_host;
	set_theme_type_variation(CACHED_NAME("PanelForeground"));

	VBoxContainer *rows = heap_new(VBoxContainer);
	rows->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	add_child(rows);

	_build_name_row(rows);
	_build_toggle_row(rows);
	_build_export_path(rows, in_path_owner);
}

void ExportPresetHeader::_build_name_row(VBoxContainer *in_rows) {
	HBoxContainer *row = heap_new(HBoxContainer);
	row->add_child(export_widgets::make_header_label(TTRC("Name:")));

	name_edit = heap_new(LineEdit);
	name_edit->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	name_edit->connect(SCENE_NAME(text_submitted), member_callable(this, &ExportPresetHeader::_name_changed));
	name_edit->connect(SCENE_NAME(focus_exited), member_callable(this, &ExportPresetHeader::_name_editing_finished));
	row->add_child(name_edit);

	in_rows->add_child(row);
}

void ExportPresetHeader::_build_toggle_row(VBoxContainer *in_rows) {
	runnable = export_widgets::make_check_button(TTRC("Runnable"));
	runnable->set_tooltip_text(TTRC("If checked, the preset will be available for use in remote deploy.\nOnly one preset per platform may be marked as runnable."));
	runnable->connect(SCENE_NAME(pressed), member_callable(this, &ExportPresetHeader::_runnable_pressed));

	advanced_options = export_widgets::make_check_button(TTRC("Advanced Options"));
	advanced_options->set_tooltip_text(TTRC("If checked, the advanced options will be shown."));
	advanced_options->set_pressed(GET_EDITOR_SETTING("_export_preset_advanced_mode"));
	advanced_options->connect(SCENE_NAME(pressed), member_callable(this, &ExportPresetHeader::_advanced_options_pressed));

	HBoxContainer *row = heap_new(HBoxContainer);
	row->add_spacer(true);
	row->add_child(advanced_options);
	row->add_child(runnable);
	in_rows->add_child(row);
}

void ExportPresetHeader::_build_export_path(VBoxContainer *in_rows, Object *in_path_owner) {
	export_path = heap_new(EditorPropertyPath);
	in_rows->add_child(export_path);
	export_path->set_label(TTRC("Export Path"));
	export_path->set_object_and_property(in_path_owner, "export_path");
	export_path->set_save_mode();
	export_path->connect("property_changed", member_callable(this, &ExportPresetHeader::_export_path_changed));
}

void ExportPresetHeader::show_preset(const Ref<EditorExportPreset> &in_preset) {
	name_edit->set_text(in_preset->get_name());

	Vector<String> filters;
	for (const String &extension : in_preset->get_platform()->get_binary_extensions(in_preset)) {
		filters.push_back("*." + extension);
	}
	export_path->get_path_edit()->clear();
	export_path->setup(filters, false, true, false);
	export_path->update_property();

	runnable->set_pressed(in_preset->is_runnable());
}

void ExportPresetHeader::set_search_active(bool in_active) {
	advanced_options->set_disabled(in_active);
	if (in_active) {
		advanced_options->set_pressed_no_signal(true);
		advanced_options->set_tooltip_text(TTRC("Advanced settings are always shown when searching."));
		return;
	}
	advanced_options->set_pressed_no_signal(GET_EDITOR_SETTING("_export_preset_advanced_mode"));
	advanced_options->set_tooltip_text("");
}

void ExportPresetHeader::_restore_name(const Ref<EditorExportPreset> &in_preset, const String &in_reason) {
	PRINT_EDITOR_ERROR(in_reason);
	name_edit->set_text(in_preset->get_name());
}

void ExportPresetHeader::_name_changed(const String &in_name) {
	if (host->is_filling()) {
		return;
	}
	const Ref<EditorExportPreset> current = host->get_current_preset();
	RETURN_IF(current.is_null());

	const String trimmed = in_name.strip_edges();
	if (trimmed.is_empty()) {
		_restore_name(current, "Invalid preset name: preset name cannot be empty!");
		return;
	}
	if (EditorExport::get_singleton()->has_preset_with_name(trimmed, host->get_current_index())) {
		_restore_name(current, vformat("Invalid preset name: a preset with the name '%s' already exists!", trimmed));
		return;
	}

	current->set_name(trimmed);
	host->reload_preset_list();
}

void ExportPresetHeader::_name_editing_finished() {
	if (host->is_filling()) {
		return;
	}
	_name_changed(name_edit->get_text());
}

void ExportPresetHeader::_runnable_pressed() {
	if (host->is_filling()) {
		return;
	}
	const Ref<EditorExportPreset> current = host->get_current_preset();
	RETURN_IF(current.is_null());

	if (runnable->is_pressed()) {
		EditorExport::get_singleton()->set_runnable_preset(current);
	} else {
		EditorExport::get_singleton()->unset_runnable_preset(current);
	}
	host->reload_preset_list();
}

void ExportPresetHeader::_advanced_options_pressed() {
	if (host->is_filling()) {
		return;
	}
	EditorSettings::get_singleton()->set_setting("_export_preset_advanced_mode", advanced_options->is_pressed());
	EditorSettings::get_singleton()->save();

	const Ref<EditorExportPreset> current = host->get_current_preset();
	if (current.is_valid()) {
		current->notify_property_list_changed();
	}
	host->reload_preset_list();
}

void ExportPresetHeader::_export_path_changed(const StringName &in_property, const Variant &in_value, const String &in_field, bool in_changing) {
	if (host->is_filling()) {
		return;
	}
	const Ref<EditorExportPreset> current = host->get_current_preset();
	RETURN_IF(current.is_null());

	current->set_export_path(in_value);
	host->reload_preset_list();
	host->update_export_all();
}
