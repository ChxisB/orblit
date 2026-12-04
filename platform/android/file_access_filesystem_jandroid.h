/**************************************************************************/
/*  file_access_filesystem_jandroid.h                                     */

#pragma once

#include "core/io/file_access.h"

#include <jni.h>

class FileAccessFilesystemJAndroid : public FileAccess {
	ORBLIT_SOFTCLASS(FileAccessFilesystemJAndroid, FileAccess);
	static jobject file_access_handler;
	static jclass cls;

	static jmethodID _file_open;
	static jmethodID _file_get_size;
	static jmethodID _file_seek;
	static jmethodID _file_seek_end;
	static jmethodID _file_tell;
	static jmethodID _file_eof;
	static jmethodID _file_set_eof;
	static jmethodID _file_read;
	static jmethodID _file_write;
	static jmethodID _file_flush;
	static jmethodID _file_close;
	static jmethodID _file_exists;
	static jmethodID _file_last_modified;
	static jmethodID _file_last_accessed;
	static jmethodID _file_resize;
	static jmethodID _file_size;

	int id;
	String absolute_path;
	String path_src;

	void _close(); ///< close a file
	void _set_eof(bool eof);

public:
	virtual Error open_internal(const String &in_path, int in_mode_flags) override; ///< open a file
	virtual bool is_open() const override; ///< true when file is open

	/// returns the path for the current open file
	virtual String get_path() const override;
	/// returns the absolute path for the current open file
	virtual String get_path_absolute() const override;

	virtual void seek(uint64_t in_position) override; ///< seek to a given position
	virtual void seek_end(int64_t in_position = 0) override; ///< seek from the end of file
	virtual uint64_t get_position() const override; ///< get position in the file
	virtual uint64_t get_length() const override; ///< get size of the file

	virtual bool eof_reached() const override; ///< reading passed EOF

	virtual Error resize(int64_t in_length_arg) override;
	virtual String get_line() const override; ///< get a line
	virtual uint64_t get_buffer(uint8_t *in_dst, uint64_t in_length_arg) const override;

	virtual Error get_error() const override; ///< get last error

	virtual void flush() override;
	virtual bool store_buffer(const uint8_t *in_src, uint64_t in_length_arg) override;

	virtual bool file_exists(const String &in_path) override; ///< return true if a file exists

	static void setup(jobject in_file_access_handler);
	static void terminate();

	virtual uint64_t _get_modified_time(const String &in_file) override;
	virtual uint64_t _get_access_time(const String &in_file) override;
	virtual int64_t _get_size(const String &in_file) override;
	virtual BitField<FileAccess::UnixPermissionFlags> _get_unix_permissions(const String &in_file) override { return 0; }
	virtual Error _set_unix_permissions(const String &in_file, BitField<FileAccess::UnixPermissionFlags> in_permissions) override { return ERR_UNAVAILABLE; }

	virtual bool _get_hidden_attribute(const String &in_file) override { return false; }
	virtual Error _set_hidden_attribute(const String &in_file, bool in_hidden) override { return ERR_UNAVAILABLE; }
	virtual bool _get_read_only_attribute(const String &in_file) override { return false; }
	virtual Error _set_read_only_attribute(const String &in_file, bool in_ro) override { return ERR_UNAVAILABLE; }

	virtual void close() override;

	FileAccessFilesystemJAndroid();
	~FileAccessFilesystemJAndroid();
};
