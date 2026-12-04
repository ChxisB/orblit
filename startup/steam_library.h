/**************************************************************************/
/*  steam_library.h                                                       */

#pragma once

#include "core/containers/vector.h"
#include "core/string/ustring.h"
#include "startup/steam_calls.h"

// Where the Steam library may sit next to the executable, most likely first. The system is a feature tag such as
// "windows", "macos" or "linuxbsd". Any other system has no known place.
[[nodiscard]] Vector<String> steam_library_paths(const String &in_executable_dir, const String &in_system, bool in_64bit);

// The Steam library loaded from disk. It closes the library when it goes out of scope.
class SteamLibrary final : public SteamSymbolSource {
	void *handle = nullptr;

public:
	SteamLibrary() = default;
	SteamLibrary(const SteamLibrary &) = delete;
	SteamLibrary &operator=(const SteamLibrary &) = delete;
	~SteamLibrary() { close(); }

	// Loads the first library found next to the running executable. False when there is none.
	bool open();
	void close();
	[[nodiscard]] bool is_open() const { return handle != nullptr; }

	[[nodiscard]] void *find(const char *in_name_arg) const override;
};
