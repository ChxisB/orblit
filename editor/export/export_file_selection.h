/**************************************************************************/
/*  export_file_selection.h                                               */

#pragma once

#include "editor/export/editor_export_preset.h"

class EditorFileSystemDirectory;

// Which project files an export carries, from the preset's mode and filters.
namespace ExportFileSelection {

// Every file under the folder, except plain text files.
void add_all(EditorFileSystemDirectory *in_dir, HashSet<String> &r_paths);

// The files that a preset with choices per file does not remove.
void add_customized(const Ref<EditorExportPreset> &in_preset, EditorFileSystemDirectory *in_dir, EditorExportPreset::FileExportMode in_mode, HashSet<String> &r_paths);

// The file and everything it loads, directly or not.
void add_with_dependencies(const String &in_path, HashSet<String> &r_paths);

// Adds or removes the project files that match a comma separated filter.
void apply_filter(HashSet<String> &r_paths, const String &in_filter, bool in_exclude);

struct FilteredCaches {
	Vector<uint8_t> extension_list;
	Vector<uint8_t> global_class_list;
	Vector<uint8_t> uids;
};

// The project lists the engine reads at start, cut down to the exported files.
FilteredCaches filtered_caches(const HashSet<String> &in_paths);

} // namespace ExportFileSelection
