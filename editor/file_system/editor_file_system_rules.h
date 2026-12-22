/**************************************************************************/
/*  editor_file_system_rules.h                                            */

#pragma once

#include "core/containers/hash_set.h"
#include "core/containers/vector.h"
#include "core/string/string_name.h"
#include "core/string/ustring.h"

// Decisions of the editor file system that need no running editor.
namespace EditorFileSystemRules {

struct FileTimes {
	uint64_t source = 0;
	uint64_t import = 0;
};

// The cache is trusted while both times equal the ones on disk.
[[nodiscard]] bool times_differ(const FileTimes &cached, const FileTimes &current);

// True when the file name ends with one of the import extensions. Extensions carry
// their leading dot. Case is ignored.
[[nodiscard]] bool has_import_extension(const String &file_name, const HashSet<String> &import_extensions);

// Loaders know most types. A file they cannot type still gets one when the project
// settings list its extension as a text or other file.
[[nodiscard]] StringName type_or_fallback(const StringName &found, const String &extension, const HashSet<String> &text_extensions, const HashSet<String> &other_extensions);

// True when one of the paths is not on disk.
[[nodiscard]] bool any_missing(const Vector<String> &paths);

} // namespace EditorFileSystemRules
