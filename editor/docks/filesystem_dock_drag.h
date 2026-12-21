/**************************************************************************/
/*  filesystem_dock_drag.h                                                */

#pragma once

#include "core/containers/vector.h"
#include "core/string/ustring.h"

// Rules for dragging files, folders and favorites in the file system dock.
namespace FileSystemDockDrag {

// Whether a drag holds favorites, and if so whether it holds nothing else.
enum class FavoriteDrag {
	NONE,
	ALL,
	MIXED,
};

[[nodiscard]] FavoriteDrag classify_favorite_drag(int in_favorite_count, int in_other_count);

// The kinds of tree rows a favorite can be dropped on.
enum class DropRow {
	FAVORITES_HEADING,
	FAVORITE,
	RESOURCES_ROOT,
	OTHER,
};

// Favorites go in the list, so a drop is only allowed where it picks a place in it. The section
// is the part of the row under the pointer: -1 for its upper edge, 0 for the middle, 1 for its
// lower edge. The heading takes drops below it and the project root takes drops above it.
[[nodiscard]] bool accepts_favorite_drop(DropRow in_row, int in_section);

// Index in the favorites where dropped favorites are inserted, before any dragged one is removed.
[[nodiscard]] int favorite_insert_position(DropRow in_row, const Vector<String> &in_favorites, const String &in_row_path, int in_section);

// The favorites after the dragged ones moved to the position. The dragged ones keep their order.
[[nodiscard]] Vector<String> moved_favorites(Vector<String> in_favorites, const Vector<String> &in_dragged, int in_position);

// A folder cannot be dropped into itself or into one of its own subfolders.
[[nodiscard]] bool drops_folder_into_itself(const String &in_target_folder, const Vector<String> &in_dragged);

// Where files dropped on a row of the tree go: a folder, or into the favorites.
struct FolderTarget {
	String folder;
	bool favorites = false;
};

[[nodiscard]] FolderTarget tree_drop_target(bool in_is_favorites_heading, bool in_is_favorite, int in_section, const String &in_row_path);

// The tree shows a folder by its own name. This is the text of the row of the folder that holds the
// path, where res:// keeps its full name.
[[nodiscard]] String parent_row_text(const String &in_path);

} // namespace FileSystemDockDrag
