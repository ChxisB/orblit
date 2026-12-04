/**************************************************************************/
/*  file_access_android.h                                                 */

#pragma once

#include "core/io/file_access.h"

#include <android/asset_manager.h>
#include <android/log.h>
#include <jni.h>

class FileAccessAndroid : public FileAccess {
	ORBLIT_SOFTCLASS(FileAccessAndroid, FileAccess);
	static AAssetManager *asset_manager;
	static jobject j_asset_manager;

	mutable AAsset *asset = nullptr;
	mutable uint64_t len = 0;
	mutable uint64_t pos = 0;
	mutable bool eof = false;
	String absolute_path;
	String path_src;

	void _close();

public:
	virtual Error open_internal(const String &in_path, int in_mode_flags) override; // open a file
	virtual bool is_open() const override; // true when file is open

	/// returns the path for the current open file
	virtual String get_path() const override;
	/// returns the absolute path for the current open file
	virtual String get_path_absolute() const override;

	virtual void seek(uint64_t in_position) override; // seek to a given position
	virtual void seek_end(int64_t in_position = 0) override; // seek from the end of file
	virtual uint64_t get_position() const override; // get position in the file
	virtual uint64_t get_length() const override; // get size of the file

	virtual bool eof_reached() const override; // reading passed EOF

	virtual Error resize(int64_t in_length_arg) override { return ERR_UNAVAILABLE; }
	virtual uint64_t get_buffer(uint8_t *in_dst, uint64_t in_length_arg) const override;

	virtual Error get_error() const override; // get last error

	virtual void flush() override;
	virtual bool store_buffer(const uint8_t *in_src, uint64_t in_length_arg) override;

	virtual bool file_exists(const String &in_path) override; // return true if a file exists

	virtual uint64_t _get_modified_time(const String &in_file) override { return 0; }
	virtual uint64_t _get_access_time(const String &in_file) override { return 0; }
	virtual int64_t _get_size(const String &in_file) override;
	virtual BitField<FileAccess::UnixPermissionFlags> _get_unix_permissions(const String &in_file) override { return 0; }
	virtual Error _set_unix_permissions(const String &in_file, BitField<FileAccess::UnixPermissionFlags> in_permissions) override { return ERR_UNAVAILABLE; }

	virtual bool _get_hidden_attribute(const String &in_file) override { return false; }
	virtual Error _set_hidden_attribute(const String &in_file, bool in_hidden) override { return ERR_UNAVAILABLE; }
	virtual bool _get_read_only_attribute(const String &in_file) override { return false; }
	virtual Error _set_read_only_attribute(const String &in_file, bool in_ro) override { return ERR_UNAVAILABLE; }

	virtual void close() override;

	static void setup(jobject in_asset_manager);

	static void terminate();

	~FileAccessAndroid();
};
