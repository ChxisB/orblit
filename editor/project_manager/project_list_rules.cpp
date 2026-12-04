/**************************************************************************/
/*  project_list_rules.cpp                                                */

#include "editor/project_manager/project_list_rules.h"

#include "core/os/os.h"
#include "core/version.h"

namespace ProjectListRules {

VersionRelation compare_version(const String &in_feature) {
	const int major = int(in_feature.get_slicec('.', 0).to_int());
	const int minor = int(in_feature.get_slicec('.', 1).to_int());
	if (major != ORBLIT_VERSION_MAJOR) {
		return major > ORBLIT_VERSION_MAJOR ? VersionRelation::NEWER_MAJOR : VersionRelation::OLDER_MAJOR;
	}
	if (minor != ORBLIT_VERSION_MINOR) {
		return minor > ORBLIT_VERSION_MINOR ? VersionRelation::NEWER_MINOR : VersionRelation::OLDER_MINOR;
	}
	return VersionRelation::SAME;
}

Search parse_search(const String &in_entry) {
	Search search;
	PackedStringArray words;
	for (const String &word : in_entry.split(" ")) {
		if (word.begins_with("tag:")) {
			search.tags.push_back(word.get_slicec(':', 1));
		} else {
			words.push_back(word);
		}
	}
	search.text = String(" ").join(words);
	return search;
}

bool Search::matches(const String &in_name, const String &in_path, const PackedStringArray &in_tags) const {
	for (const String &tag : tags) {
		if (!in_tags.has(tag)) {
			return false;
		}
	}
	if (text.is_empty()) {
		return true;
	}
	// Only the folder name counts until the text holds a slash, so a parent folder does not match every project.
	const String place = text.contains_char('/') ? in_path : in_path.get_file();
	return in_name.containsn(text) || place.containsn(text);
}

String toggle_search_tag(const String &in_entry, const String &in_tag) {
	const String word = "tag:" + in_tag;
	const int at = in_entry.find(word);
	if (at > -1) {
		// The extra character takes the space between this word and the next one.
		return in_entry.erase(at, word.length() + 1);
	}
	const bool needs_space = !in_entry.is_empty() && !in_entry.ends_with(" ");
	return in_entry + (needs_space ? " " : "") + word;
}

// OS::get_user_data_dir() reads the project that is loaded. A listed project is not, so its rules are repeated here.
String get_user_dir(const Ref<ConfigFile> &in_project, const String &in_raw_name) {
	const OS *os = OS::get_singleton();
	const String shared = os->get_orblit_dir_name().path_join("app_userdata");
	if (in_raw_name.is_empty()) {
		return shared.path_join("[unnamed project]");
	}
	const String own = os->get_safe_dir_name(in_raw_name);
	if (!bool(in_project->get_value("application", "config/use_custom_user_dir", false))) {
		return shared.path_join(own);
	}
	const String custom = os->get_safe_dir_name(in_project->get_value("application", "config/custom_user_dir_name", ""), true);
	return custom.is_empty() ? own : custom;
}

} // namespace ProjectListRules
