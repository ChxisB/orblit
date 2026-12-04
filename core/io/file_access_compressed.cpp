/**************************************************************************/
/*  file_access_compressed.cpp                                            */

#include "file_access_compressed.h"

#include "core/math/math_funcs_binary.h"

void FileAccessCompressed::configure(const String &in_magic, Compression::Mode in_mode, uint32_t in_block_size) {
	magic = in_magic.ascii().get_data();
	magic = (magic + "    ").substr(0, 4);

	cmode = in_mode;
	block_size = in_block_size;
}

Error FileAccessCompressed::open_after_magic(Ref<FileAccess> in_base) {
	f = in_base;
	cmode = (Compression::Mode)f->get_32();
	block_size = f->get_32();
	if (block_size == 0) {
		f.unref();
		RETURN_VALUE_AFTER_ERROR_MSG(ERR_FILE_CORRUPT, vformat("Can't open compressed file '%s' with block size 0, it is corrupted.", in_base->get_path()));
	}
	read_total = f->get_32();
	uint32_t bc = (read_total / block_size) + 1;
	uint64_t acc_ofs = f->get_position() + bc * 4;
	uint32_t max_bs = 0;
	for (uint32_t i = 0; i < bc; i++) {
		ReadBlock rb;
		rb.offset = acc_ofs;
		rb.csize = f->get_32();
		acc_ofs += rb.csize;
		max_bs = MAX(max_bs, rb.csize);
		read_blocks.push_back(rb);
	}

	comp_buffer.resize(max_bs);
	buffer.resize(block_size);
	read_ptr = buffer.ptrw();
	at_end = false;
	read_eof = false;
	read_block_count = bc;
	read_block_size = read_blocks.size() == 1 ? read_total : block_size;

	read_block = 0;
	read_pos = 0;

	return _try_load_block(0) ? OK : ERR_FILE_CORRUPT;
}

// Reads the block at the current file position. A cut file gives a short read and leaves
// the previous block in comp_buffer, so a short read is as fatal as bad data.
bool FileAccessCompressed::_try_load_block(uint32_t in_index) const {
	const uint32_t csize = read_blocks[in_index].csize;
	const bool loaded = f->get_buffer(comp_buffer.ptrw(), csize) == csize &&
			Compression::decompress(buffer.ptrw(), read_blocks.size() == 1 ? read_total : block_size, comp_buffer.ptr(), csize, cmode) != -1;
	if (!loaded) {
		at_end = true;
	}
	return loaded;
}

Error FileAccessCompressed::open_internal(const String &in_path, int in_mode_flags) {
	RETURN_VALUE_IF(in_mode_flags == READ_WRITE, ERR_UNAVAILABLE);
	_close();

	Error err;
	f = FileAccess::open(in_path, in_mode_flags, &err);
	if (err != OK) {
		//not openable
		f.unref();
		return err;
	}

	if (in_mode_flags & WRITE) {
		buffer.clear();
		writing = true;
		write_pos = 0;
		write_buffer_size = 256;
		buffer.resize(256);
		write_max = 0;
		write_ptr = buffer.ptrw();

		//don't store anything else unless it's done saving!
	} else {
		char rmagic[5];
		f->get_buffer((uint8_t *)rmagic, 4);
		rmagic[4] = 0;
		err = ERR_FILE_UNRECOGNIZED;
		if (magic != rmagic || (err = open_after_magic(f)) != OK) {
			f.unref();
			return err;
		}
	}

	return OK;
}

void FileAccessCompressed::_close() {
	if (f.is_null()) {
		return;
	}

	if (writing) {
		//save block table and all compressed blocks

		CharString mgc = magic.utf8();
		f->store_buffer((const uint8_t *)mgc.get_data(), mgc.length()); //write header 4
		f->store_32(cmode); //write compression mode 4
		f->store_32(block_size); //write block size 4
		f->store_32(uint32_t(write_max)); //max amount of data written 4
		uint32_t bc = (write_max / block_size) + 1;

		for (uint32_t i = 0; i < bc; i++) {
			f->store_32(0); //compressed sizes, will update later
		}

		uint32_t last_block_size = write_max % block_size;

		// Temporary buffer for compressed data blocks.
		LocalVector<uint8_t> temp_cblock;
		temp_cblock.resize(Compression::get_max_compressed_buffer_size(bc == 1 ? last_block_size : block_size, cmode));
		uint8_t *temp_cblock_ptr = temp_cblock.ptr();

		// Compress and store the blocks.
		LocalVector<uint32_t> block_sizes;
		for (uint32_t i = 0; i < bc; i++) {
			uint32_t bl = i == (bc - 1) ? last_block_size : block_size;
			uint8_t *bp = &write_ptr[i * block_size];

			const int64_t compressed_size = Compression::compress(temp_cblock_ptr, bp, bl, cmode);
			RETURN_IF_MSG(compressed_size < 0, "FileAccessCompressed: Error compressing data.");

			f->store_buffer(temp_cblock_ptr, (uint64_t)compressed_size);
			block_sizes.push_back(compressed_size);
		}

		f->seek(16); //ok write block sizes
		for (uint32_t i = 0; i < bc; i++) {
			f->store_32(block_sizes[i]);
		}
		f->seek_end();
		f->store_buffer((const uint8_t *)mgc.get_data(), mgc.length()); //magic at the end too
	} else {
		comp_buffer.clear();
		read_blocks.clear();
	}
	buffer.clear();
	f.unref();
}

bool FileAccessCompressed::is_open() const {
	return f.is_valid();
}

String FileAccessCompressed::get_path() const {
	if (f.is_valid()) {
		return f->get_path();
	} else {
		return "";
	}
}

String FileAccessCompressed::get_path_absolute() const {
	if (f.is_valid()) {
		return f->get_path_absolute();
	} else {
		return "";
	}
}

void FileAccessCompressed::seek(uint64_t in_position) {
	RETURN_IF_MSG(f.is_null(), "File must be opened before use.");

	if (writing) {
		RETURN_IF(in_position > write_max);

		write_pos = in_position;

	} else {
		RETURN_IF(in_position > read_total);
		if (in_position == read_total) {
			at_end = true;
		} else {
			at_end = false;
			read_eof = false;
			uint32_t block_idx = in_position / block_size;
			if (block_idx != read_block) {
				read_block = block_idx;
				f->seek(read_blocks[read_block].offset);
				RETURN_IF_MSG(!_try_load_block(read_block), "Compressed file is corrupt.");
				read_block_size = read_block == read_block_count - 1 ? read_total % block_size : block_size;
			}

			read_pos = in_position % block_size;
		}
	}
}

void FileAccessCompressed::seek_end(int64_t in_position) {
	RETURN_IF_MSG(f.is_null(), "File must be opened before use.");
	if (writing) {
		seek(write_max + in_position);
	} else {
		seek(read_total + in_position);
	}
}

uint64_t FileAccessCompressed::get_position() const {
	RETURN_VALUE_IF_MSG(f.is_null(), 0, "File must be opened before use.");
	if (writing) {
		return write_pos;
	} else {
		return (uint64_t)read_block * block_size + read_pos;
	}
}

uint64_t FileAccessCompressed::get_length() const {
	RETURN_VALUE_IF_MSG(f.is_null(), 0, "File must be opened before use.");
	if (writing) {
		return write_max;
	} else {
		return read_total;
	}
}

bool FileAccessCompressed::eof_reached() const {
	RETURN_VALUE_IF_MSG(f.is_null(), false, "File must be opened before use.");
	if (writing) {
		return false;
	} else {
		return read_eof;
	}
}

uint64_t FileAccessCompressed::get_buffer(uint8_t *in_dst, uint64_t in_length_arg) const {
	if (in_length_arg == 0) {
		return 0;
	}

	RETURN_VALUE_IF_NULL(in_dst, -1);
	RETURN_VALUE_IF_MSG(f.is_null(), -1, "File must be opened before use.");
	RETURN_VALUE_IF_MSG(writing, -1, "File has not been opened in read mode.");

	if (at_end) {
		read_eof = true;
		return 0;
	}

	uint64_t dst_idx = 0;
	while (true) {
		// Copy over as much of our current block as possible.
		const uint32_t copied_bytes_count = MIN(in_length_arg - dst_idx, read_block_size - read_pos);
		memcpy(in_dst + dst_idx, read_ptr + read_pos, copied_bytes_count);
		dst_idx += copied_bytes_count;
		read_pos += copied_bytes_count;

		if (dst_idx == in_length_arg) {
			// We're done! We read back all that was requested.
			return in_length_arg;
		}

		// We're not done yet; try reading the next block.
		read_block++;

		if (read_block >= read_block_count) {
			// We're done! We read back the whole file.
			read_block--;
			at_end = true;
			if (dst_idx + 1 < in_length_arg) {
				read_eof = true;
			}
			return dst_idx;
		}

		// Read the next block of compressed data.
		RETURN_VALUE_IF_MSG(!_try_load_block(read_block), -1, "Compressed file is corrupt.");
		read_block_size = read_block == read_block_count - 1 ? read_total % block_size : block_size;
		read_pos = 0;
	}

	return in_length_arg;
}

Error FileAccessCompressed::get_error() const {
	return read_eof ? ERR_FILE_EOF : OK;
}

void FileAccessCompressed::flush() {
	RETURN_IF_MSG(f.is_null(), "File must be opened before use.");
	RETURN_IF_MSG(!writing, "File has not been opened in write mode.");

	// compressed files keep data in memory till close()
}

bool FileAccessCompressed::store_buffer(const uint8_t *in_src, uint64_t in_length_arg) {
	RETURN_VALUE_IF_MSG(f.is_null(), false, "File must be opened before use.");
	RETURN_VALUE_IF_MSG(!writing, false, "File has not been opened in write mode.");

	if (write_pos + (in_length_arg) > write_max) {
		write_max = write_pos + (in_length_arg);
	}
	if (write_max > write_buffer_size) {
		write_buffer_size = Math::next_power_of_2(write_max);
		RETURN_VALUE_IF(buffer.resize(write_buffer_size) != OK, false);
		write_ptr = buffer.ptrw();
	}

	if (in_length_arg) {
		memcpy(write_ptr + write_pos, in_src, in_length_arg);
	}

	write_pos += in_length_arg;
	return true;
}

bool FileAccessCompressed::file_exists(const String &in_name_arg) {
	Ref<FileAccess> fa = FileAccess::open(in_name_arg, FileAccess::READ);
	if (fa.is_null()) {
		return false;
	}
	return true;
}

uint64_t FileAccessCompressed::_get_modified_time(const String &in_file) {
	if (f.is_valid()) {
		return f->get_modified_time(in_file);
	} else {
		return 0;
	}
}

uint64_t FileAccessCompressed::_get_access_time(const String &in_file) {
	if (f.is_valid()) {
		return f->get_access_time(in_file);
	} else {
		return 0;
	}
}

int64_t FileAccessCompressed::_get_size(const String &in_file) {
	if (f.is_valid()) {
		return f->get_size(in_file);
	} else {
		return -1;
	}
}

BitField<FileAccess::UnixPermissionFlags> FileAccessCompressed::_get_unix_permissions(const String &in_file) {
	if (f.is_valid()) {
		return f->_get_unix_permissions(in_file);
	}
	return 0;
}

Error FileAccessCompressed::_set_unix_permissions(const String &in_file, BitField<FileAccess::UnixPermissionFlags> in_permissions) {
	if (f.is_valid()) {
		return f->_set_unix_permissions(in_file, in_permissions);
	}
	return FAILED;
}

bool FileAccessCompressed::_get_hidden_attribute(const String &in_file) {
	if (f.is_valid()) {
		return f->_get_hidden_attribute(in_file);
	}
	return false;
}

Error FileAccessCompressed::_set_hidden_attribute(const String &in_file, bool in_hidden) {
	if (f.is_valid()) {
		return f->_set_hidden_attribute(in_file, in_hidden);
	}
	return FAILED;
}

bool FileAccessCompressed::_get_read_only_attribute(const String &in_file) {
	if (f.is_valid()) {
		return f->_get_read_only_attribute(in_file);
	}
	return false;
}

Error FileAccessCompressed::_set_read_only_attribute(const String &in_file, bool in_ro) {
	if (f.is_valid()) {
		return f->_set_read_only_attribute(in_file, in_ro);
	}
	return FAILED;
}

void FileAccessCompressed::close() {
	_close();
}

FileAccessCompressed::~FileAccessCompressed() {
	_close();
}
