/**************************************************************************/
/*  project_zip_packer.h                                                  */

#pragma once

class String;

typedef void *zipFile;

class ProjectZIPPacker {
	static void _zip_file(const String &in_path, const String &in_base_path, zipFile in_zip);
	static void _zip_recursive(const String &in_path, const String &in_base_path, zipFile in_zip);

public:
	static String get_project_zip_safe_name();
	static void pack_project_zip(const String &in_path);
	static void pack_zip_absolute_path(const String &in_output_path, const String &in_source_absolute_path);
};
