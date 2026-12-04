/**************************************************************************/
/*  export_template_rules.cpp                                             */

#include "export_template_rules.h"

namespace ExportTemplateRules {

bool has_official_templates(const String &in_version_status) {
	return in_version_status != "dev" && in_version_status != "beta" && in_version_status != "rc";
}

bool is_version_file(const String &in_entry_path) {
	return in_entry_path.ends_with("version.txt");
}

bool is_macos_junk(const String &in_name) {
	return in_name.begins_with("__MACOSX");
}

bool is_valid_version(const String &in_version) {
	// The version names the folder the templates are unpacked into.
	return in_version.get_slice_count(".") >= 3 && in_version.is_valid_filename() && in_version != "..";
}

String get_contents_dir(const String &in_version_file_path) {
	return in_version_file_path.get_base_dir().trim_suffix("/").trim_suffix("\\");
}

String get_install_path(const String &in_entry_path, const String &in_contents_dir, String &out_subdir) {
	const String file_name = in_entry_path.get_file();
	const String entry_dir = in_entry_path.get_base_dir().trim_suffix("/");

	out_subdir = String();
	if (entry_dir == in_contents_dir || !entry_dir.begins_with(in_contents_dir)) {
		return file_name;
	}
	out_subdir = entry_dir.substr(in_contents_dir.length(), in_entry_path.length()).trim_prefix("/");
	return out_subdir.path_join(file_name);
}

bool has_known_file(const Vector<String> &in_files, const HashSet<String> &in_known) {
	for (const String &file : in_files) {
		if (in_known.has(file)) {
			return true;
		}
	}
	return false;
}

int get_check_cache_value(bool in_indeterminate, bool in_checked) {
	if (in_indeterminate) {
		return 1;
	}
	return in_checked ? 2 : 0;
}

float get_average_progress(const Vector<float> &in_progress) {
	float sum = 0.0;
	for (const float value : in_progress) {
		sum += value;
	}
	return sum / in_progress.size();
}

float get_overall_progress(int in_download_count, const Vector<float> &in_started) {
	float sum = 0.0;
	for (const float value : in_started) {
		sum += value;
	}
	const int not_started = in_download_count - in_started.size();
	return (sum + not_started) / in_download_count;
}

String get_android_build_directory(const String &in_gradle_directory) {
	if (in_gradle_directory.is_empty()) {
		return "res://android/build";
	}
	return in_gradle_directory.path_join("build");
}

String get_android_version_file(const String &in_build_directory) {
	return in_build_directory.get_base_dir().path_join(".build_version");
}

String get_android_template_identifier(const String &in_source_zip, const String &in_md5) {
	return in_source_zip + String(" [") + in_md5 + String("]");
}

} //namespace ExportTemplateRules
