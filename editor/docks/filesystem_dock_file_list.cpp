/**************************************************************************/
/*  filesystem_dock_file_list.cpp                                         */

#include "core/object/callable_mp.h"
#include "editor/docks/filesystem_breadcrumbs.h"
#include "editor/docks/filesystem_dock.h"
#include "editor/editor_string_names.h"
#include "editor/inspector/editor_resource_preview.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "scene/ui/slider.h"

namespace {

// Theme icon names of a thumbnail size class.
struct ThumbnailIcons {
	const char *folder;
	const char *file;
	const char *broken_file;
};

constexpr ThumbnailIcons MEDIUM_THUMBNAILS = { "FolderMediumThumb", "FileMediumThumb", "FileDeadMediumThumb" };
constexpr ThumbnailIcons BIG_THUMBNAILS = { "FolderBigThumb", "FileBigThumb", "FileDeadBigThumb" };

// Largest thumbnail size that still uses the medium icons.
constexpr int MEDIUM_THUMBNAIL_LIMIT = 64;

// Search results stop here, so a broad search cannot freeze the dock.
constexpr int MAX_SEARCH_RESULTS = 10000;

// The folders of a directory in display order.
Vector<int> subdir_order(int in_count, bool in_reversed) {
	Vector<int> order;
	for (int n = 0; n < in_count; n++) {
		order.push_back(in_reversed ? in_count - 1 - n : n);
	}
	return order;
}

void copy_file_details(FileInfo &out_info, const EditorFileSystemDirectory *in_directory, int in_index) {
	out_info.type = in_directory->get_file_type(in_index);
	out_info.icon_path = in_directory->get_file_icon_path(in_index);
	out_info.import_broken = !in_directory->get_file_import_is_valid(in_index);
	out_info.modified_time = in_directory->get_file_modified_time(in_index);
}

} // namespace

Color FileSystemDock::_folder_item_color(const Color &in_color, const Color &in_default) const {
	// Colored folders are brightened on a light theme, so they stay readable.
	const bool brighten = !editor_is_dark_icon_and_font && in_color != in_default;
	return brighten ? in_color * ITEM_COLOR_SCALE : in_color;
}

bool FileSystemDock::_search_accepts(const String &in_text) {
	return searched_tokens.is_empty() || _matches_all_search_tokens(in_text);
}

int FileSystemDock::_add_folder_item(const String &in_text, const String &in_path, const Ref<Texture2D> &in_icon) {
	files->add_item(in_text, in_icon, true);
	const int item_index = files->get_item_count() - 1;
	files->set_item_metadata(item_index, in_path);
	return item_index;
}

void FileSystemDock::_set_up_file_list_layout(FileListState &io_state) {
	const int thumbnail_size = thumbnail_size_setting * EDSCALE;
	const int class_icon_size = get_theme_constant(CACHED_NAME("class_icon_size"), EditorStringName(Editor));
	io_state.use_thumbnails = file_list_display_mode == FILE_LIST_DISPLAY_THUMBNAILS;

	if (io_state.use_thumbnails) {
		files->set_theme_type_variation("FileTiles");
		files->set_max_columns(0);
		files->set_icon_mode(ItemList::ICON_MODE_TOP);
		files->set_fixed_column_width(thumbnail_size * 3 / 2);
		files->set_max_text_lines(2);
		files->set_fixed_icon_size(Size2(thumbnail_size, thumbnail_size));
		files->set_fixed_tag_icon_size(Size2(class_icon_size, class_icon_size));

		const ThumbnailIcons &icons = thumbnail_size < MEDIUM_THUMBNAIL_LIMIT ? MEDIUM_THUMBNAILS : BIG_THUMBNAILS;
		io_state.folder_icon = get_editor_theme_icon(icons.folder);
		io_state.file_thumbnail = get_editor_theme_icon(icons.file);
		io_state.broken_file_thumbnail = get_editor_theme_icon(icons.broken_file);
	} else {
		files->set_theme_type_variation("ItemListSecondary");
		files->set_icon_mode(ItemList::ICON_MODE_LEFT);
		files->set_max_columns(1);
		files->set_max_text_lines(1);
		files->set_fixed_column_width(0);
		files->set_fixed_icon_size(Size2(class_icon_size, class_icon_size));
		io_state.folder_icon = get_theme_icon(CACHED_NAME("folder"), CACHED_NAME("FileDialog"));
	}

	thumbnail_size_slider->set_visible(io_state.use_thumbnails);
	io_state.default_folder_color = get_theme_color(CACHED_NAME("folder_icon_color"), CACHED_NAME("FileDialog"));
}

void FileSystemDock::_collect_favorite_entries(const FileListState &in_state, List<FileInfo> &out_list) {
	for (const String &favorite : EditorSettings::get_singleton()->get_favorites()) {
		if (!favorite.begins_with("res://")) {
			continue;
		}

		if (favorite == "res://") {
			const String label = FileSystemBreadcrumbs::get_project_label();
			if (_search_accepts(label)) {
				_add_folder_item(label, favorite, in_state.folder_icon);
			}
		} else if (favorite.ends_with("/")) {
			const String folder_name = favorite.substr(0, favorite.length() - 1).get_file();
			if (_search_accepts(folder_name)) {
				const int item_index = _add_folder_item(folder_name, favorite, in_state.folder_icon);
				files->set_item_icon_modulate(item_index, _folder_item_color(get_dir_icon_color(favorite, in_state.default_folder_color), in_state.default_folder_color));
			}
		} else {
			FileInfo file_info;
			file_info.name = favorite.get_file();
			file_info.path = favorite;
			int index;
			if (const EditorFileSystemDirectory *directory = EditorFileSystem::get_singleton()->find_file(favorite, &index)) {
				copy_file_details(file_info, directory, index);
			} else {
				// A favorite that the file system no longer knows is shown as a broken file.
				file_info.type = "";
				file_info.import_broken = true;
				file_info.modified_time = 0;
			}
			if (_search_accepts(file_info.name)) {
				out_list.push_back(file_info);
			}
		}
	}
}

void FileSystemDock::_add_subfolder_items(FileListState &io_state, const String &in_directory, EditorFileSystemDirectory *in_efd) {
	// A folder without its own color takes the one of the folder it sits in.
	const Color inherited_color = get_dir_icon_color(in_directory, io_state.default_folder_color);

	if (in_directory != "res://") {
		String parent = in_directory.get_base_dir();
		if (parent != "res://" && !parent.ends_with("/")) {
			parent += "/";
		}
		const int up_index = _add_folder_item("..", parent, io_state.folder_icon);
		files->set_item_selectable(up_index, false);
		files->set_item_icon_modulate(up_index, _folder_item_color(inherited_color, io_state.default_folder_color));
	}

	for (const int subdir_index : subdir_order(in_efd->get_subdir_count(), file_sort == FileSortOption::FILE_SORT_NAME_REVERSE)) {
		const String folder_name = in_efd->get_subdir(subdir_index)->get_name();
		const String folder_path = in_directory.path_join(folder_name) + "/";
		const Color folder_color = assigned_folder_colors.has(folder_path) && folder_colors.has(assigned_folder_colors[folder_path]) ? folder_colors[assigned_folder_colors[folder_path]] : inherited_color;

		const int item_index = _add_folder_item(folder_name, folder_path, io_state.folder_icon);
		files->set_item_icon_modulate(item_index, _folder_item_color(folder_color, io_state.default_folder_color));
		if (io_state.previous_selection.has(folder_path)) {
			files->select(item_index, false);
			io_state.valid_selection.insert(item_index);
		}
	}
}

bool FileSystemDock::_collect_directory_entries(FileListState &io_state, List<FileInfo> &out_list) {
	String directory = current_path;
	if (!directory.begins_with("res://")) {
		directory = "res://" + directory;
	}
	if (directory.ends_with("/") && directory != "res://") {
		directory = directory.substr(0, directory.length() - 1);
	}

	EditorFileSystem *file_system = EditorFileSystem::get_singleton();
	EditorFileSystemDirectory *efd = file_system->get_filesystem_path(directory);
	if (!efd) {
		// The current path names a file, so its folder is listed and the file is focused.
		directory = current_path.get_base_dir();
		io_state.file_to_focus = current_path.get_file();
		efd = file_system->get_filesystem_path(directory);
	}
	if (!efd) {
		return false;
	}

	if (!searched_tokens.is_empty()) {
		_search(file_system->get_filesystem(), &out_list, MAX_SEARCH_RESULTS);
		return true;
	}

	if (display_mode == DISPLAY_MODE_TREE_ONLY || always_show_folders) {
		_add_subfolder_items(io_state, directory, efd);
	}
	for (int i = 0; i < efd->get_file_count(); i++) {
		FileInfo file_info;
		file_info.name = efd->get_file(i);
		file_info.path = directory.path_join(file_info.name);
		copy_file_details(file_info, efd, i);
		out_list.push_back(file_info);
	}
	return true;
}

void FileSystemDock::_add_file_list_item(FileListState &io_state, const FileInfo &in_info, bool in_keep_selection) {
	const Ref<Texture2D> type_icon = _get_tree_item_icon(!in_info.import_broken, in_info.type, in_info.icon_path);
	const Ref<Texture2D> thumbnail = in_info.import_broken ? io_state.broken_file_thumbnail : io_state.file_thumbnail;
	String tooltip = FileSystemBreadcrumbs::get_shown_path(in_info.path);
	if (in_info.import_broken) {
		tooltip += "\n" + TTR("Status: Import of file failed. Please fix file and reimport manually.");
	}

	const int item_index = _add_folder_item(in_info.name, in_info.path, io_state.use_thumbnails ? thumbnail : type_icon);
	if (io_state.use_thumbnails) {
		files->set_item_tag_icon(item_index, type_icon);
	}
	if (in_info.path == main_scene_path) {
		files->set_item_custom_fg_color(item_index, get_theme_color(CACHED_NAME("accent_color"), EditorStringName(Editor)));
	}
	if (!in_info.import_broken) {
		EditorResourcePreview::get_singleton()->queue_resource_preview(in_info.path, member_callable(this, &FileSystemDock::_file_list_thumbnail_done).bind(item_index, in_info.name));
	}

	if (io_state.previous_selection.has(in_info.path)) {
		files->select(item_index, false);
		if (current_path == in_info.path) {
			files->set_current(item_index);
		}
		io_state.valid_selection.insert(item_index);
	}
	if (!in_keep_selection && !io_state.file_to_focus.is_empty() && in_info.name == io_state.file_to_focus) {
		files->select(item_index, true);
		files->ensure_current_is_visible();
	}

	for (const String &source : in_info.sources) {
		tooltip += "\nSource: " + source;
	}
	files->set_item_tooltip(item_index, tooltip);
}

void FileSystemDock::_update_file_list(bool in_keep_selection, const Vector<String> &in_override_selection) {
	FileListState state;
	if (in_keep_selection) {
		state.previous_selection = in_override_selection.is_empty() ? _file_list_get_selected() : in_override_selection;
	}

	files->clear();
	_update_path_row();
	_set_up_file_list_layout(state);

	List<FileInfo> file_list;
	if (current_path == "Favorites") {
		_collect_favorite_entries(state, file_list);
	} else if (!_collect_directory_entries(state, file_list)) {
		return;
	}

	sort_file_info_list(file_list, file_sort);
	for (const FileInfo &info : file_list) {
		_add_file_list_item(state, info, in_keep_selection);
	}

	// One of the kept selections has to be the current item.
	if (files->get_current() == -1 && !state.valid_selection.is_empty()) {
		files->set_current(*state.valid_selection.begin());
	}
	_update_foot();
}
