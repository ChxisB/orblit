/**************************************************************************/
/*  export_template_rules.h                                               */

#pragma once

#include "core/containers/hash_set.h"
#include "core/containers/vector.h"
#include "core/string/ustring.h"

// The rules of the export template manager that need no dialog around them: when downloads exist,
// how a template archive maps to files on disk, how the check boxes and the progress bars add up,
// and where the Android build files live.
namespace ExportTemplateRules {

// Builds with a development status have no numbered release, so there is nothing to download.
[[nodiscard]] bool has_official_templates(const String &in_version_status);

// The archive of templates holds a "version.txt" with the version of the build that made them.
[[nodiscard]] bool is_version_file(const String &in_entry_path);

// The built-in archiver of macOS adds a folder that holds no templates.
[[nodiscard]] bool is_macos_junk(const String &in_name);

// A version reads major.minor[.patch].status[.module_config], so it has at least three parts.
[[nodiscard]] bool is_valid_version(const String &in_version);

// The folder of the archive that holds version.txt. All templates are below it.
[[nodiscard]] String get_contents_dir(const String &in_version_file_path);

// Where an archive entry goes below the template folder. `out_subdir` is the folder to create for it,
// and is empty for an entry that sits right in the contents folder.
[[nodiscard]] String get_install_path(const String &in_entry_path, const String &in_contents_dir, String &out_subdir);

// True when one of the files is a file of a known template.
[[nodiscard]] bool has_known_file(const Vector<String> &in_files, const HashSet<String> &in_known);

// What the tree remembers of a check box: 0 off, 1 mixed, 2 on.
[[nodiscard]] int get_check_cache_value(bool in_indeterminate, bool in_checked);

// The average of the progress values of the files of one template. Without files it is not a number.
[[nodiscard]] float get_average_progress(const Vector<float> &in_progress);

// The progress of all downloads. A file that is not in the list of running ones counts as finished.
[[nodiscard]] float get_overall_progress(int in_download_count, const Vector<float> &in_started);

// The folder a Gradle build uses. A preset can name its own folder, and its build goes below it.
[[nodiscard]] String get_android_build_directory(const String &in_gradle_directory);

// The file that says which template the Android build folder was made from.
[[nodiscard]] String get_android_version_file(const String &in_build_directory);

// A custom source template is told apart by its path and its checksum.
[[nodiscard]] String get_android_template_identifier(const String &in_source_zip, const String &in_md5);

} //namespace ExportTemplateRules
