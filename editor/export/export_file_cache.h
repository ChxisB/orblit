/**************************************************************************/
/*  export_file_cache.h                                                   */

#pragma once

#include "core/containers/hash_map.h"
#include "core/string/ustring.h"

// Remembers what each source file was rewritten to, so that an export does not
// rewrite files that have not changed.
class ExportFileCache {
public:
	struct Entry {
		uint64_t source_modified_time = 0;
		// Of the file and its import settings together.
		String source_md5;
		// Empty when the source is exported as it is.
		String saved_path;
		// Entries that no export touched since loading are dropped on save.
		bool used = false;
	};

	// False when there is no cache file yet.
	[[nodiscard]] bool load(const String &in_cache_path);
	[[nodiscard]] bool save(const String &in_cache_path) const;

	// True when the source has not changed since it was recorded.
	// It marks the entry used as it answers, so that one lookup is enough.
	bool try_reuse(const String &in_source_path, String &r_saved_path);
	// The state of a source file now, taken before it is rewritten.
	static Entry stamp(const String &in_source_path);
	void record(const String &in_source_path, const Entry &in_entry) { entries[in_source_path] = in_entry; }

private:
	HashMap<String, Entry> entries;
};
