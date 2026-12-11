/**************************************************************************/
/*  dependency_editor.h                                                   */

#pragma once

#include "editor/file_system/dependency_rules.h"
#include "scene/ui/dialogs.h"

class EditorFileDialog;
class EditorFileSystemDirectory;
class ItemList;
class LineEdit;
class MarginContainer;
class MenuButton;
class PopupMenu;
class Tree;
class TreeItem;
class VBoxContainer;

// Lists what one resource needs and repoints the files that went missing.
class DependencyEditor : public AcceptDialog {
	ORBLIT_CLASS(DependencyEditor, AcceptDialog);

	enum TreeColumn {
		COLUMN_TYPE,
		COLUMN_NAME,
		COLUMN_PATH,
		COLUMN_COUNT,
	};

	Tree *tree = nullptr;
	Button *fix_button = nullptr;
	LineEdit *filter = nullptr;
	MenuButton *menu_sort = nullptr;
	Label *warning_label = nullptr;
	EditorFileDialog *search = nullptr;

	DependencyEditorSortBy sort_by = DependencyEditorSortBy::PATH;
	// The resource whose dependencies are shown.
	String editing;
	// The dependency that the search dialog is replacing.
	String replacing;
	List<String> missing;

	void _add_heading_row(VBoxContainer *in_rows);
	void _add_filter_row(VBoxContainer *in_rows);
	void _add_dependency_tree(VBoxContainer *in_rows);

	void _update_list();
	void _add_dependency_row(TreeItem *in_root, const String &in_dependency, const Ref<Texture2D> &in_load_icon);
	void _show_in_use_warning();
	void _update_menu_sort();
	void _sort_option_selected(int in_id);

	void _load_pressed(Object *in_item, int in_column, int in_id, MouseButton in_button);
	void _replacement_selected(const String &in_path);
	void _fix_all();
	void _apply_remaps(const HashMap<String, String> &in_remaps);

protected:
	void _notification(int in_what);

public:
	void edit(const String &in_path);
	DependencyEditor();
};

// Lists the files and settings that use one resource.
class DependencyEditorOwners : public AcceptDialog {
	ORBLIT_CLASS(DependencyEditorOwners, AcceptDialog);

	enum FileMenu {
		FILE_MENU_OPEN,
	};

	Label *owners_count = nullptr;
	Label *no_owners_label = nullptr;
	MarginContainer *owners_margin = nullptr;
	ItemList *owners = nullptr;
	PopupMenu *file_options = nullptr;

	void _add_message_labels(VBoxContainer *in_rows);
	void _add_owner_list(VBoxContainer *in_rows);

	void _add_file_owners(const String &in_path);
	void _add_setting_owners(const String &in_path);
	void _show_result(const String &in_path);

	// Empty when the selection cannot be opened together.
	[[nodiscard]] String _get_open_label(const PackedInt32Array &in_selected) const;
	void _list_rmb_clicked(int in_item, const Vector2 &in_position, MouseButton in_button);
	void _empty_clicked(const Vector2 &in_position, MouseButton in_button);
	void _select_file(int in_index);
	void _file_option(int in_option);

public:
	void show(const String &in_path);
	DependencyEditorOwners();
};

// Confirms a removal and shows what would break.
class DependencyRemoveDialog : public ConfirmationDialog {
	ORBLIT_CLASS(DependencyRemoveDialog, ConfirmationDialog);

	Label *text = nullptr;
	ItemList *files_to_delete_list = nullptr;
	VBoxContainer *owners_box = nullptr;
	Tree *owners = nullptr;

	// Every file that goes, mapped to the removed folder holding it, if any.
	HashMap<String, String> all_remove_files;
	Vector<String> dirs_to_delete;
	Vector<String> files_to_delete;

	void _add_file_list(VBoxContainer *in_rows);
	void _add_owner_tree(VBoxContainer *in_rows);

	void _register_removed_folder(EditorFileSystemDirectory *in_folder, const String &in_root);
	void _list_targets();

	[[nodiscard]] Vector<RemovedDependency> _find_broken_dependencies() const;
	void _add_file_owners(Vector<RemovedDependency> &r_broken) const;
	void _add_setting_owners(Vector<RemovedDependency> &r_broken) const;
	void _add_remap_owners(Vector<RemovedDependency> &r_broken) const;

	void _show_prompt(const Vector<RemovedDependency> &in_broken);
	void _build_owner_tree(const Vector<RemovedDependency> &in_broken);
	void _add_dependency_item(const RemovedDependency &in_entry, HashMap<String, TreeItem *> &r_items);
	TreeItem *_add_icon_item(TreeItem *in_parent, const String &in_text, const StringName &in_icon);

	[[nodiscard]] HashMap<String, StringName> _map_path_settings() const;
	void _release_resource(const String &in_path);
	void _move_to_trash(const Vector<String> &in_paths, const StringName &in_removed_signal);
	void _forget_removed_favorites();

	void ok_pressed() override;

	static void register_members();

public:
	void show(const Vector<String> &in_folders, const Vector<String> &in_files);
	DependencyRemoveDialog();
};

// Shown when a resource fails to load because files are missing.
class DependencyErrorDialog : public ConfirmationDialog {
	ORBLIT_CLASS(DependencyErrorDialog, ConfirmationDialog);

	enum ButtonId {
		BUTTON_ID_SEARCH,
		BUTTON_ID_OPEN_DEPS_EDITOR,
	};

	Tree *files = nullptr;
	EditorFileDialog *replacement_file_dialog = nullptr;
	DependencyEditor *deps_editor = nullptr;

	String for_file;
	TreeItem *replacing_item = nullptr;
	bool errors_fixed = false;

	void _add_missing_item(TreeItem *in_root, const String &in_missing, const HashSet<String> &in_owners);
	void _add_referrer_item(TreeItem *in_parent, const String &in_owner);

	void ok_pressed() override;
	void _on_files_button_clicked(TreeItem *in_item, int in_column, int in_id, MouseButton in_button);
	void _search_replacement(TreeItem *in_item);
	void _open_dependency_editor(const String &in_owner);
	void _on_replacement_file_selected(const String &in_path);
	void _check_for_resolved();

public:
	void show(const String &in_for_file, const HashMap<String, HashSet<String>> &in_report);
	DependencyErrorDialog();
};

// Finds the files that no other file uses and deletes the chosen ones.
class OrphanResourcesDialog : public ConfirmationDialog {
	ORBLIT_CLASS(OrphanResourcesDialog, ConfirmationDialog);

	Tree *files = nullptr;
	ConfirmationDialog *delete_confirm = nullptr;
	DependencyEditor *dep_edit = nullptr;
	List<String> paths;

	void _add_orphan_tree(VBoxContainer *in_rows);
	void _add_orphans(EditorFileSystemDirectory *in_folder, const HashSet<String> &in_used, TreeItem *in_parent);
	void _add_orphan_folder(EditorFileSystemDirectory *in_folder, const HashSet<String> &in_used, TreeItem *in_parent);
	void _add_orphan_file(EditorFileSystemDirectory *in_folder, int in_index, TreeItem *in_parent);
	void _find_to_delete(TreeItem *in_item, List<String> &r_paths) const;

	void ok_pressed() override;
	void _delete_confirm();
	void _button_pressed(Object *in_item, int in_column, int in_id, MouseButton in_button);
	void refresh();

public:
	void show();
	OrphanResourcesDialog();
};
