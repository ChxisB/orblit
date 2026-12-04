/**************************************************************************/
/*  android_apk_zip.h                                                     */

#pragma once

#include "core/containers/vector.h"
#include "core/error/error_list.h"
#include "core/io/zip_io.h"
#include "core/string/ustring.h"

// Reports whether an asset is worth deflating. Formats that are already compressed
// are stored as they are, so that Android can map them straight from the APK.
bool android_should_compress_asset(const String &in_path, const Vector<uint8_t> &in_data);

// Adds one entry to an open zip file. The method is Z_DEFLATED or 0 for stored.
void android_zip_write(zipFile in_zip, const String &in_name, const Vector<uint8_t> &in_data, int in_method);

// Returns the number of padding bytes that bring a stored entry to its alignment.
// Shared objects are aligned to a 16 KiB page and everything else to 4 bytes.
int android_zip_padding(int64_t in_offset, bool in_page_aligned);

// Copies every entry without recompressing it and pads stored entries to their
// alignment. This has to run before the APK is signed.
Error android_align_apk(const String &in_unaligned_path, const String &in_aligned_path);

// Removes the listed files when it goes out of scope.
class AndroidTempFiles final {
	Vector<String> paths;

public:
	AndroidTempFiles() = default;
	AndroidTempFiles(const AndroidTempFiles &) = delete;
	AndroidTempFiles &operator=(const AndroidTempFiles &) = delete;
	~AndroidTempFiles();

	void add(const String &in_path) { paths.push_back(in_path); }
};
