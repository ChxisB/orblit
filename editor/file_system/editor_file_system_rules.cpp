/**************************************************************************/
/*  editor_file_system_rules.cpp                                          */

#include "editor_file_system_rules.h"

#include "core/io/file_access.h"

namespace EditorFileSystemRules {

bool times_differ(const FileTimes &cached, const FileTimes &current) {
	return cached.source != current.source || cached.import != current.import;
}

bool has_import_extension(const String &file_name, const HashSet<String> &import_extensions) {
	for (const String &extension : import_extensions) {
		if (file_name.right(extension.length()).nocasecmp_to(extension) == 0) {
			return true;
		}
	}
	return false;
}

StringName type_or_fallback(const StringName &found, const String &extension, const HashSet<String> &text_extensions, const HashSet<String> &other_extensions) {
	if (!found.is_empty()) {
		return found;
	}
	if (text_extensions.has(extension)) {
		return "TextFile";
	}
	return other_extensions.has(extension) ? StringName("OtherFile") : found;
}

bool any_missing(const Vector<String> &paths) {
	for (const String &path : paths) {
		if (!FileAccess::exists(path)) {
			return true;
		}
	}
	return false;
}

} // namespace EditorFileSystemRules
