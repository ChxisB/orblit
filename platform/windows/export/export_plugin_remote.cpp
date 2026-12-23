/**************************************************************************/
/*  export_plugin_remote.cpp                                              */

#include "export_plugin.h"
#include "windows_remote_scripts.h"

#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/os/os.h"
#include "editor/editor_node.h"
#include "editor/export/editor_export.h"
#include "editor/file_system/editor_paths.h"
#include "editor/settings/editor_settings.h"
#include "scene/resources/image_texture.h"

namespace {

// Makes a folder on the remote system and prints its path. The two shells quote it differently.
#ifndef WINDOWS_ENABLED
constexpr const char *CREATE_TEMP_FOLDER = "powershell -command \\\"\\$tmp = Join-Path \\$Env:Temp \\$(New-Guid); New-Item -Type Directory -Path \\$tmp | Out-Null; Write-Output \\$tmp\\\"";
#else
constexpr const char *CREATE_TEMP_FOLDER = "powershell -command \"$tmp = Join-Path $Env:Temp $(New-Guid); New-Item -Type Directory -Path $tmp ^| Out-Null; Write-Output $tmp\"";
#endif

// Deletes the local files of a run when the run ends, whichever way it ends.
class RunFiles final {
	String base_path;

public:
	explicit RunFiles(const String &in_base_path) :
			base_path(in_base_path) {}
	RunFiles(const RunFiles &) = delete;
	RunFiles &operator=(const RunFiles &) = delete;

	~RunFiles() {
		const Ref<DirAccess> files = DirAccess::create(DirAccess::ACCESS_FILESYSTEM);
		for (const char *suffix : { ".zip", "_start.ps1", "_clean.ps1" }) {
			if (files->file_exists(base_path + suffix)) {
				files->remove(base_path + suffix);
			}
		}
	}
};

Vector<String> split_arguments(const Variant &in_text) {
	return String(in_text).split(" ", false);
}

bool write_script(const String &in_path, const String &in_text) {
	const Ref<FileAccess> file = FileAccess::open(in_path, FileAccess::WRITE);
	if (file.is_null()) {
		return false;
	}
	file->store_string(in_text);
	return true;
}

} // namespace

bool EditorExportPlatformWindows::poll_export() {
	const Ref<EditorExportPreset> preset = EditorExport::get_singleton()->get_runnable_preset_for_platform(this);

	const int previous = menu_options;
	menu_options = (preset.is_valid() && preset->get("ssh_remote_deploy/enabled").operator bool());
	if (ssh_pid != 0 || !cleanup_commands.is_empty()) {
		if (menu_options == 0) {
			cleanup();
		} else {
			menu_options += 1;
		}
	}
	return menu_options != previous;
}

Ref<Texture2D> EditorExportPlatformWindows::get_option_icon(int in_index) const {
	if (in_index == 1) {
		return stop_icon;
	}
	return EditorExportPlatform::get_option_icon(in_index);
}

int EditorExportPlatformWindows::get_options_count() const {
	return menu_options;
}

String EditorExportPlatformWindows::get_option_label(int in_index) const {
	return in_index ? TTR("Stop and uninstall") : TTR("Run on remote Windows system");
}

String EditorExportPlatformWindows::get_option_tooltip(int in_index) const {
	return in_index ? TTR("Stop and uninstall running project from the remote system") : TTR("Run exported project on remote Windows system");
}

void EditorExportPlatformWindows::cleanup() {
	if (ssh_pid != 0 && OS::get_singleton()->is_process_running(ssh_pid)) {
		print_line("Terminating connection...");
		OS::get_singleton()->kill(ssh_pid);
		OS::get_singleton()->delay_usec(1000);
	}

	if (!cleanup_commands.is_empty()) {
		print_line("Stopping and deleting previous version...");
		for (const SSHCleanupCommand &command : cleanup_commands) {
			if (command.wait) {
				ssh_run_on_remote(command.host, command.port, command.ssh_args, command.cmd_args);
			} else {
				ssh_run_on_remote_no_wait(command.host, command.port, command.ssh_args, command.cmd_args);
			}
		}
	}
	ssh_pid = 0;
	cleanup_commands.clear();
}

bool EditorExportPlatformWindows::_write_run_scripts(const Ref<EditorExportPreset> &in_preset, const RemoteRun &in_run, const String &in_temp_dir) {
	const String file_name = in_run.base_path.get_file();
	WindowsScriptValues values;
	values.temp_dir = in_temp_dir;
	values.archive_name = file_name + ".zip";
	values.exe_name = file_name + ".exe";
	values.command_arguments = in_run.command_arguments;

	const String start_script = windows_fill_script(in_preset->get("ssh_remote_deploy/run_script"), values);
	const String clean_script = windows_fill_script(in_preset->get("ssh_remote_deploy/cleanup_script"), values);
	return write_script(in_run.base_path + "_start.ps1", start_script) && write_script(in_run.base_path + "_clean.ps1", clean_script);
}

Error EditorExportPlatformWindows::_deploy_to_remote(const Ref<EditorExportPreset> &in_preset, EditorProgress &io_progress, RemoteRun &io_run) {
	print_line("Creating temporary directory...");
	io_progress.step(TTR("Creating temporary directory..."), 2);
	String temp_dir;
	Error err = ssh_run_on_remote(io_run.host, io_run.port, io_run.ssh_args, CREATE_TEMP_FOLDER, &temp_dir);
	if (err != OK || temp_dir.is_empty()) {
		return err;
	}

	print_line("Uploading archive...");
	io_progress.step(TTR("Uploading archive..."), 3);
	RETURN_IF_ERROR(ssh_push_to_remote(io_run.host, io_run.port, io_run.scp_args, io_run.base_path + ".zip", temp_dir));

	if (io_run.command_arguments.is_empty()) {
		io_run.command_arguments = " ";
	}
	// A script that cannot be written ends the run with the status of the upload, which is OK.
	if (!_write_run_scripts(in_preset, io_run, temp_dir)) {
		return err;
	}

	print_line("Uploading scripts...");
	io_progress.step(TTR("Uploading scripts..."), 4);
	RETURN_IF_ERROR(ssh_push_to_remote(io_run.host, io_run.port, io_run.scp_args, io_run.base_path + "_start.ps1", temp_dir));
	RETURN_IF_ERROR(ssh_push_to_remote(io_run.host, io_run.port, io_run.scp_args, io_run.base_path + "_clean.ps1", temp_dir));

	print_line("Starting project...");
	io_progress.step(TTR("Starting project..."), 5);
	const String file_name = io_run.base_path.get_file();
	RETURN_IF_ERROR(ssh_run_on_remote_no_wait(io_run.host, io_run.port, io_run.ssh_args, windows_remote_script_command(temp_dir, file_name + "_start.ps1"), &ssh_pid, io_run.debug_port));

	cleanup_commands.clear();
	cleanup_commands.push_back({ io_run.host, io_run.port, io_run.ssh_args, windows_remote_script_command(temp_dir, file_name + "_clean.ps1"), false });

	print_line("Project started.");
	return OK;
}

Error EditorExportPlatformWindows::run(const Ref<EditorExportPreset> &in_preset, int in_device_arg, BitField<EditorExportPlatform::DebugFlags> in_debug_flags) {
	cleanup();
	if (in_device_arg) { // Stop command, cleanup only.
		return OK;
	}

	EditorProgress ep("run", TTR("Running..."), 5);

	const String dest = EditorPaths::get_singleton()->get_temp_dir().path_join("windows");
	const Ref<DirAccess> da = DirAccess::create(DirAccess::ACCESS_FILESYSTEM);
	if (!da->dir_exists(dest)) {
		const Error err = da->make_dir_recursive(dest);
		if (err != OK) {
			EditorNode::get_singleton()->show_warning(TTR("Could not create temp directory:") + "\n" + dest);
			return err;
		}
	}

	RemoteRun remote;
	remote.host = in_preset->get("ssh_remote_deploy/host").operator String();
	remote.port = in_preset->get("ssh_remote_deploy/port").operator String();
	if (remote.port.is_empty()) {
		remote.port = "22";
	}
	remote.ssh_args = split_arguments(in_preset->get("ssh_remote_deploy/extra_args_ssh"));
	remote.scp_args = split_arguments(in_preset->get("ssh_remote_deploy/extra_args_scp"));
	remote.base_path = dest.path_join("tmp_windows_export");

	if (ep.step(TTR("Exporting project..."), 1)) {
		return ERR_SKIP;
	}
	const Error err = export_project(in_preset, true, remote.base_path + ".zip", in_debug_flags);
	if (err != OK) {
		DirAccess::remove_file_or_error(remote.base_path + ".zip");
		return err;
	}

	const RunFiles run_files(remote.base_path);
	remote.command_arguments = windows_join_arguments(gen_export_flags(in_debug_flags));
	const bool use_remote = in_debug_flags.has_flag(DEBUG_FLAG_REMOTE_DEBUG) || in_debug_flags.has_flag(DEBUG_FLAG_DUMB_CLIENT);
	remote.debug_port = use_remote ? int(GET_EDITOR_SETTING("network/debug/remote_port")) : -1;
	return _deploy_to_remote(in_preset, ep, remote);
}
