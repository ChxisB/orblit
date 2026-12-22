/**************************************************************************/
/*  macos_zip_entry.cpp                                                   */

#include "macos_zip_entry.h"

MacOSZipReader::MacOSZipReader(const String &in_path) {
	zlib_filefunc_def io = zipio_create_io(&io_file);
	zip = unzOpen2(in_path.utf8().get_data(), &io);
}

MacOSZipReader::~MacOSZipReader() {
	if (zip) {
		unzClose(zip);
	}
}

bool MacOSZipReader::next_entry(MacOSZipEntry &r_entry) {
	const int moved = started ? unzGoToNextFile(zip) : unzGoToFirstFile(zip);
	started = true;
	if (moved != UNZ_OK) {
		return false;
	}

	unz_file_info info;
	char name[16384];
	if (unzGetCurrentFileInfo(zip, &info, name, sizeof(name), nullptr, 0, nullptr, 0) != UNZ_OK) {
		return false;
	}
	r_entry.name = String::utf8(name);
	r_entry.size = info.uncompressed_size;
	// The high half of the attributes holds the Unix mode.
	r_entry.is_symlink = ((info.external_fa >> 16L) & 0120000) == 0120000;
	return true;
}

Vector<uint8_t> MacOSZipReader::read_current(uint64_t in_size) {
	Vector<uint8_t> data;
	data.resize(in_size);
	unzOpenCurrentFile(zip);
	unzReadCurrentFile(zip, data.ptrw(), data.size());
	unzCloseCurrentFile(zip);
	return data;
}
