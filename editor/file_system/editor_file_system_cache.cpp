/**************************************************************************/
/*  editor_file_system_cache.cpp                                          */

#include "editor_file_system_cache.h"

namespace {

// Script class data sits in one column, split again by this separator.
constexpr const char *SUB_COLUMN = "<>";
constexpr const char *PATH_LIST_SEPARATOR = "<*>";
constexpr const char *COLUMN = "::";

// The file name, type, uid, two times, validity, group file and class column come first.
// The deps column is last and may hold the column separator itself.
constexpr int COLUMN_COUNT = 9;
constexpr int CLASS_SUB_COLUMN_COUNT = 7;

String type_column(const EditorFileSystemCacheEntry &entry) {
	String type = entry.type;
	if (!entry.resource_script_class.is_empty()) {
		type += "/" + entry.resource_script_class;
	}
	return type;
}

String class_column(const EditorFileSystemCacheEntry &entry) {
	const EditorFileSystemScriptClass &script = entry.class_info;
	return String(SUB_COLUMN).join({ script.name, script.extends, script.icon_path, itos(script.is_abstract), itos(script.is_tool), entry.import_md5, String(PATH_LIST_SEPARATOR).join(entry.import_dest_paths) });
}

bool read_class_column(const String &column, EditorFileSystemCacheEntry &r_entry) {
	const Vector<String> parts = column.split(SUB_COLUMN);
	if (parts.size() < CLASS_SUB_COLUMN_COUNT) {
		return false;
	}
	r_entry.class_info.name = parts[0];
	r_entry.class_info.extends = parts[1];
	r_entry.class_info.icon_path = parts[2];
	r_entry.class_info.is_abstract = parts[3].to_int() != 0;
	r_entry.class_info.is_tool = parts[4].to_int() != 0;
	r_entry.import_md5 = parts[5];
	r_entry.import_dest_paths = parts[6].split(PATH_LIST_SEPARATOR);
	return true;
}

} // namespace

namespace EditorFileSystemCache {

String directory_line(const String &path, uint64_t modified_time) {
	return String(COLUMN) + path + COLUMN + String::num_int64(modified_time);
}

String file_line(const String &file_name, const EditorFileSystemCacheEntry &entry) {
	return String(COLUMN).join({ file_name, type_column(entry), itos(entry.uid), itos(entry.modification_time), itos(entry.import_modification_time), itos(entry.import_valid), entry.import_group_file, class_column(entry), String(SUB_COLUMN).join(entry.deps) });
}

bool is_directory_line(const String &line) {
	return line.begins_with(COLUMN);
}

bool read_directory_line(const String &line, String &r_path) {
	if (!is_directory_line(line)) {
		return false;
	}
	const Vector<String> columns = line.split(COLUMN);
	if (columns.size() != 3) {
		return false;
	}
	r_path = columns[1];
	return true;
}

bool read_file_line(const String &line, const String &directory, String &r_path, EditorFileSystemCacheEntry &r_entry) {
	const Vector<String> columns = line.split(COLUMN, true, COLUMN_COUNT - 1);
	if (columns.size() < COLUMN_COUNT) {
		return false;
	}
	EditorFileSystemCacheEntry entry;
	entry.type = columns[1].get_slicec('/', 0);
	entry.resource_script_class = columns[1].get_slicec('/', 1);
	entry.uid = columns[2].to_int();
	entry.modification_time = columns[3].to_int();
	entry.import_modification_time = columns[4].to_int();
	entry.import_valid = columns[5].to_int() != 0;
	entry.import_group_file = columns[6].strip_edges();
	if (!read_class_column(columns[7], entry)) {
		return false;
	}
	entry.deps = columns[8].strip_edges().split(SUB_COLUMN, false);
	r_path = directory.path_join(columns[0]);
	r_entry = entry;
	return true;
}

} // namespace EditorFileSystemCache
