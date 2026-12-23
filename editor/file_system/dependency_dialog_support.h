/**************************************************************************/
/*  dependency_dialog_support.h                                           */

#pragma once

#include "core/containers/local_vector.h"
#include "core/string/string_name.h"
#include "core/string/ustring.h"
#include "editor/file_system/editor_file_system.h"

class Control;
class EditorFileDialog;
class MarginContainer;

namespace DependencyDialogs {

// A project setting that holds a resource path.
struct PathSetting {
	StringName name;
	String path;
};

// Every path setting of the project, with UIDs resolved.
[[nodiscard]] LocalVector<PathSetting> read_path_settings();

// Opens the dialog near the missing file and limits it to files of its type.
void setup_replacement_search(EditorFileDialog *in_dialog, const String &in_file, const String &in_type);

// Adds a growing margin that draws its content without a border.
MarginContainer *add_borderless_margin(Control *in_parent);

// Visits every file below a folder. Subfolders come before the folder's own files.
template <typename Visitor>
void for_each_file(EditorFileSystemDirectory *in_folder, const Visitor &in_visit) {
	if (!in_folder) {
		return;
	}
	for (int i = 0; i < in_folder->get_subdir_count(); i++) {
		for_each_file(in_folder->get_subdir(i), in_visit);
	}
	for (int i = 0; i < in_folder->get_file_count(); i++) {
		in_visit(in_folder, i);
	}
}

} // namespace DependencyDialogs
