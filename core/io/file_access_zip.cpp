/**************************************************************************/
/*  file_access_zip.cpp                                                   */

#ifdef MINIZIP_ENABLED

#include "file_access_zip.h"

#include "core/io/file_access.h"

extern "C" {

struct ZipData {
	Ref<FileAccess> f;
};

static void *orblit_open(voidpf in_opaque, const char *in_fname, int in_mode) {
	if (in_mode & ZLIB_FILEFUNC_MODE_WRITE) {
		return nullptr;
	}

	Ref<FileAccess> f = FileAccess::open(String::utf8(in_fname), FileAccess::READ);
	RETURN_VALUE_IF(f.is_null(), nullptr);

	ZipData *zd = heap_new(ZipData);
	zd->f = f;
	return zd;
}

static uLong orblit_read(voidpf in_opaque, voidpf in_stream, void *out_buf_arg, uLong in_size_arg) {
	ZipData *zd = (ZipData *)in_stream;
	zd->f->get_buffer((uint8_t *)out_buf_arg, in_size_arg);
	return in_size_arg;
}

static uLong orblit_write(voidpf in_opaque, voidpf in_stream, const void *in_buf_arg, uLong in_size_arg) {
	return 0;
}

static long orblit_tell(voidpf in_opaque, voidpf in_stream) {
	ZipData *zd = (ZipData *)in_stream;
	return zd->f->get_position();
}

static long orblit_seek(voidpf in_opaque, voidpf in_stream, uLong in_offset_arg, int in_origin) {
	ZipData *zd = (ZipData *)in_stream;

	uint64_t pos = in_offset_arg;
	switch (in_origin) {
		case ZLIB_FILEFUNC_SEEK_CUR:
			pos = zd->f->get_position() + in_offset_arg;
			break;
		case ZLIB_FILEFUNC_SEEK_END:
			pos = zd->f->get_length() + in_offset_arg;
			break;
		default:
			break;
	}

	zd->f->seek(pos);
	return 0;
}

static int orblit_close(voidpf in_opaque, voidpf in_stream) {
	ZipData *zd = (ZipData *)in_stream;
	heap_delete(zd);
	return 0;
}

static int orblit_testerror(voidpf in_opaque, voidpf in_stream) {
	ZipData *zd = (ZipData *)in_stream;
	return zd->f->get_error() != OK ? 1 : 0;
}

static voidpf orblit_alloc(voidpf in_opaque, uInt in_items, uInt in_size_arg) {
	return heap_alloc((size_t)in_items * in_size_arg);
}

static void orblit_free(voidpf in_opaque, voidpf out_address) {
	heap_free(out_address);
}
} // extern "C"

void ZipArchive::close_handle(unzFile in_file) const {
	RETURN_IF_NULL_MSG(in_file, "Cannot close a file if none is open.");
	unzCloseCurrentFile(in_file);
	unzClose(in_file);
}

unzFile ZipArchive::get_file_handle(const String &in_file) const {
	RETURN_VALUE_IF_MSG(!file_exists(in_file), nullptr, vformat("File '%s' doesn't exist.", in_file));
	File file = files[in_file];

	zlib_filefunc_def io;
	memset(&io, 0, sizeof(io));

	io.opaque = nullptr;
	io.zopen_file = orblit_open;
	io.zread_file = orblit_read;
	io.zwrite_file = orblit_write;

	io.ztell_file = orblit_tell;
	io.zseek_file = orblit_seek;
	io.zclose_file = orblit_close;
	io.zerror_file = orblit_testerror;

	io.alloc_mem = orblit_alloc;
	io.free_mem = orblit_free;

	unzFile pkg = unzOpen2(packages[file.package].filename.utf8().get_data(), &io);
	RETURN_VALUE_IF_NULL_MSG(pkg, nullptr, vformat("Cannot open file '%s'.", packages[file.package].filename));
	int unz_err = unzGoToFilePos(pkg, &file.file_pos);
	if (unz_err != UNZ_OK || unzOpenCurrentFile(pkg) != UNZ_OK) {
		unzClose(pkg);
		RETURN_VALUE_AFTER_ERROR(nullptr);
	}

	return pkg;
}

bool ZipArchive::try_open_pack(const String &in_path, bool in_replace_files, uint64_t in_offset_arg, const Vector<uint8_t> &in_decryption_key) {
	// load with offset feature only supported for PCK files
	RETURN_VALUE_IF_MSG(in_offset_arg != 0, false, "Invalid PCK data. Note that loading files with a non-zero offset isn't supported with ZIP archives.");

	if (in_path.get_extension().nocasecmp_to("zip") != 0 && in_path.get_extension().nocasecmp_to("pcz") != 0) {
		return false;
	}

	zlib_filefunc_def io;
	memset(&io, 0, sizeof(io));

	io.opaque = nullptr;
	io.zopen_file = orblit_open;
	io.zread_file = orblit_read;
	io.zwrite_file = orblit_write;

	io.ztell_file = orblit_tell;
	io.zseek_file = orblit_seek;
	io.zclose_file = orblit_close;
	io.zerror_file = orblit_testerror;

	unzFile zfile = unzOpen2(in_path.utf8().get_data(), &io);
	RETURN_VALUE_IF_NULL(zfile, false);

	unz_global_info64 gi;
	int err = unzGetGlobalInfo64(zfile, &gi);
	RETURN_VALUE_IF(err != UNZ_OK, false);

	Package pkg;
	pkg.filename = in_path;
	packages.push_back(pkg);
	int pkg_num = packages.size() - 1;

	for (uint64_t i = 0; i < gi.number_entry; i++) {
		char filename_inzip[256];

		unz_file_info64 file_info;
		err = unzGetCurrentFileInfo64(zfile, &file_info, filename_inzip, sizeof(filename_inzip), nullptr, 0, nullptr, 0);
		CONTINUE_IF(err != UNZ_OK);

		File f;
		f.package = pkg_num;
		unzGetFilePos(zfile, &f.file_pos);

		String fname = String("res://") + String::utf8(filename_inzip);
		files[fname] = f;

		uint8_t md5[16] = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };
		PackedData::get_singleton()->add_path(in_path, fname, 1, 0, md5, this, in_replace_files, false);
		//printf("packed data add path %s, %s\n", in_name_arg.utf8().get_data(), fname.utf8().get_data());

		if ((i + 1) < gi.number_entry) {
			unzGoToNextFile(zfile);
		}
	}

	unzClose(zfile);

	return true;
}

bool ZipArchive::file_exists(const String &in_name_arg) const {
	return files.has(in_name_arg);
}

Ref<FileAccess> ZipArchive::get_file(const String &in_path, PackedData::PackedFile *in_file, const Vector<uint8_t> &in_decryption_key) {
	return heap_new(FileAccessZip(in_path, *in_file));
}

ZipArchive *ZipArchive::get_singleton() {
	if (instance == nullptr) {
		instance = heap_new(ZipArchive);
	}

	return instance;
}

ZipArchive::ZipArchive() {
	instance = this;
}

ZipArchive::~ZipArchive() {
	packages.clear();
}

Error FileAccessZip::open_internal(const String &in_path, int in_mode_flags) {
	_close();

	RETURN_VALUE_IF(in_mode_flags & FileAccess::WRITE, FAILED);
	ZipArchive *arch = ZipArchive::get_singleton();
	RETURN_VALUE_IF_NULL(arch, FAILED);
	zfile = arch->get_file_handle(in_path);
	RETURN_VALUE_IF_NULL(zfile, FAILED);

	int err = unzGetCurrentFileInfo64(zfile, &file_info, nullptr, 0, nullptr, 0, nullptr, 0);
	RETURN_VALUE_IF(err != UNZ_OK, FAILED);

	return OK;
}

void FileAccessZip::_close() {
	if (!zfile) {
		return;
	}

	ZipArchive *arch = ZipArchive::get_singleton();
	RETURN_IF_NULL(arch);
	arch->close_handle(zfile);
	zfile = nullptr;
}

bool FileAccessZip::is_open() const {
	return zfile != nullptr;
}

void FileAccessZip::seek(uint64_t in_position) {
	RETURN_IF_NULL(zfile);

	unzSeekCurrentFile(zfile, in_position);
}

void FileAccessZip::seek_end(int64_t in_position) {
	RETURN_IF_NULL(zfile);
	unzSeekCurrentFile(zfile, get_length() + in_position);
}

uint64_t FileAccessZip::get_position() const {
	RETURN_VALUE_IF_NULL(zfile, 0);
	return unztell64(zfile);
}

uint64_t FileAccessZip::get_length() const {
	RETURN_VALUE_IF_NULL(zfile, 0);
	return file_info.uncompressed_size;
}

bool FileAccessZip::eof_reached() const {
	RETURN_VALUE_IF_NULL(zfile, true);

	return at_eof;
}

uint64_t FileAccessZip::get_buffer(uint8_t *in_dst, uint64_t in_length_arg) const {
	RETURN_VALUE_IF(!in_dst && in_length_arg > 0, -1);
	RETURN_VALUE_IF_NULL(zfile, -1);

	at_eof = unzeof(zfile);
	if (at_eof) {
		return 0;
	}
	int64_t read = unzReadCurrentFile(zfile, in_dst, in_length_arg);
	RETURN_VALUE_IF(read < 0, read);
	if ((uint64_t)read < in_length_arg) {
		at_eof = true;
	}
	return read;
}

Error FileAccessZip::get_error() const {
	if (!zfile) {
		return ERR_UNCONFIGURED;
	}
	if (eof_reached()) {
		return ERR_FILE_EOF;
	}

	return OK;
}

void FileAccessZip::flush() {
	RETURN_AFTER_ERROR();
}

bool FileAccessZip::store_buffer(const uint8_t *in_src, uint64_t in_length_arg) {
	RETURN_VALUE_AFTER_ERROR(false);
}

bool FileAccessZip::file_exists(const String &in_name_arg) {
	return false;
}

void FileAccessZip::close() {
	_close();
}

FileAccessZip::FileAccessZip(const String &in_path, const PackedData::PackedFile &in_file) {
	open_internal(in_path, FileAccess::READ);
}

FileAccessZip::~FileAccessZip() {
	_close();
}

#endif // MINIZIP_ENABLED
