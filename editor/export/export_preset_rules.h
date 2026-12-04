/**************************************************************************/
/*  export_preset_rules.h                                                 */

#pragma once

#include "core/containers/list.h"
#include "core/containers/rb_set.h"
#include "core/string/ustring.h"

// The export dialog's decisions about names, lists and paths, kept apart from
// its widgets so that they can be tested.
namespace export_preset_rules {

// The base name, then "base 2", "base 3" and so on, whichever is free first.
[[nodiscard]] String numbered_name(const String &in_base, const Vector<String> &in_taken);

// The name with " (copy)" added as often as it takes to be free.
[[nodiscard]] String copied_name(const String &in_name, const Vector<String> &in_taken);

// The preset to show once another is gone. Negative when none is left.
[[nodiscard]] int selection_after_delete(int in_deleted, int in_count_before);

// Where an item lands when it is dropped in front of the item at `in_before`.
// Taking it out first moves every later item up by one.
[[nodiscard]] int move_destination(int in_from, int in_before);

// Each line of a platform's problem report as a list item.
[[nodiscard]] String bulleted(const String &in_lines);

[[nodiscard]] bool is_valid_encryption_key(const String &in_key);

// Swaps in the platform's first extension when the path has one it can't write.
[[nodiscard]] String keep_listed_extension(const String &in_path, const List<String> &in_extensions);

[[nodiscard]] String default_file_name(const String &in_stem, const List<String> &in_extensions);

// The platform's features, the preset's comma separated ones and the float
// precision of this build.
[[nodiscard]] RBSet<String> collect_features(const List<String> &in_platform_features, const String &in_custom);

[[nodiscard]] String joined_features(const RBSet<String> &in_features);

// Whether the resource tree offers a file of this type.
[[nodiscard]] bool lists_resource_type(const String &in_type, bool in_scenes_only);

} // namespace export_preset_rules
