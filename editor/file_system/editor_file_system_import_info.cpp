/**************************************************************************/
/*  editor_file_system_import_info.cpp                                    */

#include "editor_file_system_import_info.h"

#include "core/io/file_access.h"
#include "core/variant/variant_parser.h"

namespace EditorFileSystemImportInfo {

namespace {

// Walks the "key=value" items of a settings file. Tags such as [remap] are reported
// with an empty key.
class ItemReader {
public:
	struct Item {
		String key;
		Variant value;
		String tag;
	};

	explicit ItemReader(const Ref<FileAccess> &file, int first_line) :
			line(first_line) {
		stream.f = file;
	}

	// Gives OK for an item, ERR_FILE_EOF at the end and another error for broken text.
	Error next(Item &r_item) {
		VariantParser::Tag tag;
		const Error err = VariantParser::parse_tag_assign_eof(&stream, line, error_text, tag, r_item.key, r_item.value, nullptr, true);
		r_item.tag = tag.name;
		return err;
	}

	int get_line() const { return line; }
	const String &get_error_text() const { return error_text; }

private:
	VariantParser::StreamFile stream;
	int line;
	String error_text;
};

void print_parse_error(const String &file_label, const ItemReader &reader) {
	PRINT_ERROR("ResourceFormatImporter::load - '" + file_label + ":" + itos(reader.get_line()) + "' error '" + reader.get_error_text() + "'.");
}

// Failed imports are skipped until the user retries by hand, which avoids an endless reimport loop.
bool marks_failed_import(const String &key, const Variant &value) {
	return key == "valid" && !value.operator bool();
}

bool take_output(const String &key, const Variant &value, Vector<String> &r_paths) {
	if (key.begins_with("path")) {
		r_paths.push_back(value);
		return true;
	}
	if (key == "files") {
		const Array listed = value;
		for (const Variant &entry : listed) {
			r_paths.push_back(entry);
		}
		return true;
	}
	return false;
}

void take_details(const String &key, const Variant &value, ImportSummary &r_summary) {
	if (key == "importer_version") {
		r_summary.version = value;
	} else if (key == "importer") {
		r_summary.importer = value;
	} else if (key == "uid") {
		r_summary.has_uid = true;
	} else if (key == "source_file") {
		r_summary.source_file = value;
	} else if (key == "dest_files") {
		r_summary.dest_files = value;
	} else if (key == "metadata") {
		r_summary.metadata = value;
	}
}

// Text after the [remap] and [deps] sections holds the import parameters, which are not read here.
bool is_header_tag(const String &tag) {
	return tag == "remap" || tag == "deps";
}

} // namespace

ImportSummary read_import_file(const String &source_path) {
	ImportSummary summary;
	const String import_path = source_path + ".import";
	const Ref<FileAccess> file = FileAccess::open(import_path, FileAccess::READ);
	if (file.is_null()) {
		return summary;
	}

	ItemReader reader(file, 0);
	ItemReader::Item item;
	summary.status = ReadStatus::READ;
	while (true) {
		const Error err = reader.next(item);
		if (err == ERR_FILE_EOF) {
			break;
		}
		if (err != OK) {
			print_parse_error(import_path, reader);
			summary.status = ReadStatus::BROKEN;
			break;
		}
		if (item.key.is_empty()) {
			if (!is_header_tag(item.tag)) {
				break;
			}
			continue;
		}
		if (marks_failed_import(item.key, item.value)) {
			summary.status = ReadStatus::INVALID;
			break;
		}
		if (!take_output(item.key, item.value, summary.output_paths)) {
			take_details(item.key, item.value, summary);
		}
	}
	summary.lines_read = reader.get_line();
	return summary;
}

HashSummary read_hash_file(const String &source_path, const String &base_path, int first_line) {
	HashSummary summary;
	const Ref<FileAccess> file = FileAccess::open(base_path + ".md5", FileAccess::READ);
	if (file.is_null()) {
		return summary;
	}

	ItemReader reader(file, first_line);
	ItemReader::Item item;
	summary.status = ReadStatus::READ;
	while (true) {
		const Error err = reader.next(item);
		if (err == ERR_FILE_EOF) {
			break;
		}
		if (err != OK) {
			// The message names the settings file, as it always did.
			print_parse_error(source_path + ".import.md5", reader);
			summary.status = ReadStatus::BROKEN;
			break;
		}
		if (item.key == "source_md5") {
			summary.source_md5 = item.value;
		} else if (item.key == "dest_md5") {
			summary.dest_md5 = item.value;
		}
	}
	return summary;
}

} // namespace EditorFileSystemImportInfo
