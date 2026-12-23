/**************************************************************************/
/*  editor_export_platform_remote.cpp                                     */

// How an export reaches a running game: the launch flags it starts with and the
// commands for devices reached over SSH.

#include "core/os/os.h"
#include "editor/export/editor_export_platform.h"
#include "editor/export/export_rules.h"
#include "editor/script/script_editor_plugin.h"
#include "editor/settings/editor_settings.h"

namespace {

// The address the running game uses to reach the editor.
String editor_host(const String &in_platform_name, BitField<EditorExportPlatform::DebugFlags> in_flags_arg) {
	// An Android device on Wi-Fi has an address of its own for this.
	if (in_platform_name == "Android" && EditorSettings::get_singleton()->has_setting("export/android/use_wifi_for_remote_debug") && GET_EDITOR_SETTING("export/android/use_wifi_for_remote_debug")) {
		return GET_EDITOR_SETTING("export/android/wifi_remote_debug_host");
	}
	if (in_flags_arg.has_flag(EditorExportPlatform::DEBUG_FLAG_REMOTE_DEBUG_LOCALHOST)) {
		return "localhost";
	}
	return GET_EDITOR_SETTING("network/debug/remote_host");
}

void add_file_server_flags(const String &in_host, Vector<String> &r_flags) {
	const int port = GET_EDITOR_SETTING("filesystem/file_server/port");
	const String password = GET_EDITOR_SETTING("filesystem/file_server/password");
	r_flags.push_back("--remote-fs");
	r_flags.push_back(in_host + ":" + itos(port));
	if (!password.is_empty()) {
		r_flags.push_back("--remote-fs-password");
		r_flags.push_back(password);
	}
}

// The game starts with the breakpoints already set in the editor.
void add_breakpoint_flags(Vector<String> &r_flags) {
	List<String> breakpoints;
	ScriptEditor::get_singleton()->get_breakpoints(&breakpoints);
	if (breakpoints.is_empty()) {
		return;
	}
	Vector<String> encoded;
	for (const String &breakpoint : breakpoints) {
		encoded.push_back(breakpoint.replace(" ", "%20"));
	}
	r_flags.push_back("--breakpoints");
	r_flags.push_back(String(",").join(encoded));
}

// The program from the editor settings, or the one on the search path.
String remote_program(const String &in_setting, const String &in_fallback) {
	const String path = GET_EDITOR_SETTING(in_setting);
	return path.is_empty() ? in_fallback : path;
}

// The shared options and then the caller's own.
List<String> remote_arguments(const String &in_port_flag, const String &in_port, const Vector<String> &in_extra) {
	List<String> arguments;
	for (const String &argument : ExportRules::ssh_options(in_port_flag, in_port)) {
		arguments.push_back(argument);
	}
	for (const String &argument : in_extra) {
		arguments.push_back(argument);
	}
	return arguments;
}

// A forwarded port lets the device reach the editor as localhost.
void add_port_forward(int in_port, List<String> &r_arguments) {
	if (in_port > 0) {
		r_arguments.push_back("-R");
		r_arguments.push_back(vformat("%d:localhost:%d", in_port, in_port));
	}
}

void echo_command(const String &in_program, const List<String> &in_arguments) {
	if (!OS::get_singleton()->is_stdout_verbose()) {
		return;
	}
	OS::get_singleton()->print("Executing: %s", in_program.utf8().get_data());
	for (const String &argument : in_arguments) {
		OS::get_singleton()->print(" %s", argument.utf8().get_data());
	}
	OS::get_singleton()->print("\n");
}

// A command that ran and failed still has something to say.
Error command_result(Error in_launch, int in_exit_code, const String &in_output) {
	if (in_launch != OK) {
		return in_launch;
	}
	if (in_exit_code != 0) {
		if (!in_output.is_empty()) {
			print_line(in_output);
		}
		return FAILED;
	}
	return OK;
}

} // namespace

Vector<String> EditorExportPlatform::gen_export_flags(BitField<EditorExportPlatform::DebugFlags> in_flags_arg) {
	Vector<String> flags;
	const String host = editor_host(get_name(), in_flags_arg);

	if (in_flags_arg.has_flag(DEBUG_FLAG_DUMB_CLIENT)) {
		add_file_server_flags(host, flags);
	}
	if (in_flags_arg.has_flag(DEBUG_FLAG_REMOTE_DEBUG)) {
		const int port = GET_EDITOR_SETTING("network/debug/remote_port");
		flags.push_back("--remote-debug");
		flags.push_back(get_debug_protocol() + host + ":" + String::num_int64(port));
		add_breakpoint_flags(flags);
	}
	if (in_flags_arg.has_flag(DEBUG_FLAG_VIEW_COLLISIONS)) {
		flags.push_back("--debug-collisions");
	}
	if (in_flags_arg.has_flag(DEBUG_FLAG_VIEW_NAVIGATION)) {
		flags.push_back("--debug-navigation");
	}
	return flags;
}

Error EditorExportPlatform::ssh_run_on_remote(const String &in_host, const String &in_port_arg, const Vector<String> &in_ssh_args, const String &in_cmd_args, String *out_out, int in_port_fwd) const {
	const String program = remote_program("export/ssh/ssh", "ssh");
	List<String> arguments = remote_arguments("-p", in_port_arg, in_ssh_args);
	add_port_forward(in_port_fwd, arguments);
	arguments.push_back(in_host);
	arguments.push_back(in_cmd_args);
	echo_command(program, arguments);

	String output;
	int exit_code = -1;
	const Error launch = OS::get_singleton()->execute(program, arguments, &output, &exit_code, true);

	const String lines = output.replace("\r\n", "\n");
	if (output.is_empty()) {
		print_verbose(vformat("Exit code: %d", exit_code));
	} else {
		print_verbose(vformat("Exit code: %d, Output: %s", exit_code, lines));
	}
	if (out_out) {
		// Callers ask one question at a time, so the answer is the first line.
		*out_out = lines.get_slicec('\n', 0);
	}
	return command_result(launch, exit_code, output);
}

Error EditorExportPlatform::ssh_run_on_remote_no_wait(const String &in_host, const String &in_port_arg, const Vector<String> &in_ssh_args, const String &in_cmd_args, ProcessID *out_pid, int in_port_fwd) const {
	const String program = remote_program("export/ssh/ssh", "ssh");
	List<String> arguments = remote_arguments("-p", in_port_arg, in_ssh_args);
	add_port_forward(in_port_fwd, arguments);
	arguments.push_back(in_host);
	arguments.push_back(in_cmd_args);
	echo_command(program, arguments);

	return OS::get_singleton()->create_process(program, arguments, out_pid);
}

Error EditorExportPlatform::ssh_push_to_remote(const String &in_host, const String &in_port_arg, const Vector<String> &in_scp_args, const String &in_src_file, const String &in_dst_file) const {
	const String program = remote_program("export/ssh/scp", "scp");
	List<String> arguments = remote_arguments("-P", in_port_arg, in_scp_args);
	arguments.push_back(in_src_file);
	arguments.push_back(vformat("%s:%s", in_host, in_dst_file));
	echo_command(program, arguments);

	String output;
	int exit_code = -1;
	const Error launch = OS::get_singleton()->execute(program, arguments, &output, &exit_code, true);
	return command_result(launch, exit_code, output);
}

Error EditorExportPlatform::_ssh_run_on_remote(const String &in_host, const String &in_port_arg, const Vector<String> &in_ssh_args, const String &in_cmd_args, Array out_output, int in_port_fwd) const {
	String first_line;
	const Error err = ssh_run_on_remote(in_host, in_port_arg, in_ssh_args, in_cmd_args, &first_line, in_port_fwd);
	// A script cannot pass a String by reference, so it gets the line in its array.
	out_output.push_back(first_line);
	return err;
}

ProcessID EditorExportPlatform::_ssh_run_on_remote_no_wait(const String &in_host, const String &in_port_arg, const Vector<String> &in_ssh_args, const String &in_cmd_args, int in_port_fwd) const {
	ProcessID pid = 0;
	const Error err = ssh_run_on_remote_no_wait(in_host, in_port_arg, in_ssh_args, in_cmd_args, &pid, in_port_fwd);
	return err == OK ? pid : ProcessID(-1);
}
