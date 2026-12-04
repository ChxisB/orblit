/**************************************************************************/
/*  file_info.cpp                                                         */

#include "file_info.h"

void sort_file_info_list(List<FileInfo> &out_file_list, FileSortOption in_file_sort_option) {
	// Sort the file list if needed.
	switch (in_file_sort_option) {
		case FileSortOption::FILE_SORT_TYPE:
			out_file_list.sort_custom<FileInfoTypeComparator>();
			break;
		case FileSortOption::FILE_SORT_TYPE_REVERSE:
			out_file_list.sort_custom<FileInfoTypeComparator>();
			out_file_list.reverse();
			break;
		case FileSortOption::FILE_SORT_MODIFIED_TIME:
			out_file_list.sort_custom<FileInfoModifiedTimeComparator>();
			break;
		case FileSortOption::FILE_SORT_MODIFIED_TIME_REVERSE:
			out_file_list.sort_custom<FileInfoModifiedTimeComparator>();
			out_file_list.reverse();
			break;
		case FileSortOption::FILE_SORT_NAME_REVERSE:
			out_file_list.sort();
			out_file_list.reverse();
			break;
		case FileSortOption::FILE_SORT_NAME:
			out_file_list.sort();
			break;
		default:
			RETURN_AFTER_ERROR_MSG("Invalid file sort option.");
			break;
	}
}
