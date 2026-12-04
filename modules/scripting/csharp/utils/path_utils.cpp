/**************************************************************************/
/*  path_utils.cpp                                                        */

#include "path_utils.h"

#include "core/config/project_settings.h"
#include "core/io/file_access.h"
#include "core/os/os.h"

#include <cstdlib>

#ifdef WINDOWS_ENABLED
#include <windows.h>

#define ENV_PATH_SEP ";"
#else
#include <unistd.h>

#define ENV_PATH_SEP ":"
#endif

namespace Path {

String find_executable(const String &in_name_arg) {
#ifdef WINDOWS_ENABLED
	Vector<String> exts = OS::get_singleton()->get_environment("PATHEXT").split(ENV_PATH_SEP, false);
#endif
	Vector<String> env_path = OS::get_singleton()->get_environment("PATH").split(ENV_PATH_SEP, false);

	if (env_path.is_empty()) {
		return String();
	}

	for (int i = 0; i < env_path.size(); i++) {
		String p = Path::join(env_path[i], in_name_arg);

#ifdef WINDOWS_ENABLED
		for (int j = 0; j < exts.size(); j++) {
			String p2 = p + exts[j].to_lower(); // lowercase to reduce risk of case mismatch warning

			if (FileAccess::exists(p2)) {
				return p2;
			}
		}
#else
		if (FileAccess::exists(p)) {
			return p;
		}
#endif
	}

	return String();
}

String cwd() {
#ifdef WINDOWS_ENABLED
	const DWORD expected_size = ::GetCurrentDirectoryW(0, nullptr);

	Char16String buffer;
	buffer.resize_uninitialized((int)expected_size);
	if (::GetCurrentDirectoryW(expected_size, (wchar_t *)buffer.ptrw()) == 0) {
		return ".";
	}

	String result = String::utf16(buffer.ptr());
	if (result.is_empty()) {
		return ".";
	}
	return result.simplify_path();
#else
	char buffer[PATH_MAX];
	if (::getcwd(buffer, sizeof(buffer)) == nullptr) {
		return ".";
	}

	String result;
	if (result.append_utf8(buffer) != OK) {
		return ".";
	}

	return result.simplify_path();
#endif
}

String abspath(const String &in_path) {
	if (in_path.is_absolute_path()) {
		return in_path.simplify_path();
	} else {
		return Path::join(Path::cwd(), in_path).simplify_path();
	}
}

String realpath(const String &in_path) {
#ifdef WINDOWS_ENABLED
	// Open file without read/write access
	HANDLE hFile = ::CreateFileW((LPCWSTR)(in_path.utf16().get_data()), 0,
			FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
			nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);

	if (hFile == INVALID_HANDLE_VALUE) {
		return in_path;
	}

	const DWORD expected_size = ::GetFinalPathNameByHandleW(hFile, nullptr, 0, FILE_NAME_NORMALIZED);

	if (expected_size == 0) {
		::CloseHandle(hFile);
		return in_path;
	}

	Char16String buffer;
	buffer.resize_uninitialized((int)expected_size);
	::GetFinalPathNameByHandleW(hFile, (wchar_t *)buffer.ptrw(), expected_size, FILE_NAME_NORMALIZED);

	::CloseHandle(hFile);

	String result = String::utf16(buffer.ptr());
	if (result.is_empty()) {
		return in_path;
	}

	return result.simplify_path();
#elif defined(UNIX_ENABLED)
	char *resolved_path = ::realpath(in_path.utf8().get_data(), nullptr);

	if (!resolved_path) {
		return in_path;
	}

	String result;
	Error parse_ok = result.append_utf8(resolved_path);
	::free(resolved_path);

	if (parse_ok != OK) {
		return in_path;
	}

	return result.simplify_path();
#endif
}

String join(const String &in_a_arg, const String &in_b_arg) {
	if (in_a_arg.is_empty()) {
		return in_b_arg;
	}

	const char32_t a_last = in_a_arg[in_a_arg.length() - 1];
	if ((a_last == '/' || a_last == '\\') ||
			(in_b_arg.size() > 0 && (in_b_arg[0] == '/' || in_b_arg[0] == '\\'))) {
		return in_a_arg + in_b_arg;
	}

	return in_a_arg + "/" + in_b_arg;
}

String join(const String &in_a_arg, const String &in_b_arg, const String &in_c) {
	return Path::join(Path::join(in_a_arg, in_b_arg), in_c);
}

String join(const String &in_a_arg, const String &in_b_arg, const String &in_c, const String &in_d) {
	return Path::join(Path::join(Path::join(in_a_arg, in_b_arg), in_c), in_d);
}

String relative_to_impl(const String &in_path, const String &in_relative_to) {
	// This function assumes arguments are normalized and absolute paths

	if (in_path.begins_with(in_relative_to)) {
		return in_path.substr(in_relative_to.length() + 1);
	} else {
		String base_dir = in_relative_to.get_base_dir();

		if (base_dir.length() <= 2 && (base_dir.is_empty() || base_dir.ends_with(":"))) {
			return in_path;
		}

		return String("..").path_join(relative_to_impl(in_path, base_dir));
	}
}

#ifdef WINDOWS_ENABLED
String get_drive_letter(const String &in_norm_path) {
	int idx = in_norm_path.find(":/");
	if (idx != -1 && idx < in_norm_path.find_char('/')) {
		return in_norm_path.substr(0, idx + 1);
	}
	return String();
}
#endif

String relative_to(const String &in_path, const String &in_relative_to) {
	String relative_to_abs_norm = abspath(in_relative_to);
	String path_abs_norm = abspath(in_path);

#ifdef WINDOWS_ENABLED
	if (get_drive_letter(relative_to_abs_norm) != get_drive_letter(path_abs_norm)) {
		return path_abs_norm;
	}
#endif

	return relative_to_impl(path_abs_norm, relative_to_abs_norm);
}

const Vector<String> reserved_assembly_names = { "OrblitSharp", "OrblitSharpEditor", "Orblit.SourceGenerators" };

String get_csharp_project_name() {
	String name = GET_PROJECT_SETTING("dotnet/project/assembly_name");
	if (name.is_empty()) {
		name = GET_PROJECT_SETTING("application/config/name");
		Vector<String> invalid_chars = Vector<String>({ //
				// Windows reserved filename chars.
				":", "*", "?", "\"", "<", ">", "|",
				// Directory separators.
				"/", "\\",
				// Other chars that have been found to break assembly loading.
				";", "'", "=", "," });
		name = name.strip_edges();
		for (int i = 0; i < invalid_chars.size(); i++) {
			name = name.replace(invalid_chars[i], "-");
		}
	}

	if (name.is_empty()) {
		name = "UnnamedProject";
	}

	// Avoid reserved names that conflict with Orblit assemblies.
	if (reserved_assembly_names.has(name)) {
		name += "_";
	}

	return name;
}

} // namespace Path
