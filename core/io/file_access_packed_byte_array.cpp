/**************************************************************************/
/*  file_access_packed_byte_array.cpp                                     */

#include "file_access_packed_byte_array.h"

Error FileAccessPackedByteArray::open_custom(const PackedByteArray &in_data_arg) {
	data = in_data_arg;
	pos = 0;
	return OK;
}

void FileAccessPackedByteArray::seek(uint64_t in_position) {
	RETURN_IF(in_position > (uint64_t)data.size());
	pos = in_position;
}

void FileAccessPackedByteArray::seek_end(int64_t in_position) {
	RETURN_IF((int64_t)data.size() + in_position < 0);
	seek(data.size() + in_position);
}

uint64_t FileAccessPackedByteArray::get_position() const {
	return pos;
}

uint64_t FileAccessPackedByteArray::get_length() const {
	return data.size();
}

bool FileAccessPackedByteArray::eof_reached() const {
	return pos >= (uint64_t)data.size();
}

uint64_t FileAccessPackedByteArray::get_buffer(uint8_t *in_dst, uint64_t in_length_arg) const {
	RETURN_VALUE_IF_NULL(in_dst, -1);

	const uint64_t left = pos < (uint64_t)data.size() ? data.size() - pos : 0;
	const uint64_t read = MIN(in_length_arg, left);

	if (read < in_length_arg) {
		PRINT_WARNING("Reading less data than requested");
	}

	// Indexing data at its end is out of range, so take the pointer and add to it.
	memcpy(in_dst, data.ptr() + pos, read);
	pos += read;

	return read;
}

Error FileAccessPackedByteArray::get_error() const {
	return pos >= (uint64_t)data.size() ? ERR_FILE_EOF : OK;
}

Error FileAccessPackedByteArray::resize(int64_t in_length_arg) {
	return data.resize(in_length_arg);
}

bool FileAccessPackedByteArray::store_buffer(const uint8_t *in_src, uint64_t in_length_arg) {
	if (!in_length_arg) {
		return true;
	}

	RETURN_VALUE_IF_NULL(in_src, false);

	uint64_t left = data.size() - pos;
	uint64_t write = MIN(in_length_arg, left);

	memcpy(data.ptrw() + pos, in_src, write);
	pos += write;

	RETURN_VALUE_IF_MSG(write < in_length_arg, false, "Writing less data than requested.");

	return true;
}
