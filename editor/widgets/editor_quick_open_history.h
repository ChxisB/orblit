/**************************************************************************/
/*  editor_quick_open_history.h                                           */

#pragma once

#include "core/containers/a_hash_map.h"
#include "core/io/config_file.h"
#include "core/io/resource_uid.h"

// The resources picked last for each base type, newest first, kept in a file between sessions.
class QuickOpenHistory final {
public:
	static constexpr int MAX_PICKS = 20;

	QuickOpenHistory();

	// Reads the file. Picks whose resource is gone are dropped from it too.
	void load(const String &in_path);
	// Forgets the picks of one type whose resource has gone since the file was read.
	void prune(const StringName &in_type);
	// Puts a resource at the front of the picks of a type and saves them.
	void record(const StringName &in_type, ResourceUID::ID in_uid);

	// Null when nothing was ever picked for the type.
	[[nodiscard]] const Vector<ResourceUID::ID> *find(const StringName &in_type) const { return picks.getptr(in_type); }

private:
	String path;
	Ref<ConfigFile> file;
	AHashMap<StringName, Vector<ResourceUID::ID>> picks;

	void _write_to_file(const StringName &in_type, const Vector<ResourceUID::ID> &in_uids);
};
