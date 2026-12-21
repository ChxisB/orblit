/**************************************************************************/
/*  filesystem_dock_drag.cpp                                              */

#include "filesystem_dock_drag.h"

namespace FileSystemDockDrag {

FavoriteDrag classify_favorite_drag(int in_favorite_count, int in_other_count) {
	if (in_favorite_count == 0) {
		return FavoriteDrag::NONE;
	}
	return in_other_count == 0 ? FavoriteDrag::ALL : FavoriteDrag::MIXED;
}

bool accepts_favorite_drop(DropRow in_row, int in_section) {
	switch (in_row) {
		case DropRow::FAVORITES_HEADING:
			return in_section == 1;
		case DropRow::FAVORITE:
			return true;
		case DropRow::RESOURCES_ROOT:
			return in_section == -1;
		case DropRow::OTHER:
			break;
	}
	return false;
}

int favorite_insert_position(DropRow in_row, const Vector<String> &in_favorites, const String &in_row_path, int in_section) {
	if (in_row == DropRow::FAVORITES_HEADING) {
		return 0;
	}
	if (in_row == DropRow::RESOURCES_ROOT) {
		return in_favorites.size();
	}
	return in_favorites.find(in_row_path) + (in_section == 1 ? 1 : 0);
}

Vector<String> moved_favorites(Vector<String> in_favorites, const Vector<String> &in_dragged, int in_position) {
	// Dragged favorites that sat before the position shift it up once they are taken out.
	Vector<int> old_places;
	int shift = 0;
	for (const String &dragged : in_dragged) {
		const int old_place = in_favorites.find(dragged);
		old_places.push_back(old_place);
		if (old_place < in_position) {
			shift++;
		}
	}
	old_places.sort();
	for (int i = 0; i < old_places.size(); i++) {
		in_favorites.remove_at(old_places[i] - i);
	}

	int insert_at = in_position - shift;
	for (const String &dragged : in_dragged) {
		in_favorites.insert(insert_at++, dragged);
	}
	return in_favorites;
}

bool drops_folder_into_itself(const String &in_target_folder, const Vector<String> &in_dragged) {
	const String target = in_target_folder.ends_with("/") ? in_target_folder : in_target_folder + "/";
	for (const String &dragged : in_dragged) {
		if (dragged.ends_with("/") && target.begins_with(dragged)) {
			return true;
		}
	}
	return false;
}

FolderTarget tree_drop_target(bool in_is_favorites_heading, bool in_is_favorite, int in_section, const String &in_row_path) {
	FolderTarget target;
	if ((in_is_favorites_heading && in_section >= 0) || in_is_favorite) {
		target.favorites = true;
		return target;
	}

	const bool on_row = in_section == 0 || in_section == 2;
	if (on_row) {
		// Dropped on a file, the folder that holds it takes the drop.
		target.folder = in_row_path.ends_with("/") ? in_row_path : in_row_path.get_base_dir();
	} else if (in_row_path != "res://") {
		// Between two rows, the drop goes to the folder that holds the row.
		target.folder = in_row_path.trim_suffix("/").get_base_dir();
	}
	return target;
}

String parent_row_text(const String &in_path) {
	String folder = in_path.substr(0, in_path.rfind_char('/') + 1);
	if (folder.size() > String("res://").size()) {
		// Drop the trailing slash, then keep the last name.
		folder = folder.left(folder.size() - 2);
		folder = folder.substr(folder.rfind_char('/') + 1);
	}
	return folder;
}

} // namespace FileSystemDockDrag
