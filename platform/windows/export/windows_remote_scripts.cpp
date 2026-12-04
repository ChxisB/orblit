/**************************************************************************/
/*  windows_remote_scripts.cpp                                            */

#include "windows_remote_scripts.h"

#include "core/variant/variant.h"

String windows_fill_script(const String &in_script, const WindowsScriptValues &in_values) {
	String script = in_script.replace("{temp_dir}", in_values.temp_dir);
	script = script.replace("{archive_name}", in_values.archive_name);
	script = script.replace("{exe_name}", in_values.exe_name);
	return script.replace("{cmd_args}", in_values.command_arguments);
}

String windows_remote_script_command(const String &in_temp_dir, const String &in_script_name) {
	return vformat("powershell -file \"%s\\%s\"", in_temp_dir, in_script_name);
}

String windows_join_arguments(const Vector<String> &in_arguments) {
	return String(" ").join(in_arguments);
}
