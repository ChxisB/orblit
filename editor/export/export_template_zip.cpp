/**************************************************************************/
/*  export_template_zip.cpp                                               */

#include "export_template_zip.h"

TemplateZipReader::TemplateZipReader(const String &in_path) {
	zlib_filefunc_def io = zipio_create_io(&io_file);
	archive = unzOpen2(in_path.utf8().get_data(), &io);
}

TemplateZipReader::~TemplateZipReader() {
	if (archive) {
		unzClose(archive);
	}
}

bool TemplateZipReader::first() {
	cursor_status = unzGoToFirstFile(archive);
	return cursor_status == UNZ_OK;
}

bool TemplateZipReader::next() {
	cursor_status = unzGoToNextFile(archive);
	return cursor_status == UNZ_OK;
}

bool TemplateZipReader::get_entry(Entry &out_entry) const {
	unz_file_info info;
	char name[16384];
	if (unzGetCurrentFileInfo(archive, &info, name, sizeof(name), nullptr, 0, nullptr, 0) != UNZ_OK) {
		return false;
	}
	out_entry.path = String::utf8(name);
	out_entry.size = info.uncompressed_size;
	out_entry.attributes = info.external_fa;
	return true;
}

int TemplateZipReader::read(Vector<uint8_t> &out_data) {
	unz_file_info info = {};
	unzGetCurrentFileInfo(archive, &info, nullptr, 0, nullptr, 0, nullptr, 0);
	out_data.resize(info.uncompressed_size);

	unzOpenCurrentFile(archive);
	const int result = unzReadCurrentFile(archive, out_data.ptrw(), out_data.size());
	unzCloseCurrentFile(archive);
	return result;
}

int TemplateZipReader::count_entries() {
	int count = 0;
	for (bool ok = first(); ok; ok = next()) {
		count++;
	}
	return count;
}

bool write_extracted_file(const String &in_path, const Vector<uint8_t> &in_data, uint64_t in_attributes) {
	Ref<FileAccess> file = FileAccess::open(in_path, FileAccess::WRITE);
	if (file.is_null()) {
		return false;
	}
	file->store_buffer(in_data.ptr(), in_data.size());
	file.unref(); // Closes the file, so the mode below applies to a finished file.
#ifndef WINDOWS_ENABLED
	FileAccess::set_unix_permissions(in_path, (in_attributes >> 16) & 0x01FF);
#endif
	return true;
}
