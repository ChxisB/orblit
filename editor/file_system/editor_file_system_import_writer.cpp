/**************************************************************************/
/*  editor_file_system_import_writer.cpp                                  */

#include "editor_file_system_import_writer.h"

#include "core/variant/variant_parser.h"

namespace EditorFileSystemImportWriter {

String format_value(const Variant &value) {
	String text;
	VariantWriter::write_to_string(value, text, true);
	return text;
}

void write_param(const Ref<FileAccess> &file, const String &name, const Variant &value) {
	file->store_line(name + "=" + format_value(value));
}

void write_remap_header(const Ref<FileAccess> &file, const RemapHeader &header) {
	file->store_line("[remap]");
	file->store_line("");
	file->store_line("importer=\"" + header.importer + "\"");
	if (header.version > 0) {
		file->store_line("importer_version=" + itos(header.version));
	}
	if (!header.resource_type.is_empty()) {
		file->store_line("type=\"" + header.resource_type + "\"");
	}
	// The uid is stored in its readable form.
	file->store_line("uid=\"" + ResourceUID::get_singleton()->id_to_text(header.uid) + "\"");
}

Error write_hash_file(const String &source_path, const String &base_path, const Vector<String> &dest_paths) {
	const String hash_path = base_path + ".md5";
	const Ref<FileAccess> file = FileAccess::open(hash_path, FileAccess::WRITE);
	RETURN_VALUE_IF_MSG(file.is_null(), ERR_FILE_CANT_OPEN, "Cannot open MD5 file '" + hash_path + "'.");

	file->store_line("source_md5=\"" + FileAccess::get_md5(source_path) + "\"");
	if (dest_paths.size()) {
		file->store_line("dest_md5=\"" + FileAccess::get_multiple_md5(dest_paths) + "\"\n");
	}
	return OK;
}

} // namespace EditorFileSystemImportWriter
