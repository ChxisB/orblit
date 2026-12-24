/**************************************************************************/
/*  dependency_rules.h                                                    */

#pragma once

#include "core/containers/hash_map.h"
#include "core/containers/list.h"
#include "core/containers/vector.h"
#include "core/string/ustring.h"

enum class DependencyEditorSortBy {
	TYPE,
	TYPE_REVERSE,
	NAME,
	NAME_REVERSE,
	PATH,
	PATH_REVERSE,
	MAX,
};

// A file that breaks when `dependency` is removed.
struct RemovedDependency {
	String file;
	String file_type;
	String dependency;
	// The removed folder holding the dependency. Empty when it was picked on its own.
	String dependency_folder;

	// Entries from removed folders sort first, so the tree lists folders on top.
	bool operator<(const RemovedDependency &in_other) const;
};

// Finds a new home for missing files among files that share their name.
class DependencyRepair final {
	// File name, then missing path, then the best match so far.
	HashMap<String, HashMap<String, String>> wanted;

public:
	void want(const String &in_missing_path);
	void offer(const String &in_file_name, const String &in_found_path);

	[[nodiscard]] bool wants(const String &in_file_name) const { return wanted.has(in_file_name); }
	// Missing path to new path, for the files that found a match.
	[[nodiscard]] HashMap<String, String> get_remaps() const;
};

// A dependency is written as "uid::type::path" or as a bare path.
namespace DependencyRules {

struct LocaleRemap {
	String path;
	String locale;
};

[[nodiscard]] String get_listed_path(const String &in_dependency);
[[nodiscard]] String get_listed_type(const String &in_dependency);
// The path the UID points at today. The written path when the UID is unknown.
[[nodiscard]] String get_resolved_path(const String &in_dependency);
// The path as the file on disk spells it.
[[nodiscard]] String get_stored_path(const String &in_dependency);
[[nodiscard]] List<String> filter_by_path(const List<String> &in_dependencies, const String &in_text);
void sort(List<String> &r_dependencies, DependencyEditorSortBy in_sort_by);

// Splits a "path:locale" translation remap entry.
[[nodiscard]] LocaleRemap split_locale_remap(const String &in_entry);

// Favorites that are not among the removed folders and files.
[[nodiscard]] Vector<String> keep_favorites(const Vector<String> &in_favorites, const Vector<String> &in_removed_folders, const Vector<String> &in_removed_files);

} // namespace DependencyRules
