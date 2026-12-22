/**************************************************************************/
/*  editor_file_system_import_info.h                                      */

#pragma once

#include "core/containers/vector.h"
#include "core/string/ustring.h"
#include "core/variant/variant.h"

// Readers for the two small text files an import leaves next to a source file:
// "<source>.import" holds the settings and outputs, and the ".md5" file in the
// import folder holds the hashes that tell whether the outputs are still current.
namespace EditorFileSystemImportInfo {

enum class ReadStatus {
	MISSING, // The file cannot be opened.
	BROKEN, // The file does not parse. The error is already printed.
	INVALID, // The file records a failed import.
	READ,
};

struct ImportSummary {
	ReadStatus status = ReadStatus::MISSING;
	// Every "path*" value and every entry of "files".
	Vector<String> output_paths;
	String importer;
	int version = 0;
	bool has_uid = false;
	String source_file;
	Vector<String> dest_files;
	Variant metadata;
	// The hash reader goes on counting from here, so its errors carry the same line numbers as before.
	int lines_read = 0;
};

struct HashSummary {
	ReadStatus status = ReadStatus::MISSING;
	String source_md5;
	String dest_md5;
};

[[nodiscard]] ImportSummary read_import_file(const String &source_path);
[[nodiscard]] HashSummary read_hash_file(const String &source_path, const String &base_path, int first_line);

} // namespace EditorFileSystemImportInfo
