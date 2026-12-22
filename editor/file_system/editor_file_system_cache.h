/**************************************************************************/
/*  editor_file_system_cache.h                                            */

#pragma once

#include "core/containers/vector.h"
#include "core/io/resource_uid.h"
#include "core/string/string_name.h"
#include "core/string/ustring.h"

struct EditorFileSystemScriptClass {
	String name;
	String extends;
	String icon_path;
	bool is_tool = false;
	bool is_abstract = false;
};

// What the cache file remembers about one file between two editor sessions.
struct EditorFileSystemCacheEntry {
	ResourceUID::ID uid = ResourceUID::INVALID_ID;
	StringName type;
	String resource_script_class;
	Vector<String> deps;
	uint64_t modification_time = 0;

	bool import_valid = false;
	uint64_t import_modification_time = 0;
	String import_md5;
	String import_group_file;
	Vector<String> import_dest_paths;

	EditorFileSystemScriptClass class_info;
};

// The cache is a text file. A line starting with "::" opens a directory. Every other
// line describes a file of the open directory. Columns are separated by "::".
namespace EditorFileSystemCache {

[[nodiscard]] String directory_line(const String &path, uint64_t modified_time);
[[nodiscard]] String file_line(const String &file_name, const EditorFileSystemCacheEntry &entry);

[[nodiscard]] bool is_directory_line(const String &line);

// Both readers return false for a line that is not of their kind or is cut short.
[[nodiscard]] bool read_directory_line(const String &line, String &r_path);
[[nodiscard]] bool read_file_line(const String &line, const String &directory, String &r_path, EditorFileSystemCacheEntry &r_entry);

} // namespace EditorFileSystemCache
