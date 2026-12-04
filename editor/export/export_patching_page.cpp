/**************************************************************************/
/*  export_patching_page.cpp                                              */

#include "export_patching_page.h"

#include "core/config/project_settings.h"
#include "core/object/callable_mp.h"
#include "editor/export/export_dialog_host.h"
#include "editor/export/export_preset_rules.h"
#include "editor/export/export_widgets.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/editor_file_dialog.h"
#include "scene/ui/check_button.h"
#include "scene/ui/dialogs.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/spin_box.h"
#include "scene/ui/tree.h"

#include <zstd.h>

// A keyboard drag has no pointer, so it arrives at this position.
static const Point2 PATCH_KEYBOARD_POINT = Point2(Math::INF, Math::INF);

enum ExportPatchButton {
	PATCH_BUTTON_REMOVE,
	PATCH_BUTTON_BROWSE,
};

ExportPatchingPage::ExportPatchingPage(ExportDialogHost *in_host) {
	host = in_host;
	set_name(TTRC("Patching"));
	VBoxContainer *column = export_widgets::add_scroll_column(this);
	column->set_v_size_flags(Control::SIZE_EXPAND_FILL);

	_build_delta_settings(column);
	_build_delta_filters(column);
	_build_patch_list(column);
	_build_patch_popups();

	add_button = heap_new(Button);
	add_button->set_text(TTRC("Add Pack"));
	add_button->set_h_size_flags(Control::SIZE_SHRINK_CENTER);
	add_button->connect(SCENE_NAME(pressed), member_callable(this, &ExportPatchingPage::_add_pack_pressed));
	column->add_child(add_button);
}

void ExportPatchingPage::_build_delta_settings(VBoxContainer *in_column) {
	delta_encoding = export_widgets::make_check_button(TTRC("Enable Delta Encoding"));
	delta_encoding->set_tooltip_text(TTRC("If checked, any change to a file already present in the base packs will be exported as the difference between the old file and the new file.\n"
										  "Enabling this comes at the cost of longer export times as well as longer load times for patched resources."));
	delta_encoding->connect(SCENE_NAME(toggled), member_callable(this, &ExportPatchingPage::_delta_encoding_toggled));
	in_column->add_child(delta_encoding);

	zstd_level = heap_new(SpinBox);
	zstd_level->set_min(ZSTD_minCLevel());
	zstd_level->set_max(ZSTD_maxCLevel());
	zstd_level->set_step(1);
	zstd_level->set_tooltip_text(
			vformat(TTR("The Zstandard compression level to use when generating delta-encoded patches.\n"
						"Higher positive levels will reduce patch sizes, at the cost of longer export time, but do not affect the time it takes to apply patches.\n"
						"Negative levels will reduce the time it takes to apply patches, at the cost of worse compression.\n"
						"Levels above 19 require more memory both during export and when applying patches, usually for very little benefit.\n"
						"Level 0 will cause Zstandard to use its default compression level, which is currently level %d."),
					ZSTD_CLEVEL_DEFAULT));
	zstd_level->connect(SCENE_NAME(value_changed), member_callable(this, &ExportPatchingPage::_zstd_level_changed));
	in_column->add_margin_child(TTRC("Delta Encoding Compression Level"), zstd_level);

	min_reduction = heap_new(SpinBox);
	min_reduction->set_min(0.0);
	min_reduction->set_max(100.0);
	min_reduction->set_step(1.0);
	min_reduction->set_format("%s%%");
	min_reduction->set_tooltip_text(TTRC("How much smaller, when compared to the new file, a delta-encoded patch needs to be for it to be exported.\n"
										 "If the patch is not at least this much smaller, the new file will be exported as-is."));
	min_reduction->connect(SCENE_NAME(value_changed), member_callable(this, &ExportPatchingPage::_min_reduction_changed));
	in_column->add_margin_child(TTRC("Delta Encoding Minimum Size Reduction"), min_reduction);
}

void ExportPatchingPage::_build_delta_filters(VBoxContainer *in_column) {
	include_filter = export_widgets::make_named_line_edit(TTRC("Delta Encoding Include Filters"));
	include_filter->connect(SCENE_NAME(text_changed), member_callable(this, &ExportPatchingPage::_include_filter_changed));
	in_column->add_margin_child(TTRC("Filters to include files/folders from being delta-encoded\n(comma-separated, e.g: *.gdc, scripts/*)"), include_filter);

	exclude_filter = export_widgets::make_named_line_edit(TTRC("Delta Encoding Exclude Filters"));
	exclude_filter->connect(SCENE_NAME(text_changed), member_callable(this, &ExportPatchingPage::_exclude_filter_changed));
	in_column->add_margin_child(TTRC("Filters to exclude files/folders from being delta-encoded\n(comma-separated, e.g: *.ctex, textures/*)"), exclude_filter);
}

void ExportPatchingPage::_build_patch_list(VBoxContainer *in_column) {
	patches = heap_new(Tree);
	patches->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	patches->set_custom_minimum_size(Size2(1, 75 * EDSCALE));
	patches->set_hide_root(true);
	patches->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	patches->set_theme_type_variation("TreeSecondary");
	patches->connect("button_clicked", member_callable(this, &ExportPatchingPage::_patch_button_clicked));
	patches->connect("item_edited", member_callable(this, &ExportPatchingPage::_patch_edited));
	SET_DRAG_FORWARDING_GCD(patches, ExportPatchingPage);
	patches->set_edit_checkbox_cell_only_when_checkbox_is_pressed(true);
	in_column->add_margin_child(TTRC("Base Packs:"), patches, true);
}

void ExportPatchingPage::_build_patch_popups() {
	pack_picker = heap_new(EditorFileDialog);
	pack_picker->add_filter("*.opack", TTRC("Orblit Project Pack"));
	pack_picker->add_filter("*.aab", TTRC("Android App Bundle"));
	pack_picker->add_filter("*.apk", TTRC("Android Package"));
	pack_picker->set_access(EditorFileDialog::ACCESS_FILESYSTEM);
	pack_picker->set_file_mode(EditorFileDialog::FILE_MODE_OPEN_FILE);
	pack_picker->connect("file_selected", member_callable(this, &ExportPatchingPage::_pack_picked));
	add_child(pack_picker);

	erase_confirm = heap_new(ConfirmationDialog);
	erase_confirm->set_ok_button_text(TTRC("Delete"));
	erase_confirm->connect(SCENE_NAME(confirmed), member_callable(this, &ExportPatchingPage::_erase_confirmed));
	add_child(erase_confirm);
}

void ExportPatchingPage::_notification(int in_what) {
	if (in_what == NOTIFICATION_THEME_CHANGED) {
		add_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("Add")));
	}
}

void ExportPatchingPage::show_preset(const Ref<EditorExportPreset> &in_preset) {
	_show_delta_settings(in_preset);
	_show_patches(in_preset);
}

void ExportPatchingPage::_show_delta_settings(const Ref<EditorExportPreset> &in_preset) {
	const bool enabled = in_preset->is_patch_delta_encoding_enabled();
	delta_encoding->set_pressed(enabled);
	zstd_level->set_editable(enabled);
	zstd_level->set_value(in_preset->get_patch_delta_zstd_level());
	min_reduction->set_editable(enabled);
	min_reduction->set_value(in_preset->get_patch_delta_min_reduction() * 100);
	include_filter->set_editable(enabled);
	exclude_filter->set_editable(enabled);
	if (!typing_filters) {
		include_filter->set_text(in_preset->get_patch_delta_include_filter());
		exclude_filter->set_text(in_preset->get_patch_delta_exclude_filter());
	}
}

void ExportPatchingPage::_show_patches(const Ref<EditorExportPreset> &in_preset) {
	patches->clear();
	TreeItem *root = patches->create_item();
	const Vector<String> paths = in_preset->get_patches();
	for (int i = 0; i < paths.size(); i++) {
		TreeItem *item = patches->create_item(root);
		item->set_cell_mode(0, TreeItem::CELL_MODE_STRING);
		item->set_editable(0, true);
		item->set_text(0, paths[i].get_file());
		item->set_tooltip_text(0, paths[i]);
		item->set_metadata(0, i);
		item->add_button(0, get_editor_theme_icon(CACHED_NAME("Remove")), PATCH_BUTTON_REMOVE);
		item->add_button(0, get_editor_theme_icon(CACHED_NAME("FileBrowse")), PATCH_BUTTON_BROWSE);
	}
}

void ExportPatchingPage::clear_patches() {
	patches->clear();
}

void ExportPatchingPage::_delta_encoding_toggled(bool in_pressed) {
	if (host->is_filling()) {
		return;
	}
	const Ref<EditorExportPreset> current = host->get_current_preset();
	RETURN_IF(current.is_null());

	current->set_patch_delta_encoding_enabled(in_pressed);
	host->reload_current_preset();
}

void ExportPatchingPage::_zstd_level_changed(double in_value) {
	if (host->is_filling()) {
		return;
	}
	const Ref<EditorExportPreset> current = host->get_current_preset();
	RETURN_IF(current.is_null());

	current->set_patch_delta_zstd_level((int)in_value);
	host->reload_current_preset();
}

void ExportPatchingPage::_min_reduction_changed(double in_value) {
	if (host->is_filling()) {
		return;
	}
	const Ref<EditorExportPreset> current = host->get_current_preset();
	RETURN_IF(current.is_null());

	current->set_patch_delta_min_reduction(in_value / 100.0);
	host->reload_current_preset();
}

void ExportPatchingPage::_include_filter_changed(const String &in_filter) {
	if (host->is_filling()) {
		return;
	}
	const Ref<EditorExportPreset> current = host->get_current_preset();
	RETURN_IF(current.is_null());

	current->set_patch_delta_include_filter(include_filter->get_text());
	_reload_keeping_filters();
}

void ExportPatchingPage::_exclude_filter_changed(const String &in_filter) {
	if (host->is_filling()) {
		return;
	}
	const Ref<EditorExportPreset> current = host->get_current_preset();
	RETURN_IF(current.is_null());

	current->set_patch_delta_exclude_filter(exclude_filter->get_text());
	_reload_keeping_filters();
}

void ExportPatchingPage::_reload_keeping_filters() {
	const ExportScopedFlag typing(typing_filters);
	host->reload_current_preset();
}

void ExportPatchingPage::_patch_button_clicked(Object *in_item, int in_column, int in_id, int in_mouse_button) {
	TreeItem *item = Object::cast_to<TreeItem>(in_item);
	patch_index = item->get_metadata(0);

	const Ref<EditorExportPreset> current = host->get_current_preset();
	RETURN_IF(current.is_null());

	if (in_id == PATCH_BUTTON_REMOVE) {
		_ask_to_erase_patch(current);
	} else {
		pack_picker->popup_file_dialog();
	}
}

void ExportPatchingPage::_ask_to_erase_patch(const Ref<EditorExportPreset> &in_preset) {
	const Vector<String> paths = in_preset->get_patches();
	RETURN_IF_BAD_INDEX(patch_index, paths.size());

	erase_confirm->set_text(vformat(TTR("Delete patch '%s' from list?"), paths[patch_index].get_file()));
	erase_confirm->popup_centered();
}

void ExportPatchingPage::_patch_edited() {
	TreeItem *item = patches->get_edited();
	if (!item) {
		return;
	}
	const Ref<EditorExportPreset> current = host->get_current_preset();
	RETURN_IF(current.is_null());

	const String path = item->get_text(0);
	current->set_patch(item->get_metadata(0), path);
	item->set_tooltip_text(0, path);
}

void ExportPatchingPage::_pack_picked(const String &in_path) {
	const Ref<EditorExportPreset> current = host->get_current_preset();
	RETURN_IF(current.is_null());

	const String relative = ProjectSettings::get_singleton()->get_resource_path().path_to_file(in_path);
	if (patch_index >= current->get_patches().size()) {
		current->add_patch(relative);
	} else {
		current->set_patch(patch_index, relative);
	}
	host->reload_current_preset();
}

void ExportPatchingPage::_erase_confirmed() {
	const Ref<EditorExportPreset> current = host->get_current_preset();
	RETURN_IF(current.is_null());

	if (patch_index < current->get_patches().size()) {
		current->remove_patch(patch_index);
		host->reload_current_preset();
	}
}

void ExportPatchingPage::_add_pack_pressed() {
	const Ref<EditorExportPreset> current = host->get_current_preset();
	RETURN_IF(current.is_null());

	// One past the end, so the picked file is appended.
	patch_index = current->get_patches().size();
	pack_picker->popup_file_dialog();
}

TreeItem *ExportPatchingPage::_patch_at(const Point2 &in_point) const {
	return in_point == PATCH_KEYBOARD_POINT ? patches->get_selected() : patches->get_item_at_position(in_point);
}

Variant ExportPatchingPage::get_drag_data_fw(const Point2 &in_point, Control *in_from) {
	TreeItem *item = _patch_at(in_point);
	if (!item) {
		return Variant();
	}

	Label *preview = export_widgets::make_focusable_label();
	preview->set_text(item->get_text(0));
	patches->set_drag_preview(preview);

	Dictionary dragged;
	dragged["type"] = "export_patch";
	dragged["patch"] = (int)item->get_metadata(0);
	return dragged;
}

bool ExportPatchingPage::can_drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from) const {
	const Dictionary dragged = in_data_arg;
	if (dragged.get("type", "") != "export_patch" || !_patch_at(in_point)) {
		return false;
	}
	patches->set_drop_mode_flags(Tree::DROP_MODE_INBETWEEN);
	return true;
}

void ExportPatchingPage::drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from) {
	const Dictionary dragged = in_data_arg;
	const int from = dragged["patch"];

	TreeItem *item = _patch_at(in_point);
	if (!item) {
		return;
	}

	const Point2 drop_point = in_point == PATCH_KEYBOARD_POINT ? patches->get_item_rect(item).position : in_point;
	// A drop on the lower half of a row goes after it.
	int before = item->get_metadata(0);
	if (patches->get_drop_section_at_position(drop_point) > 0) {
		before++;
	}
	const int to = export_preset_rules::move_destination(from, before);

	const Ref<EditorExportPreset> current = host->get_current_preset();
	const String path = current->get_patch(from);
	current->remove_patch(from);
	current->add_patch(path, to);
	host->reload_current_preset();
}
