/**************************************************************************/
/*  windows_remote_scripts.h                                              */

#pragma once

#include "core/containers/vector.h"
#include "core/string/ustring.h"

// The values that the placeholders of the remote run and cleanup scripts stand for.
struct WindowsScriptValues {
	String temp_dir;
	String archive_name;
	String exe_name;
	String command_arguments;
};

// Replaces {temp_dir}, {archive_name}, {exe_name} and {cmd_args}, in this order.
[[nodiscard]] String windows_fill_script(const String &in_script, const WindowsScriptValues &in_values);

// The ssh command that runs a PowerShell script from the remote temp folder.
[[nodiscard]] String windows_remote_script_command(const String &in_temp_dir, const String &in_script_name);

// Export flags as one command line.
[[nodiscard]] String windows_join_arguments(const Vector<String> &in_arguments);
