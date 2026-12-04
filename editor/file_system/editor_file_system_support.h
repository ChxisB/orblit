/**************************************************************************/
/*  editor_file_system_support.h                                          */

#pragma once

#include "core/containers/vector.h"
#include "core/io/resource_uid.h"
#include "core/string/string_name.h"
#include "core/string/ustring.h"

// Small rules shared by the sources that make up the editor file system.
namespace EditorFileSystemSupport {

// Text and other plain files have no import settings, so they are always valid.
inline bool is_plain_type(const StringName &type) {
	return type == "TextFile" || type == "OtherFile";
}

// Importers named "keep" and "skip" leave the source file alone on purpose.
inline bool is_passive_importer(const String &importer) {
	return importer == "keep" || importer == "skip";
}

// Points an uid at a path, whether or not the registry has seen the uid before.
inline void bind_uid(ResourceUID::ID uid, const String &path) {
	ResourceUID *registry = ResourceUID::get_singleton();
	if (registry->has_id(uid)) {
		registry->set_id(uid, path);
	} else {
		registry->add_id(uid, path);
	}
}

// Where a new name goes in a list that is kept sorted by name without regard to case.
// Equal names go after the existing ones.
template <typename Item, typename NameOf>
int sorted_position(const Vector<Item *> &items, const String &name, NameOf name_of) {
	int position = 0;
	while (position < items.size() && name.filenocasecmp_to(name_of(items[position])) >= 0) {
		position++;
	}
	return position;
}

// Inserts the item in sorted place and gives back the index it landed on.
template <typename Item, typename NameOf>
int insert_sorted(Vector<Item *> &items, Item *item, const String &name, NameOf name_of) {
	const int position = sorted_position(items, name, name_of);
	if (position == items.size()) {
		items.push_back(item);
	} else {
		items.insert(position, item);
	}
	return position;
}

} // namespace EditorFileSystemSupport
