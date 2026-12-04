/**************************************************************************/
/*  dir_access_macos.h                                                    */

#pragma once

#if defined(UNIX_ENABLED)

#include "backends/unix/dir_access_unix.h"

#include <dirent.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

class DirAccessMacOS : public DirAccessUnix {
	ORBLIT_SOFTCLASS(DirAccessMacOS, DirAccessUnix);

protected:
	virtual String fix_unicode_name(const char *in_name_arg) const override;

	virtual int get_drive_count() override;
	virtual String get_drive(int in_drive) override;

	virtual bool is_hidden(const String &in_name_arg) override;
	virtual bool is_case_sensitive(const String &in_path) const override;

	virtual String get_filesystem_type() const override;

	virtual bool is_bundle(const String &in_file) const override;
};

#endif // UNIX ENABLED
