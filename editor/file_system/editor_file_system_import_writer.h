/**************************************************************************/
/*  editor_file_system_import_writer.h                                    */

#pragma once

#include "core/io/file_access.h"
#include "core/io/resource_uid.h"
#include "core/variant/variant.h"

// Pieces of the text files an import writes: the ".import" file next to the source and the
// hash file in the import folder.
namespace EditorFileSystemImportWriter {

struct RemapHeader {
	String importer;
	int version = 0;
	String resource_type;
	ResourceUID::ID uid = ResourceUID::INVALID_ID;
};

// The text form of a value, as it appears after "=" in the settings files.
[[nodiscard]] String format_value(const Variant &value);

// Writes "name=value" for one import parameter.
void write_param(const Ref<FileAccess> &file, const String &name, const Variant &value);

// Starts the [remap] section. The importer version and the type are left out when they are unset.
// The section must come first in the file, because readers stop early once they have it.
void write_remap_header(const Ref<FileAccess> &file, const RemapHeader &header);

// Stores the hash of the source and, when there are outputs, the hash of the outputs together.
Error write_hash_file(const String &source_path, const String &base_path, const Vector<String> &dest_paths);

} // namespace EditorFileSystemImportWriter
