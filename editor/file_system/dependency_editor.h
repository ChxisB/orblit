/**************************************************************************/
/*  dependency_editor.h                                                   */

#pragma once

#include "scene/ui/dialogs.h"

class EditorFileDialog;
class EditorFileSystemDirectory;
class ItemList;
class PopupMenu;
class Tree;
class TreeItem;
class VBoxContainer;
class LineEdit;
class MenuButton;

enum class DependencyEditorSortBy {
	TYPE,
	TYPE_REVERSE,
	NAME,
	NAME_REVERSE,
	PATH,
	PATH_REVERSE,
	MAX,
};

enum class Column {
	TYPE,
	NAME,
	PATH,
	MAX,
};

class DependencyEditor : public AcceptDialog {
	ORBLIT_CLASS(DependencyEditor, AcceptDialog);

	Tree *tree = nullptr;
	Button *fixdeps = nullptr;
	Label *warning_label = nullptr;
	LineEdit *filter = nullptr;
	MenuButton *menu_sort = nullptr;

	EditorFileDialog *search = nullptr;

	DependencyEditorSortBy sort_by = DependencyEditorSortBy::PATH;
	String replacing;
	String editing;
	List<String> missing;

	void _fix_and_find(EditorFileSystemDirectory *efsd, HashMap<String, HashMap<String, String>> &candidates);

	void _searched(const String &in_path);
	void _load_pressed(Object *in_item, int in_cell, int in_button, MouseButton in_mouse_button);
	List<String> _filter_deps(const List<String> &in_deps);
	void _fix_all();
	void _update_list();

	void _update_menu_sort();
	void _sort_option_selected(int in_id_arg);
	void _update_file();

protected:
	void _notification(int in_what);

public:
	void edit(const String &in_path);
	DependencyEditor();
};

class DependencyEditorOwners : public AcceptDialog {
	ORBLIT_CLASS(DependencyEditorOwners, AcceptDialog);

	Label *owners_count = nullptr;
	Label *empty = nullptr;
	MarginContainer *owners_mc = nullptr;
	ItemList *owners = nullptr;
	PopupMenu *file_options = nullptr;
	String editing;

	void _fill_owners(EditorFileSystemDirectory *efsd);

	void _list_rmb_clicked(int in_item, const Vector2 &in_pos_arg, MouseButton in_mouse_button_index);
	void _select_file(int in_idx_arg);
	void _empty_clicked(const Vector2 &in_pos_arg, MouseButton in_mouse_button_index);
	void _file_option(int in_option);

private:
	enum FileMenu {
		FILE_MENU_OPEN,
	};

public:
	void show(const String &in_path);
	DependencyEditorOwners();
};

class DependencyRemoveDialog : public ConfirmationDialog {
	ORBLIT_CLASS(DependencyRemoveDialog, ConfirmationDialog);

	Label *text = nullptr;
	Tree *owners = nullptr;
	VBoxContainer *vb_owners = nullptr;
	ItemList *files_to_delete_list = nullptr;

	HashMap<String, String> all_remove_files;
	Vector<String> dirs_to_delete;
	Vector<String> files_to_delete;

	struct RemovedDependency {
		String file;
		String file_type;
		String dependency;
		String dependency_folder;

		bool operator<(const RemovedDependency &in_other) const {
			if (dependency_folder.is_empty() != in_other.dependency_folder.is_empty()) {
				return in_other.dependency_folder.is_empty();
			} else {
				return dependency < in_other.dependency;
			}
		}
	};

	void _find_files_in_removed_folder(EditorFileSystemDirectory *efsd, const String &in_folder);
	void _find_all_removed_dependencies(EditorFileSystemDirectory *efsd, Vector<RemovedDependency> &in_removed);
	void _find_setting_owners_of_removed_files(Vector<RemovedDependency> &in_removed);
	void _find_localization_remaps_of_removed_files(Vector<RemovedDependency> &in_removed);
	void _build_removed_dependency_tree(const Vector<RemovedDependency> &in_removed);
	void _show_files_to_delete_list();

	void ok_pressed() override;

	static void register_members();

public:
	void show(const Vector<String> &in_folders, const Vector<String> &in_files_arg);
	DependencyRemoveDialog();
};

class DependencyErrorDialog : public ConfirmationDialog {
	ORBLIT_CLASS(DependencyErrorDialog, ConfirmationDialog);

	StringName icon_name_fail;
	StringName icon_name_check;

	String for_file;

	TreeItem *replacing_item = nullptr;
	bool errors_fixed = false;

	Tree *files = nullptr;

	EditorFileDialog *replacement_file_dialog = nullptr;
	DependencyEditor *deps_editor = nullptr;

	void ok_pressed() override;

	void _on_files_button_clicked(TreeItem *in_item, int in_column, int in_id_arg, MouseButton in_button);
	void _on_replacement_file_selected(const String &in_path);
	void _check_for_resolved();

public:
	void show(const String &in_for_file, const HashMap<String, HashSet<String>> &in_report);

	DependencyErrorDialog();
};

class OrphanResourcesDialog : public ConfirmationDialog {
	ORBLIT_CLASS(OrphanResourcesDialog, ConfirmationDialog);

	DependencyEditor *dep_edit = nullptr;
	Tree *files = nullptr;
	ConfirmationDialog *delete_confirm = nullptr;
	void ok_pressed() override;

	bool _fill_owners(EditorFileSystemDirectory *efsd, HashMap<String, int> &refs, TreeItem *in_parent);

	List<String> paths;
	void _find_to_delete(TreeItem *in_item, List<String> &out_paths);
	void _delete_confirm();
	void _button_pressed(Object *in_item, int in_column, int in_id_arg, MouseButton in_button);

	void refresh();

public:
	void show();
	OrphanResourcesDialog();
};
