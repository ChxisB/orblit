/**************************************************************************/
/*  filesystem_dock_move_rules.cpp                                        */

#include "filesystem_dock_move_rules.h"

namespace FileSystemDockMove {

NameProblem classify_new_name(const String &in_name, bool in_unknown_extension) {
	if (in_name.is_empty()) {
		return NameProblem::EMPTY;
	}
	if (in_name.contains_char('/') || in_name.contains_char('\\') || in_name.contains_char(':')) {
		return NameProblem::INVALID_CHARACTERS;
	}
	if (in_name[0] == '.') {
		return NameProblem::LEADING_DOT;
	}
	return in_unknown_extension ? NameProblem::UNKNOWN_EXTENSION : NameProblem::NONE;
}

String as_move_path(bool in_is_file, const String &in_path) {
	return (in_is_file || in_path.ends_with("/")) ? in_path : in_path + "/";
}

MoveVerdict judge_move(const String &in_old_path, const String &in_new_path, bool in_is_file) {
	if (in_new_path == in_old_path) {
		return MoveVerdict::SAME_PATH;
	}
	if (in_old_path == "res://") {
		return MoveVerdict::RESOURCE_ROOT;
	}
	if (!in_is_file && in_new_path.begins_with(in_old_path)) {
		return MoveVerdict::INTO_ITSELF;
	}
	return MoveVerdict::PROCEED;
}

bool name_is_taken(bool in_exists, bool in_case_sensitive, const String &in_new_path, const String &in_old_path) {
	return in_exists && (in_case_sensitive || in_new_path.to_lower() != in_old_path.to_lower());
}

HashSet<String> intersect_targets(const HashSet<String> &in_first, const HashSet<String> &in_second) {
	HashSet<String> common;
	for (const String &target : in_first) {
		if (in_second.has(target)) {
			common.insert(target);
		}
	}
	return common;
}

} // namespace FileSystemDockMove
