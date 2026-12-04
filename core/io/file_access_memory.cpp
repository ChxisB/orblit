/**************************************************************************/
/*  file_access_memory.cpp                                                */

#include "file_access_memory.h"

#include "core/config/project_settings.h"

static HashMap<String, Vector<uint8_t>> *files = nullptr;

void FileAccessMemory::register_file(const String &in_name_arg, const Vector<uint8_t> &in_data_arg) {
	if (!files) {
		files = heap_new((HashMap<String, Vector<uint8_t>>));
	}

	String name;
	if (ProjectSettings::get_singleton()) {
		name = ProjectSettings::get_singleton()->globalize_path(in_name_arg);
	} else {
		name = in_name_arg;
	}
	//name = DirAccess::normalize_path(name);

	(*files)[name] = in_data_arg;
}

void FileAccessMemory::cleanup() {
	if (!files) {
		return;
	}

	heap_delete(files);
}

Ref<FileAccess> FileAccessMemory::create() {
	return heap_new(FileAccessMemory);
}

bool FileAccessMemory::file_exists(const String &in_name_arg) {
	String name = fix_path(in_name_arg);
	//name = DirAccess::normalize_path(name);

	return files && (files->find(name) != nullptr);
}

Error FileAccessMemory::open_custom(const uint8_t *in_data_arg, uint64_t in_len_arg) {
	data = (uint8_t *)in_data_arg;
	length = in_len_arg;
	pos = 0;
	return OK;
}

Error FileAccessMemory::open_internal(const String &in_path, int in_mode_flags) {
	RETURN_VALUE_IF_NULL(files, ERR_FILE_NOT_FOUND);

	String name = fix_path(in_path);
	//name = DirAccess::normalize_path(name);

	HashMap<String, Vector<uint8_t>>::Iterator E = files->find(name);
	RETURN_VALUE_IF_MSG(!E, ERR_FILE_NOT_FOUND, vformat("Can't find file '%s'.", in_path));

	data = E->value.ptrw();
	length = E->value.size();
	pos = 0;

	return OK;
}

bool FileAccessMemory::is_open() const {
	return data != nullptr;
}

void FileAccessMemory::seek(uint64_t in_position) {
	RETURN_IF_NULL(data);
	RETURN_IF(in_position > length);
	pos = in_position;
}

void FileAccessMemory::seek_end(int64_t in_position) {
	RETURN_IF_NULL(data);
	RETURN_IF((int64_t)length + in_position < 0);
	seek(length + in_position);
}

uint64_t FileAccessMemory::get_position() const {
	RETURN_VALUE_IF_NULL(data, 0);
	return pos;
}

uint64_t FileAccessMemory::get_length() const {
	RETURN_VALUE_IF_NULL(data, 0);
	return length;
}

bool FileAccessMemory::eof_reached() const {
	return pos >= length;
}

uint64_t FileAccessMemory::get_buffer(uint8_t *in_dst, uint64_t in_length_arg) const {
	if (!in_length_arg) {
		return 0;
	}

	RETURN_VALUE_IF_NULL(in_dst, -1);
	RETURN_VALUE_IF_NULL(data, -1);

	uint64_t left = length - pos;
	uint64_t read = MIN(in_length_arg, left);

	if (read < in_length_arg) {
		PRINT_WARNING("Reading less data than requested");
	}

	memcpy(in_dst, &data[pos], read);
	pos += read;

	return read;
}

Error FileAccessMemory::get_error() const {
	return pos >= length ? ERR_FILE_EOF : OK;
}

void FileAccessMemory::flush() {
	RETURN_IF_NULL(data);
}

bool FileAccessMemory::store_buffer(const uint8_t *in_src, uint64_t in_length_arg) {
	if (!in_length_arg) {
		return true;
	}

	RETURN_VALUE_IF_NULL(in_src, false);

	uint64_t left = length - pos;
	uint64_t write = MIN(in_length_arg, left);

	memcpy(&data[pos], in_src, write);
	pos += write;

	RETURN_VALUE_IF_MSG(write < in_length_arg, false, "Writing less data than requested.");

	return true;
}
