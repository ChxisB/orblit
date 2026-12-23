/**************************************************************************/
/*  export_patching_page.h                                                */

#pragma once

#include "editor/export/editor_export_preset.h"
#include "scene/ui/scroll_container.h"

class Button;
class CheckButton;
class ConfirmationDialog;
class EditorFileDialog;
class ExportDialogHost;
class LineEdit;
class SpinBox;
class Tree;
class TreeItem;
class VBoxContainer;

// The "Patching" tab: delta encoding, and the packs a patch is made against.
class ExportPatchingPage final : public ScrollContainer {
	ORBLIT_CLASS(ExportPatchingPage, ScrollContainer);

	ExportDialogHost *host = nullptr;
	CheckButton *delta_encoding = nullptr;
	SpinBox *zstd_level = nullptr;
	SpinBox *min_reduction = nullptr;
	LineEdit *include_filter = nullptr;
	LineEdit *exclude_filter = nullptr;
	Tree *patches = nullptr;
	Button *add_button = nullptr;
	EditorFileDialog *pack_picker = nullptr;
	ConfirmationDialog *erase_confirm = nullptr;
	// The patch that the file picker or the confirmation is about.
	int patch_index = -1;
	// Set while the filters are typed, so a reload leaves the caret alone.
	bool typing_filters = false;

	void _build_delta_settings(VBoxContainer *in_column);
	void _build_delta_filters(VBoxContainer *in_column);
	void _build_patch_list(VBoxContainer *in_column);
	void _build_patch_popups();

	void _show_delta_settings(const Ref<EditorExportPreset> &in_preset);
	void _show_patches(const Ref<EditorExportPreset> &in_preset);

	void _delta_encoding_toggled(bool in_pressed);
	void _zstd_level_changed(double in_value);
	void _min_reduction_changed(double in_value);
	void _include_filter_changed(const String &in_filter);
	void _exclude_filter_changed(const String &in_filter);
	void _reload_keeping_filters();

	void _patch_button_clicked(Object *in_item, int in_column, int in_id, int in_mouse_button);
	void _ask_to_erase_patch(const Ref<EditorExportPreset> &in_preset);
	void _patch_edited();
	void _pack_picked(const String &in_path);
	void _erase_confirmed();
	void _add_pack_pressed();

	[[nodiscard]] TreeItem *_patch_at(const Point2 &in_point) const;
	Variant get_drag_data_fw(const Point2 &in_point, Control *in_from);
	bool can_drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from) const;
	void drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from);

protected:
	void _notification(int in_what);

public:
	void show_preset(const Ref<EditorExportPreset> &in_preset);
	void clear_patches();

	ExportPatchingPage(ExportDialogHost *in_host);
};
