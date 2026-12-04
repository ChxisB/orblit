/**************************************************************************/
/*  groups_editor.h                                                       */

#pragma once

#include "scene/ui/dialogs.h"

class Button;
class CheckBox;
class CheckButton;
class EditorValidationPanel;
class Label;
class LineEdit;
class PopupMenu;
class Tree;
class TreeItem;

class GroupsEditor : public VBoxContainer {
	ORBLIT_CLASS(GroupsEditor, VBoxContainer);

	const String GLOBAL_GROUP_PREFIX = "global_group/";

	bool updating_tree = false;
	bool updating_groups = false;
	bool groups_dirty = false;
	bool update_groups_and_tree_queued = false;

	LocalVector<Entity *> selection;
	Entity *scene_root_node = nullptr;
	Stage *scene_tree = nullptr;

	ConfirmationDialog *add_group_dialog = nullptr;
	LineEdit *add_group_name = nullptr;
	LineEdit *add_group_description = nullptr;
	CheckButton *global_group_button = nullptr;
	EditorValidationPanel *add_validation_panel = nullptr;

	ConfirmationDialog *rename_group_dialog = nullptr;
	LineEdit *rename_group = nullptr;
	CheckBox *rename_check_box = nullptr;
	EditorValidationPanel *rename_validation_panel = nullptr;

	ConfirmationDialog *remove_group_dialog = nullptr;
	CheckBox *remove_check_box = nullptr;
	Label *remove_label = nullptr;

	PopupMenu *menu = nullptr;

	VBoxContainer *holder = nullptr;
	LineEdit *filter = nullptr;
	Button *add = nullptr;
	Tree *tree = nullptr;
	Label *select_a_node = nullptr;

	HashMap<ObjectID, HashMap<StringName, bool>> scene_groups_cache;
	HashMap<StringName, bool> scene_groups_for_caching;

	HashMap<StringName, bool> scene_groups;
	HashMap<StringName, String> global_groups;

	void _update_scene_groups(const ObjectID &in_id_arg);
	void _cache_scene_groups(const ObjectID &in_id_arg);

	void _show_add_group_dialog();
	void _show_rename_group_dialog();
	void _show_remove_group_dialog();

	void _check_add();
	void _check_rename();
	void _validate_name(const String &in_name_arg, EditorValidationPanel *in_validation_panel);

	void _update_tree();

	void _update_groups();
	void _load_scene_groups(Entity *in_node_arg);

	void _add_scene_group(const String &in_name_arg);
	void _rename_scene_group(const String &in_old_name, const String &in_new_name);
	void _remove_scene_group(const String &in_name_arg);

	bool _has_group(const String &in_name_arg);
	void _set_group_checked(const String &in_name_arg, bool in_checked);

	void _confirm_add();
	void _confirm_rename();
	void _confirm_delete();

	void _item_edited();
	void _item_mouse_selected(const Vector2 &in_pos_arg, MouseButton in_mouse_button);
	void _modify_group(Object *in_item, int in_column, int in_id_arg, MouseButton in_mouse_button);
	void _menu_id_pressed(int in_id_arg);

	void _update_groups_and_tree();
	void _queue_update_groups_and_tree();

	void _groups_gui_input(Ref<InputEvent> in_event);

	void _node_removed(Entity *in_node_arg);

	void _add_to_group(const StringName &in_name_arg, bool in_persist, const Array &in_nodes);
	void _remove_from_group(const StringName &in_name_arg, const Array &in_nodes);
	void _get_group_mask(const StringName &in_name_arg, Array &out_nodes, bool in_invert);
	bool _can_edit(const StringName &in_group_arg);

protected:
	void _notification(int in_what);
	static void register_members();

public:
	enum ModifyButton {
		DELETE_GROUP,
		COPY_GROUP,
		RENAME_GROUP,
		CONVERT_GROUP,
	};

	void set_selection(const Vector<Entity *> &in_nodes);

	GroupsEditor();
};
