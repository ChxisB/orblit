/**************************************************************************/
/*  steam_library.cpp                                                     */

#include "steam_library.h"

#include "core/io/file_access.h"
#include "core/os/os.h"

Vector<String> steam_library_paths(const String &p_executable_dir, const String &p_system, bool p_64bit) {
	Vector<String> paths;
	if (p_system == "linuxbsd") {
		paths.push_back(p_executable_dir.path_join("libsteam_api.so"));
		paths.push_back(p_executable_dir.path_join("../lib").path_join("libsteam_api.so"));
	} else if (p_system == "windows") {
		paths.push_back(p_executable_dir.path_join(p_64bit ? "steam_api64.dll" : "steam_api.dll"));
	} else if (p_system == "macos") {
		paths.push_back(p_executable_dir.path_join("libsteam_api.dylib"));
		paths.push_back(p_executable_dir.path_join("../Frameworks").path_join("libsteam_api.dylib"));
	}
	return paths;
}

namespace {
String system_here() {
	for (const char *system : { "linuxbsd", "windows", "macos" }) {
		if (OS::get_singleton()->has_feature(system)) {
			return system;
		}
	}
	return String();
}
} // namespace

bool SteamLibrary::open() {
	close();
	const String dir = OS::get_singleton()->get_executable_path().get_base_dir();
	for (const String &path : steam_library_paths(dir, system_here(), OS::get_singleton()->has_feature("64"))) {
		if (FileAccess::exists(path) && OS::get_singleton()->open_dynamic_library(path, handle) == OK) {
			print_verbose("Loaded SteamAPI library");
			return true;
		}
		handle = nullptr;
	}
	return false;
}

void SteamLibrary::close() {
	if (handle != nullptr) {
		OS::get_singleton()->close_dynamic_library(handle);
		handle = nullptr;
	}
}

void *SteamLibrary::find(const char *p_name) const {
	void *symbol = nullptr;
	if (handle == nullptr || OS::get_singleton()->get_dynamic_library_symbol_handle(handle, p_name, symbol, true) != OK) {
		return nullptr;
	}
	return symbol;
}
