/**************************************************************************/
/*  filesystem_dock_tree.cpp                                              */

#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/resource_loader.h"
#include "core/object/callable_mp.h"
#include "editor/docks/filesystem_breadcrumbs.h"
#include "editor/docks/filesystem_dock.h"
#include "editor/docks/filesystem_foot.h"
#include "editor/editor_string_names.h"
#include "editor/inspector/editor_resource_preview.h"
#include "editor/settings/editor_settings.h"
#include "scene/ui/slider.h"

namespace {

struct SplitPaths {
	Vector<String> files;
	Vector<String> folders;
};

[[nodiscard]] SplitPaths split_files_and_folders(const Vector<String> &in_paths) {
	SplitPaths split;
	for (const String &path : in_paths) {
		(path.ends_with("/") ? split.folders : split.files).push_back(path);
	}
	return split;
}

// Keeps the order of the list and drops the entries that are gone from the project.
[[nodiscard]] Vector<String> existing_favorites(const Vector<String> &in_favorites) {
	const Ref<DirAccess> access = DirAccess::create(DirAccess::ACCESS_RESOURCES);
	Vector<String> kept;
	for (const String &favorite : in_favorites) {
		if (access->dir_exists(favorite) || access->file_exists(favorite)) {
			kept.push_back(favorite);
		}
	}
	return kept;
}

// A folder goes first and its last child is visited before its first child.
void collect_uncollapsed(TreeItem *in_item, Vector<String> &out_paths) {
	if (!in_item->is_collapsed() && in_item->get_child_count() > 0) {
		const Variant path = in_item->get_metadata(0);
		if (path) {
			out_paths.push_back(path);
		}
	}
	for (int i = in_item->get_child_count() - 1; i >= 0; i--) {
		collect_uncollapsed(in_item->get_child(i), out_paths);
	}
}

struct NavigationTarget {
	String path;
	bool is_directory = false;
	bool exists = true;
};

[[nodiscard]] NavigationTarget find_navigation_target(const String &in_path) {
	NavigationTarget target;
	target.path = in_path;
	if (in_path.is_empty()) {
		target.path = "res://";
		target.is_directory = true;
		return target;
	}
	if (in_path == "Favorites") {
		return target;
	}
	const Ref<DirAccess> access = DirAccess::create(DirAccess::ACCESS_RESOURCES);
	if (access->dir_exists(in_path)) {
		target.is_directory = true;
		if (!in_path.ends_with("/")) {
			target.path += "/";
		}
	} else {
		target.exists = access->file_exists(in_path);
	}
	return target;
}

// Folder rows end in a slash. The row of a file is found by the name after a slash.
void select_tree_entry(TreeItem *in_folder_item, const NavigationTarget &in_target) {
	const String suffix = in_target.is_directory ? in_target.path.trim_suffix("/").get_file() + "/" : "/" + in_target.path.get_file();
	TreeItem *item = in_target.is_directory ? in_folder_item : in_folder_item->get_first_child();
	for (; item; item = item->get_next()) {
		if (item->get_metadata(0).operator String().ends_with(suffix)) {
			item->select(0);
			return;
		}
	}
}

} // namespace

Ref<Texture2D> FileSystemDock::_get_tree_item_icon(bool in_is_valid, const String &in_file_type, const String &in_icon_path) const {
	if (!in_icon_path.is_empty()) {
		const Ref<Texture2D> custom_icon = ResourceLoader::load(in_icon_path);
		if (custom_icon.is_valid()) {
			return custom_icon;
		}
	}
	if (!in_is_valid) {
		return get_editor_theme_icon(CACHED_NAME("ImportFail"));
	}
	return get_editor_theme_icon(has_theme_icon(in_file_type, EditorStringName(EditorIcons)) ? StringName(in_file_type) : CACHED_NAME("File"));
}

void FileSystemDock::_color_folder_item(TreeItem *in_item, const String &in_path) {
	// An unknown color name is skipped. Looking it up would add it as black.
	if (assigned_folder_colors.has(in_path) && folder_colors.has(assigned_folder_colors[in_path])) {
		const Color custom_color = folder_colors[assigned_folder_colors[in_path]];
		in_item->set_icon_modulate(0, editor_is_dark_icon_and_font ? custom_color : custom_color * ITEM_COLOR_SCALE);
		in_item->set_custom_bg_color(0, Color(custom_color, editor_is_dark_icon_and_font ? ITEM_ALPHA_MIN : ITEM_ALPHA_MAX));
		return;
	}

	TreeItem *parent = in_item->get_parent();
	if (!parent) {
		return;
	}
	const Color parent_bg_color = parent->get_custom_bg_color(0);
	if (parent_bg_color == Color()) {
		in_item->set_icon_modulate(0, get_theme_color(CACHED_NAME("folder_icon_color"), CACHED_NAME("FileDialog")));
		return;
	}
	const bool parent_is_colored = assigned_folder_colors.has(parent->get_metadata(0));
	in_item->set_custom_bg_color(0, parent_is_colored ? parent_bg_color.darkened(ITEM_BG_DARK_SCALE) : parent_bg_color);
	in_item->set_icon_modulate(0, parent->get_icon_modulate(0));
}

void FileSystemDock::_describe_folder_item(TreeItem *in_item, EditorFileSystemDirectory *in_dir, DirAccess *in_access) {
	const String path = in_dir->get_path();
	if (in_dir->get_name().is_empty()) {
		project_label = FileSystemBreadcrumbs::get_project_label();
		in_item->set_text(0, project_label);
	} else {
		in_item->set_text(0, in_dir->get_name());
	}
	FileSystemTree::set_file_count(in_item, in_dir->get_file_count());
	in_item->set_structured_text_bidi_override(0, TextSystem::STRUCTURED_TEXT_FILE);
	in_item->set_icon(0, get_editor_theme_icon(CACHED_NAME("Folder")));
	if (in_access->is_link(path)) {
		in_item->set_icon_overlay(0, get_editor_theme_icon(CACHED_NAME("LinkOverlay")));
		in_item->set_tooltip_text(0, vformat(TTR("Link to: %s"), in_access->read_link(path)));
	}
	in_item->set_selectable(0, true);
	in_item->set_metadata(0, path);
}

List<FileInfo> FileSystemDock::_collect_tree_files(EditorFileSystemDirectory *in_dir) const {
	List<FileInfo> files_to_show;
	for (int i = 0; i < in_dir->get_file_count(); i++) {
		const String file_type = in_dir->get_file_type(i);
		if (_is_file_type_disabled_by_feature_profile(file_type)) {
			continue;
		}
		FileInfo info;
		info.name = in_dir->get_file(i);
		info.type = file_type;
		info.icon_path = in_dir->get_file_icon_path(i);
		info.import_broken = !in_dir->get_file_import_is_valid(i);
		info.modified_time = in_dir->get_file_modified_time(i);
		files_to_show.push_back(info);
	}
	sort_file_info_list(files_to_show, file_sort);
	return files_to_show;
}

void FileSystemDock::_add_tree_file_item(TreeItem *in_folder_item, const FileInfo &in_info, const TreeFileContext &in_context) {
	const String folder_path = in_folder_item->get_metadata(0);
	const String file_path = folder_path.path_join(in_info.name);

	TreeItem *item = tree->create_item(in_folder_item);
	item->set_text(0, in_info.name);
	item->set_structured_text_bidi_override(0, TextSystem::STRUCTURED_TEXT_FILE);
	item->set_icon(0, _get_tree_item_icon(!in_info.import_broken, in_info.type, in_info.icon_path));
	if (in_context.access->is_link(file_path)) {
		item->set_icon_overlay(0, get_editor_theme_icon(CACHED_NAME("LinkOverlay")));
		// TRANSLATORS: This is a tooltip for a file that is a symbolic link to another file.
		item->set_tooltip_text(0, vformat(TTR("Link to: %s"), in_context.access->read_link(file_path)));
	}
	item->set_icon_max_width(0, in_context.icon_size);

	const Color folder_bg_color = in_folder_item->get_custom_bg_color(0);
	if (assigned_folder_colors.has(folder_path)) {
		item->set_custom_bg_color(0, folder_bg_color.darkened(ITEM_BG_DARK_SCALE));
	} else if (folder_bg_color != Color()) {
		item->set_custom_bg_color(0, folder_bg_color);
	}

	item->set_metadata(0, file_path);
	item->set_accept_children(false);
	if (current_path == file_path || in_context.selected_paths.has(file_path)) {
		item->select(0, current_path == file_path);
	}
	if (main_scene_path == file_path) {
		item->set_custom_color(0, get_theme_color(CACHED_NAME("accent_color"), EditorStringName(Editor)));
	}
	EditorResourcePreview::get_singleton()->queue_resource_preview(file_path, member_callable(this, &FileSystemDock::_tree_thumbnail_done).bind(tree_update_id, item->get_instance_id()));
}

void FileSystemDock::_create_tree(TreeItem *in_parent, EditorFileSystemDirectory *in_dir_arg, const Vector<String> &in_uncollapsed_paths, const Vector<String> &in_selected_paths) {
	TreeItem *folder_item = tree->create_item(in_parent);
	const String folder_path = in_dir_arg->get_path();
	if (in_dir_arg->get_name().is_empty()) {
		resources_item = folder_item;
	}

	const Ref<DirAccess> access = DirAccess::create(DirAccess::ACCESS_RESOURCES);
	_color_folder_item(folder_item, folder_path);
	_describe_folder_item(folder_item, in_dir_arg, access.ptr());
	folder_map[folder_path] = folder_item;

	const bool is_current = current_path == folder_path;
	if (is_current || in_selected_paths.has(folder_path) || (display_mode != DISPLAY_MODE_TREE_ONLY && current_path.get_base_dir() == folder_path)) {
		folder_item->select(0, is_current);
	}
	folder_item->set_collapsed(!in_uncollapsed_paths.has(folder_path));

	const int subdir_count = in_dir_arg->get_subdir_count();
	const bool reversed = file_sort == FileSortOption::FILE_SORT_NAME_REVERSE;
	for (int step = 0; step < subdir_count; step++) {
		_create_tree(folder_item, in_dir_arg->get_subdir(reversed ? subdir_count - 1 - step : step), in_uncollapsed_paths, in_selected_paths);
	}

	if (display_mode != DISPLAY_MODE_TREE_ONLY) {
		if (folder_path.get_base_dir() == current_path.get_base_dir()) {
			folder_item->select(0);
		}
		return;
	}

	TreeFileContext context;
	context.access = access.ptr();
	context.icon_size = get_theme_constant(CACHED_NAME("class_icon_size"), EditorStringName(Editor));
	context.selected_paths = in_selected_paths;
	for (const FileInfo &info : _collect_tree_files(in_dir_arg)) {
		_add_tree_file_item(folder_item, info, context);
	}
}

Vector<String> FileSystemDock::get_uncollapsed_paths() const {
	Vector<String> paths;
	TreeItem *root = tree->get_root();
	if (!root) {
		return paths;
	}
	if (!favorites_item->is_collapsed()) {
		paths.push_back(favorites_item->get_metadata(0));
	}
	// The folders come right after the favorites.
	TreeItem *folders = root->get_first_child()->get_next();
	if (folders) {
		collect_uncollapsed(folders, paths);
	}
	return paths;
}

void FileSystemDock::_create_favorites_item(TreeItem *in_root, const Vector<String> &in_uncollapsed_paths) {
	favorites_item = tree->create_item(in_root);
	favorites_item->set_icon(0, get_editor_theme_icon(CACHED_NAME("Favorites")));
	favorites_item->set_text(0, TTRC("Favorites"));
	favorites_item->set_auto_translate_mode(0, AUTO_TRANSLATE_MODE_ALWAYS);
	favorites_item->set_metadata(0, "Favorites");
	favorites_item->set_collapsed(!in_uncollapsed_paths.has("Favorites"));
}

FileSystemDock::FavoriteLook FileSystemDock::_get_favorite_look(const String &in_favorite) const {
	const Ref<Texture2D> folder_icon = get_editor_theme_icon(CACHED_NAME("Folder"));
	const Color default_color = get_theme_color(CACHED_NAME("folder_icon_color"), CACHED_NAME("FileDialog"));

	FavoriteLook look;
	if (in_favorite == "res://") {
		look.text = FileSystemBreadcrumbs::get_project_label();
		look.icon = folder_icon;
		look.color = default_color;
	} else if (in_favorite.ends_with("/")) {
		look.text = in_favorite.substr(0, in_favorite.length() - 1).get_file();
		look.icon = folder_icon;
		look.color = FileSystemDock::get_dir_icon_color(in_favorite, default_color);
	} else {
		int index = 0;
		EditorFileSystemDirectory *dir = EditorFileSystem::get_singleton()->find_file(in_favorite, &index);
		look.text = in_favorite.get_file();
		look.icon = dir ? _get_tree_item_icon(dir->get_file_import_is_valid(index), dir->get_file_type(index), dir->get_file_icon_path(index)) : get_editor_theme_icon(CACHED_NAME("File"));
		look.color = Color(1, 1, 1);
	}
	return look;
}

void FileSystemDock::_add_favorite_item(const String &in_favorite) {
	const FavoriteLook look = _get_favorite_look(in_favorite);
	TreeItem *item = tree->create_item(favorites_item);
	item->set_text(0, look.text);
	item->set_icon(0, look.icon);
	item->set_icon_modulate(0, look.color);
	item->set_icon_max_width(0, get_theme_constant(CACHED_NAME("class_icon_size"), EditorStringName(Editor)));
	item->set_tooltip_text(0, in_favorite == "res://" ? look.text : FileSystemBreadcrumbs::get_shown_path(in_favorite));
	item->set_selectable(0, true);
	item->set_metadata(0, in_favorite);
	item->set_accept_children(false);

	if (in_favorite == main_scene_path) {
		item->set_custom_color(0, get_theme_color(CACHED_NAME("accent_color"), EditorStringName(Editor)));
	}
	// A folder has no preview.
	if (!in_favorite.ends_with("/")) {
		EditorResourcePreview::get_singleton()->queue_resource_preview(in_favorite, member_callable(this, &FileSystemDock::_tree_thumbnail_done).bind(tree_update_id, item->get_instance_id()));
	}
}

void FileSystemDock::_update_tree(const Vector<String> &in_uncollapsed_paths, bool in_uncollapse_root, bool in_scroll_to_selected, const Vector<String> &in_override_selection) {
	const Vector<String> previous_selection = in_override_selection.is_empty() ? _tree_get_selected(false) : in_override_selection;

	tree->clear();
	tree_update_id++;
	updating_tree = true;
	TreeItem *root = tree->create_item();
	root->set_accept_children(false);
	folder_map.clear();
	_create_favorites_item(root, in_uncollapsed_paths);

	const Vector<String> saved_favorites = EditorSettings::get_singleton()->get_favorites();
	const Vector<String> favorite_paths = existing_favorites(saved_favorites);
	if (favorite_paths.size() != saved_favorites.size()) {
		EditorSettings::get_singleton()->set_favorites(favorite_paths);
		// Setting favorites causes the tree to update, so continuing is redundant.
		updating_tree = false;
		return;
	}
	for (const String &favorite : favorite_paths) {
		if (favorite.begins_with("res://")) {
			_add_favorite_item(favorite);
		}
	}

	Vector<String> uncollapsed_paths = in_uncollapsed_paths;
	if (in_uncollapse_root && !uncollapsed_paths.has("res://")) {
		uncollapsed_paths.push_back("res://");
	}
	_create_tree(root, EditorFileSystem::get_singleton()->get_filesystem(), uncollapsed_paths, previous_selection);
	if (!searched_tokens.is_empty()) {
		_update_filtered_items();
	}
	if (in_scroll_to_selected) {
		tree->ensure_cursor_is_visible();
	}
	updating_tree = false;
}

bool FileSystemDock::_update_filtered_items(TreeItem *in_tree_item) {
	TreeItem *item = in_tree_item ? in_tree_item : tree->get_root();
	RETURN_VALUE_IF_NULL(item, false);

	bool child_is_visible = false;
	for (TreeItem *child = item->get_first_child(); child; child = child->get_next()) {
		child_is_visible = _update_filtered_items(child) || child_is_visible;
	}

	if (searched_tokens.is_empty()) {
		item->set_visible(true);
		// The hidden root above res:// and the favorites stays open.
		item->set_collapsed(item != tree->get_root() && !uncollapsed_paths_before_search.has(item->get_metadata(0)));
		return true;
	}

	if (child_is_visible) {
		item->set_collapsed(false);
	}
	const bool is_pinned = item == resources_item || item == favorites_item;
	const bool is_visible = child_is_visible || is_pinned || _matches_all_search_tokens(item->get_text(0));
	item->set_visible(is_visible);
	return is_visible;
}

void FileSystemDock::_show_tree_only_mode(const Vector<String> &in_selected_paths) {
	button_toggle_display_mode->set_button_icon(get_editor_theme_icon(CACHED_NAME("Panels1")));
	tree->show();
	tree->set_v_size_flags(SIZE_EXPAND_FILL);
	tree->set_theme_type_variation("");
	toolbar2_hbc->set_visible(!horizontal);
	if (horizontal) {
		tree->set_scroll_hint_mode(touches_bottom ? Tree::SCROLL_HINT_MODE_TOP : Tree::SCROLL_HINT_MODE_BOTH);
		tree_mc->set_theme_type_variation("NoBorderHorizontal");
	} else {
		tree->set_scroll_hint_mode(Tree::SCROLL_HINT_MODE_TOP);
		tree_mc->set_theme_type_variation("NoBorderBottomPanel");
	}
	button_file_list_display_mode->hide();
	thumbnail_size_slider->hide();
	foot->hide();

	_update_tree(get_uncollapsed_paths(), false, true, in_selected_paths);
	file_list_vb->hide();
}

void FileSystemDock::_show_split_mode(const Vector<String> &in_selected_paths) {
	const bool is_vertical = display_mode == DISPLAY_MODE_VSPLIT;
	split_box->set_vertical(is_vertical);
	split_box->set_split_offset(is_vertical ? split_box_offset_v : split_box_offset_h);
	button_toggle_display_mode->set_button_icon(get_editor_theme_icon(is_vertical ? CACHED_NAME("Panels2") : CACHED_NAME("Panels2Alt")));

	tree->show();
	tree->set_v_size_flags(SIZE_EXPAND_FILL);
	tree->set_theme_type_variation("TreeSecondary");
	tree->set_scroll_hint_mode(Tree::SCROLL_HINT_MODE_DISABLED);
	tree_mc->set_theme_type_variation("");
	files->set_scroll_hint_mode(ItemList::SCROLL_HINT_MODE_DISABLED);

	toolbar2_hbc->hide();
	button_file_list_display_mode->show();
	file_list_vb->show();
	foot->show();

	if (old_display_mode != DISPLAY_MODE_TREE_ONLY) {
		tree->ensure_cursor_is_visible();
		// The earlier updates may have run before the dock was in the stage, so icons can be broken.
		update_all();
		return;
	}
	// Folders stay selected in the tree. Files move to the list.
	const SplitPaths split = split_files_and_folders(in_selected_paths);
	_update_tree(get_uncollapsed_paths(), false, true, split.folders);
	_update_file_list(!split.files.is_empty(), split.files);
}

void FileSystemDock::_update_display_mode(bool in_force) {
	if (!in_force && old_display_mode == display_mode) {
		return;
	}

	// Keep the selection when the mode changes.
	Vector<String> selected_paths;
	if (old_display_mode != display_mode && old_display_mode != DISPLAY_MODE_VSPLIT) {
		selected_paths = get_selected_paths();
	}
	if (display_mode == DISPLAY_MODE_TREE_ONLY) {
		_show_tree_only_mode(selected_paths);
	} else {
		_show_split_mode(selected_paths);
	}
	old_display_mode = display_mode;
}

void FileSystemDock::_navigate_to_path(const String &in_path, bool in_select_in_favorites, bool in_grab_focus) {
	const NavigationTarget target = find_navigation_target(in_path);
	if (!target.exists) {
		RETURN_AFTER_ERROR_MSG(vformat("Cannot navigate to '%s' as it has not been found in the file system!", in_path));
	}

	current_path = target.path;
	_update_path_row();
	_push_to_history();

	String folder_key = target.path.get_base_dir();
	if (folder_key != "res://") {
		folder_key += "/";
	}
	TreeItem **folder_slot = folder_map.getptr(folder_key);
	if (!folder_slot) {
		return;
	}
	TreeItem *folder_item = *folder_slot;

	// A target folder stays folded. Every folder above the target opens.
	TreeItem *open_from = target.path == folder_key ? folder_item->get_parent() : folder_item;
	for (TreeItem *ancestor = open_from; ancestor; ancestor = ancestor->get_parent()) {
		ancestor->set_collapsed(false);
	}

	tree->deselect_all();
	if (display_mode == DISPLAY_MODE_TREE_ONLY) {
		select_tree_entry(folder_item, target);
		if (in_grab_focus) {
			tree->grab_focus(true);
		}
	} else {
		folder_item->select(0);
		_update_file_list(false);
		if (in_grab_focus) {
			files->grab_focus(true);
		}
	}
	tree->ensure_cursor_is_visible();
}
