/**************************************************************************/
/*  filesystem_dock_menu.h                                                */

#pragma once

#include "core/containers/hash_set.h"
#include "core/containers/vector.h"
#include "core/string/ustring.h"

// What the context menu of the file system dock needs to know about the selected paths.
namespace FileSystemDockMenu {

struct SelectionTraits {
	bool none = true;
	bool single = false;
	bool all_files = false;
	bool all_folders = false;
	bool all_scenes = true;
	bool all_favorites = true;
	bool all_not_favorites = true;
	// The root folder is neither renamed, moved nor removed. It can be the first or second path.
	bool root_unselected = false;
};

// Folders end in a slash. A scene is a file for which the predicate holds.
template <class IsScene>
[[nodiscard]] SelectionTraits describe_selection(const Vector<String> &in_paths, const Vector<String> &in_favorites, IsScene &&in_is_scene) {
	SelectionTraits traits;
	traits.none = in_paths.is_empty();
	traits.single = in_paths.size() == 1;
	traits.all_files = !traits.none;
	traits.all_folders = !traits.none;
	for (const String &path : in_paths) {
		if (path.ends_with("/")) {
			traits.all_files = false;
		} else {
			traits.all_folders = false;
			traits.all_scenes = traits.all_scenes && in_is_scene(path);
		}
		if (in_favorites.has(path)) {
			traits.all_not_favorites = false;
		} else {
			traits.all_favorites = false;
		}
	}
	traits.root_unselected = !traits.none && in_paths[0] != "res://" && (in_paths.size() <= 1 || in_paths[1] != "res://");
	return traits;
}

// Reimporting needs every path to have the same file extension, and an importable one.
[[nodiscard]] bool share_one_recognized_extension(const Vector<String> &in_paths, const HashSet<String> &in_recognized);

} // namespace FileSystemDockMenu
