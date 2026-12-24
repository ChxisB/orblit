/**************************************************************************/
/*  project_list_rules.h                                                  */

#pragma once

#include "core/io/config_file.h"
#include "core/string/ustring.h"
#include "core/variant/variant.h"

// What the project list decides from values alone, kept apart from the cards so tests can reach it.
namespace ProjectListRules {

enum class VersionRelation {
	SAME,
	OLDER_MAJOR,
	OLDER_MINOR,
	NEWER_MAJOR,
	NEWER_MINOR,
};

struct Search {
	String text;
	PackedStringArray tags;

	[[nodiscard]] bool matches(const String &in_name, const String &in_path, const PackedStringArray &in_tags) const;
};

[[nodiscard]] VersionRelation compare_version(const String &in_feature);
[[nodiscard]] Search parse_search(const String &in_entry);
[[nodiscard]] String toggle_search_tag(const String &in_entry, const String &in_tag);

// The user data folder that a project would use when it runs, as OS::get_user_data_dir() takes it.
[[nodiscard]] String get_user_dir(const Ref<ConfigFile> &in_project, const String &in_raw_name);

} // namespace ProjectListRules
