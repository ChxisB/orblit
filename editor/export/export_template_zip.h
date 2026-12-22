/**************************************************************************/
/*  export_template_zip.h                                                 */

#pragma once

#include "core/containers/vector.h"
#include "core/io/file_access.h"
#include "core/io/zip_io.h"

// A template archive that is read entry by entry. Closing it is automatic.
class TemplateZipReader {
public:
	struct Entry {
		String path;
		int64_t size = 0; // The size when uncompressed.
		uint64_t attributes = 0; // The unix mode sits in the upper 16 bits.
	};

private:
	Ref<FileAccess> io_file;
	unzFile archive = nullptr;
	int cursor_status = UNZ_END_OF_LIST_OF_FILE; // The result of the last move.

public:
	explicit TemplateZipReader(const String &in_path);
	~TemplateZipReader();
	TemplateZipReader(const TemplateZipReader &) = delete;
	TemplateZipReader &operator=(const TemplateZipReader &) = delete;

	bool is_open() const { return archive != nullptr; }

	// Move to the first or the next entry. False when there is none.
	bool first();
	bool next();

	// The entry under the cursor. False when its information cannot be read.
	bool get_entry(Entry &out_entry) const;

	// Reads the entry under the cursor. The result is the number of bytes, or negative on an error.
	int read(Vector<uint8_t> &out_data);

	// The number of entries from the cursor on.
	int count_entries();
};

// Writes a file taken from an archive and gives it the mode the archive stored.
// There are no unix modes on Windows. False when the file cannot be opened.
bool write_extracted_file(const String &in_path, const Vector<uint8_t> &in_data, uint64_t in_attributes);
