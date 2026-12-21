/**************************************************************************/
/*  dir_access_unix.cpp                                                   */

#include "dir_access_unix.h"

#if defined(UNIX_ENABLED)

#include "backends/unix/dir_access_unix_drives.h"
#include "backends/unix/dir_access_unix_fstype.h"
#include "backends/unix/os_unix_text.h"

#include <sys/stat.h>
#include <sys/statvfs.h>

#include <cerrno>
#include <climits>
#include <cstdio>
#include <cstring>
#ifdef __linux__
#include <sys/statfs.h>
#endif
#ifdef LINUXBSD_ENABLED
#include <fcntl.h>
#include <sys/ioctl.h>
#endif

// A relative path starts in the folder this object is in.
static String anchored(const String &in_folder, const String &in_path) {
	return in_path.is_relative_path() ? in_folder.path_join(in_path) : in_path;
}

static String without_trailing_slash(const String &in_path) {
	return in_path.ends_with("/") ? in_path.left(-1) : in_path;
}

// A link, or a file system that does not fill in the entry type, needs stat to
// tell. stat follows a link to what it points to.
static bool entry_is_directory(const dirent &in_entry, const String &in_folder, const String &in_name) {
	if (in_entry.d_type != DT_UNKNOWN && in_entry.d_type != DT_LNK) {
		return in_entry.d_type == DT_DIR;
	}
	struct stat info = {};
	return stat(in_folder.path_join(in_name).utf8().get_data(), &info) == 0 && S_ISDIR(info.st_mode);
}

String DirAccessUnix::fix_path(const String &in_path) const {
	return DirAccess::fix_path(in_path).simplify_path();
}

Error DirAccessUnix::list_dir_begin() {
	list_dir_end();

	dir_stream = opendir(current_dir.utf8().get_data());
	return dir_stream ? OK : ERR_CANT_OPEN;
}

String DirAccessUnix::get_next() {
	if (!dir_stream) {
		return "";
	}
	const dirent *entry = readdir(dir_stream);
	if (entry == nullptr) {
		list_dir_end();
		return "";
	}

	const String name = fix_unicode_name(entry->d_name);
	_cisdir = entry_is_directory(*entry, current_dir, name);
	_cishidden = is_hidden(name);
	return name;
}

bool DirAccessUnix::current_is_dir() const {
	return _cisdir;
}

bool DirAccessUnix::current_is_hidden() const {
	return _cishidden;
}

void DirAccessUnix::list_dir_end() {
	if (dir_stream) {
		closedir(dir_stream);
	}
	dir_stream = nullptr;
	_cisdir = false;
}

bool DirAccessUnix::file_exists(String in_file) {
	GLOBAL_LOCK_FUNCTION

	const String path = fix_path(anchored(current_dir, in_file));
	struct stat info = {};
	return stat(path.utf8().get_data(), &info) == 0 && !S_ISDIR(info.st_mode);
}

bool DirAccessUnix::dir_exists(String in_dir_arg) {
	GLOBAL_LOCK_FUNCTION

	const String path = fix_path(anchored(get_current_dir(), in_dir_arg));
	struct stat info = {};
	return stat(path.utf8().get_data(), &info) == 0 && S_ISDIR(info.st_mode);
}

bool DirAccessUnix::is_readable(String in_dir_arg) {
	GLOBAL_LOCK_FUNCTION

	const String path = fix_path(anchored(get_current_dir(), in_dir_arg));
	return access(path.utf8().get_data(), R_OK) == 0;
}

bool DirAccessUnix::is_writable(String in_dir_arg) {
	GLOBAL_LOCK_FUNCTION

	const String path = fix_path(anchored(get_current_dir(), in_dir_arg));
	return access(path.utf8().get_data(), W_OK) == 0;
}

uint64_t DirAccessUnix::get_modified_time(String in_file) {
	const String path = fix_path(anchored(current_dir, in_file));
	struct stat info = {};
	if (stat(path.utf8().get_data(), &info) != 0) {
		RETURN_VALUE_AFTER_ERROR(0);
	}
	return info.st_mtime;
}

int DirAccessUnix::get_drive_count() {
	List<String> drives;
	unix_collect_drives(drives);
	return drives.size();
}

String DirAccessUnix::get_drive(int in_drive) {
	List<String> drives;
	unix_collect_drives(drives);
	RETURN_VALUE_IF_BAD_INDEX(in_drive, drives.size(), "");
	return drives.get(in_drive);
}

int DirAccessUnix::get_current_drive() {
	// The drive with the longest name that starts the current folder is the one it is on.
	// The count and the names come from the virtual functions, which a platform may replace.
	const String folder = get_current_dir().to_lower();
	int best = 0;
	int best_length = -1;
	const int count = get_drive_count();
	for (int i = 0; i < count; i++) {
		const String name = get_drive(i).to_lower();
		if (best_length < name.length() && folder.begins_with(name)) {
			best_length = name.length();
			best = i;
		}
	}
	return best;
}

bool DirAccessUnix::drives_are_shortcuts() {
	return true;
}

Error DirAccessUnix::make_dir(String in_dir_arg) {
	GLOBAL_LOCK_FUNCTION

	const String path = fix_path(anchored(get_current_dir(), in_dir_arg));
	if (mkdir(path.utf8().get_data(), S_IRWXU | S_IRWXG | S_IROTH | S_IXOTH) == 0) {
		return OK;
	}
	return errno == EEXIST ? ERR_ALREADY_EXISTS : ERR_CANT_CREATE;
}

Error DirAccessUnix::change_dir(String in_dir_arg) {
	GLOBAL_LOCK_FUNCTION

	in_dir_arg = fix_path(in_dir_arg);

	// The target is tried with a real chdir. The process goes back to this folder afterwards.
	String previous_dir;
	RETURN_VALUE_IF(!unix_read_working_directory(previous_dir), ERR_BUG);

	String target = in_dir_arg.is_relative_path() ? current_dir.path_join(in_dir_arg).simplify_path() : in_dir_arg;
	if (chdir(target.utf8().get_data()) != 0) {
		return ERR_INVALID_PARAMETER;
	}

	// A target outside the root folder is refused. Links can lead out of it, so
	// the folder the system really entered is checked as well.
	const String root = _get_root_path();
	if (!root.is_empty() && !target.begins_with(root)) {
		String entered;
		RETURN_VALUE_IF(!unix_read_working_directory(entered), ERR_BUG);
		if (!entered.begins_with(root)) {
			target = current_dir;
		}
	}

	current_dir = target;
	RETURN_VALUE_IF(chdir(previous_dir.utf8().get_data()) != 0, ERR_BUG);
	return OK;
}

String DirAccessUnix::get_current_dir(bool in_include_drive) const {
	const String root = _get_root_path();
	if (root.is_empty()) {
		return current_dir;
	}
	// The folder is shown below the root string instead of its real location.
	const String below_root = current_dir.replace_first(root, "");
	return _get_root_string() + (below_root.begins_with("/") ? below_root.substr(1) : below_root);
}

Error DirAccessUnix::rename(String in_path, String in_new_path) {
	const String from = without_trailing_slash(fix_path(anchored(get_current_dir(), in_path)));
	const String to = without_trailing_slash(fix_path(anchored(get_current_dir(), in_new_path)));

	if (::rename(from.utf8().get_data(), to.utf8().get_data()) == 0) {
		return OK;
	}
	if (errno != EXDEV) {
		return FAILED;
	}
	// The two folders are on different devices, so copy the file and then remove the original.
	const Error copy_error = copy(from, to);
	return copy_error != OK ? copy_error : remove(from);
}

Error DirAccessUnix::remove(String in_path) {
	const String path = without_trailing_slash(fix_path(anchored(get_current_dir(), in_path)));

	struct stat info = {};
	if (lstat(path.utf8().get_data(), &info) != 0) {
		return FAILED;
	}

	// A link to a folder goes away like a file. The folder it points to stays.
	const bool is_folder = S_ISDIR(info.st_mode) && !is_link(path);
	const int removed = is_folder ? ::rmdir(path.utf8().get_data()) : ::unlink(path.utf8().get_data());
	if (removed != 0) {
		return FAILED;
	}
	if (remove_notification_func != nullptr) {
		remove_notification_func(path);
	}
	return OK;
}

bool DirAccessUnix::is_link(String in_file) {
	const String path = without_trailing_slash(fix_path(anchored(get_current_dir(), in_file)));
	struct stat info = {};
	return lstat(path.utf8().get_data(), &info) == 0 && S_ISLNK(info.st_mode);
}

String DirAccessUnix::read_link(String in_file) {
	const String path = without_trailing_slash(fix_path(anchored(get_current_dir(), in_file)));

	char buffer[PATH_MAX];
	memset(buffer, 0, PATH_MAX);
	const ssize_t length = readlink(path.utf8().get_data(), buffer, sizeof(buffer));
	String target;
	if (length > 0) {
		target.append_utf8(buffer, length);
	}
	return target;
}

Error DirAccessUnix::create_link(String in_source, String in_target) {
	const String source = fix_path(in_source);
	const String link = fix_path(anchored(get_current_dir(), in_target));
	return symlink(source.utf8().get_data(), link.utf8().get_data()) == 0 ? OK : FAILED;
}

uint64_t DirAccessUnix::get_space_left() {
	struct statvfs info;
	if (statvfs(current_dir.utf8().get_data(), &info) != 0) {
		return 0;
	}
	return static_cast<uint64_t>(info.f_bavail) * static_cast<uint64_t>(info.f_frsize);
}

String DirAccessUnix::get_filesystem_type() const {
#ifdef __linux__
	struct statfs info;
	if (statfs(current_dir.utf8().get_data(), &info) != 0) {
		return "";
	}
	return unix_filesystem_name(static_cast<unsigned int>(info.f_type));
#else
	// Only Linux reports a type here.
	return "";
#endif
}

bool DirAccessUnix::is_hidden(const String &in_name_arg) {
	return in_name_arg != "." && in_name_arg != ".." && in_name_arg.begins_with(".");
}

#if defined(LINUXBSD_ENABLED)
// Reads the case folding flag of a folder. Returns false when the file system has none.
static bool read_casefold_flag(const String &in_path, bool &out_casefold) {
	const int descriptor = ::open(in_path.utf8().get_data(), O_RDONLY | O_NONBLOCK);
	if (descriptor == -1) {
		return false;
	}
	constexpr long casefold_flag = 0x40000000; // FS_CASEFOLD_FL
	long flags = 0;
	const bool known = ioctl(descriptor, _IOR('f', 1, long), &flags) >= 0;
	::close(descriptor);
	out_casefold = (flags & casefold_flag) != 0;
	return known;
}
#endif

bool DirAccessUnix::is_case_sensitive(const String &in_path) const {
#if defined(LINUXBSD_ENABLED)
	String path = in_path;
	if (!path.is_absolute_path()) {
		path = get_current_dir().path_join(path);
	}
	bool casefold = false;
	if (read_casefold_flag(fix_path(path), casefold)) {
		return !casefold;
	}
#endif
	return true;
}

bool DirAccessUnix::is_equivalent(const String &in_path_a, const String &in_path_b) const {
	struct stat first = {};
	struct stat second = {};
	if (stat(fix_path(in_path_a).utf8().get_data(), &first) != 0 || stat(fix_path(in_path_b).utf8().get_data(), &second) != 0) {
		return DirAccess::is_equivalent(in_path_a, in_path_b);
	}
	return first.st_dev == second.st_dev && first.st_ino == second.st_ino;
}

DirAccessUnix::DirAccessUnix() {
	// Start in the absolute form of the working directory.
	RETURN_IF(!unix_read_working_directory(current_dir));
	change_dir(current_dir);
}

DirAccessUnix::RemoveNotificationFunc DirAccessUnix::remove_notification_func = nullptr;

DirAccessUnix::~DirAccessUnix() {
	list_dir_end();
}

#endif // UNIX_ENABLED
