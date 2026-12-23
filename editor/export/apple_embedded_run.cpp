/**************************************************************************/
/*  apple_embedded_run.cpp                                                */

#include "core/io/file_access.h"
#include "core/os/os.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/export/editor_export_platform_apple_embedded.h"

#ifdef MACOS_ENABLED
#include "core/containers/local_vector.h"
#include "core/os/process_id.h"
#include "editor/export/editor_export.h"
#include "editor/file_system/editor_paths.h"
#include "editor/script/script_editor_plugin.h"
#include "editor/settings/editor_settings.h"

namespace {

// Asks Spotlight, since Xcode can live outside /Applications.
bool apple_spotlight_finds_xcode() {
	const List<String> arguments = { "kMDItemCFBundleIdentifier=com.apple.dt.Xcode" };
	String output;
	if (OS::get_singleton()->execute("mdfind", arguments, &output) != OK) {
		return false;
	}
	for (const String &path : output.split("\n")) {
		if (!path.is_empty() && DirAccess::dir_exists_absolute(path.strip_edges())) {
			return true;
		}
	}
	return false;
}

bool apple_has_xcrun() {
	return FileAccess::exists("/usr/bin/xcrun") || FileAccess::exists("/bin/xcrun");
}

// Empty when the platform has no ios-deploy setting.
String apple_ios_deploy_setting(const String &in_platform_name) {
	const String setting = "export/" + in_platform_name + "/ios_deploy";
	if (!EditorSettings::get_singleton() || !EditorSettings::get_singleton()->has_setting(setting)) {
		return String();
	}
	return GET_EDITOR_SETTING(setting);
}

// Lists devices older than Xcode 15 can see.
Vector<AppleDevice> apple_list_ios_deploy_devices(const String &in_tool) {
	const List<String> arguments = { "-c", "-timeout", "1", "-j", "-u", "-I" };
	String output;
	int exit_code = 0;
	const Error err = OS::get_singleton()->execute(in_tool, arguments, &output, &exit_code, true);
	if (err != OK || exit_code != 0) {
		return Vector<AppleDevice>();
	}
	return apple_devices_from_ios_deploy(output);
}

Vector<AppleDevice> apple_list_xcode_devices(const String &in_device_types) {
	// The timeout stops a hung devicectl from holding up editor shutdown.
	const List<String> arguments = { "devicectl", "list", "devices", "-j", "-", "-q", "--timeout", "5", "--filter", vformat("hardwareProperties.deviceType MATCHES '%s'", in_device_types) };
	String output;
	int exit_code = 0;
	const Error err = OS::get_singleton()->execute("xcrun", arguments, &output, &exit_code, false);
	if (err != OK || exit_code != 0) {
		return Vector<AppleDevice>();
	}
	return apple_devices_from_devicectl(output);
}

bool apple_same_plugins(const Vector<PluginConfigAppleEmbedded> &in_left, const Vector<PluginConfigAppleEmbedded> &in_right) {
	if (in_left.size() != in_right.size()) {
		return false;
	}
	for (int i = 0; i < in_left.size(); i++) {
		if (in_left[i].name != in_right[i].name || in_left[i].last_updated != in_right[i].last_updated) {
			return false;
		}
	}
	return true;
}

// Waits before the next scan, in short steps so that quitting stays quick.
void apple_wait_for_next_scan(const SafeFlag &in_quit) {
	const uint64_t start = OS::get_singleton()->get_ticks_usec();
	while (OS::get_singleton()->get_ticks_usec() - start < 3000000) {
		OS::get_singleton()->delay_usec(200000);
		if (in_quit.is_set()) {
			break;
		}
	}
}

// Cuts a pipe's bytes at line breaks, so that a callback never sees half a
// character or half a line.
class AppleLineReader final {
	Ref<FileAccess> pipe;
	LocalVector<char> pending;

	// Tools print UTF-8, but one stray byte must not drop the whole chunk.
	static void append_text(Span<char> in_bytes, String &r_text) {
		const uint32_t old_size = r_text.size();
		if (r_text.append_utf8(in_bytes) == OK) {
			return;
		}
		r_text.resize_uninitialized(old_size);
		if (old_size > 0) {
			r_text[old_size - 1] = '\0';
		}
		r_text.append_latin1(in_bytes);
	}

public:
	explicit AppleLineReader(const Ref<FileAccess> &in_pipe) :
			pipe(in_pipe) {}

	void read_lines(String &r_text) {
		const uint64_t available = pipe->get_length() - pipe->get_position();
		if (available == 0) {
			return;
		}
		const uint32_t start = pending.size();
		pending.resize_uninitialized(start + available);
		pipe->get_buffer((uint8_t *)pending.ptr() + start, available);

		// The waiting bytes never hold a line break, so only new ones count.
		uint32_t end = pending.size();
		while (end > start && pending[end - 1] != '\n') {
			end--;
		}
		if (end == start) {
			return;
		}
		append_text(Span<char>(pending.ptr(), end), r_text);
		const uint32_t remain = pending.size() - end;
		memmove(pending.ptr(), pending.ptr() + end, remain);
		pending.resize_uninitialized(remain);
	}

	// Hands over a last line that has no break.
	void flush(String &r_text) {
		if (pending.size() > 0) {
			append_text(pending.span(), r_text);
		}
	}
};

AppleRemoteSettings apple_remote_settings(BitField<EditorExportPlatform::DebugFlags> in_flags, const String &in_protocol) {
	AppleRemoteSettings settings;
	settings.host = GET_EDITOR_SETTING("network/debug/remote_host");
	settings.debug_port = (int)GET_EDITOR_SETTING("network/debug/remote_port");
	settings.debug_protocol = in_protocol;
	if (in_flags.has_flag(EditorExportPlatform::DEBUG_FLAG_DUMB_CLIENT)) {
		settings.file_server_port = GET_EDITOR_SETTING("filesystem/file_server/port");
		settings.file_server_password = GET_EDITOR_SETTING("filesystem/file_server/password");
	}
	if (in_flags.has_flag(EditorExportPlatform::DEBUG_FLAG_REMOTE_DEBUG)) {
		ScriptEditor::get_singleton()->get_breakpoints(&settings.breakpoints);
	}
	return settings;
}

// The export was only needed to get the app onto the device.
void apple_remove_run_files(const Ref<DirAccess> &in_access, const String &in_id) {
	if (in_access->change_dir(EditorPaths::get_singleton()->get_temp_dir().path_join(in_id)) != OK) {
		return;
	}
	in_access->erase_contents_recursive();
	in_access->change_dir("..");
	in_access->remove(in_id);
}

} // namespace

void EditorExportPlatformAppleEmbedded::_start_remote_device_poller_thread() {
	check_for_changes_thread.start(_check_for_changes_poll_thread, this);
}

void EditorExportPlatformAppleEmbedded::_stop_remote_device_poller_thread() {
	quit_request.set();
	if (check_for_changes_thread.is_started()) {
		check_for_changes_thread.wait_to_finish();
	}
}

bool EditorExportPlatformAppleEmbedded::_check_xcode_install() {
	static bool xcode_found = false;
	if (!xcode_found) {
		xcode_found = apple_spotlight_finds_xcode();
	}
	return xcode_found;
}

void EditorExportPlatformAppleEmbedded::_refresh_plugin_list() {
	// Nothing to do if we already know the plugins have changed.
	if (plugins_changed.is_set()) {
		return;
	}
	MutexLock lock(plugins_lock);
	if (!apple_same_plugins(plugins, get_plugins(get_platform_name()))) {
		plugins_changed.set();
	}
}

void EditorExportPlatformAppleEmbedded::_refresh_device_list(const String &in_device_types) {
	Vector<AppleDevice> found;
	const String ios_deploy = apple_ios_deploy_setting(get_platform_name());
	if (has_runnable_preset.is_set() && !ios_deploy.is_empty()) {
		found = apple_list_ios_deploy_devices(ios_deploy);
	}
	if (has_runnable_preset.is_set() && _check_xcode_install() && apple_has_xcrun()) {
		found.append_array(apple_list_xcode_devices(in_device_types));
	}

	MutexLock lock(device_lock);
	if (!apple_same_device_ids(devices, found)) {
		devices = found;
		devices_changed.set();
	}
}

void EditorExportPlatformAppleEmbedded::_check_for_changes_poll_thread(void *ud) {
	EditorExportPlatformAppleEmbedded *platform = static_cast<EditorExportPlatformAppleEmbedded *>(ud);
	const String device_types = String("|").join(platform->get_device_types());
	while (!platform->quit_request.is_set()) {
		platform->_refresh_plugin_list();
		platform->_refresh_device_list(device_types);
		apple_wait_for_next_scan(platform->quit_request);
	}
}

void EditorExportPlatformAppleEmbedded::_update_preset_status() {
	has_runnable_preset.set_to(EditorExport::get_singleton()->get_runnable_preset_for_platform(this).is_valid());
	devices_changed.set();
}

int EditorExportPlatformAppleEmbedded::_execute(const String &in_path, const List<String> &in_arguments, std::function<void(const String &)> in_on_data) {
	Dictionary pipe_info = OS::get_singleton()->execute_with_pipe(in_path, in_arguments, false);
	RETURN_VALUE_IF_MSG(pipe_info.is_empty(), 1, "execute_with_pipe failed");

	Ref<FileAccess> fa_stdout = pipe_info["stdio"];
	Ref<FileAccess> fa_stderr = pipe_info["stderr"];
	const ProcessID pid = pipe_info["pid"];
	AppleLineReader stdout_reader(fa_stdout);
	AppleLineReader stderr_reader(fa_stderr);

	while (true) {
		String output;
		stdout_reader.read_lines(output);
		stderr_reader.read_lines(output);
		if (!output.is_empty()) {
			in_on_data(output);
		} else if (!OS::get_singleton()->is_process_running(pid)) {
			break;
		}
		OS::get_singleton()->delay_usec(1000);
	}

	String output;
	stdout_reader.flush(output);
	stderr_reader.flush(output);
	if (!output.is_empty()) {
		in_on_data(output);
	}

	fa_stdout->close();
	fa_stderr->close();

	return OS::get_singleton()->get_process_exit_code(pid);
}

Error EditorExportPlatformAppleEmbedded::_launch_with_ios_deploy(const AppleLaunch &in_launch, EditorProgress &r_progress) {
	if (r_progress.step("Installing and running on device...", 4)) {
		return ERR_SKIP;
	}
	List<String> args = { "-u", "-I", "--id", in_launch.device.id, "--justlaunch", "--bundle", in_launch.app_path };
	String app_args;
	for (const String &argument : in_launch.arguments) {
		app_args += argument + " ";
	}
	if (!app_args.is_empty()) {
		args.push_back("--args");
		args.push_back(app_args);
	}

	String ios_deploy = GET_EDITOR_SETTING("export/" + get_platform_name() + "/ios_deploy");
	if (ios_deploy.is_empty()) {
		ios_deploy = "ios-deploy";
	}
	String log;
	int exit_code = 0;
	const Error err = OS::get_singleton()->execute(ios_deploy, args, &log, &exit_code, true);
	if (err != OK) {
		add_message(EXPORT_MESSAGE_WARNING, TTR("Run"), TTR("Could not start ios-deploy executable."));
		return err;
	}
	if (exit_code != 0) {
		print_line("ios-deploy:\n" + log);
		add_message(EXPORT_MESSAGE_ERROR, TTR("Run"), TTR("Installation/running failed, see editor log for details."));
		return ERR_UNCONFIGURED;
	}
	return OK;
}

Error EditorExportPlatformAppleEmbedded::_launch_with_devicectl(const AppleLaunch &in_launch, EditorProgress &r_progress) {
	if (r_progress.step("Installing to device...", 3)) {
		return ERR_SKIP;
	}
	String log;
	const auto keep_log = [&log](const String &in_text) {
		log.append_utf32(in_text.span());
	};
	const List<String> install = { "devicectl", "device", "install", "app", "-d", in_launch.device.id, in_launch.app_path };
	if (_execute("xcrun", install, keep_log) != 0) {
		print_line("device install:\n" + log);
		add_message(EXPORT_MESSAGE_ERROR, TTR("Run"), TTR("Installation failed, see editor log for details."));
		return ERR_UNCONFIGURED;
	}

	if (r_progress.step("Running on device...", 4)) {
		return ERR_SKIP;
	}
	const String bundle_identifier = in_launch.preset->get("application/bundle_identifier");
	List<String> launch = { "devicectl", "device", "process", "launch", "--terminate-existing", "-d", in_launch.device.id, bundle_identifier };
	for (const String &argument : in_launch.arguments) {
		launch.push_back(argument);
	}
	log = String();
	// The app is installed by now, so a failed launch does not fail the run.
	if (_execute("xcrun", launch, keep_log) != 0) {
		print_line("devicectl launch:\n" + log);
		add_message(EXPORT_MESSAGE_ERROR, TTR("Run"), TTR("Running failed, see editor log for details."));
	}
	return OK;
}

#endif

int EditorExportPlatformAppleEmbedded::get_options_count() const {
	MutexLock lock(device_lock);
	return devices.size();
}

String EditorExportPlatformAppleEmbedded::get_options_tooltip() const {
	return TTR("Select device from the list");
}

Ref<Texture2D> EditorExportPlatformAppleEmbedded::get_option_icon(int in_index) const {
	MutexLock lock(device_lock);
	if (in_index < 0 || in_index >= devices.size()) {
		return Ref<Texture2D>();
	}
	const Ref<Theme> theme = EditorNode::get_singleton()->get_editor_theme();
	if (theme.is_null()) {
		return Ref<Texture2D>();
	}
	return theme->get_icon(devices[in_index].wifi ? "IOSDeviceWireless" : "IOSDeviceWired", EditorStringName(EditorIcons));
}

String EditorExportPlatformAppleEmbedded::get_option_label(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, devices.size(), "");
	MutexLock lock(device_lock);
	return devices[in_index].name;
}

String EditorExportPlatformAppleEmbedded::get_option_tooltip(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, devices.size(), "");
	MutexLock lock(device_lock);
	return "UUID: " + devices[in_index].id;
}

Error EditorExportPlatformAppleEmbedded::run(const Ref<EditorExportPreset> &in_preset, int in_device_arg, BitField<EditorExportPlatform::DebugFlags> in_debug_flags) {
#ifdef MACOS_ENABLED
	RETURN_VALUE_IF_BAD_INDEX(in_device_arg, devices.size(), ERR_INVALID_PARAMETER);

	String can_export_error;
	bool can_export_missing_templates;
	if (!can_export(in_preset, can_export_error, can_export_missing_templates)) {
		add_message(EXPORT_MESSAGE_ERROR, TTR("Run"), can_export_error);
		return ERR_UNCONFIGURED;
	}

	MutexLock lock(device_lock);

	EditorProgress ep("run", vformat(TTR("Running on %s"), devices[in_device_arg].name), 3);

	const String id = "tmpexport." + uitos(OS::get_singleton()->get_unix_time());

	Ref<DirAccess> filesystem_da = DirAccess::create(DirAccess::ACCESS_FILESYSTEM);
	RETURN_VALUE_IF_MSG(filesystem_da.is_null(), ERR_CANT_CREATE, "Cannot create DirAccess for path '" + EditorPaths::get_singleton()->get_temp_dir() + "'.");
	const String work_dir = EditorPaths::get_singleton()->get_temp_dir().path_join(id);
	filesystem_da->make_dir_recursive(work_dir);

	const AppleDevice device = devices[in_device_arg];

	// Export before sending to device.
	Error err = _export_project_helper(in_preset, true, work_dir.path_join("export.ipa"), in_debug_flags, true, true);
	if (err == OK) {
		const String app_path = work_dir.path_join("export.xcarchive/Products/Applications/export.app");
		const Vector<String> arguments = apple_run_arguments(in_debug_flags, apple_remote_settings(in_debug_flags, get_debug_protocol()));
		const AppleLaunch launch = { in_preset, device, app_path, arguments };
		err = device.use_ios_deploy ? _launch_with_ios_deploy(launch, ep) : _launch_with_devicectl(launch, ep);
	}
	apple_remove_run_files(filesystem_da, id);
	return err;
#else
	return ERR_UNCONFIGURED;
#endif
}
