/**************************************************************************/
/*  file_access_unix.h                                                    */

#pragma once

#if defined(UNIX_ENABLED)

#include "core/io/file_access.h"

#include <cstdio>

class FileAccessUnix : public FileAccess {
	ORBLIT_SOFTCLASS(FileAccessUnix, FileAccess);
	FILE *f = nullptr;
	int flags = 0;
	void check_errors(bool in_write = false) const;
	mutable Error last_error = OK;
	String save_path;
	String path;
	String path_src;

	void _close();

#if defined(TOOLS_ENABLED)
	String get_real_path() const; // Returns the resolved real path for the current open file.
#endif

public:
	typedef void (*CloseNotificationFunc)(const String &in_file, int in_flags_arg);
	static CloseNotificationFunc close_notification_func;

	virtual Error open_internal(const String &in_path, int in_mode_flags) override; ///< open a file
	virtual bool is_open() const override; ///< true when file is open

	virtual String get_path() const override; /// returns the path for the current open file
	virtual String get_path_absolute() const override; /// returns the absolute path for the current open file

	virtual void seek(uint64_t in_position) override; ///< seek to a given position
	virtual void seek_end(int64_t in_position = 0) override; ///< seek from the end of file
	virtual uint64_t get_position() const override; ///< get position in the file
	virtual uint64_t get_length() const override; ///< get size of the file

	virtual bool eof_reached() const override; ///< reading passed EOF

	virtual uint64_t get_buffer(uint8_t *in_dst, uint64_t in_length_arg) const override;

	virtual Error get_error() const override; ///< get last error

	virtual Error resize(int64_t in_length_arg) override;
	virtual void flush() override;
	virtual bool store_buffer(const uint8_t *in_src, uint64_t in_length_arg) override; ///< store an array of bytes

	virtual bool file_exists(const String &in_path) override; ///< return true if a file exists

	virtual uint64_t _get_modified_time(const String &in_file) override;
	virtual uint64_t _get_access_time(const String &in_file) override;
	virtual int64_t _get_size(const String &in_file) override;
	virtual BitField<FileAccess::UnixPermissionFlags> _get_unix_permissions(const String &in_file) override;
	virtual Error _set_unix_permissions(const String &in_file, BitField<FileAccess::UnixPermissionFlags> in_permissions) override;

	virtual bool _get_hidden_attribute(const String &in_file) override;
	virtual Error _set_hidden_attribute(const String &in_file, bool in_hidden) override;
	virtual bool _get_read_only_attribute(const String &in_file) override;
	virtual Error _set_read_only_attribute(const String &in_file, bool in_ro) override;

	virtual PackedByteArray _get_extended_attribute(const String &in_file, const String &in_attribute_name) override;
	virtual Error _set_extended_attribute(const String &in_file, const String &in_attribute_name, const PackedByteArray &in_data_arg) override;
	virtual Error _remove_extended_attribute(const String &in_file, const String &in_attribute_name) override;
	virtual PackedStringArray _get_extended_attributes_list(const String &in_file) override;

	virtual void close() override;

	FileAccessUnix() {}
	virtual ~FileAccessUnix();
};

#endif // UNIX_ENABLED
