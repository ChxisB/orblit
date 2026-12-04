/**************************************************************************/
/*  editor_dir_dialog.h                                                   */

#pragma once

#include "scene/ui/dialogs.h"

class DirectoryCreateDialog;
class EditorFileSystemDirectory;
class Tree;
class TreeItem;

class EditorDirDialog : public ConfirmationDialog {
	ORBLIT_CLASS(EditorDirDialog, ConfirmationDialog);

	DirectoryCreateDialog *makedialog = nullptr;

	Button *makedir = nullptr;
	Button *copy = nullptr;
	HashSet<String> opened_paths;
	String new_dir_path;
	String base_directory_path;

	Tree *tree = nullptr;
	bool updating = false;

	void _item_collapsed(Object *in_item);
	void _item_activated();
	void _update_dir(const Color &in_default_folder_color, const Dictionary &in_assigned_folder_colors, const HashMap<String, Color> &in_folder_colors, bool in_is_dark_icon_and_font, TreeItem *in_item, EditorFileSystemDirectory *in_dir_arg, const String &in_select_path = String());

	void _make_dir();
	void _make_dir_confirm(const String &in_path, const String &in_base_dir);

	void _copy_pressed();
	void ok_pressed() override;

	bool must_reload = false;

protected:
	void _notification(int in_what);
	static void register_members();

public:
	void config(const Vector<String> &in_paths);
	void reload(const String &in_path = "");

	EditorDirDialog();
};
