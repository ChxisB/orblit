/**************************************************************************/
/*  dependency_rules.cpp                                                  */

#include "editor/file_system/dependency_rules.h"

#include "core/io/resource_uid.h"

namespace {

struct DependencyTypeOrder {
	bool operator()(const String &in_left, const String &in_right) const {
		const String left_type = DependencyRules::get_listed_type(in_left);
		const String right_type = DependencyRules::get_listed_type(in_right);
		if (left_type != right_type) {
			return left_type < right_type;
		}
		return DependencyRules::get_listed_path(in_left) < DependencyRules::get_listed_path(in_right);
	}
};

struct DependencyPathOrder {
	bool operator()(const String &in_left, const String &in_right) const {
		return DependencyRules::get_listed_path(in_left) < DependencyRules::get_listed_path(in_right);
	}
};

struct DependencyNameOrder {
	bool operator()(const String &in_left, const String &in_right) const {
		const String left = DependencyRules::get_listed_path(in_left);
		const String right = DependencyRules::get_listed_path(in_right);
		const String left_name = left.get_file();
		const String right_name = right.get_file();
		if (left_name != right_name) {
			return left_name < right_name;
		}
		return left < right;
	}
};

// Counts the segments two paths share at the same distance from the end.
int count_matching_tail(const String &in_missing, const String &in_candidate) {
	const Vector<String> missing = in_missing.replace_first("res://", "").split("/");
	const Vector<String> candidate = in_candidate.replace_first("res://", "").split("/");
	int matches = 0;
	for (int back = 1; back <= missing.size() && back <= candidate.size(); back++) {
		if (missing[missing.size() - back] == candidate[candidate.size() - back]) {
			matches++;
		}
	}
	return matches;
}

} // namespace

bool RemovedDependency::operator<(const RemovedDependency &in_other) const {
	const bool alone = dependency_folder.is_empty();
	if (alone != in_other.dependency_folder.is_empty()) {
		return !alone;
	}
	return dependency < in_other.dependency;
}

void DependencyRepair::want(const String &in_missing_path) {
	wanted[in_missing_path.get_file()][in_missing_path] = String();
}

void DependencyRepair::offer(const String &in_file_name, const String &in_found_path) {
	HashMap<String, String> *matches = wanted.getptr(in_file_name);
	if (!matches) {
		return;
	}
	for (KeyValue<String, String> &match : *matches) {
		// The first file found wins a tie.
		if (match.value.is_empty() || count_matching_tail(match.key, in_found_path) > count_matching_tail(match.key, match.value)) {
			match.value = in_found_path;
		}
	}
}

HashMap<String, String> DependencyRepair::get_remaps() const {
	HashMap<String, String> remaps;
	for (const KeyValue<String, HashMap<String, String>> &named : wanted) {
		for (const KeyValue<String, String> &match : named.value) {
			if (!match.value.is_empty()) {
				remaps[match.key] = match.value;
			}
		}
	}
	return remaps;
}

namespace DependencyRules {

String get_listed_path(const String &in_dependency) {
	return in_dependency.contains("::") ? in_dependency.get_slice("::", 2) : in_dependency;
}

String get_listed_type(const String &in_dependency) {
	return in_dependency.contains("::") ? in_dependency.get_slice("::", 1) : String("Resource");
}

String get_resolved_path(const String &in_dependency) {
	if (in_dependency.get_slice_count("::") < 3) {
		return in_dependency.get_slice("::", 0);
	}
	const ResourceUID::ID uid = ResourceUID::get_singleton()->text_to_id(in_dependency.get_slice("::", 0));
	if (uid != ResourceUID::INVALID_ID && ResourceUID::get_singleton()->has_id(uid)) {
		return ResourceUID::get_singleton()->get_id_path(uid);
	}
	return in_dependency.get_slice("::", 2);
}

String get_stored_path(const String &in_dependency) {
	return in_dependency.get_slice("::", in_dependency.get_slice_count("::") > 2 ? 2 : 0);
}

List<String> filter_by_path(const List<String> &in_dependencies, const String &in_text) {
	if (in_text.is_empty()) {
		return List<String>(in_dependencies);
	}
	List<String> kept;
	for (const String &dependency : in_dependencies) {
		if (get_listed_path(dependency).containsn(in_text)) {
			kept.push_back(dependency);
		}
	}
	return kept;
}

void sort(List<String> &r_dependencies, DependencyEditorSortBy in_sort_by) {
	bool descending = false;
	switch (in_sort_by) {
		case DependencyEditorSortBy::TYPE_REVERSE:
			descending = true;
			[[fallthrough]];
		case DependencyEditorSortBy::TYPE:
			r_dependencies.sort_custom<DependencyTypeOrder>();
			break;
		case DependencyEditorSortBy::NAME_REVERSE:
			descending = true;
			[[fallthrough]];
		case DependencyEditorSortBy::NAME:
			r_dependencies.sort_custom<DependencyNameOrder>();
			break;
		case DependencyEditorSortBy::PATH_REVERSE:
			descending = true;
			[[fallthrough]];
		case DependencyEditorSortBy::PATH:
			r_dependencies.sort_custom<DependencyPathOrder>();
			break;
		case DependencyEditorSortBy::MAX:
			break;
	}
	if (descending) {
		r_dependencies.reverse();
	}
}

LocaleRemap split_locale_remap(const String &in_entry) {
	// The path has a ':' of its own, so the locale starts at the last one.
	const int colon = in_entry.rfind_char(':');
	return { in_entry.substr(0, colon), in_entry.substr(colon + 1) };
}

Vector<String> keep_favorites(const Vector<String> &in_favorites, const Vector<String> &in_removed_folders, const Vector<String> &in_removed_files) {
	Vector<String> kept;
	for (const String &favorite : in_favorites) {
		const Vector<String> &removed = favorite.ends_with("/") ? in_removed_folders : in_removed_files;
		if (!removed.has(favorite)) {
			kept.push_back(favorite);
		}
	}
	return kept;
}

} // namespace DependencyRules
