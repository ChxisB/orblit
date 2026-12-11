/**************************************************************************/
/*  stage_dialog.h                                                        */

#pragma once

#include "core/containers/local_vector.h"
#include "scene/ui/dialogs.h"

class CheckButton;
class FilterLineEdit;
class StageEditor;
class TextureRect;

// Asks the user for one entity of the edited scene.
class StageDialog : public ConfirmationDialog {
	ORBLIT_CLASS(StageDialog, ConfirmationDialog);

	VBoxContainer *content = nullptr;
	FilterLineEdit *filter = nullptr;
	CheckButton *show_all_nodes = nullptr; // Only there to see past `valid_types`.
	StageEditor *tree = nullptr;
	HBoxContainer *allowed_types_hbox = nullptr; // Null while every type is allowed.
	LocalVector<TextureRect *> valid_type_icons;

	void _build_filter_row();
	void _build_tree(Control *in_parent);
	void _build_allowed_types(const Vector<StringName> &in_valid);
	void _add_allowed_type(Control *in_parent, const StringName &in_type);
	void _filter_changed(const String &in_filter);
	void _show_all_nodes_changed(bool in_button_pressed);
	void _selected_changed();
	void _select();
	void _cancel();

protected:
	void _update_valid_type_icons();
	void _notification(int in_what);
	static void register_members();

public:
	void popup_scenetree_dialog(Entity *in_selected_node = nullptr, Entity *in_marked_node = nullptr, bool in_marked_node_selectable = true, bool in_marked_node_children_selectable = true);
	void set_valid_types(const Vector<StringName> &in_valid);

	StageEditor *get_scene_tree() { return tree; }
	LineEdit *get_filter_line_edit();

	StageDialog();
};
