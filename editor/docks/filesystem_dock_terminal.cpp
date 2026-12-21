/**************************************************************************/
/*  filesystem_dock_terminal.cpp                                          */

#include "filesystem_dock_terminal.h"

#include "core/os/os.h"
#include "editor/editor_node.h"

namespace FileSystemDockTerminal {

namespace {

constexpr const char *DIRECTORY_PLACEHOLDER = "{directory}";

// What an emulator needs in front of the user's arguments to open in a folder.
struct EmulatorArguments {
	const char *name_suffix;
	const char *first;
	// Null when one argument is enough.
	const char *second;
	// False when the arguments above already name the folder.
	bool takes_default_directory;
};

// The suffix is matched, so an install outside the default path is found too.
constexpr EmulatorArguments LINUX_EMULATORS[] = {
	{ "konsole", "--workdir", nullptr, true },
	{ "gnome-terminal", "--working-directory", nullptr, true },
	{ "urxvt", "-cd", nullptr, true },
	{ "xfce4-terminal", "--working-directory", nullptr, true },
	{ "lxterminal", "--working-directory={directory}", nullptr, false },
	{ "kitty", "--directory", nullptr, true },
	{ "alacritty", "--working-directory", nullptr, true },
	{ "xterm", "-e", "cd '{directory}' && exec $SHELL", false },
};

// Returns false when the arguments name the folder themselves.
bool add_linux_arguments(const String &in_emulator, List<String> &io_arguments) {
	for (const EmulatorArguments &known : LINUX_EMULATORS) {
		if (in_emulator.ends_with(known.name_suffix)) {
			io_arguments.push_back(known.first);
			if (known.second) {
				io_arguments.push_back(known.second);
			}
			return known.takes_default_directory;
		}
	}
	return true;
}

// Windows paths are case insensitive and the program may have an extension.
bool add_windows_arguments(const String &in_emulator, List<String> &io_arguments) {
	const String program = in_emulator.get_basename().to_lower();
	if (program == "powershell") {
		io_arguments.push_back("-noexit");
		io_arguments.push_back("-command");
		io_arguments.push_back("cd '{directory}'");
		return false;
	}
	if (program == "cmd") {
		io_arguments.push_back("/K");
		io_arguments.push_back("cd /d {directory}");
		return false;
	}
	return true;
}

#ifdef LINUXBSD_ENABLED
bool is_found_by_shell(const String &in_emulator) {
	String shell_output;
	List<String> shell_arguments;
	shell_arguments.push_back("-cr");
	shell_arguments.push_back("command -v " + in_emulator);
	const Error err = OS::get_singleton()->execute("bash", shell_arguments, &shell_output);
	if (err == ERR_CANT_FORK) {
		PRINT_EDITOR_ERROR(vformat(TTR("Couldn't run external program to check for terminal emulator presence: command -v %s"), in_emulator));
	}
	return err == OK && shell_output.contains_char('/');
}
#endif // LINUXBSD_ENABLED

} // namespace

Platform current_platform() {
#if defined(WINDOWS_ENABLED)
	return Platform::WINDOWS;
#elif defined(MACOS_ENABLED)
	return Platform::MACOS;
#elif defined(LINUXBSD_ENABLED)
	return Platform::LINUXBSD;
#else
	return Platform::OTHER;
#endif
}

Vector<String> default_emulators(Platform in_platform) {
	Vector<String> emulators;
	switch (in_platform) {
		case Platform::WINDOWS:
			// PowerShell is the default since Windows 10.
			emulators.push_back("powershell");
			break;
		case Platform::MACOS:
			// The `open` command avoids a second Terminal icon in the Dock, which launching the bundle gives.
			emulators.push_back("open");
			break;
		case Platform::LINUXBSD:
			for (const char *name : { "gnome-terminal", "konsole", "xfce4-terminal", "lxterminal", "kitty", "alacritty", "urxvt", "xterm" }) {
				emulators.push_back(name);
			}
			break;
		case Platform::OTHER:
			break;
	}
	return emulators;
}

String pick_emulator(Platform in_platform, const Vector<String> &in_candidates) {
	if (in_platform != Platform::LINUXBSD) {
		return in_candidates.is_empty() ? String() : in_candidates[0];
	}
#ifdef LINUXBSD_ENABLED
	for (const String &candidate : in_candidates) {
		if (is_found_by_shell(candidate)) {
			return candidate;
		}
	}
#endif
	return String();
}

List<String> command_arguments(Platform in_platform, const String &in_emulator, const String &in_user_flags, bool in_user_chose_emulator) {
	List<String> arguments;
	bool add_default_directory = true;
	switch (in_platform) {
		case Platform::LINUXBSD:
			if (in_user_flags.is_empty()) {
				add_default_directory = add_linux_arguments(in_emulator, arguments);
			}
			break;
		case Platform::MACOS:
			if (!in_user_chose_emulator) {
				arguments.push_back("-b");
				arguments.push_back("com.apple.terminal");
			}
			break;
		case Platform::WINDOWS:
			add_default_directory = add_windows_arguments(in_emulator, arguments);
			break;
		case Platform::OTHER:
			break;
	}

	const String user_arguments = in_user_flags.is_empty() ? String(DIRECTORY_PLACEHOLDER) : in_user_flags;
	for (const String &argument : user_arguments.split(" ")) {
		// The emulator may name the folder itself, so the placeholder must not appear twice.
		if (add_default_directory || argument != DIRECTORY_PLACEHOLDER) {
			arguments.push_back(argument);
		}
	}
	return arguments;
}

void fill_directory(List<String> &io_arguments, const String &in_directory) {
	for (String &argument : io_arguments) {
		argument = argument.replace(DIRECTORY_PLACEHOLDER, in_directory);
	}
}

} // namespace FileSystemDockTerminal
