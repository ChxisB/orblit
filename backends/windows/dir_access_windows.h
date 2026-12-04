/**************************************************************************/
/*  dir_access_windows.h                                                  */

#pragma once

#ifdef WINDOWS_ENABLED

#include "core/io/dir_access.h"

struct DirAccessWindowsPrivate;

class DirAccessWindows : public DirAccess {
	ORBLIT_SOFTCLASS(DirAccessWindows, DirAccess);
	enum {
		MAX_DRIVES = 26
	};

	DirAccessWindowsPrivate *p = nullptr;
	/* Windows stuff */

	struct DriveInfo {
		String path;
		String label;
	};

	LocalVector<DriveInfo> drives;
	void _update_drives();

	String current_dir;

	bool _cisdir = false;
	bool _cishidden = false;

protected:
	virtual String fix_path(const String &in_path) const override;

public:
	virtual Error list_dir_begin() override; ///< This starts dir listing
	virtual String get_next() override;
	virtual bool current_is_dir() const override;
	virtual bool current_is_hidden() const override;
	virtual void list_dir_end() override; ///<

	virtual int get_drive_count() override;
	virtual String get_drive(int in_drive) override;
	virtual String get_drive_label(int in_drive) override;

	virtual Error change_dir(String in_dir_arg) override; ///< can be relative or absolute, return false on success
	virtual String get_current_dir(bool in_include_drive = true) const override; ///< return current dir location

	virtual bool file_exists(String in_file) override;
	virtual bool dir_exists(String in_dir_arg) override;

	virtual Error make_dir(String in_dir_arg) override;

	virtual Error rename(String in_path, String in_new_path) override;
	virtual Error remove(String in_path) override;

	virtual bool is_link(String in_file) override;
	virtual String read_link(String in_file) override;
	virtual Error create_link(String in_source, String in_target) override;

	uint64_t get_space_left() override;

	virtual String get_filesystem_type() const override;
	virtual bool is_case_sensitive(const String &in_path) const override;
	virtual bool is_equivalent(const String &in_path_a, const String &in_path_b) const override;

	DirAccessWindows();
	~DirAccessWindows();
};

#endif // WINDOWS_ENABLED
