/**************************************************************************/
/*  editor_quick_open_rules.h                                             */

#pragma once

#include "core/math/vector2i.h"
#include "core/os/keyboard.h"
#include "core/string/ustring.h"

// The parts of the Quick Open dialog that need no widgets, so tests can reach them.
namespace QuickOpenRules {

// A match is a start and a length in the whole path. These cut it to the folder or to the file name,
// which the results draw as separate labels. A length of zero or less means nothing to mark.
[[nodiscard]] Vector2i get_folder_highlight(const Vector2i &in_match, int in_dir_index);
[[nodiscard]] Vector2i get_file_name_highlight(const Vector2i &in_match, int in_dir_index);

// Where a navigation key takes the selection. Other keys leave it where it is.
[[nodiscard]] int step_list_selection(Key in_key, int in_index, int in_count);
[[nodiscard]] int step_grid_selection(Key in_key, int in_index, int in_count, int in_columns);

[[nodiscard]] bool is_scene_file(const String &in_path);

} // namespace QuickOpenRules
