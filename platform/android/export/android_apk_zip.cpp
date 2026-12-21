/**************************************************************************/
/*  android_apk_zip.cpp                                                   */

#include "android_apk_zip.h"

#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/os/os.h"

namespace {

constexpr int PAGE_ALIGNMENT = 16 * 1024;
constexpr int WORD_ALIGNMENT = 4;
constexpr int NAME_CAPACITY = 16384;
// A stored entry may already carry padding, and a new page alignment pad can follow it.
constexpr int EXTRA_READ_CAPACITY = 16384 - WORD_ALIGNMENT;
constexpr int EXTRA_CAPACITY = EXTRA_READ_CAPACITY + PAGE_ALIGNMENT;

const char *const STORED_SUFFIXES[] = {
	// Images.
	".jpg",
	".jpeg",
	".png",
	".gif",
	".webp",
	// Audio.
	".wav",
	".mp2",
	".mp3",
	".ogg",
	".aac",
	".m4a",
	".amr",
	".awb",
	".wma",
	// Video.
	".mpg",
	".mpeg",
	".mp4",
	".m4v",
	".3gp",
	".3gpp",
	".3g2",
	".3gpp2",
	".wmv",
	// Music and ringtone formats.
	".mid",
	".midi",
	".smf",
	".jet",
	".rtttl",
	".imy",
	".xmf",
	// Engine files that are already packed or too small to gain from deflate.
	".cfb",
	".oscnb",
	".ctex",
	".stex",
	".opack",
};

zip_fileinfo current_zip_fileinfo() {
	const OS::DateTime now = OS::get_singleton()->get_datetime();
	zip_fileinfo info;
	memset(&info, 0, sizeof(info));
	info.tmz_date.tm_year = now.year;
	info.tmz_date.tm_mon = now.month - 1; // zero based
	info.tmz_date.tm_mday = now.day;
	info.tmz_date.tm_hour = now.hour;
	info.tmz_date.tm_min = now.minute;
	info.tmz_date.tm_sec = now.second;
	return info;
}

bool copy_aligned_entry(unzFile in_source, zipFile in_target, int64_t &io_bias) {
	unz_file_info info;
	memset(&info, 0, sizeof(info));
	char name[NAME_CAPACITY];
	Vector<uint8_t> extra;
	extra.resize(EXTRA_CAPACITY);
	if (unzGetCurrentFileInfo(in_source, &info, name, NAME_CAPACITY, extra.ptrw(), EXTRA_READ_CAPACITY, nullptr, 0) != UNZ_OK) {
		return false;
	}
	const String entry_name = String::utf8(name);
	const int extra_size = MIN((int)info.size_file_extra, EXTRA_READ_CAPACITY);

	Vector<uint8_t> data;
	data.resize(info.compressed_size);
	int method;
	int level;
	unzOpenCurrentFile2(in_source, &method, &level, 1); // raw read
	const int64_t data_offset = unzGetCurrentFileZStreamPos64(in_source);
	unzReadCurrentFile(in_source, data.ptrw(), data.size());
	unzCloseCurrentFile(in_source);

	int padding = 0;
	if (!info.compression_method) {
		padding = android_zip_padding(data_offset + io_bias, entry_name.ends_with(".so"));
	}
	memset(extra.ptrw() + extra_size, 0, padding);

	const zip_fileinfo times = current_zip_fileinfo();
	zipOpenNewFileInZip2(in_target, entry_name.utf8().get_data(), &times, extra.ptr(), extra_size + padding, nullptr, 0, nullptr, method, level, 1);
	zipWriteInFileInZip(in_target, data.ptr(), data.size());
	zipCloseFileInZipRaw(in_target, info.uncompressed_size, info.crc);
	io_bias += padding;
	return true;
}

} // namespace

bool android_should_compress_asset(const String &in_path, const Vector<uint8_t> &in_data) {
	const String lowered = in_path.to_lower();
	for (const char *suffix : STORED_SUFFIXES) {
		if (lowered.ends_with(suffix)) {
			return false;
		}
	}
	// Resources that start with the packed marker are compressed already.
	const bool packed = in_data.size() >= 4 && in_data[0] == 'R' && in_data[1] == 'S' && in_data[2] == 'C' && in_data[3] == 'C';
	return !packed;
}

void android_zip_write(zipFile in_zip, const String &in_name, const Vector<uint8_t> &in_data, int in_method) {
	const zip_fileinfo times = current_zip_fileinfo();
	zipOpenNewFileInZip(in_zip, in_name.utf8().get_data(), &times, nullptr, 0, nullptr, 0, nullptr, in_method, Z_DEFAULT_COMPRESSION);
	zipWriteInFileInZip(in_zip, in_data.ptr(), in_data.size());
	zipCloseFileInZip(in_zip);
}

int android_zip_padding(int64_t in_offset, bool in_page_aligned) {
	const int64_t unit = in_page_aligned ? PAGE_ALIGNMENT : WORD_ALIGNMENT;
	return (unit - in_offset % unit) % unit;
}

Error android_align_apk(const String &in_unaligned_path, const String &in_aligned_path) {
	Ref<FileAccess> source_file;
	zlib_filefunc_def source_io = zipio_create_io(&source_file);
	unzFile source = unzOpen2(in_unaligned_path.utf8().get_data(), &source_io);
	if (!source) {
		return ERR_FILE_NOT_FOUND;
	}
	Ref<FileAccess> target_file;
	zlib_filefunc_def target_io = zipio_create_io(&target_file);
	zipFile target = zipOpen2(in_aligned_path.utf8().get_data(), APPEND_STATUS_CREATE, nullptr, &target_io);

	// Every pad shifts the data that follows, so the offsets are corrected by the pads so far.
	int64_t bias = 0;
	int status = unzGoToFirstFile(source);
	while (status == UNZ_OK && copy_aligned_entry(source, target, bias)) {
		status = unzGoToNextFile(source);
	}
	zipClose(target, nullptr);
	unzClose(source);
	return OK;
}

AndroidTempFiles::~AndroidTempFiles() {
	for (const String &path : paths) {
		if (FileAccess::exists(path)) {
			DirAccess::remove_file_or_error(path);
		}
	}
}
