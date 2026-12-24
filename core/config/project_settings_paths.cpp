/**************************************************************************/
/*  project_settings_paths.cpp                                            */

#include "core/config/project_settings.h"
#include "core/io/dir_access.h"
#include "core/io/resource_uid.h"
#include "core/os/os.h"

// Whether the path starts with a scheme such as "res://" or "uid://".
static bool _has_path_scheme(const String &in_path) {
	const int end = in_path.find("://");
	for (int i = 0; i < end; i++) {
		if (!is_ascii_alphanumeric_char(in_path[i])) {
			return false;
		}
	}
	return end > 0;
}

// The scheme stands for the folder. Without a folder, the path is left relative.
static String _replace_path_scheme(const String &in_path, const String &in_scheme, const String &in_folder) {
	if (in_folder.is_empty()) {
		return in_path.replace(in_scheme, "");
	}
	return in_path.replace(in_scheme.trim_suffix("/"), in_folder);
}

String ProjectSettings::localize_path(const String &in_path) const {
	const String path = in_path.simplify_path();

	const bool outside = path.is_absolute_path() && !path.begins_with(resource_path);
	if (resource_path.is_empty() || outside || _has_path_scheme(path)) {
		return path;
	}

	// Only a folder that exists can be resolved. Anything else is placed by its parent.
	Ref<DirAccess> dir = DirAccess::create(DirAccess::ACCESS_FILESYSTEM);
	if (dir->change_dir(path) == OK) {
		return _localize_folder(path, dir->get_current_dir());
	}
	return _localize_by_parent(path);
}

String ProjectSettings::_localize_folder(const String &in_path, const String &in_folder) const {
	// Both end in "/", so "/my/project" does not claim "/my/project_data".
	const String root = resource_path.path_join("");
	const String folder = in_folder.replace_char('\\', '/').path_join("");
	return folder.begins_with(root) ? folder.replace_first(root, "res://") : in_path;
}

String ProjectSettings::_localize_by_parent(const String &in_path) const {
	const int slash = in_path.rfind_char('/');
	if (slash == -1) {
		return "res://" + in_path;
	}
	const String parent = localize_path(in_path.substr(0, slash));
	if (parent.is_empty()) {
		return "";
	}
	// A parent that ends in "/" already holds the separator.
	return parent + in_path.substr(parent.ends_with("/") ? slash + 1 : slash);
}

String ProjectSettings::globalize_path(const String &in_path) const {
	if (in_path.begins_with("res://")) {
		return _replace_path_scheme(in_path, "res://", resource_path);
	}
	if (in_path.begins_with("uid://")) {
		return _replace_path_scheme(ResourceUID::uid_to_path(in_path), "res://", resource_path);
	}
	if (in_path.begins_with("user://")) {
		return _replace_path_scheme(in_path, "user://", OS::get_singleton()->get_user_data_dir());
	}
	return in_path;
}
