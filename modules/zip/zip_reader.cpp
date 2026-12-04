/**************************************************************************/
/*  zip_reader.cpp                                                        */

#include "zip_reader.h"

#include "core/error/error_macros.h"
#include "core/io/zip_io.h"
#include "core/object/class_registry.h"

Error ZIPReader::open(const String &in_path) {
	if (fa.is_valid()) {
		close();
	}

	zlib_filefunc_def io = zipio_create_io(&fa);
	uzf = unzOpen2(in_path.utf8().get_data(), &io);
	return uzf != nullptr ? OK : FAILED;
}

Error ZIPReader::close() {
	RETURN_VALUE_IF_MSG(fa.is_null(), FAILED, "ZIPReader cannot be closed because it is not open.");

	Error err = unzClose(uzf) == UNZ_OK ? OK : FAILED;
	if (err == OK) {
		ASSERT_IN_DEV_BUILD(fa.is_null());
		uzf = nullptr;
	}

	return err;
}

PackedStringArray ZIPReader::get_files() {
	RETURN_VALUE_IF_MSG(fa.is_null(), PackedStringArray(), "ZIPReader must be opened before use.");

	unz_global_info gi;
	int err = unzGetGlobalInfo(uzf, &gi);
	RETURN_VALUE_IF(err != UNZ_OK, PackedStringArray());
	if (gi.number_entry == 0) {
		return PackedStringArray();
	}

	err = unzGoToFirstFile(uzf);
	RETURN_VALUE_IF(err != UNZ_OK, PackedStringArray());

	List<String> s;
	do {
		unz_file_info64 file_info;
		String filepath;

		err = orblit_unzip_get_current_file_info(uzf, file_info, filepath);
		if (err == UNZ_OK) {
			s.push_back(filepath);
		}
	} while (unzGoToNextFile(uzf) == UNZ_OK);

	PackedStringArray arr;
	arr.resize(s.size());
	int idx = 0;
	for (const List<String>::Element *E = s.front(); E; E = E->next()) {
		arr.set(idx++, E->get());
	}
	return arr;
}

PackedByteArray ZIPReader::read_file(const String &in_path, bool in_case_sensitive) {
	RETURN_VALUE_IF_MSG(fa.is_null(), PackedByteArray(), "ZIPReader must be opened before use.");

	int err = UNZ_OK;

	// Locate and open the file.
	err = orblit_unzip_locate_file(uzf, in_path, in_case_sensitive);
	RETURN_VALUE_IF_MSG(err != UNZ_OK, PackedByteArray(), "File does not exist in zip archive: " + in_path);
	err = unzOpenCurrentFile(uzf);
	RETURN_VALUE_IF_MSG(err != UNZ_OK, PackedByteArray(), "Could not open file within zip archive.");

	// Read the file info.
	unz_file_info info;
	err = unzGetCurrentFileInfo(uzf, &info, nullptr, 0, nullptr, 0, nullptr, 0);
	RETURN_VALUE_IF_MSG(err != UNZ_OK, PackedByteArray(), "Unable to read file information from zip archive.");
	RETURN_VALUE_IF_MSG(info.uncompressed_size > INT_MAX, PackedByteArray(), "File contents too large to read from zip archive (>2 GB).");

	// Read the file data.
	PackedByteArray data;
	data.resize(info.uncompressed_size);
	uint8_t *buffer = data.ptrw();
	int to_read = data.size();
	while (to_read > 0) {
		int bytes_read = unzReadCurrentFile(uzf, buffer, to_read);
		RETURN_VALUE_IF_MSG(bytes_read < 0, PackedByteArray(), "IO/zlib error reading file from zip archive.");
		RETURN_VALUE_IF_MSG(bytes_read == UNZ_EOF && to_read != 0, PackedByteArray(), "Incomplete file read from zip archive.");
		ASSERT_IN_DEV_BUILD(bytes_read <= to_read);
		buffer += bytes_read;
		to_read -= bytes_read;
	}

	// Verify the data and return.
	err = unzCloseCurrentFile(uzf);
	RETURN_VALUE_IF_MSG(err != UNZ_OK, PackedByteArray(), "CRC error reading file from zip archive.");
	return data;
}

bool ZIPReader::file_exists(const String &in_path, bool in_case_sensitive) {
	RETURN_VALUE_IF_MSG(fa.is_null(), false, "ZIPReader must be opened before use.");

	int cs = in_case_sensitive ? 1 : 2;
	if (unzLocateFile(uzf, in_path.utf8().get_data(), cs) != UNZ_OK) {
		return false;
	}
	if (unzOpenCurrentFile(uzf) != UNZ_OK) {
		return false;
	}

	unzCloseCurrentFile(uzf);
	return true;
}

int ZIPReader::get_compression_level(const String &in_path, bool in_case_sensitive) {
	RETURN_VALUE_IF_MSG(fa.is_null(), -1, "ZIPReader must be opened before use.");

	int cs = in_case_sensitive ? 1 : 2;
	if (unzLocateFile(uzf, in_path.utf8().get_data(), cs) != UNZ_OK) {
		return -1;
	}

	int method;
	int level;
	if (unzOpenCurrentFile2(uzf, &method, &level, 1) != UNZ_OK) {
		return -1;
	}

	unzCloseCurrentFile(uzf);

	return level;
}

ZIPReader::ZIPReader() {}

ZIPReader::~ZIPReader() {
	if (fa.is_valid()) {
		close();
	}
}

void ZIPReader::register_members() {
	ClassRegistry::bind_method(D_METHOD("open", "path"), &ZIPReader::open);
	ClassRegistry::bind_method(D_METHOD("close"), &ZIPReader::close);
	ClassRegistry::bind_method(D_METHOD("get_files"), &ZIPReader::get_files);
	ClassRegistry::bind_method(D_METHOD("read_file", "path", "case_sensitive"), &ZIPReader::read_file, DEFVAL(Variant(true)));
	ClassRegistry::bind_method(D_METHOD("file_exists", "path", "case_sensitive"), &ZIPReader::file_exists, DEFVAL(Variant(true)));
	ClassRegistry::bind_method(D_METHOD("get_compression_level", "path", "case_sensitive"), &ZIPReader::get_compression_level, DEFVAL(Variant(true)));
}
