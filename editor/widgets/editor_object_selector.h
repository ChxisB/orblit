/**************************************************************************/
/*  editor_object_selector.h                                              */

#pragma once

#include "scene/ui/button.h"
#include "scene/ui/label.h"
#include "scene/ui/popup_menu.h"
#include "scene/ui/texture_rect.h"

class EditorSelectionHistory;
class HBoxContainer;
class MarginContainer;
class PanelContainer;
class VBoxContainer;

class EditorObjectSelector : public Button {
	ORBLIT_CLASS(EditorObjectSelector, Button);

	EditorSelectionHistory *history = nullptr;

	MarginContainer *main_mc = nullptr;
	PanelContainer *icon_chip = nullptr;
	TextureRect *current_object_icon = nullptr;
	Label *current_object_label = nullptr;
	HBoxContainer *kind_row = nullptr;
	Label *kind_label = nullptr;
	Label *class_label = nullptr;
	TextureRect *sub_objects_icon = nullptr;
	PopupMenu *sub_objects_menu = nullptr;

	Vector<ObjectID> objects;

	void _show_popup();
	void _id_pressed(int in_idx_arg);
	void _about_to_show();
	void _add_children_to_popup(Object *in_obj, int in_depth = 0);
	void _add_names(HBoxContainer *in_parent);
	void _fit_class();
	void _show_kind(const Object *in_object);
	void _apply_theme();

protected:
	void _notification(int in_what);

public:
	virtual Size2 get_minimum_size() const override;

	void update_path();
	void clear_path();
	void enable_path();

	EditorObjectSelector(EditorSelectionHistory *in_history_arg);
};
