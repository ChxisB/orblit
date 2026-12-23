/**************************************************************************/
/*  export_preset_sidebar.h                                               */

#pragma once

#include "editor/export/editor_export_preset.h"
#include "scene/ui/box_container.h"

class Button;
class ConfirmationDialog;
class ExportDialogHost;
class ItemList;
class MenuButton;

// The list of presets and the buttons that add, copy, delete and reorder them.
class ExportPresetSidebar final : public VBoxContainer {
	ORBLIT_CLASS(ExportPresetSidebar, VBoxContainer);

	ExportDialogHost *host = nullptr;
	MenuButton *add_button = nullptr;
	Button *duplicate_button = nullptr;
	Button *delete_button = nullptr;
	ItemList *list = nullptr;
	ConfirmationDialog *delete_confirm = nullptr;

	void _build_header();
	void _build_list();

	void _edit_picked(int in_index);
	void _delete_confirmed();
	void _add_preset(int in_platform);
	void _duplicate_preset();
	void _ask_to_delete();
	void _edit_last_preset();

	[[nodiscard]] int _position_under(const Point2 &in_point) const;
	[[nodiscard]] Control *_make_drag_preview(int in_position) const;
	Variant get_drag_data_fw(const Point2 &in_point, Control *in_from);
	[[nodiscard]] bool can_drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from) const;
	void drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from);

protected:
	void _notification(int in_what);

public:
	// Fills the menu of the Add button.
	void list_platforms();

	void clear_presets();
	void append_preset(const Ref<EditorExportPreset> &in_preset);
	void select_preset(int in_index);
	void deselect_all();
	void set_preset_actions_enabled(bool in_enabled);

	[[nodiscard]] int get_current() const;
	[[nodiscard]] int get_preset_count() const;
	[[nodiscard]] bool has_current() const;

	ExportPresetSidebar(ExportDialogHost *in_host);
};
