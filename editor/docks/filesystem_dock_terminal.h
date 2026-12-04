/**************************************************************************/
/*  filesystem_dock_terminal.h                                            */

#pragma once

#include "core/containers/list.h"
#include "core/containers/vector.h"
#include "core/string/ustring.h"

// How the file system dock opens a terminal emulator in a folder.
namespace FileSystemDockTerminal {

enum class Platform {
	WINDOWS,
	MACOS,
	LINUXBSD,
	OTHER,
};

[[nodiscard]] Platform current_platform();

// The emulators to try when the user has not chosen one, most common first.
[[nodiscard]] Vector<String> default_emulators(Platform in_platform);

// The emulator to start. Linux and BSD have no fixed terminal, so the first candidate that the
// shell can find wins. Elsewhere the first candidate is used as it is. Empty when nothing fits.
[[nodiscard]] String pick_emulator(Platform in_platform, const Vector<String> &in_candidates);

// The arguments that start the emulator in a folder. The folder is still the {directory}
// placeholder. Flags given by the user replace the built in ones, and an emulator that takes
// the folder as part of its own arguments does not get the placeholder a second time.
[[nodiscard]] List<String> command_arguments(Platform in_platform, const String &in_emulator, const String &in_user_flags, bool in_user_chose_emulator);

// Puts the folder in place of every {directory} placeholder.
void fill_directory(List<String> &io_arguments, const String &in_directory);

} // namespace FileSystemDockTerminal
