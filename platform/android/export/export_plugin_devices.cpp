/**************************************************************************/
/*  export_plugin_devices.cpp                                             */

#include "export_plugin.h"

#ifndef ANDROID_ENABLED

#include "android_apk_zip.h"
#include "android_device_info.h"

#include "core/io/file_access.h"
#include "core/object/callable_mp.h"
#include "core/os/os.h"
#include "editor/editor_log.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/export/android_sdk_manager.h"
#include "editor/export/editor_export.h"
#include "editor/file_system/editor_paths.h"
#include "editor/settings/editor_settings.h"
#include "scene/resources/image_texture.h"

namespace {

constexpr uint64_t POLL_INTERVAL_USEC = 3000000;
constexpr uint64_t POLL_STEP_MSEC = 200;

void wait_for_next_poll(const SafeFlag &in_quit) {
	const uint64_t started = OS::get_singleton()->get_ticks_usec();
	while (OS::get_singleton()->get_ticks_usec() - started < POLL_INTERVAL_USEC) {
		OS::get_singleton()->delay_usec(1000 * POLL_STEP_MSEC);
		if (in_quit.is_set()) {
			return;
		}
	}
}

String run_adb(const String &in_adb, const List<String> &in_args) {
	String output;
	int exit_code = 0;
	OS::get_singleton()->execute(in_adb, in_args, &output, &exit_code);
	return output;
}

// One attached device, reached through adb.
class AdbTarget final {
	String adb_path;
	String serial;
	bool pins_user_zero;

public:
	struct Result {
		Error error = OK;
		int exit_code = 0;
		String output;

		[[nodiscard]] bool failed() const { return error != OK || exit_code != 0; }
	};

	AdbTarget(const String &in_adb_path, const String &in_serial, bool in_pins_user_zero) :
			adb_path(in_adb_path), serial(in_serial), pins_user_zero(in_pins_user_zero) {}

	// The arguments that select this device, followed by the adb command.
	[[nodiscard]] List<String> command(const String &in_name) const {
		List<String> args;
		args.push_back("-s");
		args.push_back(serial);
		args.push_back(in_name);
		return args;
	}

	// Secondary users cannot be reached on a device with an old Android version, so the option is not always added.
	void add_user_option(List<String> &io_args) const {
		if (pins_user_zero) {
			io_args.push_back("--user");
			io_args.push_back("0");
		}
	}

	[[nodiscard]] const String &get_serial() const { return serial; }

	Result run(const List<String> &in_args) const {
		Result result;
		result.error = OS::get_singleton()->execute(adb_path, in_args, &result.output, &result.exit_code, true);
		print_verbose(result.output);
		return result;
	}
};

// Adds the text that a pipe holds right now.
void append_available_text(const Ref<FileAccess> &in_pipe, String &io_text) {
	PackedByteArray buffer;
	buffer.resize(in_pipe->get_length());
	const uint64_t size = in_pipe->get_buffer(buffer.ptrw(), buffer.size());
	io_text.append_utf8((const char *)buffer.ptr(), size);
}

// Opens a TCP forward from the device to the editor.
void reverse_port(const AdbTarget &in_target, int in_port, const char *in_label) {
	List<String> args = in_target.command("reverse");
	args.push_back("tcp:" + itos(in_port));
	args.push_back("tcp:" + itos(in_port));
	const AdbTarget::Result result = in_target.run(args);
	print_line(String(in_label) + itos(result.exit_code));
}

void reverse_debug_ports(const AdbTarget &in_target, BitField<EditorExportPlatform::DebugFlags> in_flags) {
	List<String> clear_args = in_target.command("reverse");
	clear_args.push_back("--remove-all");
	in_target.run(clear_args);

	if (in_flags.has_flag(EditorExportPlatform::DEBUG_FLAG_REMOTE_DEBUG)) {
		reverse_port(in_target, GET_EDITOR_SETTING("network/debug/remote_port"), "Reverse result: ");
	}
	if (in_flags.has_flag(EditorExportPlatform::DEBUG_FLAG_DUMB_CLIENT)) {
		reverse_port(in_target, GET_EDITOR_SETTING("filesystem/file_server/port"), "Reverse result2: ");
	}
}

void announce_debug_route(bool in_forced_wifi) {
	const char *message = in_forced_wifi ? "--- Wi-Fi remote debug enabled in project settings; debugging over Wi-Fi ---" : "--- Debugging over USB ---";
	EditorNode::get_singleton()->get_log()->add_message(message, EditorLog::MSG_TYPE_EDITOR);
	print_line(String(message).to_upper());
}

// Puts the exported package on one device and starts it.
struct Deployment {
	EditorExportPlatform *platform;
	AdbTarget target;
	String device_name;
	String package;
	String apk_path;

	void report(const String &in_text) const { platform->add_message(EditorExportPlatform::EXPORT_MESSAGE_ERROR, TTR("Run"), in_text); }

	[[nodiscard]] Error deploy(EditorProgress &io_progress) const {
		if (bool(GET_EDITOR_SETTING("export/android/one_click_deploy_clear_previous_install"))) {
			if (io_progress.step(TTR("Uninstalling..."), 1)) {
				return ERR_SKIP;
			}
			print_line("Uninstalling previous version: " + device_name);
			List<String> args = target.command("uninstall");
			target.add_user_option(args);
			args.push_back(package);
			target.run(args);
		}

		print_line("Installing to device (please wait...): " + device_name);
		if (io_progress.step(TTR("Installing to device, please wait..."), 2)) {
			return ERR_SKIP;
		}
		List<String> args = target.command("install");
		target.add_user_option(args);
		args.push_back("-r");
		args.push_back(apk_path);
		const AdbTarget::Result result = target.run(args);
		if (result.failed()) {
			report(vformat(TTR("Could not install to device: %s"), result.output));
			return ERR_CANT_CREATE;
		}
		return OK;
	}

	[[nodiscard]] Error launch(bool in_mirror) const { return in_mirror ? launch_with_scrcpy() : launch_with_adb(); }

private:
	[[nodiscard]] Error launch_with_adb() const {
		List<String> args = target.command("shell");
		args.push_back("am");
		args.push_back("start");
		target.add_user_option(args);
		args.push_back("-a");
		args.push_back("android.intent.action.MAIN");
		// The implicit launch goes by the LAUNCHER category and the package of the app.
		args.push_back("-c");
		args.push_back("android.intent.category.LAUNCHER");
		args.push_back(package);

		const AdbTarget::Result implicit_launch = target.run(args);
		if (!implicit_launch.failed() && !implicit_launch.output.contains("Error: Activity not started")) {
			return OK;
		}

		// An explicit launch names the component, which works when the implicit one finds nothing.
		const String component = package + "/com.orblit.game.OrblitAppLauncher";
		print_line("Implicit launch failed... Trying explicit launch using", component);
		args.erase(package);
		args.push_back("-n");
		args.push_back(component);
		const AdbTarget::Result explicit_launch = target.run(args);
		if (explicit_launch.failed() || explicit_launch.output.begins_with("Error: Activity not started")) {
			report(TTR("Could not execute on device."));
			return ERR_CANT_CREATE;
		}
		return OK;
	}

	[[nodiscard]] Error launch_with_scrcpy() const {
		String scrcpy = GET_EDITOR_SETTING("export/android/scrcpy/path");
		if (scrcpy.is_empty()) {
			scrcpy = "scrcpy";
		}
		List<String> args;
		args.push_back("-s");
		args.push_back(target.get_serial());
		if (bool(GET_EDITOR_SETTING("export/android/scrcpy/virtual_display"))) {
			args.push_back("--new-display=" + String(GET_EDITOR_SETTING("export/android/scrcpy/screen_size")));
			if (bool(GET_EDITOR_SETTING("export/android/scrcpy/local_ime"))) {
				args.push_back("--display-ime-policy=local");
			}
			if (bool(GET_EDITOR_SETTING("export/android/scrcpy/no_decorations"))) {
				args.push_back("--no-vd-system-decorations");
			}
		}
		args.push_back("--start-app=+" + package);

		const Dictionary process = OS::get_singleton()->execute_with_pipe(scrcpy, args, false);
		if (!process.has("pid") || int(process["pid"]) <= 0) {
			report(TTR("Could not start scrcpy executable. Configure scrcpy path in the Editor Settings (Export > Android > scrcpy > Path)."));
			return ERR_CANT_CREATE;
		}

		String output;
		String error_output;
		const Ref<FileAccess> standard_output = process["stdio"];
		const Ref<FileAccess> standard_error = process["stderr"];
		const uint64_t started = OS::get_singleton()->get_ticks_usec();
		bool connected = false;
		while (!connected && standard_output->is_open() && standard_error->is_open() && OS::get_singleton()->get_ticks_usec() - started < POLL_INTERVAL_USEC) {
			append_available_text(standard_output, output);
			append_available_text(standard_error, error_output);
			connected = output.contains("[server] INFO: Device:");
		}
		print_verbose(output);
		print_verbose(error_output);
		if (connected) {
			return OK;
		}
		OS::get_singleton()->kill(int(process["pid"]));
		report(TTR("Could not execute on device, scrcpy failed with the following error:\n" + error_output));
		return ERR_CANT_CREATE;
	}
};

} // namespace

void EditorExportPlatformAndroid::_check_for_changes_poll_thread(void *ud) {
	// The calls below read editor settings. Without them, the next start tries again.
	if (!EditorSettings::get_singleton()) {
		return;
	}

	EditorExportPlatformAndroid *platform = static_cast<EditorExportPlatformAndroid *>(ud);
	while (!platform->quit_request.is_set()) {
		platform->_refresh_devices();
		wait_for_next_poll(platform->quit_request);
	}

	if (platform->has_runnable_preset.is_set() && GET_EDITOR_SETTING("export/android/shutdown_adb_on_exit")) {
		const String adb = AndroidSDKManager::get_adb_path();
		if (FileAccess::exists(adb)) {
			List<String> args;
			args.push_back("kill-server");
			OS::get_singleton()->execute(adb, args);
		}
	}
}

void EditorExportPlatformAndroid::_refresh_devices() {
	const String adb = AndroidSDKManager::get_adb_path();
	// Starting adb before the editor is ready made it lock the doc cache file, so wait for the editor.
	const bool can_ask = has_runnable_preset.is_set() && FileAccess::exists(adb) && EditorNode::get_singleton()->is_editor_ready();
	if (!can_ask) {
		return;
	}

	List<String> list_args;
	list_args.push_back("devices");
	const Vector<String> serials = android_parse_adb_devices(run_adb(adb, list_args));

	MutexLock lock(device_lock);
	Vector<String> known_serials;
	for (const Device &known : devices) {
		known_serials.push_back(known.id);
	}
	if (android_same_serials(known_serials, serials)) {
		return;
	}

	Vector<Device> updated;
	for (const String &serial : serials) {
		Device device = _describe_device(adb, serial);
		if (!device.id.is_empty()) {
			updated.push_back(device);
		}
	}
	devices = updated;
	devices_changed.set();
}

EditorExportPlatformAndroid::Device EditorExportPlatformAndroid::_describe_device(const String &in_adb, const String &in_serial) const {
	Device device;
	for (const Device &known : devices) {
		if (known.id == in_serial) {
			device.architecture = known.architecture;
			device.description = known.description;
			device.name = known.name;
			device.api_level = known.api_level;
		}
	}
	device.id = in_serial;
	if (!device.description.is_empty()) {
		return device;
	}

	List<String> props_args;
	props_args.push_back("-s");
	props_args.push_back(in_serial);
	props_args.push_back("shell");
	props_args.push_back("getprop");
	const AndroidDeviceProps props = android_parse_device_props(in_serial, run_adb(in_adb, props_args));
	if (!props.has_model) {
		return Device();
	}
	device.description = props.description;
	device.name = props.name;
	device.api_level = props.api_level;
	device.architecture = props.architecture;
	return device;
}

void EditorExportPlatformAndroid::_update_preset_status() {
	const bool has_runnable = EditorExport::get_singleton()->get_runnable_preset_for_platform(this).is_valid();
	devices_changed.set();
	if (!has_runnable) {
		has_runnable_preset.clear();
		_stop_check_for_changes_poll_thread();
		return;
	}
	has_runnable_preset.set();
	_start_check_for_changes_poll_thread();
}

void EditorExportPlatformAndroid::_start_check_for_changes_poll_thread() {
	quit_request.clear();
	if (check_for_changes_thread.is_started()) {
		return;
	}
	check_for_changes_thread.start(_check_for_changes_poll_thread, this);
}

void EditorExportPlatformAndroid::_stop_check_for_changes_poll_thread() {
	quit_request.set();
	if (check_for_changes_thread.is_started()) {
		check_for_changes_thread.wait_to_finish();
	}
}

bool EditorExportPlatformAndroid::poll_export() {
	if (!devices_changed.is_set()) {
		return false;
	}
	// The flag is only cleared when this reports true, so a change made meanwhile is not lost.
	devices_changed.clear();
	return true;
}

int EditorExportPlatformAndroid::get_options_count() const {
	MutexLock lock(device_lock);
	return devices.size() + 1;
}

Ref<Texture2D> EditorExportPlatformAndroid::get_option_icon(int in_index) const {
	if (in_index != 0) {
		return EditorExportPlatform::get_option_icon(in_index - 1);
	}
	const Ref<Theme> theme = EditorNode::get_singleton()->get_editor_theme();
	RETURN_VALUE_IF(theme.is_null(), Ref<ImageTexture>());
	return theme->get_icon(use_scrcpy ? CACHED_NAME("GuiChecked") : CACHED_NAME("GuiUnchecked"), EditorStringName(EditorIcons));
}

String EditorExportPlatformAndroid::get_options_tooltip() const {
	return TTR("Select device from the list");
}

String EditorExportPlatformAndroid::get_option_label(int in_index) const {
	MutexLock lock(device_lock);
	RETURN_VALUE_IF_BAD_INDEX(in_index, devices.size() + 1, "");
	if (in_index == 0) {
		return TTR("Mirror Android devices");
	}
	return devices[in_index - 1].name;
}

String EditorExportPlatformAndroid::get_option_tooltip(int in_index) const {
	MutexLock lock(device_lock);
	RETURN_VALUE_IF_BAD_INDEX(in_index, devices.size() + 1, "");
	if (in_index == 0) {
		return TTR("If enabled, \"scrcpy\" is used to start the project and automatically stream device display (or virtual display) content.");
	}
	const Device &device = devices[in_index - 1];
	// A single device has no neighbors to tell apart from, so its name leads the text.
	return devices.size() == 1 ? device.name + "\n\n" + device.description : device.description;
}

String EditorExportPlatformAndroid::get_device_architecture(int in_index) const {
	MutexLock lock(device_lock);
	RETURN_VALUE_IF_BAD_INDEX(in_index, devices.size() + 1, "");
	if (in_index == 0) {
		return String();
	}
	return devices[in_index - 1].architecture;
}

Error EditorExportPlatformAndroid::run(const Ref<EditorExportPreset> &in_preset, int in_device_arg, BitField<EditorExportPlatform::DebugFlags> in_debug_flags) {
	if (in_device_arg == 0) {
		use_scrcpy = !use_scrcpy;
		EditorSettings::get_singleton()->set_project_metadata("android", "use_scrcpy", use_scrcpy);
		devices_changed.set();
		return ERR_SKIP;
	}

	String export_error;
	bool missing_templates;
	if (!can_export(in_preset, export_error, missing_templates)) {
		add_message(EXPORT_MESSAGE_ERROR, TTR("Run"), export_error);
		return ERR_UNCONFIGURED;
	}

	// A copy, because a run takes minutes and the device poll must not wait for it.
	Device device;
	{
		MutexLock lock(device_lock);
		RETURN_VALUE_IF_BAD_INDEX(in_device_arg - 1, devices.size(), ERR_INVALID_PARAMETER);
		device = devices[in_device_arg - 1];
	}
	EditorProgress progress("run", vformat(TTR("Running on %s"), device.name), 3);
	if (progress.step(TTR("Exporting APK..."), 0)) {
		return ERR_SKIP;
	}

	const bool forced_wifi = GET_EDITOR_SETTING("export/android/use_wifi_for_remote_debug");
	if (!forced_wifi) {
		in_debug_flags.set_flag(DEBUG_FLAG_REMOTE_DEBUG_LOCALHOST);
	}
	const String apk_path = EditorPaths::get_singleton()->get_temp_dir().path_join("tmpexport." + uitos(OS::get_singleton()->get_unix_time()) + ".apk");
	AndroidTempFiles temporary_files;
	temporary_files.add(apk_path);
	temporary_files.add(apk_path + ".idsig");
	RETURN_IF_ERROR(export_project_helper(in_preset, true, apk_path, EXPORT_FORMAT_APK, true, in_debug_flags));

	const bool pins_user = bool(GET_EDITOR_SETTING("export/android/force_system_user")) && device.api_level >= 17;
	const AdbTarget target(AndroidSDKManager::get_adb_path(), device.id, pins_user);
	const Deployment deployment = { this, target, device.name, get_package_name(in_preset, in_preset->get("package/unique_name")), apk_path };
	RETURN_IF_ERROR(deployment.deploy(progress));

	const bool uses_remote_debug = in_debug_flags.has_flag(DEBUG_FLAG_REMOTE_DEBUG) || in_debug_flags.has_flag(DEBUG_FLAG_DUMB_CLIENT);
	if (uses_remote_debug) {
		announce_debug_route(forced_wifi);
		if (!forced_wifi) {
			reverse_debug_ports(target, in_debug_flags);
		}
	}
	if (progress.step(TTR("Running on device..."), 3)) {
		return ERR_SKIP;
	}
	return deployment.launch(use_scrcpy);
}

#endif // ANDROID_ENABLED
