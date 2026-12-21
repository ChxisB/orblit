/**************************************************************************/
/*  filesystem_dock_move_rules.h                                          */

#pragma once

#include "core/containers/hash_set.h"
#include "core/string/ustring.h"

// The rules for renaming, moving and converting files in the file system dock.
namespace FileSystemDockMove {

enum class NameProblem {
	NONE,
	EMPTY,
	INVALID_CHARACTERS,
	LEADING_DOT,
	UNKNOWN_EXTENSION,
};

// The unknown extension only counts when the new name passes the other checks.
[[nodiscard]] NameProblem classify_new_name(const String &in_name, bool in_unknown_extension);

// A folder path ends in a slash and a file path does not.
[[nodiscard]] String as_move_path(bool in_is_file, const String &in_path);

enum class MoveVerdict {
	PROCEED,
	SAME_PATH,
	RESOURCE_ROOT,
	INTO_ITSELF,
};

// Both paths are normalized by `as_move_path`. A folder path always ends in a slash, so a longer
// sibling name does not count as a folder moved into itself.
[[nodiscard]] MoveVerdict judge_move(const String &in_old_path, const String &in_new_path, bool in_is_file);

// A target that only differs in case is the item itself on a file system that ignores case.
[[nodiscard]] bool name_is_taken(bool in_exists, bool in_case_sensitive, const String &in_new_path, const String &in_old_path);

// Keeps the order of the first set.
[[nodiscard]] HashSet<String> intersect_targets(const HashSet<String> &in_first, const HashSet<String> &in_second);

} // namespace FileSystemDockMove
