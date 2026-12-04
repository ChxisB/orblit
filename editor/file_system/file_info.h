/**************************************************************************/
/*  file_info.h                                                           */

#pragma once

#include "core/containers/list.h"
#include "core/string/string_name.h"

enum class FileSortOption {
	FILE_SORT_NAME = 0,
	FILE_SORT_NAME_REVERSE = 1,
	FILE_SORT_TYPE = 2,
	FILE_SORT_TYPE_REVERSE = 3,
	FILE_SORT_MODIFIED_TIME = 4,
	FILE_SORT_MODIFIED_TIME_REVERSE = 5,
	FILE_SORT_MAX = 6,
};

struct FileInfo {
	String name;
	String path;
	String icon_path;
	StringName type;
	Vector<String> sources;
	bool import_broken = false;
	uint64_t modified_time = 0;

	bool operator<(const FileInfo &in_fi) const {
		return FileNoCaseComparator()(name, in_fi.name);
	}
};

struct FileInfoTypeComparator {
	bool operator()(const FileInfo &in_a_arg, const FileInfo &in_b_arg) const {
		return FileNoCaseComparator()(in_a_arg.name.get_extension() + in_a_arg.type + in_a_arg.name.get_basename(), in_b_arg.name.get_extension() + in_b_arg.type + in_b_arg.name.get_basename());
	}
};

struct FileInfoModifiedTimeComparator {
	bool operator()(const FileInfo &in_a_arg, const FileInfo &in_b_arg) const {
		return in_a_arg.modified_time > in_b_arg.modified_time;
	}
};

void sort_file_info_list(List<FileInfo> &out_file_list, FileSortOption in_file_sort_option);
