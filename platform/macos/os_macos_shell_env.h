/**************************************************************************/
/*  os_macos_shell_env.h                                                  */

#pragma once

#include "core/containers/vector.h"
#include "core/string/ustring.h"

struct ShellVariable {
	String name;
	String value;
};

// Reads the output of `env` and keeps the variables worth taking over from a
// login shell. Names the system sets per process, such as PWD, are dropped.
Vector<ShellVariable> macos_parse_shell_environment(const String &in_env_output);
