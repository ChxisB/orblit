/**************************************************************************/
/*  macos_remote_run.cpp                                                  */

// Runs an export on another Mac over SSH, and offers to stop and remove it.

#include "export_plugin.h"
#include "macos_export_job.h"

#include "core/os/os.h"
#include "editor/editor_node.h"
#include "editor/export/editor_export.h"
#include "editor/file_system/editor_paths.h"
#include "editor/settings/editor_settings.h"

namespace {

// Removes what a run leaves on this machine, however the run ends.
class MacOSRunFiles final {
	const Ref<DirAccess> dir;
	const String base_path;

public:
	MacOSRunFiles(const Ref<DirAccess> &in_dir, const String &in_base_path) :
			dir(in_dir), base_path(in_base_path) {}
	// A copy would remove the files a second time.
	MacOSRunFiles(const MacOSRunFiles &) = delete;
	MacOSRunFiles &operator=(const MacOSRunFiles &) = delete;

	~MacOSRunFiles() {
		for (const char *suffix : { ".zip", "_start.sh", "_clean.sh" }) {
			const String file = base_path + suffix;
			if (dir->file_exists(file)) {
				dir->remove(file);
			}
		}
	}
};

// What the scripts in the preset can ask for by name.
struct MacOSScriptValues {
	String temp_dir;
	String archive_name;
	String exe_name;
	String cmd_args;
};

[[nodiscard]] bool _macos_write_run_script(const String &in_path, const String &in_script, const MacOSScriptValues &in_values) {
	const String script = in_script.replace("{temp_dir}", in_values.temp_dir)
								  .replace("{archive_name}", in_values.archive_name)
								  .replace("{exe_name}", in_values.exe_name)
								  .replace("{cmd_args}", in_values.cmd_args);
	const Ref<FileAccess> file = FileAccess::open(in_path, FileAccess::WRITE);
	if (file.is_null()) {
		return false;
	}
	file->store_string(script);
	return true;
}

} // namespace

// The menu offers running when the runnable preset deploys over SSH, and also
// stopping while a run is in place.
bool EditorExportPlatformMacOS::poll_export() {
	const Ref<EditorExportPreset> preset = EditorExport::get_singleton()->get_runnable_preset_for_platform(this);
	const bool can_run = preset.is_valid() && bool(preset->get("ssh_remote_deploy/enabled"));
	const bool running = ssh_pid != 0 || !cleanup_commands.is_empty();

	const int previous = menu_options;
	menu_options = can_run ? 1 : 0;
	if (running) {
		if (can_run) {
			menu_options = 2;
		} else {
			// Deploying was turned off, so what it left is removed now.
			cleanup();
		}
	}
	return menu_options != previous;
}

// Stops the run started from here and removes what it uploaded.
void EditorExportPlatformMacOS::cleanup() {
	OS *os = OS::get_singleton();
	if (ssh_pid != 0 && os->is_process_running(ssh_pid)) {
		print_line("Terminating connection...");
		os->kill(ssh_pid);
		os->delay_usec(1000);
	}

	if (!cleanup_commands.is_empty()) {
		print_line("Stopping and deleting previous version...");
	}
	for (const SSHCleanupCommand &command : cleanup_commands) {
		ssh_run_on_remote_no_wait(command.host, command.port, command.ssh_args, command.cmd_args);
	}
	ssh_pid = 0;
	cleanup_commands.clear();
}

MacOSRemote EditorExportPlatformMacOS::_remote_of(const Ref<EditorExportPreset> &in_preset) {
	MacOSRemote remote;
	remote.host = in_preset->get("ssh_remote_deploy/host");
	remote.port = in_preset->get("ssh_remote_deploy/port");
	if (remote.port.is_empty()) {
		remote.port = "22";
	}
	remote.ssh_args = String(in_preset->get("ssh_remote_deploy/extra_args_ssh")).split(" ", false);
	remote.scp_args = String(in_preset->get("ssh_remote_deploy/extra_args_scp")).split(" ", false);
	return remote;
}

// Copies a script to the remote folder and makes it executable there.
Error EditorExportPlatformMacOS::_upload_script(const MacOSRemote &in_remote, const String &in_script, const String &in_remote_dir) const {
	const Error err = ssh_push_to_remote(in_remote.host, in_remote.port, in_remote.scp_args, in_script, in_remote_dir);
	if (err != OK) {
		return err;
	}
	return ssh_run_on_remote(in_remote.host, in_remote.port, in_remote.ssh_args, vformat("chmod +x \"%s/%s\"", in_remote_dir, in_script.get_file()));
}

// Uploads the archive and both scripts, then starts the project without waiting
// for it to end.
Error EditorExportPlatformMacOS::_start_remote(const Ref<EditorExportPreset> &in_preset, const String &in_base_path, BitField<EditorExportPlatform::DebugFlags> in_flags, EditorProgress &r_progress) {
	const MacOSRemote remote = _remote_of(in_preset);
	MacOSScriptValues values;
	values.archive_name = in_base_path.get_file() + ".zip";
	values.exe_name = macos_package_name(in_preset);
	values.cmd_args = String(" ").join(gen_export_flags(in_flags));
	const bool forwards_debugger = in_flags.has_flag(DEBUG_FLAG_REMOTE_DEBUG) || in_flags.has_flag(DEBUG_FLAG_DUMB_CLIENT);
	const int debug_port = GET_EDITOR_SETTING("network/debug/remote_port");

	print_line("Creating temporary directory...");
	r_progress.step(TTR("Creating temporary directory..."), 2);
	Error err = ssh_run_on_remote(remote.host, remote.port, remote.ssh_args, "mktemp -d", &values.temp_dir);
	if (err != OK || values.temp_dir.is_empty()) {
		return err;
	}

	print_line("Uploading archive...");
	r_progress.step(TTR("Uploading archive..."), 3);
	err = ssh_push_to_remote(remote.host, remote.port, remote.scp_args, in_base_path + ".zip", values.temp_dir);
	if (err != OK) {
		return err;
	}

	const String start_script = in_base_path + "_start.sh";
	const String clean_script = in_base_path + "_clean.sh";
	if (!_macos_write_run_script(start_script, in_preset->get("ssh_remote_deploy/run_script"), values) ||
			!_macos_write_run_script(clean_script, in_preset->get("ssh_remote_deploy/cleanup_script"), values)) {
		PRINT_ERROR(vformat("Could not write the remote run scripts beside \"%s\".", in_base_path));
		return ERR_CANT_CREATE;
	}

	print_line("Uploading scripts...");
	r_progress.step(TTR("Uploading scripts..."), 4);
	err = _upload_script(remote, start_script, values.temp_dir);
	if (err == OK) {
		err = _upload_script(remote, clean_script, values.temp_dir);
	}
	if (err != OK) {
		return err;
	}

	print_line("Starting project...");
	r_progress.step(TTR("Starting project..."), 5);
	const String start_command = vformat("\"%s/%s\"", values.temp_dir, start_script.get_file());
	err = ssh_run_on_remote_no_wait(remote.host, remote.port, remote.ssh_args, start_command, &ssh_pid, forwards_debugger ? debug_port : -1);
	if (err != OK) {
		return err;
	}

	cleanup_commands.clear();
	cleanup_commands.push_back({ remote.host, remote.port, remote.ssh_args, vformat("\"%s/%s\"", values.temp_dir, clean_script.get_file()) });
	print_line("Project started.");
	return OK;
}

// A second device entry is the stop command, which only cleans up.
Error EditorExportPlatformMacOS::run(const Ref<EditorExportPreset> &in_preset, int in_device, BitField<EditorExportPlatform::DebugFlags> in_flags) {
	cleanup();
	if (in_device != 0) {
		return OK;
	}

	EditorProgress progress("run", TTR("Running..."), 5);
	const String folder = EditorPaths::get_singleton()->get_temp_dir().path_join("macos");
	const Ref<DirAccess> dir = DirAccess::create(DirAccess::ACCESS_FILESYSTEM);
	if (!dir->dir_exists(folder)) {
		const Error err = dir->make_dir_recursive(folder);
		if (err != OK) {
			EditorNode::get_singleton()->show_warning(TTR("Could not create temp directory:") + "\n" + folder);
			return err;
		}
	}

	const String base_path = folder.path_join("tmp_macos_export");
	if (progress.step(TTR("Exporting project..."), 1)) {
		return ERR_SKIP;
	}
	const Error err = export_project(in_preset, true, base_path + ".zip", in_flags);
	if (err != OK) {
		DirAccess::remove_file_or_error(base_path + ".zip");
		return err;
	}

	const MacOSRunFiles files(dir, base_path);
	return _start_remote(in_preset, base_path, in_flags, progress);
}
