/**************************************************************************/
/*  file_access_encrypted.cpp                                             */

#include "file_access_encrypted.h"

#include "core/variant/variant.h"

Error FileAccessEncrypted::open_and_parse(Ref<FileAccess> in_base, const Vector<uint8_t> &in_key, Mode in_mode, bool in_with_magic, const Vector<uint8_t> &in_iv_arg) {
	RETURN_VALUE_IF_MSG(file.is_valid(), ERR_ALREADY_IN_USE, vformat("Can't open file while another file from path '%s' is open.", file->get_path_absolute()));
	RETURN_VALUE_IF(in_key.size() != 32, ERR_INVALID_PARAMETER);

	pos = 0;
	eofed = false;
	use_magic = in_with_magic;

	if (in_mode == MODE_WRITE_AES256) {
		data.clear();
		writing = true;
		file = in_base;
		key = in_key;
		if (in_iv_arg.is_empty()) {
			iv.resize(16);
			Error err = CryptoCore::generate_random(iv.ptrw(), 16);
			RETURN_VALUE_IF(err != OK, err);
		} else {
			RETURN_VALUE_IF(in_iv_arg.size() != 16, ERR_INVALID_PARAMETER);
			iv = in_iv_arg;
		}

	} else if (in_mode == MODE_READ) {
		writing = false;
		key = in_key;

		if (use_magic) {
			uint32_t magic = in_base->get_32();
			RETURN_VALUE_IF(magic != ENCRYPTED_HEADER_MAGIC, ERR_FILE_UNRECOGNIZED);
		}

		unsigned char md5d[16];
		in_base->get_buffer(md5d, 16);
		length = in_base->get_64();

		iv.resize(16);
		in_base->get_buffer(iv.ptrw(), 16);

		base = in_base->get_position();
		RETURN_VALUE_IF(in_base->get_length() < base + length, ERR_FILE_CORRUPT);
		uint64_t ds = length;
		if (ds % 16) {
			ds += 16 - (ds % 16);
		}
		data.resize(ds);

		uint64_t blen = in_base->get_buffer(data.ptrw(), ds);
		RETURN_VALUE_IF(blen != ds, ERR_FILE_CORRUPT);

		CryptoCore::decrypt_cfb(data.ptrw(), data.ptrw(), ds, key.ptrw(), key.size(), iv.ptrw());
		data.resize(length);

		unsigned char hash[16];
		RETURN_VALUE_IF(CryptoCore::md5(data.ptr(), data.size(), hash) != OK, ERR_BUG);

		RETURN_VALUE_IF_MSG(String::md5(hash) != String::md5(md5d), ERR_FILE_CORRUPT, "The MD5 sum of the decrypted file does not match the expected value. It could be that the file is corrupt, or that the provided decryption key is invalid.");

		file = in_base;
	}

	return OK;
}

Error FileAccessEncrypted::open_and_parse_password(Ref<FileAccess> in_base, const String &in_key, Mode in_mode) {
	String cs = in_key.md5_text();
	RETURN_VALUE_IF(cs.length() != 32, ERR_INVALID_PARAMETER);
	Vector<uint8_t> key_md5;
	key_md5.resize(32);
	for (int i = 0; i < 32; i++) {
		key_md5.write[i] = cs[i];
	}

	return open_and_parse(in_base, key_md5, in_mode);
}

Error FileAccessEncrypted::open_internal(const String &in_path, int in_mode_flags) {
	return OK;
}

void FileAccessEncrypted::_close() {
	if (file.is_null()) {
		return;
	}

	if (writing) {
		LocalVector<uint8_t> compressed;
		uint64_t len = data.size();
		if (len % 16) {
			len += 16 - (len % 16);
		}

		unsigned char hash[16];
		RETURN_IF(CryptoCore::md5(data.ptr(), data.size(), hash) != OK); // Bug?

		compressed.resize(len);
		memcpy(compressed.ptr(), data.ptr(), data.size());
		memset(compressed.ptr() + data.size(), 0, len - data.size());
		Error err = CryptoCore::encrypt_cfb(compressed.ptr(), compressed.ptr(), len, key.ptr(), key.size(), iv.ptr());
		RETURN_IF_MSG(err, "Error encrypting file data: " + itos(err));

		if (use_magic) {
			file->store_32(ENCRYPTED_HEADER_MAGIC);
		}

		file->store_buffer(hash, 16);
		file->store_64(data.size());
		file->store_buffer(iv.ptr(), 16);

		file->store_buffer(compressed.ptr(), compressed.size());
		data.clear();
	}

	file.unref();
}

bool FileAccessEncrypted::is_open() const {
	return file.is_valid();
}

String FileAccessEncrypted::get_path() const {
	if (file.is_valid()) {
		return file->get_path();
	} else {
		return "";
	}
}

String FileAccessEncrypted::get_path_absolute() const {
	if (file.is_valid()) {
		return file->get_path_absolute();
	} else {
		return "";
	}
}

void FileAccessEncrypted::seek(uint64_t in_position) {
	if (in_position > get_length()) {
		in_position = get_length();
	}

	pos = in_position;
	eofed = false;
}

void FileAccessEncrypted::seek_end(int64_t in_position) {
	seek(get_length() + in_position);
}

uint64_t FileAccessEncrypted::get_position() const {
	return pos;
}

uint64_t FileAccessEncrypted::get_length() const {
	return data.size();
}

bool FileAccessEncrypted::eof_reached() const {
	return eofed;
}

uint64_t FileAccessEncrypted::get_buffer(uint8_t *in_dst, uint64_t in_length_arg) const {
	RETURN_VALUE_IF_MSG(writing, -1, "File has not been opened in read mode.");

	if (!in_length_arg) {
		return 0;
	}

	RETURN_VALUE_IF_NULL(in_dst, -1);

	uint64_t to_copy = MIN(in_length_arg, get_length() - pos);

	memcpy(in_dst, data.ptr() + pos, to_copy);
	pos += to_copy;

	if (to_copy < in_length_arg) {
		eofed = true;
	}

	return to_copy;
}

Error FileAccessEncrypted::get_error() const {
	return eofed ? ERR_FILE_EOF : OK;
}

bool FileAccessEncrypted::store_buffer(const uint8_t *in_src, uint64_t in_length_arg) {
	RETURN_VALUE_IF_MSG(!writing, false, "File has not been opened in write mode.");

	if (!in_length_arg) {
		return true;
	}

	RETURN_VALUE_IF_NULL(in_src, false);

	if (pos + in_length_arg >= get_length()) {
		RETURN_VALUE_IF(data.resize(pos + in_length_arg) != OK, false);
	}

	memcpy(data.ptrw() + pos, in_src, in_length_arg);
	pos += in_length_arg;

	return true;
}

void FileAccessEncrypted::flush() {
	RETURN_IF_MSG(!writing, "File has not been opened in write mode.");

	// encrypted files keep data in memory till close()
}

bool FileAccessEncrypted::file_exists(const String &in_name_arg) {
	Ref<FileAccess> fa = FileAccess::open(in_name_arg, FileAccess::READ);
	if (fa.is_null()) {
		return false;
	}
	return true;
}

uint64_t FileAccessEncrypted::_get_modified_time(const String &in_file) {
	if (file.is_valid()) {
		return file->get_modified_time(in_file);
	} else {
		return 0;
	}
}

uint64_t FileAccessEncrypted::_get_access_time(const String &in_file) {
	if (file.is_valid()) {
		return file->get_access_time(in_file);
	} else {
		return 0;
	}
}

int64_t FileAccessEncrypted::_get_size(const String &in_file) {
	if (file.is_valid()) {
		return file->get_size(in_file);
	} else {
		return -1;
	}
}

BitField<FileAccess::UnixPermissionFlags> FileAccessEncrypted::_get_unix_permissions(const String &in_file) {
	if (file.is_valid()) {
		return file->_get_unix_permissions(in_file);
	}
	return 0;
}

Error FileAccessEncrypted::_set_unix_permissions(const String &in_file, BitField<FileAccess::UnixPermissionFlags> in_permissions) {
	if (file.is_valid()) {
		return file->_set_unix_permissions(in_file, in_permissions);
	}
	return FAILED;
}

bool FileAccessEncrypted::_get_hidden_attribute(const String &in_file) {
	if (file.is_valid()) {
		return file->_get_hidden_attribute(in_file);
	}
	return false;
}

Error FileAccessEncrypted::_set_hidden_attribute(const String &in_file, bool in_hidden) {
	if (file.is_valid()) {
		return file->_set_hidden_attribute(in_file, in_hidden);
	}
	return FAILED;
}

bool FileAccessEncrypted::_get_read_only_attribute(const String &in_file) {
	if (file.is_valid()) {
		return file->_get_read_only_attribute(in_file);
	}
	return false;
}

Error FileAccessEncrypted::_set_read_only_attribute(const String &in_file, bool in_ro) {
	if (file.is_valid()) {
		return file->_set_read_only_attribute(in_file, in_ro);
	}
	return FAILED;
}

void FileAccessEncrypted::close() {
	_close();
}

FileAccessEncrypted::~FileAccessEncrypted() {
	_close();
}
