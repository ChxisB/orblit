/**************************************************************************/
/*  export_file_cache.cpp                                                 */

#include "export_file_cache.h"

#include "core/io/file_access.h"

namespace {

// Import settings change the result as much as the file does, so both are summed.
String source_sum(const String &in_path) {
	String sum = FileAccess::get_md5(in_path);
	if (FileAccess::exists(in_path + ".import")) {
		sum += FileAccess::get_md5(in_path + ".import");
	}
	return sum;
}

} // namespace

bool ExportFileCache::load(const String &in_cache_path) {
	Ref<FileAccess> file = FileAccess::open(in_cache_path, FileAccess::READ);
	if (file.is_null()) {
		return false;
	}
	// One entry per line. The first blank line ends the list.
	for (String line = file->get_line(); !line.is_empty(); line = file->get_line()) {
		const Vector<String> fields = line.split("::");
		if (fields.size() != 4) {
			continue;
		}
		Entry entry;
		entry.source_md5 = fields[1].strip_edges();
		entry.source_modified_time = fields[2].strip_edges().to_int();
		entry.saved_path = fields[3];
		entries[fields[0]] = entry;
	}
	return true;
}

bool ExportFileCache::save(const String &in_cache_path) const {
	Ref<FileAccess> file = FileAccess::open(in_cache_path, FileAccess::WRITE);
	if (file.is_null()) {
		return false;
	}
	for (const KeyValue<String, Entry> &E : entries) {
		if (E.value.used) {
			file->store_line(E.key + "::" + E.value.source_md5 + "::" + itos(E.value.source_modified_time) + "::" + E.value.saved_path);
		}
	}
	return true;
}

bool ExportFileCache::try_reuse(const String &in_source_path, String &r_saved_path) {
	Entry *entry = entries.getptr(in_source_path);
	// A rewritten file that has been deleted has to be made again.
	if (!entry || (!entry->saved_path.is_empty() && !FileAccess::exists(entry->saved_path))) {
		return false;
	}

	// The sum is only worked out when the time differs, as it reads the whole file.
	const uint64_t modified = FileAccess::get_modified_time(in_source_path);
	if (entry->source_modified_time != modified) {
		if (entry->source_md5 != source_sum(in_source_path)) {
			return false;
		}
		entry->source_modified_time = modified;
	}
	entry->used = true;
	r_saved_path = entry->saved_path;
	return true;
}

ExportFileCache::Entry ExportFileCache::stamp(const String &in_source_path) {
	Entry entry;
	entry.used = true;
	entry.source_modified_time = FileAccess::get_modified_time(in_source_path);
	entry.source_md5 = source_sum(in_source_path);
	return entry;
}
