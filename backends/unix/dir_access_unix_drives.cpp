/**************************************************************************/
/*  dir_access_unix_drives.cpp                                            */

#include "dir_access_unix_drives.h"

#ifdef UNIX_ENABLED

#include "core/os/os.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

#if __has_include(<mntent.h>)
#include <mntent.h>
#endif

static bool starts_with(const char *in_text, const char *in_prefix) {
	return strncmp(in_text, in_prefix, strlen(in_prefix)) == 0;
}

static void add_unique(List<String> &io_drives, const String &in_name) {
	if (!io_drives.find(in_name)) {
		io_drives.push_back(in_name);
	}
}

bool unix_is_user_mount(const char *in_device, const char *in_mount_dir) {
	if (!starts_with(in_device, "/dev")) {
		return false;
	}
	for (const char *prefix : { "/media", "/mnt", "/home", "/run/media" }) {
		if (starts_with(in_mount_dir, prefix)) {
			return true;
		}
	}
	return false;
}

String unix_bookmark_path(const char *in_line) {
	if (!starts_with(in_line, "file://")) {
		return String();
	}
	// A bookmark may be followed by a label after a space.
	const Vector<String> words = String::utf8(in_line + strlen("file://")).strip_edges().split_spaces();
	return words.is_empty() ? String() : words[0].uri_file_decode();
}

#if __has_include(<mntent.h>) && defined(LINUXBSD_ENABLED)
static void add_mounted_drives(List<String> &io_drives) {
	FILE *table = setmntent("/etc/mtab", "r");
	if (table == nullptr) {
		return;
	}
	mntent entry;
	char buffer[4096];
	while (getmntent_r(table, &entry, buffer, sizeof(buffer))) {
		if (entry.mnt_dir != nullptr && unix_is_user_mount(entry.mnt_fsname, entry.mnt_dir)) {
			add_unique(io_drives, String::utf8(entry.mnt_dir));
		}
	}
	endmntent(table);
}
#endif

static void add_bookmarks(const char *in_home, List<String> &io_drives) {
	// The file lists the XDG folders (Documents, Downloads and so on) and the bookmarks of the user.
	char path[1024];
	snprintf(path, sizeof(path), "%s/.config/gtk-3.0/bookmarks", in_home);
	FILE *file = fopen(path, "r");
	if (file == nullptr) {
		return;
	}
	char line[1024];
	while (fgets(line, sizeof(line), file)) {
		const String folder = unix_bookmark_path(line);
		if (!folder.is_empty()) {
			add_unique(io_drives, folder);
		}
	}
	fclose(file);
}

void unix_collect_drives(List<String> &out_drives) {
	out_drives.push_back("/");

#if __has_include(<mntent.h>) && defined(LINUXBSD_ENABLED)
	add_mounted_drives(out_drives);
#endif

	const char *home = getenv("HOME");
	if (home) {
		add_unique(out_drives, String::utf8(home));
		add_bookmarks(home, out_drives);

		const String desktop = OS::get_singleton()->get_system_dir(OS::SystemDir::SYSTEM_DIR_DESKTOP);
		if (!desktop.is_empty()) {
			add_unique(out_drives, desktop);
		}
	}

	out_drives.sort();
}

#endif // UNIX_ENABLED
