/**************************************************************************/
/*  export_preset_sidebar.cpp                                             */

#include "export_preset_sidebar.h"

#include "core/object/callable_mp.h"
#include "editor/export/editor_export.h"
#include "editor/export/export_dialog_host.h"
#include "editor/export/export_preset_rules.h"
#include "editor/export/export_widgets.h"
#include "editor/themes/editor_scale.h"
#include "scene/ui/button.h"
#include "scene/ui/dialogs.h"
#include "scene/ui/item_list.h"
#include "scene/ui/label.h"
#include "scene/ui/margin_container.h"
#include "scene/ui/menu_button.h"
#include "scene/ui/popup_menu.h"
#include "scene/ui/texture_rect.h"

// A keyboard drag has no pointer, so it arrives at this position.
static const Point2 EXPORT_KEYBOARD_POINT = Point2(Math::INF, Math::INF);

static Vector<String> _export_preset_names() {
	Vector<String> names;
	for (int i = 0; i < EditorExport::get_singleton()->get_export_preset_count(); i++) {
		names.push_back(EditorExport::get_singleton()->get_export_preset(i)->get_name());
	}
	return names;
}

// A platform's first preset is the one that remote deploy runs.
static void _make_runnable_if_first(const Ref<EditorExportPreset> &in_preset) {
	EditorExport *exporter = EditorExport::get_singleton();
	if (exporter->get_runnable_preset_for_platform(in_preset->get_platform()).is_null()) {
		exporter->set_runnable_preset(in_preset);
	}
}

static void _copy_resource_settings(const Ref<EditorExportPreset> &in_from, const Ref<EditorExportPreset> &in_to) {
	in_to->set_dedicated_server(in_from->is_dedicated_server());
	in_to->set_export_filter(in_from->get_export_filter());
	in_to->set_include_filter(in_from->get_include_filter());
	in_to->set_exclude_filter(in_from->get_exclude_filter());
	in_to->set_customized_files(in_from->get_customized_files());
	in_to->set_selected_files(in_from->get_selected_files());
}

static void _copy_patch_settings(const Ref<EditorExportPreset> &in_from, const Ref<EditorExportPreset> &in_to) {
	in_to->set_patches(in_from->get_patches());
	in_to->set_patch_delta_encoding_enabled(in_from->is_patch_delta_encoding_enabled());
	in_to->set_patch_delta_zstd_level(in_from->get_patch_delta_zstd_level());
	in_to->set_patch_delta_min_reduction(in_from->get_patch_delta_min_reduction());
	in_to->set_patch_delta_include_filter(in_from->get_patch_delta_include_filter());
	in_to->set_patch_delta_exclude_filter(in_from->get_patch_delta_exclude_filter());
}

static void _copy_encryption_settings(const Ref<EditorExportPreset> &in_from, const Ref<EditorExportPreset> &in_to) {
	in_to->set_enc_in_filters_str(in_from->get_enc_in_filters_str());
	in_to->set_enc_ex_filters_str(in_from->get_enc_ex_filters_str());
	in_to->set_enc_pck(in_from->get_enc_pck());
	in_to->set_enc_directory(in_from->get_enc_directory());
	in_to->set_script_encryption_key(in_from->get_script_encryption_key());
}

ExportPresetSidebar::ExportPresetSidebar(ExportDialogHost *in_host) {
	host = in_host;
	set_h_size_flags(Control::SIZE_EXPAND_FILL);
	set_stretch_ratio(0.35);

	_build_header();
	_build_list();

	delete_confirm = heap_new(ConfirmationDialog);
	delete_confirm->set_ok_button_text(TTRC("Delete"));
	delete_confirm->connect(SCENE_NAME(confirmed), member_callable(this, &ExportPresetSidebar::_delete_confirmed));
	add_child(delete_confirm);

	set_preset_actions_enabled(false);
}

void ExportPresetSidebar::_build_header() {
	HBoxContainer *row = heap_new(HBoxContainer);
	add_child(row);
	row->add_child(export_widgets::make_header_label(TTRC("Presets")));
	row->add_spacer();

	add_button = heap_new(MenuButton);
	add_button->set_text(TTRC("Add..."));
	add_button->get_popup()->connect("index_pressed", member_callable(this, &ExportPresetSidebar::_add_preset));
	row->add_child(add_button);

	duplicate_button = heap_new(Button);
	duplicate_button->set_flat(true);
	duplicate_button->set_tooltip_text(TTRC("Duplicate"));
	duplicate_button->connect(SCENE_NAME(pressed), member_callable(this, &ExportPresetSidebar::_duplicate_preset));
	row->add_child(duplicate_button);

	delete_button = heap_new(Button);
	delete_button->set_flat(true);
	delete_button->set_tooltip_text(TTRC("Delete"));
	delete_button->connect(SCENE_NAME(pressed), member_callable(this, &ExportPresetSidebar::_ask_to_delete));
	row->add_child(delete_button);
}

void ExportPresetSidebar::_build_list() {
	MarginContainer *frame = heap_new(MarginContainer);
	frame->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	add_child(frame);

	list = heap_new(ItemList);
	list->set_custom_minimum_size(Size2(0, 200 * EDSCALE));
	list->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	list->set_theme_type_variation("ItemListSecondary");
	SET_DRAG_FORWARDING_GCD(list, ExportPresetSidebar);
	list->connect(SCENE_NAME(item_selected), member_callable(this, &ExportPresetSidebar::_edit_picked));
	frame->add_child(list);
}

void ExportPresetSidebar::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_THEME_CHANGED: {
			duplicate_button->set_button_icon(list->get_editor_theme_icon(CACHED_NAME("Duplicate")));
			delete_button->set_button_icon(list->get_editor_theme_icon(CACHED_NAME("Remove")));
		} break;
	}
}

void ExportPresetSidebar::list_platforms() {
	PopupMenu *menu = add_button->get_popup();
	menu->clear();
	for (int i = 0; i < EditorExport::get_singleton()->get_export_platform_count(); i++) {
		const Ref<EditorExportPlatform> platform = EditorExport::get_singleton()->get_export_platform(i);
		menu->add_icon_item(platform->get_logo(), platform->get_name());
	}
}

void ExportPresetSidebar::clear_presets() {
	list->clear();
}

void ExportPresetSidebar::append_preset(const Ref<EditorExportPreset> &in_preset) {
	String title = in_preset->get_name();
	if (in_preset->is_runnable()) {
		title += " (" + TTR("Runnable") + ")";
	}
	list->add_item(title, in_preset->get_platform()->get_logo());
}

void ExportPresetSidebar::select_preset(int in_index) {
	list->select(in_index);
}

void ExportPresetSidebar::deselect_all() {
	list->deselect_all();
}

void ExportPresetSidebar::set_preset_actions_enabled(bool in_enabled) {
	duplicate_button->set_disabled(!in_enabled);
	delete_button->set_disabled(!in_enabled);
}

int ExportPresetSidebar::get_current() const {
	return list->get_current();
}

int ExportPresetSidebar::get_preset_count() const {
	return list->get_item_count();
}

bool ExportPresetSidebar::has_current() const {
	return get_current() >= 0 && get_current() < get_preset_count();
}

void ExportPresetSidebar::_edit_picked(int in_index) {
	host->edit_preset(in_index);
}

void ExportPresetSidebar::_delete_confirmed() {
	host->delete_current_preset();
}

void ExportPresetSidebar::_edit_last_preset() {
	host->reload_preset_list();
	host->edit_preset(EditorExport::get_singleton()->get_export_preset_count() - 1);
}

void ExportPresetSidebar::_add_preset(int in_platform) {
	const Ref<EditorExportPlatform> platform = EditorExport::get_singleton()->get_export_platform(in_platform);
	Ref<EditorExportPreset> preset = platform->create_preset();
	RETURN_IF(preset.is_null());

	preset->set_name(export_preset_rules::numbered_name(platform->get_name(), _export_preset_names()));
	_make_runnable_if_first(preset);
	EditorExport::get_singleton()->add_export_preset(preset);
	_edit_last_preset();
}

void ExportPresetSidebar::_duplicate_preset() {
	const Ref<EditorExportPreset> source = host->get_current_preset();
	if (source.is_null()) {
		return;
	}

	Ref<EditorExportPreset> copy = source->get_platform()->create_preset();
	RETURN_IF(copy.is_null());

	copy->set_name(export_preset_rules::copied_name(source->get_name(), _export_preset_names()));
	_make_runnable_if_first(copy);
	_copy_resource_settings(source, copy);
	_copy_patch_settings(source, copy);
	copy->set_custom_features(source->get_custom_features());
	_copy_encryption_settings(source, copy);
	for (const KeyValue<StringName, Variant> &value : source->get_values()) {
		copy->set(value.key, value.value);
	}

	EditorExport::get_singleton()->add_export_preset(copy);
	_edit_last_preset();
}

void ExportPresetSidebar::_ask_to_delete() {
	const Ref<EditorExportPreset> preset = host->get_current_preset();
	if (preset.is_null()) {
		return;
	}
	delete_confirm->set_text(vformat(TTR("Delete preset '%s'?"), preset->get_name()));
	delete_confirm->popup_centered();
}

int ExportPresetSidebar::_position_under(const Point2 &in_point) const {
	if (in_point != EXPORT_KEYBOARD_POINT) {
		return list->get_item_at_position(in_point, true);
	}
	return list->is_anything_selected() ? list->get_selected_items()[0] : -1;
}

Control *ExportPresetSidebar::_make_drag_preview(int in_position) const {
	HBoxContainer *preview = heap_new(HBoxContainer);

	TextureRect *logo = heap_new(TextureRect);
	logo->set_texture(list->get_item_icon(in_position));
	preview->add_child(logo);

	Label *title = export_widgets::make_focusable_label();
	title->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED); // The user typed this name.
	title->set_text(list->get_item_text(in_position));
	preview->add_child(title);
	return preview;
}

Variant ExportPresetSidebar::get_drag_data_fw(const Point2 &in_point, Control *in_from) {
	const int position = _position_under(in_point);
	if (position < 0) {
		return Variant();
	}

	list->set_drag_preview(_make_drag_preview(position));
	Dictionary dragged;
	dragged["type"] = "export_preset";
	dragged["preset"] = position;
	return dragged;
}

bool ExportPresetSidebar::can_drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from) const {
	const Dictionary dragged = in_data_arg;
	if (!dragged.has("type") || String(dragged["type"]) != "export_preset") {
		return false;
	}
	// Below the last item there is no position, yet a preset may still go there.
	if (_position_under(in_point) >= 0) {
		return true;
	}
	return in_point == EXPORT_KEYBOARD_POINT || list->is_pos_at_end_of_items(in_point);
}

void ExportPresetSidebar::drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from) {
	if (!can_drop_data_fw(in_point, in_data_arg, in_from)) {
		return;
	}

	const Dictionary dragged = in_data_arg;
	const int from = dragged["preset"];
	const int before = _position_under(in_point);
	if (before == from) {
		return;
	}
	const int to = export_preset_rules::move_destination(from, before);

	const Ref<EditorExportPreset> preset = EditorExport::get_singleton()->get_export_preset(from);
	EditorExport::get_singleton()->remove_export_preset(from);
	EditorExport::get_singleton()->add_export_preset(preset, to);

	host->reload_preset_list();
	host->edit_preset(to >= 0 ? to : get_preset_count() - 1);
}
