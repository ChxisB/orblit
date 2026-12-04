/**************************************************************************/
/*  group_settings_editor.h                                               */

#pragma once

#include "scene/ui/dialogs.h"

class CheckBox;
class EditorFileSystemDirectory;
class EditorValidationPanel;
class FileSystemDock;
class Label;
class Tree;

class GroupSettingsEditor : public VBoxContainer {
	ORBLIT_CLASS(GroupSettingsEditor, VBoxContainer);

	const String GLOBAL_GROUP_PREFIX = "global_group/";
	const StringName group_changed = "group_changed";

	HashMap<StringName, String> groups_cache;

	bool updating_groups = false;

	AcceptDialog *message = nullptr;
	Tree *tree = nullptr;
	LineEdit *group_name = nullptr;
	LineEdit *group_description = nullptr;
	Button *add_button = nullptr;

	ConfirmationDialog *remove_dialog = nullptr;
	CheckBox *remove_check_box = nullptr;
	Label *remove_label = nullptr;

	ConfirmationDialog *rename_group_dialog = nullptr;
	LineEdit *rename_group = nullptr;
	CheckBox *rename_check_box = nullptr;
	EditorValidationPanel *rename_validation_panel = nullptr;

	void _show_remove_dialog();
	void _show_rename_dialog();

	String _check_new_group_name(const String &in_name_arg);
	void _check_rename();

	void _add_group();
	void _add_group(const String &in_name_arg, const String &in_description);

	void _modify_references(const StringName &in_name_arg, const StringName &in_new_name, bool in_is_rename);

	void _confirm_rename();
	void _confirm_delete();

	void _text_submitted(const String &in_text);
	void _group_name_text_changed(const String &in_name_arg);

	void _item_edited();
	void _item_button_pressed(Object *in_item, int in_column, int in_id_arg, MouseButton in_button);

protected:
	void _notification(int in_what);
	static void register_members();

public:
	LineEdit *get_name_box() const;
	void show_message(const String &in_message);

	void remove_references(const StringName &in_name_arg);
	void rename_references(const StringName &in_old_name, const StringName &in_new_name);

	bool remove_node_references(Entity *in_node_arg, const StringName &in_name_arg);
	bool rename_node_references(Entity *in_node_arg, const StringName &in_old_name, const StringName &in_new_name);

	void update_groups();
	void connect_filesystem_dock_signals(FileSystemDock *in_fs_dock);

	GroupSettingsEditor();
};
