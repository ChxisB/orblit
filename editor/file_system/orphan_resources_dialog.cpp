/**************************************************************************/
/*  orphan_resources_dialog.cpp                                           */

#include "core/io/dir_access.h"
#include "core/object/callable_mp.h"
#include "editor/editor_node.h"
#include "editor/file_system/dependency_dialog_support.h"
#include "editor/file_system/dependency_editor.h"
#include "editor/themes/editor_scale.h"
#include "scene/ui/box_container.h"
#include "scene/ui/margin_container.h"
#include "scene/ui/tree.h"

OrphanResourcesDialog::OrphanResourcesDialog() {
	set_title(TTR("Orphan Resource Explorer"));
	set_ok_button_text(TTR("Delete"));
	// The dialog stays open behind the confirmation.
	set_hide_on_ok(false);

	delete_confirm = heap_new(ConfirmationDialog);
	delete_confirm->connect(SCENE_NAME(confirmed), member_callable(this, &OrphanResourcesDialog::_delete_confirm));
	add_child(delete_confirm);

	dep_edit = heap_new(DependencyEditor);
	add_child(dep_edit);

	VBoxContainer *rows = heap_new(VBoxContainer);
	add_child(rows);
	_add_orphan_tree(rows);
}

void OrphanResourcesDialog::_add_orphan_tree(VBoxContainer *in_rows) {
	files = heap_new(Tree);
	files->set_theme_type_variation("TreeTable");
	files->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	files->set_hide_root(true);
	files->set_scroll_hint_mode(Tree::SCROLL_HINT_MODE_BOTTOM);
	files->set_columns(2);
	files->set_column_titles_visible(true);
	files->set_column_title(0, TTR("Resource"));
	files->set_column_title(1, TTR("Owns"));
	files->set_column_expand(0, true);
	files->set_column_expand(1, false);
	files->set_column_custom_minimum_width(1, 100 * EDSCALE);
	for (int i = 0; i < 2; i++) {
		files->set_column_clip_content(i, true);
	}
	files->connect("button_clicked", member_callable(this, &OrphanResourcesDialog::_button_pressed));

	MarginContainer *margin = in_rows->add_margin_child(TTRC("Resources Without Explicit Ownership:"), files, true);
	margin->set_theme_type_variation("NoBorderHorizontalWindow");
	margin->set_v_size_flags(Control::SIZE_EXPAND_FILL);
}

void OrphanResourcesDialog::show() {
	refresh();
	popup_centered_ratio(0.4);
}

void OrphanResourcesDialog::refresh() {
	EditorFileSystemDirectory *root = EditorFileSystem::get_singleton()->get_filesystem();
	HashSet<String> used;
	DependencyDialogs::for_each_file(root, [&used](EditorFileSystemDirectory *in_folder, int in_index) {
		for (const String &dependency : in_folder->get_file_deps(in_index)) {
			used.insert(dependency);
		}
	});

	files->clear();
	_add_orphans(root, used, files->create_item());
}

void OrphanResourcesDialog::_add_orphans(EditorFileSystemDirectory *in_folder, const HashSet<String> &in_used, TreeItem *in_parent) {
	if (!in_folder) {
		return;
	}
	for (int i = 0; i < in_folder->get_subdir_count(); i++) {
		_add_orphan_folder(in_folder->get_subdir(i), in_used, in_parent);
	}
	for (int i = 0; i < in_folder->get_file_count(); i++) {
		if (!in_used.has(in_folder->get_file_path(i))) {
			_add_orphan_file(in_folder, i, in_parent);
		}
	}
}

void OrphanResourcesDialog::_add_orphan_folder(EditorFileSystemDirectory *in_folder, const HashSet<String> &in_used, TreeItem *in_parent) {
	TreeItem *item = files->create_item(in_parent);
	item->set_text(0, in_folder->get_name());
	item->set_icon(0, files->get_theme_icon(CACHED_NAME("folder"), CACHED_NAME("FileDialog")));
	_add_orphans(in_folder, in_used, item);
	if (!item->get_first_child()) {
		heap_delete(item);
	}
}

void OrphanResourcesDialog::_add_orphan_file(EditorFileSystemDirectory *in_folder, int in_index, TreeItem *in_parent) {
	TreeItem *item = files->create_item(in_parent);
	item->set_cell_mode(0, TreeItem::CELL_MODE_CHECK);
	item->set_editable(0, true);
	item->set_text(0, in_folder->get_file(in_index));
	item->set_icon(0, EditorNode::get_singleton()->get_class_icon(in_folder->get_file_type(in_index)));
	item->set_metadata(0, in_folder->get_file_path(in_index));

	const int owned = in_folder->get_file_deps(in_index).size();
	item->set_text(1, itos(owned));
	if (owned) {
		item->add_button(1, files->get_editor_theme_icon(CACHED_NAME("GuiVisibilityVisible")), -1, false, TTR("Show Dependencies"));
	}
}

void OrphanResourcesDialog::ok_pressed() {
	paths.clear();
	_find_to_delete(files->get_root(), paths);
	if (paths.is_empty()) {
		return;
	}
	delete_confirm->set_text(vformat(TTR("Permanently delete %d item(s)? (No undo!)"), paths.size()));
	delete_confirm->popup_centered();
}

void OrphanResourcesDialog::_find_to_delete(TreeItem *in_item, List<String> &r_paths) const {
	for (TreeItem *item = in_item; item; item = item->get_next()) {
		if (item->get_cell_mode(0) == TreeItem::CELL_MODE_CHECK && item->is_checked(0)) {
			r_paths.push_back(item->get_metadata(0));
		}
		_find_to_delete(item->get_first_child(), r_paths);
	}
}

void OrphanResourcesDialog::_delete_confirm() {
	const Ref<DirAccess> directory = DirAccess::create(DirAccess::ACCESS_RESOURCES);
	for (const String &path : paths) {
		directory->remove(path);
		EditorFileSystem::get_singleton()->update_file(path);
	}
	refresh();
}

void OrphanResourcesDialog::_button_pressed(Object *in_item, int in_column, int in_id, MouseButton in_button) {
	if (in_button == MouseButton::LEFT) {
		dep_edit->edit(Object::cast_to<TreeItem>(in_item)->get_metadata(0));
	}
}
