/**************************************************************************/
/*  export_resource_tree.h                                                */

#pragma once

#include "editor/export/editor_export_preset.h"
#include "scene/ui/tree.h"

class EditorFileSystemDirectory;
class ExportDialogHost;
class PopupMenu;

// The project's files, checked off for export. A dedicated server preset also
// picks what happens to each one.
class ExportResourceTree final : public Tree {
	ExportDialogHost *host = nullptr;
	PopupMenu *mode_menu = nullptr;
	bool filling = false;

	// Returns false when the folder holds nothing to pick.
	bool _fill_directory(EditorFileSystemDirectory *in_dir, TreeItem *in_item, const Ref<EditorExportPreset> &in_preset);
	void _show_directory(EditorFileSystemDirectory *in_dir, TreeItem *in_item, const Ref<EditorExportPreset> &in_preset);
	[[nodiscard]] bool _add_subdirectories(EditorFileSystemDirectory *in_dir, TreeItem *in_item, const Ref<EditorExportPreset> &in_preset);
	[[nodiscard]] bool _add_files(EditorFileSystemDirectory *in_dir, TreeItem *in_item, const Ref<EditorExportPreset> &in_preset);
	void _add_file(EditorFileSystemDirectory *in_dir, int in_file, TreeItem *in_parent, const Ref<EditorExportPreset> &in_preset);
	void _show_file_mode(TreeItem *in_item, EditorExportPreset::FileExportMode in_mode);
	void _label_file_modes(TreeItem *in_item, EditorExportPreset::FileExportMode in_inherited);
	void _relabel_all();

	void _item_edited();
	void _check_propagated(Object *in_item, int in_column);
	void _popup_requested(bool in_arrow_clicked);
	void _mode_picked(int in_mode);

public:
	// Lists the project under in_preset's export filter. Call after clear().
	void fill(const Ref<EditorExportPreset> &in_preset);
	// Fills without taking the changes to the items as edits by the user.
	void fill_unwatched(const Ref<EditorExportPreset> &in_preset);

	ExportResourceTree(ExportDialogHost *in_host);
};
