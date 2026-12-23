/**************************************************************************/
/*  zip_io.cpp                                                            */

#include "zip_io.h"

#include "core/containers/local_vector.h"

int orblit_unzip_get_current_file_info(unzFile in_zip_file, unz_file_info64 &out_file_info, String &out_filepath) {
	const uLong short_file_path_buffer_size = 16384ul;
	char short_file_path_buffer[short_file_path_buffer_size];

	int err = unzGetCurrentFileInfo64(in_zip_file, &out_file_info, short_file_path_buffer, short_file_path_buffer_size, nullptr, 0, nullptr, 0);
	if (unlikely((err != UNZ_OK) || (out_file_info.size_filename > short_file_path_buffer_size))) {
		LocalVector<char> long_file_path_buffer;
		long_file_path_buffer.resize(out_file_info.size_filename);

		err = unzGetCurrentFileInfo64(in_zip_file, &out_file_info, long_file_path_buffer.ptr(), long_file_path_buffer.size(), nullptr, 0, nullptr, 0);
		if (err != UNZ_OK) {
			return err;
		}
		out_filepath = String::utf8(long_file_path_buffer.ptr(), out_file_info.size_filename);
	} else {
		out_filepath = String::utf8(short_file_path_buffer, out_file_info.size_filename);
	}

	return err;
}

int orblit_unzip_locate_file(unzFile in_zip_file, const String &in_filepath, bool in_case_sensitive) {
	int err = unzGoToFirstFile(in_zip_file);
	while (err == UNZ_OK) {
		unz_file_info64 current_file_info;
		String current_filepath;
		err = orblit_unzip_get_current_file_info(in_zip_file, current_file_info, current_filepath);
		if (err == UNZ_OK) {
			bool filepaths_are_equal = in_case_sensitive ? (in_filepath == current_filepath) : (in_filepath.nocasecmp_to(current_filepath) == 0);
			if (filepaths_are_equal) {
				return UNZ_OK;
			}
			err = unzGoToNextFile(in_zip_file);
		}
	}
	return err;
}

bool orblit_unzip_name_escapes(const String &in_name) {
	// Unpackers join a name to their folder, so only a ".." part leads out.
	return in_name.replace_char('\\', '/').split("/").has("..");
}

//

void *zipio_open(voidpf in_opaque, const char *in_fname, int in_mode) {
	Ref<FileAccess> *fa = reinterpret_cast<Ref<FileAccess> *>(in_opaque);
	RETURN_VALUE_IF_NULL(fa, nullptr);

	String fname = String::utf8(in_fname);

	int file_access_mode = 0;
	if (in_mode & ZLIB_FILEFUNC_MODE_READ) {
		file_access_mode |= FileAccess::READ;
	}
	if (in_mode & ZLIB_FILEFUNC_MODE_WRITE) {
		file_access_mode |= FileAccess::WRITE;
	}
	if (in_mode & ZLIB_FILEFUNC_MODE_CREATE) {
		file_access_mode |= FileAccess::WRITE_READ;
	}

	(*fa) = FileAccess::open(fname, file_access_mode);
	if (fa->is_null()) {
		return nullptr;
	}

	return in_opaque;
}

uLong zipio_read(voidpf in_opaque, voidpf in_stream, void *in_buf_arg, uLong in_size_arg) {
	Ref<FileAccess> *fa = reinterpret_cast<Ref<FileAccess> *>(in_opaque);
	RETURN_VALUE_IF_NULL(fa, 0);
	RETURN_VALUE_IF(fa->is_null(), 0);

	return (*fa)->get_buffer((uint8_t *)in_buf_arg, in_size_arg);
}

uLong zipio_write(voidpf in_opaque, voidpf in_stream, const void *in_buf_arg, uLong in_size_arg) {
	Ref<FileAccess> *fa = reinterpret_cast<Ref<FileAccess> *>(in_opaque);
	RETURN_VALUE_IF_NULL(fa, 0);
	RETURN_VALUE_IF(fa->is_null(), 0);

	bool fa_success = (*fa)->store_buffer((uint8_t *)in_buf_arg, in_size_arg);

	if (fa_success) {
		return in_size_arg;
	}

	return 0;
}

long zipio_tell(voidpf in_opaque, voidpf in_stream) {
	Ref<FileAccess> *fa = reinterpret_cast<Ref<FileAccess> *>(in_opaque);
	RETURN_VALUE_IF_NULL(fa, 0);
	RETURN_VALUE_IF(fa->is_null(), 0);

	return (*fa)->get_position();
}

long zipio_seek(voidpf in_opaque, voidpf in_stream, uLong in_offset_arg, int in_origin) {
	Ref<FileAccess> *fa = reinterpret_cast<Ref<FileAccess> *>(in_opaque);
	RETURN_VALUE_IF_NULL(fa, 0);
	RETURN_VALUE_IF(fa->is_null(), 0);

	uint64_t pos = in_offset_arg;
	switch (in_origin) {
		case ZLIB_FILEFUNC_SEEK_CUR:
			pos = (*fa)->get_position() + in_offset_arg;
			break;
		case ZLIB_FILEFUNC_SEEK_END:
			pos = (*fa)->get_length() + in_offset_arg;
			break;
		default:
			break;
	}

	(*fa)->seek(pos);
	return 0;
}

int zipio_close(voidpf in_opaque, voidpf in_stream) {
	Ref<FileAccess> *fa = reinterpret_cast<Ref<FileAccess> *>(in_opaque);
	RETURN_VALUE_IF_NULL(fa, 0);
	RETURN_VALUE_IF(fa->is_null(), 0);

	fa->unref();
	return 0;
}

int zipio_testerror(voidpf in_opaque, voidpf in_stream) {
	Ref<FileAccess> *fa = reinterpret_cast<Ref<FileAccess> *>(in_opaque);
	RETURN_VALUE_IF_NULL(fa, 1);
	RETURN_VALUE_IF(fa->is_null(), 0);

	return (fa->is_valid() && (*fa)->get_error() != OK) ? 1 : 0;
}

voidpf zipio_alloc(voidpf in_opaque, uInt in_items, uInt in_size_arg) {
	voidpf ptr = heap_alloc_zeroed((size_t)in_items * in_size_arg);
	return ptr;
}

void zipio_free(voidpf in_opaque, voidpf out_address) {
	heap_free(out_address);
}

zlib_filefunc_def zipio_create_io(Ref<FileAccess> *in_data_arg) {
	zlib_filefunc_def io;
	io.opaque = (void *)in_data_arg;
	io.zopen_file = zipio_open;
	io.zread_file = zipio_read;
	io.zwrite_file = zipio_write;
	io.ztell_file = zipio_tell;
	io.zseek_file = zipio_seek;
	io.zclose_file = zipio_close;
	io.zerror_file = zipio_testerror;
	io.alloc_mem = zipio_alloc;
	io.free_mem = zipio_free;
	return io;
}
