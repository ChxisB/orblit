/**************************************************************************/
/*  file_access_unix.cpp                                                  */

#include "file_access_unix.h"

#if defined(UNIX_ENABLED)

#include "core/string/ustring.h"

#include <fcntl.h>
#include <sys/stat.h>
#include <sys/types.h>
#if !defined(__FreeBSD__) && !defined(__OpenBSD__) && !defined(__NetBSD__) && !defined(WEB_ENABLED)
#include <sys/xattr.h>
#endif
#include <unistd.h>

#include <cerrno>
#include <cstdlib>

void FileAccessUnix::check_errors(bool in_write) const {
	RETURN_IF_NULL_MSG(f, "File must be opened before use.");

	last_error = OK;
	if (ferror(f)) {
		if (in_write) {
			last_error = ERR_FILE_CANT_WRITE;
		} else {
			last_error = ERR_FILE_CANT_READ;
		}
	}
	if (!in_write && feof(f)) {
		last_error = ERR_FILE_EOF;
	}
}

Error FileAccessUnix::open_internal(const String &in_path, int in_mode_flags) {
	_close();

	path_src = in_path;
	path = fix_path(in_path);
	//printf("opening %s, %i\n", path.utf8().get_data(), Memory::get_static_mem_usage());

	RETURN_VALUE_IF_MSG(f, ERR_ALREADY_IN_USE, "File is already in use.");
	const char *mode_string;

	if (in_mode_flags == READ) {
		mode_string = "rb";
	} else if (in_mode_flags == WRITE) {
		mode_string = "wb";
	} else if (in_mode_flags == READ_WRITE) {
		mode_string = "rb+";
	} else if (in_mode_flags == WRITE_READ) {
		mode_string = "wb+";
	} else {
		return ERR_INVALID_PARAMETER;
	}

	/* pretty much every implementation that uses fopen as primary
	   backend (unix-compatible mostly) supports utf8 encoding */

	//printf("opening %s as %s\n", in_path.utf8().get_data(), path.utf8().get_data());
	struct stat st = {};
	int err = stat(path.utf8().get_data(), &st);
	if (!err) {
		switch (st.st_mode & S_IFMT) {
			case S_IFLNK:
			case S_IFREG:
				break;
			default:
				return ERR_FILE_CANT_OPEN;
		}
	}

#if defined(TOOLS_ENABLED)
	if (in_mode_flags & READ) {
		String real_path = get_real_path();
		if (real_path != path) {
			// Don't warn on symlinks, since they can be used to simply share addons on multiple projects.
			if (real_path.to_lower() == path.to_lower()) {
				// The File system is case insensitive, but other platforms can be sensitive to it
				// To ease cross-platform development, we issue a warning if users try to access
				// a file using the wrong case (which *works* on Windows and macOS, but won't on other
				// platforms).
				PRINT_WARNING(vformat("Case mismatch opening requested file '%s', stored as '%s' in the filesystem. This file will not open when exported to other case-sensitive platforms.", path, real_path));
			}
		}
	}
#endif

	if (is_backup_save_enabled() && (in_mode_flags == WRITE)) {
		// Set save path to the symlink target, not the link itself.
		String link;
		bool is_link = false;
		{
			CharString cs = path.utf8();
			struct stat lst = {};
			if (lstat(cs.get_data(), &lst) == 0) {
				is_link = S_ISLNK(lst.st_mode);
			}
			if (is_link) {
				char buf[PATH_MAX];
				memset(buf, 0, PATH_MAX);
				ssize_t len = readlink(cs.get_data(), buf, sizeof(buf));
				if (len > 0) {
					link.append_utf8(buf, len);
				}
				if (!link.is_absolute_path()) {
					link = path.get_base_dir().path_join(link);
				}
			}
		}
		save_path = is_link ? link : path;

		// Create a temporary file in the same directory as the target file.
		path = path + "-XXXXXX";
		CharString cs = path.utf8();
		int fd = mkstemp(cs.ptrw());
		if (fd == -1) {
			last_error = ERR_FILE_CANT_OPEN;
			return last_error;
		}

		struct stat file_stat = {};
		int error = stat(save_path.utf8().get_data(), &file_stat);
		if (!error) {
			fchmod(fd, file_stat.st_mode & 0xFFF); // Mask to remove file type
		} else {
			fchmod(fd, 0644); // Fallback permissions
		}

		path = String::utf8(cs.ptr());

		f = fdopen(fd, mode_string);
		if (f == nullptr) {
			// Delete temp file and close descriptor if open failed.
			::unlink(cs.ptr());
			::close(fd);
			last_error = ERR_FILE_CANT_OPEN;
			return last_error;
		}
	} else {
		f = fopen(path.utf8().get_data(), mode_string);
	}

	if (f == nullptr) {
		switch (errno) {
			case ENOENT: {
				last_error = ERR_FILE_NOT_FOUND;
			} break;
			default: {
				last_error = ERR_FILE_CANT_OPEN;
			} break;
		}
		return last_error;
	}

	// Set close on exec to avoid leaking it to subprocesses.
	int fd = fileno(f);

	if (fd != -1) {
		int opts = fcntl(fd, F_GETFD);
		fcntl(fd, F_SETFD, opts | FD_CLOEXEC);
	}

	last_error = OK;
	flags = in_mode_flags;
	return OK;
}

void FileAccessUnix::_close() {
	if (!f) {
		return;
	}

	fclose(f);
	f = nullptr;

	if (close_notification_func) {
		close_notification_func(path, flags);
	}

	if (!save_path.is_empty()) {
		int rename_error = rename(path.utf8().get_data(), save_path.utf8().get_data());

		if (rename_error && close_fail_notify) {
			close_fail_notify(save_path);
		}

		save_path = "";
		RETURN_IF(rename_error != 0);
	}
}

bool FileAccessUnix::is_open() const {
	return (f != nullptr);
}

String FileAccessUnix::get_path() const {
	return path_src;
}

String FileAccessUnix::get_path_absolute() const {
	return path;
}

#if defined(TOOLS_ENABLED)
String FileAccessUnix::get_real_path() const {
	char *resolved_path = ::realpath(path.utf8().get_data(), nullptr);

	if (!resolved_path) {
		return path;
	}

	String result;
	Error parse_ok = result.append_utf8(resolved_path);
	::free(resolved_path);

	if (parse_ok != OK) {
		return path;
	}

	return result.simplify_path();
}
#endif

void FileAccessUnix::seek(uint64_t in_position) {
	RETURN_IF_NULL_MSG(f, "File must be opened before use.");

	if (fseeko(f, in_position, SEEK_SET)) {
		check_errors();
	}
}

void FileAccessUnix::seek_end(int64_t in_position) {
	RETURN_IF_NULL_MSG(f, "File must be opened before use.");

	if (fseeko(f, in_position, SEEK_END)) {
		check_errors();
	}
}

uint64_t FileAccessUnix::get_position() const {
	RETURN_VALUE_IF_NULL_MSG(f, 0, "File must be opened before use.");

	int64_t pos = ftello(f);
	if (pos < 0) {
		check_errors();
		RETURN_VALUE_AFTER_ERROR(0);
	}
	return pos;
}

uint64_t FileAccessUnix::get_length() const {
	RETURN_VALUE_IF_NULL_MSG(f, 0, "File must be opened before use.");

	int64_t pos = ftello(f);
	RETURN_VALUE_IF(pos < 0, 0);
	RETURN_VALUE_IF(fseeko(f, 0, SEEK_END), 0);
	int64_t size = ftello(f);
	RETURN_VALUE_IF(size < 0, 0);
	RETURN_VALUE_IF(fseeko(f, pos, SEEK_SET), 0);

	return size;
}

bool FileAccessUnix::eof_reached() const {
	return feof(f);
}

uint64_t FileAccessUnix::get_buffer(uint8_t *in_dst, uint64_t in_length_arg) const {
	RETURN_VALUE_IF_NULL_MSG(f, -1, "File must be opened before use.");
	RETURN_VALUE_IF(!in_dst && in_length_arg > 0, -1);

	uint64_t read = fread(in_dst, 1, in_length_arg, f);
	check_errors();

	return read;
}

Error FileAccessUnix::get_error() const {
	return last_error;
}

Error FileAccessUnix::resize(int64_t in_length_arg) {
	RETURN_VALUE_IF_NULL_MSG(f, FAILED, "File must be opened before use.");
	int res = ::ftruncate(fileno(f), in_length_arg);
	switch (res) {
		case 0:
			return OK;
		case EBADF:
			return ERR_FILE_CANT_OPEN;
		case EFBIG:
			return ERR_OUT_OF_MEMORY;
		case EINVAL:
			return ERR_INVALID_PARAMETER;
		default:
			return FAILED;
	}
}

void FileAccessUnix::flush() {
	RETURN_IF_NULL_MSG(f, "File must be opened before use.");
	fflush(f);
}

bool FileAccessUnix::store_buffer(const uint8_t *in_src, uint64_t in_length_arg) {
	RETURN_VALUE_IF_NULL_MSG(f, false, "File must be opened before use.");
	RETURN_VALUE_IF(!in_src && in_length_arg > 0, false);
	bool res = fwrite(in_src, 1, in_length_arg, f) == in_length_arg;
	check_errors(true);
	return res;
}

bool FileAccessUnix::file_exists(const String &in_path) {
	struct stat st = {};
	const CharString filename_utf8 = fix_path(in_path).utf8();

	// Does the name exist at all?
	if (stat(filename_utf8.get_data(), &st)) {
		return false;
	}

	// See if we have access to the file
	if (access(filename_utf8.get_data(), F_OK)) {
		return false;
	}

	// See if this is a regular file
	switch (st.st_mode & S_IFMT) {
		case S_IFLNK:
		case S_IFREG:
			return true;
		default:
			return false;
	}
}

uint64_t FileAccessUnix::_get_modified_time(const String &in_file) {
	String file = fix_path(in_file);
	struct stat st = {};
	int err = stat(file.utf8().get_data(), &st);

	if (!err) {
		uint64_t modified_time = 0;
		if ((st.st_mode & S_IFMT) == S_IFLNK || (st.st_mode & S_IFMT) == S_IFREG || (st.st_mode & S_IFDIR) == S_IFDIR) {
			modified_time = st.st_mtime;
		}
#ifdef ANDROID_ENABLED
		// Workaround for GH-101007
		//FIXME: After saving, all timestamps (st_mtime, st_ctime, st_atime) are set to the same value.
		// After exporting or after some time, only 'modified_time' resets to a past timestamp.
		uint64_t created_time = st.st_ctime;
		if (modified_time < created_time) {
			modified_time = created_time;
		}
#endif
		return modified_time;
	} else {
		return 0;
	}
}

uint64_t FileAccessUnix::_get_access_time(const String &in_file) {
	String file = fix_path(in_file);
	struct stat st = {};
	int err = stat(file.utf8().get_data(), &st);

	if (!err) {
		if ((st.st_mode & S_IFMT) == S_IFLNK || (st.st_mode & S_IFMT) == S_IFREG || (st.st_mode & S_IFDIR) == S_IFDIR) {
			return st.st_atime;
		}
	}
	RETURN_VALUE_AFTER_ERROR_MSG(0, "Failed to get access time for: " + in_file + "");
}

int64_t FileAccessUnix::_get_size(const String &in_file) {
	String file = fix_path(in_file);
	struct stat st = {};
	int err = stat(file.utf8().get_data(), &st);

	if (!err) {
		if ((st.st_mode & S_IFMT) == S_IFLNK || (st.st_mode & S_IFMT) == S_IFREG) {
			return st.st_size;
		}
	}
	RETURN_VALUE_AFTER_ERROR_MSG(-1, "Failed to get size for: " + in_file + "");
}

BitField<FileAccess::UnixPermissionFlags> FileAccessUnix::_get_unix_permissions(const String &in_file) {
	String file = fix_path(in_file);
	struct stat status = {};
	int err = stat(file.utf8().get_data(), &status);

	if (!err) {
		return status.st_mode & 0xFFF; //only permissions
	} else {
		RETURN_VALUE_AFTER_ERROR_MSG(0, "Failed to get unix permissions for: " + in_file + ".");
	}
}

Error FileAccessUnix::_set_unix_permissions(const String &in_file, BitField<FileAccess::UnixPermissionFlags> in_permissions) {
	String file = fix_path(in_file);

	int err = chmod(file.utf8().get_data(), in_permissions);
	if (!err) {
		return OK;
	}

	return FAILED;
}

bool FileAccessUnix::_get_hidden_attribute(const String &in_file) {
#if defined(__FreeBSD__) || defined(__NetBSD__) || defined(__APPLE__)
	String file = fix_path(in_file);

	struct stat st = {};
	int err = stat(file.utf8().get_data(), &st);
	RETURN_VALUE_IF_MSG(err, false, "Failed to get attributes for: " + in_file);

	return (st.st_flags & UF_HIDDEN);
#else
	return false;
#endif
}

Error FileAccessUnix::_set_hidden_attribute(const String &in_file, bool in_hidden) {
#if defined(__FreeBSD__) || defined(__NetBSD__) || defined(__APPLE__)
	String file = fix_path(in_file);

	struct stat st = {};
	int err = stat(file.utf8().get_data(), &st);
	RETURN_VALUE_IF_MSG(err, FAILED, "Failed to get attributes for: " + in_file);

	if (in_hidden) {
		err = chflags(file.utf8().get_data(), st.st_flags | UF_HIDDEN);
	} else {
		err = chflags(file.utf8().get_data(), st.st_flags & ~UF_HIDDEN);
	}
	RETURN_VALUE_IF_MSG(err, FAILED, "Failed to set attributes for: " + in_file);
	return OK;
#else
	return ERR_UNAVAILABLE;
#endif
}

bool FileAccessUnix::_get_read_only_attribute(const String &in_file) {
#if defined(__FreeBSD__) || defined(__OpenBSD__) || defined(__NetBSD__) || defined(__APPLE__)
	String file = fix_path(in_file);

	struct stat st = {};
	int err = stat(file.utf8().get_data(), &st);
	RETURN_VALUE_IF_MSG(err, false, "Failed to get attributes for: " + in_file);

	return st.st_flags & UF_IMMUTABLE;
#else
	return false;
#endif
}

Error FileAccessUnix::_set_read_only_attribute(const String &in_file, bool in_ro) {
#if defined(__FreeBSD__) || defined(__OpenBSD__) || defined(__NetBSD__) || defined(__APPLE__)
	String file = fix_path(in_file);

	struct stat st = {};
	int err = stat(file.utf8().get_data(), &st);
	RETURN_VALUE_IF_MSG(err, FAILED, "Failed to get attributes for: " + in_file);

	if (in_ro) {
		err = chflags(file.utf8().get_data(), st.st_flags | UF_IMMUTABLE);
	} else {
		err = chflags(file.utf8().get_data(), st.st_flags & ~UF_IMMUTABLE);
	}
	RETURN_VALUE_IF_MSG(err, FAILED, "Failed to set attributes for: " + in_file);
	return OK;
#else
	return ERR_UNAVAILABLE;
#endif
}

PackedByteArray FileAccessUnix::_get_extended_attribute(const String &in_file, const String &in_attribute_name) {
	RETURN_VALUE_IF(in_attribute_name.is_empty(), PackedByteArray());

	PackedByteArray data;
#if defined(__FreeBSD__) || defined(__OpenBSD__) || defined(__NetBSD__) || defined(WEB_ENABLED)
	// Not supported.
#elif defined(__APPLE__)
	String file = fix_path(in_file);
	CharString attr_name = in_attribute_name.utf8();
	ssize_t attr_size = getxattr(file.utf8().get_data(), attr_name.get_data(), nullptr, 0, 0, 0);
	if (attr_size <= 0) {
		return PackedByteArray();
	}

	data.resize(attr_size);
	attr_size = getxattr(file.utf8().get_data(), attr_name.get_data(), (void *)data.ptrw(), data.size(), 0, 0);
	RETURN_VALUE_IF_MSG(attr_size != data.size(), PackedByteArray(), "Failed to set extended attributes for: " + in_file);
#else
	String file = fix_path(in_file);
	CharString attr_name = ("user." + in_attribute_name).utf8();
	ssize_t attr_size = getxattr(file.utf8().get_data(), attr_name.get_data(), nullptr, 0);
	if (attr_size <= 0) {
		return PackedByteArray();
	}

	data.resize(attr_size);
	attr_size = getxattr(file.utf8().get_data(), attr_name.get_data(), (void *)data.ptrw(), data.size());
	RETURN_VALUE_IF_MSG(attr_size != data.size(), PackedByteArray(), "Failed to set extended attributes for: " + in_file);
#endif
	return data;
}

Error FileAccessUnix::_set_extended_attribute(const String &in_file, const String &in_attribute_name, const PackedByteArray &in_data_arg) {
	RETURN_VALUE_IF(in_attribute_name.is_empty(), FAILED);

#if defined(__FreeBSD__) || defined(__OpenBSD__) || defined(__NetBSD__) || defined(WEB_ENABLED)
	// Not supported.
#elif defined(__APPLE__)
	String file = fix_path(in_file);
	int err = setxattr(file.utf8().get_data(), in_attribute_name.utf8().get_data(), (const void *)in_data_arg.ptr(), in_data_arg.size(), 0, 0);
	if (err != 0) {
		return FAILED;
	}
#else
	String file = fix_path(in_file);
	int err = setxattr(file.utf8().get_data(), ("user." + in_attribute_name).utf8().get_data(), (const void *)in_data_arg.ptr(), in_data_arg.size(), 0);
	if (err != 0) {
		return FAILED;
	}
#endif
	return OK;
}

Error FileAccessUnix::_remove_extended_attribute(const String &in_file, const String &in_attribute_name) {
	RETURN_VALUE_IF(in_attribute_name.is_empty(), FAILED);

#if defined(__FreeBSD__) || defined(__OpenBSD__) || defined(__NetBSD__) || defined(WEB_ENABLED)
	// Not supported.
#elif defined(__APPLE__)
	String file = fix_path(in_file);
	int err = removexattr(file.utf8().get_data(), in_attribute_name.utf8().get_data(), 0);
	if (err != 0) {
		return FAILED;
	}
#else
	String file = fix_path(in_file);
	int err = removexattr(file.utf8().get_data(), ("user." + in_attribute_name).utf8().get_data());
	if (err != 0) {
		return FAILED;
	}
#endif
	return OK;
}

PackedStringArray FileAccessUnix::_get_extended_attributes_list(const String &in_file) {
	PackedStringArray ret;
#if defined(__FreeBSD__) || defined(__OpenBSD__) || defined(__NetBSD__) || defined(WEB_ENABLED)
	// Not supported.
#elif defined(__APPLE__)
	String file = fix_path(in_file);
	size_t size = listxattr(file.utf8().get_data(), nullptr, 0, 0);
	if (size > 0) {
		PackedByteArray data;
		data.resize(size);
		listxattr(file.utf8().get_data(), (char *)data.ptrw(), data.size(), 0);
		int64_t start = 0;
		for (int64_t x = 0; x < data.size(); x++) {
			if (x != start && data[x] == 0) {
				ret.push_back(String::utf8((const char *)(data.ptr() + start), x - start));
				start = x + 1;
			}
		}
	}
#else
	String file = fix_path(in_file);
	size_t size = listxattr(file.utf8().get_data(), nullptr, 0);
	if (size > 0) {
		PackedByteArray data;
		data.resize(size);
		listxattr(file.utf8().get_data(), (char *)data.ptrw(), data.size());
		int64_t start = 0;
		for (int64_t x = 0; x < data.size(); x++) {
			if (x != start && data[x] == 0) {
				String name = String::utf8((const char *)(data.ptr() + start), x - start);
				if (name.begins_with("user.")) {
					ret.push_back(name.trim_prefix("user."));
				}
				start = x + 1;
			}
		}
	}
#endif
	return ret;
}

void FileAccessUnix::close() {
	_close();
}

FileAccessUnix::CloseNotificationFunc FileAccessUnix::close_notification_func = nullptr;

FileAccessUnix::~FileAccessUnix() {
	_close();
}

#endif // UNIX_ENABLED
