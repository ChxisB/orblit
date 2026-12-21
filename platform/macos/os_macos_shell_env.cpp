/**************************************************************************/
/*  os_macos_shell_env.cpp                                                */

#include "os_macos_shell_env.h"

namespace {

constexpr const char *skipped_names[] = {
	"SHELL", "USER", "COMMAND_MODE", "TMPDIR", "TERM_SESSION_ID", "PWD", "OLDPWD", "SHLVL",
	"HOME", "DISPLAY", "LOGNAME", "TERM", "COLORTERM", "_"
};

constexpr const char *skipped_prefixes[] = { "__CF", "XPC_", "__ORBLIT" };

bool is_skipped(const String &in_name) {
	for (const char *name : skipped_names) {
		if (in_name == name) {
			return true;
		}
	}
	for (const char *prefix : skipped_prefixes) {
		if (in_name.begins_with(prefix)) {
			return true;
		}
	}
	return false;
}

} // namespace

Vector<ShellVariable> macos_parse_shell_environment(const String &in_env_output) {
	Vector<ShellVariable> variables;
	for (const String &line : in_env_output.split("\n")) {
		// A line is kept only when it has exactly one "=". A value that holds one is dropped.
		const Vector<String> parts = line.split("=", 2);
		if (parts.size() == 2 && !is_skipped(parts[0])) {
			variables.push_back({ parts[0], parts[1] });
		}
	}
	return variables;
}
