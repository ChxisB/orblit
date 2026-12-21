/**************************************************************************/
/*  editor_filename_rules.cpp                                             */

#include "editor/editor_filename_rules.h"

#include "core/containers/hash_map.h"
#include "core/containers/local_vector.h"
#include "core/variant/variant.h"

namespace EditorFilenameRules {

namespace {

// Drops the extension, the res:// prefix and any trailing slash, so a name and its path can be compared by length.
String bare_name(const String &in_name) {
	return in_name.get_basename().trim_suffix("/");
}

String bare_path(const String &in_path) {
	const String relative = in_path.begins_with("res://") ? in_path.substr(6) : in_path;
	return relative.get_basename().trim_suffix("/");
}

// The folder that sits right before the name at the end of the path, with its trailing slash. A path with a
// single folder level gives that whole level.
String last_folder(const String &in_path, int in_name_length) {
	const String folders = in_path.substr(0, in_path.length() - in_name_length);
	int slash = folders.rfind_char('/');
	slash = folders.rfind_char('/', slash - 1);
	return (slash >= 0 && folders.length() > 1) ? folders.substr(slash + 1) : folders;
}

bool has_folder_left(const String &in_path, const String &in_name) {
	return bare_path(in_path).length() - bare_name(in_name).length() >= 1;
}

void prepend_folders(const LocalVector<int> &in_group, const Vector<String> &in_paths, Vector<String> &io_names) {
	for (const int index : in_group) {
		const String name = bare_name(io_names[index]);
		const String path = bare_path(in_paths[index]);
		if (path.length() > name.length()) {
			io_names.write[index] = last_folder(path, name.length()) + io_names[index];
		}
	}
}

// Keeps the entries whose name is still shared. Returns true when at least one entry could take another folder.
bool drop_resolved(LocalVector<int> &io_group, const Vector<String> &in_paths, const Vector<String> &in_names) {
	HashMap<String, int> uses;
	for (const int index : io_group) {
		uses[in_names[index]]++;
	}

	bool can_continue = false;
	LocalVector<int> still_shared;
	for (const int index : io_group) {
		can_continue = can_continue || has_folder_left(in_paths[index], in_names[index]);
		if (uses[in_names[index]] > 1) {
			still_shared.push_back(index);
		}
	}
	io_group = still_shared;
	return can_continue;
}

void resolve_group(LocalVector<int> &io_group, const Vector<String> &in_paths, Vector<String> &io_names) {
	while (io_group.size() > 1) {
		prepend_folders(io_group, in_paths, io_names);
		if (!drop_resolved(io_group, in_paths, io_names)) {
			return;
		}
	}
}

} //namespace

void disambiguate(const Vector<String> &in_paths, Vector<String> &io_names) {
	RETURN_IF_MSG(in_paths.size() != io_names.size(), vformat("disambiguate_filenames requires two string vectors of same length (%d != %d).", in_paths.size(), io_names.size()));

	// Groups keep the order in which their name first appears.
	LocalVector<LocalVector<int>> groups;
	HashMap<String, int> group_of_name;
	for (int i = 0; i < io_names.size(); i++) {
		const int *known = group_of_name.getptr(io_names[i]);
		if (!known) {
			group_of_name[io_names[i]] = groups.size();
			groups.push_back(LocalVector<int>());
		}
		groups[known ? *known : groups.size() - 1].push_back(i);
	}

	for (LocalVector<int> &group : groups) {
		resolve_group(group, in_paths, io_names);
	}
}

} //namespace EditorFilenameRules
