/**************************************************************************/
/*  file_access_patched.h                                                 */

#pragma once

#include "core/io/file_access.h"
#include "core/io/file_access_memory.h"

class FileAccessPatched : public FileAccess {
	ORBLIT_SOFTCLASS(FileAccessPatched, FileAccess);

	Ref<FileAccess> old_file;
	mutable Vector<uint8_t> patched_file_data;
	mutable Ref<FileAccessMemory> patched_file;
	mutable Error last_error = OK;

	Error _apply_patch() const;
	bool _try_apply_patch() const;

protected:
	virtual BitField<UnixPermissionFlags> _get_unix_permissions(const String &in_file) override { return 0; }
	virtual Error _set_unix_permissions(const String &in_file, BitField<UnixPermissionFlags> in_permissions) override { return FAILED; }

	virtual bool _get_hidden_attribute(const String &in_file) override { return false; }
	virtual Error _set_hidden_attribute(const String &in_file, bool in_hidden) override { return ERR_UNAVAILABLE; }

	virtual bool _get_read_only_attribute(const String &in_file) override { return false; }
	virtual Error _set_read_only_attribute(const String &in_file, bool in_ro) override { return ERR_UNAVAILABLE; }

	virtual uint64_t _get_modified_time(const String &in_file) override { return 0; }
	virtual uint64_t _get_access_time(const String &in_file) override { return 0; }
	virtual int64_t _get_size(const String &in_file) override { return -1; }

	virtual Error open_internal(const String &in_path, int in_mode_flags) override { return ERR_UNAVAILABLE; }

public:
	Error open_custom(const Ref<FileAccess> &in_old_file);

	virtual bool is_open() const override;

	virtual void seek(uint64_t in_position) override;
	virtual void seek_end(int64_t in_position = 0) override;

	virtual uint64_t get_position() const override;
	virtual uint64_t get_length() const override;
	virtual bool eof_reached() const override;
	virtual Error get_error() const override;

	virtual bool store_buffer(const uint8_t *in_src, uint64_t in_length_arg) override;
	virtual uint64_t get_buffer(uint8_t *in_dst, uint64_t in_length_arg) const override;
	virtual Error resize(int64_t in_length_arg) override { return ERR_UNAVAILABLE; }

	virtual void flush() override;
	virtual void close() override;

	virtual bool file_exists(const String &in_name_arg) override;
};
