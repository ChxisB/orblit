/**************************************************************************/
/*  dir_access_jandroid.h                                                 */

#pragma once

#include "backends/unix/dir_access_unix.h"

#include <jni.h>

/// Android implementation of the DirAccess interface used to provide access to
/// ACCESS_FILESYSTEM and ACCESS_RESOURCES directory resources.
/// The implementation use jni in order to comply with Android filesystem
/// access restriction.
class DirAccessJAndroid : public DirAccessUnix {
	ORBLIT_SOFTCLASS(DirAccessJAndroid, DirAccessUnix);
	static jobject dir_access_handler;
	static jclass cls;

	static jmethodID _dir_open;
	static jmethodID _dir_next;
	static jmethodID _dir_close;
	static jmethodID _dir_is_dir;
	static jmethodID _dir_exists;
	static jmethodID _file_exists;
	static jmethodID _get_drive_count;
	static jmethodID _get_drive;
	static jmethodID _make_dir;
	static jmethodID _get_space_left;
	static jmethodID _rename;
	static jmethodID _remove;
	static jmethodID _current_is_hidden;

public:
	virtual Error list_dir_begin() override; ///< This starts dir listing
	virtual String get_next() override;
	virtual bool current_is_dir() const override;
	virtual bool current_is_hidden() const override;
	virtual void list_dir_end() override; ///<

	virtual int get_drive_count() override;
	virtual String get_drive(int in_drive) override;
	virtual String get_current_dir(bool in_include_drive = true) const override; ///< return current dir location

	virtual Error change_dir(String in_dir_arg) override; ///< can be relative or absolute, return false on success

	virtual bool file_exists(String in_file) override;
	virtual bool dir_exists(String in_dir_arg) override;

	virtual Error make_dir(String in_dir_arg) override;
	virtual Error make_dir_recursive(const String &in_dir_arg) override;

	virtual Error rename(String in_from, String in_to) override;
	virtual Error remove(String in_name_arg) override;

	virtual bool is_link(String in_file) override { return false; }
	virtual String read_link(String in_file) override { return in_file; }
	virtual Error create_link(String in_source, String in_target) override { return ERR_UNAVAILABLE; }

	virtual uint64_t get_space_left() override;

	static void setup(jobject in_dir_access_handler);
	static void terminate();

	DirAccessJAndroid();
	~DirAccessJAndroid();

protected:
	String _get_root_string() const override;

private:
	int id = 0;

	int dir_open(String in_path);
	void dir_close(int in_id_arg);
	String get_absolute_path(String in_path);
};
