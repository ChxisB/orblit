/**************************************************************************/
/*  macos_zip_entry.h                                                     */

#pragma once

#include "core/io/file_access.h"
#include "core/io/zip_io.h"

struct MacOSZipEntry {
	String name;
	uint64_t size = 0;
	bool is_symlink = false;
};

// Walks the entries of a zip in order. The archive closes with the reader.
class MacOSZipReader final {
	Ref<FileAccess> io_file; // The zip library reads through this.
	unzFile zip = nullptr;
	bool started = false;

public:
	explicit MacOSZipReader(const String &in_path);
	~MacOSZipReader();
	MacOSZipReader(const MacOSZipReader &) = delete;
	MacOSZipReader &operator=(const MacOSZipReader &) = delete;

	[[nodiscard]] bool is_open() const { return zip != nullptr; }
	// Moves to the next entry. False at the end or when the archive is damaged.
	[[nodiscard]] bool next_entry(MacOSZipEntry &r_entry);
	// The content of the entry last moved to.
	[[nodiscard]] Vector<uint8_t> read_current(uint64_t in_size);
};
