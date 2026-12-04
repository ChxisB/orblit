/**************************************************************************/
/*  os_unix_paths.cpp                                                     */

#include "os_unix_paths.h"

#ifdef UNIX_ENABLED

#include "core/string/char_utils.h"
#include "core/string/print_string.h"

#include <unistd.h>

#include <climits>
#include <cstdlib>
#include <cstring>

#if defined(__APPLE__)
#include <mach-o/dyld.h>
#elif defined(__FreeBSD__) || defined(__OpenBSD__) || defined(__NetBSD__)
#include <sys/param.h>
#include <sys/sysctl.h>
#endif

#if defined(__linux__)
bool unix_read_executable_path(String &out_path) {
	// The link resolves a launch through a symlink.
	char buffer[PATH_MAX];
	memset(buffer, 0, PATH_MAX);
	const ssize_t length = readlink("/proc/self/exe", buffer, sizeof(buffer));
	if (length > 0) {
		out_path.append_utf8(buffer, length);
	}
	if (out_path.is_empty()) {
		PRINT_WARNING("Couldn't get executable path from /proc/self/exe, using argv[0]");
		return false;
	}
	return true;
}
#elif defined(__OpenBSD__)
bool unix_read_executable_path(String &out_path) {
	char resolved[MAXPATHLEN];
	realpath(OS::get_singleton()->OS::get_executable_path().utf8().get_data(), resolved);
	out_path = String(resolved);
	return true;
}
#elif defined(__NetBSD__)
bool unix_read_executable_path(String &out_path) {
	int mib[4] = { CTL_KERN, KERN_PROC_ARGS, -1, KERN_PROC_PATHNAME };
	char buffer[MAXPATHLEN];
	size_t length = sizeof(buffer);
	if (sysctl(mib, 4, buffer, &length, nullptr, 0) != 0) {
		PRINT_WARNING("Couldn't get executable path from sysctl");
		return false;
	}

	// The kernel may return "/home/user/./a.out" for a launch as "./a.out".
	char resolved[MAXPATHLEN];
	realpath(buffer, resolved);
	out_path = String(resolved);
	return true;
}
#elif defined(__FreeBSD__)
bool unix_read_executable_path(String &out_path) {
	int mib[4] = { CTL_KERN, KERN_PROC, KERN_PROC_PATHNAME, -1 };
	char buffer[MAXPATHLEN];
	size_t length = sizeof(buffer);
	if (sysctl(mib, 4, buffer, &length, nullptr, 0) != 0) {
		PRINT_WARNING("Couldn't get executable path from sysctl");
		return false;
	}
	out_path = String::utf8(buffer);
	return true;
}
#elif defined(__APPLE__)
bool unix_read_executable_path(String &out_path) {
	// The first call only reports how many bytes the path needs.
	char probe[1];
	uint32_t size = 1;
	_NSGetExecutablePath(probe, &size);

	Vector<char> buffer;
	buffer.resize(size + 1);
	buffer.ptrw()[size] = 0;
	if (_NSGetExecutablePath(buffer.ptrw(), &size) == 1) {
		PRINT_WARNING("MAXPATHLEN is too small");
	}
	out_path = String::utf8(buffer.ptr());
	return true;
}
#else
bool unix_read_executable_path(String &out_path) {
	PRINT_ERROR("Warning, don't know how to obtain executable path on this OS! Please override this function properly.");
	return false;
}
#endif

static String expand_home(const OS &in_os, const String &in_path) {
	if (!in_path.begins_with("~/") && in_path != "~") {
		return in_path;
	}
	const String home = in_os.get_environment("HOME");
	return home.is_empty() ? in_path : home + in_path.substr(1);
}

// Returns the index after the variable name that starts at in_begin, or in_begin when none does.
static int variable_name_end(const String &in_path, int in_begin) {
	if (in_begin >= in_path.length() || !(is_ascii_alphabet_char(in_path[in_begin]) || is_underscore(in_path[in_begin]))) {
		return in_begin;
	}
	int end = in_begin + 1;
	while (end < in_path.length() && (is_ascii_alphanumeric_char(in_path[end]) || is_underscore(in_path[end]))) {
		end++;
	}
	return end;
}

String unix_expand_path(const OS &in_os, const String &in_path) {
	String path = expand_home(in_os, in_path);

	int position = 0;
	while (position < path.length()) {
		const int dollar = path.find_char('$', position);
		if (dollar == -1) {
			break;
		}
		const int name_begin = dollar + 1;
		const int name_end = variable_name_end(path, name_begin);
		if (name_end == name_begin) {
			position = name_begin;
			continue;
		}

		const String value = in_os.get_environment(path.substr(name_begin, name_end - name_begin));
		if (value.is_empty()) {
			position = name_end;
			continue;
		}
		// Scanning resumes after the inserted text, so a value is never expanded again.
		path = path.substr(0, dollar) + value + path.substr(name_end);
		position = dollar + value.length();
	}
	return path;
}

#endif // UNIX_ENABLED
