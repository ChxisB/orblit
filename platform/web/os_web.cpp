/**************************************************************************/
/*  os_web.cpp                                                            */

#include "os_web.h"

#include "api/javascript_bridge_singleton.h"
#include "display_system_web.h"
#include "ip_web.h"
#include "js.h"
#include "net_socket_web.h"
#include "remote_debugger_peer_messageport.h"

#include "backends/unix/dir_access_unix.h"
#include "backends/unix/file_access_unix.h"
#include "core/debugger/engine_debugger.h"
#include "core/io/file_access.h"
#include "core/os/main_loop.h"
#include "core/os/os.h"
#include "core/profiling/profiling.h"
#include "startup/main.h"

#include <dlfcn.h>
#include <emscripten.h>

void OS_Web::alert(const String &in_alert, const String &in_title) {
	orblit_js_display_alert(in_alert.utf8().get_data());
}

// Lifecycle
void OS_Web::initialize() {
	OS_Unix::initialize_core();
	IPWeb::make_default();
	NetSocketWeb::make_default();
	DisplaySystemWeb::register_web_driver();
	EngineDebugger::register_uri_handler("messageport://", RemoteDebuggerPeerMessagePort::create);
}

void OS_Web::resume_audio() {
	AudioDriverWeb::resume();
}

void OS_Web::set_main_loop(MainLoop *in_main_loop) {
	main_loop = in_main_loop;
}

MainLoop *OS_Web::get_main_loop() const {
	return main_loop;
}

void OS_Web::fs_sync_callback() {
	get_singleton()->idb_is_syncing = false;
}

bool OS_Web::main_loop_iterate() {
	OrblitProfileFrameMark;
	OrblitProfileZone("OS_Web::main_loop_iterate");
	if (is_userfs_persistent() && idb_needs_sync && !idb_is_syncing) {
		idb_is_syncing = true;
		idb_needs_sync = false;
		orblit_js_os_fs_sync(&fs_sync_callback);
	}

	DisplaySystem::get_singleton()->process_events();

	return Main::iteration();
}

void OS_Web::delete_main_loop() {
	heap_delete(main_loop);
	main_loop = nullptr;
}

void OS_Web::finalize() {
	delete_main_loop();
	for (AudioDriverWeb *driver : audio_drivers) {
		heap_delete(driver);
	}
	audio_drivers.clear();
}

// Miscellaneous

Error OS_Web::execute(const String &in_path, const List<String> &in_arguments, String *out_pipe_arg, int *out_exitcode, bool read_stderr, Mutex *in_pipe_mutex, bool in_open_console) {
	return create_process(in_path, in_arguments);
}

Dictionary OS_Web::execute_with_pipe(const String &in_path, const List<String> &in_arguments, bool in_blocking) {
	RETURN_VALUE_AFTER_ERROR_MSG(Dictionary(), "OS::execute_with_pipe is not available on the Web platform.");
}

Error OS_Web::create_process(const String &in_path, const List<String> &in_arguments, ProcessID *out_child_id, bool in_open_console) {
	Array args;
	for (const String &E : in_arguments) {
		args.push_back(E);
	}
	String json_args = Variant(args).to_json_string();
	int64_t id = orblit_js_os_execute(in_path.utf8().get_data(), json_args.utf8().get_data());
	RETURN_VALUE_IF_MSG(id < 0, ERR_UNAVAILABLE, "OS::execute() or create_process() must be implemented in JavaScript via 'EngineConfig.onExecute' if required.");
	if (out_child_id) {
		*out_child_id = id;
	}
	return OK;
}

Error OS_Web::kill(const ProcessID &in_pid) {
	int ret = orblit_js_os_kill(in_pid);
	RETURN_VALUE_IF_MSG(ret, ERR_UNAVAILABLE, "OS::kill() must be implemented in JavaScript via 'EngineConfig.onTerminatePID' if required.");
	return OK;
}

int OS_Web::get_process_id() const {
	return web_pid;
}

bool OS_Web::is_process_running(const ProcessID &in_pid) const {
	return false;
}

int OS_Web::get_process_exit_code(const ProcessID &in_pid) const {
	return -1;
}

int OS_Web::get_processor_count() const {
	return orblit_js_os_hw_concurrency_get();
}

String OS_Web::get_unique_id() const {
	RETURN_VALUE_AFTER_ERROR_MSG("", "OS::get_unique_id() is not available on the Web platform.");
}

int OS_Web::get_default_thread_pool_size() const {
#ifdef THREADS_ENABLED
	return orblit_js_os_thread_pool_size_get();
#else // No threads.
	return 1;
#endif
}

bool OS_Web::_check_internal_feature_support(const String &in_feature) {
	if (in_feature == "web") {
		return true;
	}

	if (in_feature == "web_extensions") {
#ifdef WEB_DLINK_ENABLED
		return true;
#else
		return false;
#endif
	}
	if (in_feature == "web_noextensions") {
#ifdef WEB_DLINK_ENABLED
		return false;
#else
		return true;
#endif
	}

	if (orblit_js_os_has_feature(in_feature.utf8().get_data())) {
		return true;
	}
	return false;
}

String OS_Web::get_executable_path() const {
	return OS::get_executable_path();
}

Error OS_Web::shell_open(const String &in_uri) {
	// Open URI in a new tab, browser will deal with it by protocol.
	orblit_js_os_shell_open(in_uri.utf8().get_data());
	return OK;
}

String OS_Web::get_name() const {
	return "Web";
}

void OS_Web::add_frame_delay(bool in_can_draw, bool in_wake_for_events) {
#ifndef PROXY_TO_PTHREAD_ENABLED
	OS::add_frame_delay(in_can_draw, in_wake_for_events);
#endif
}

void OS_Web::vibrate_handheld(int in_duration_ms, float in_amplitude) {
	orblit_js_input_vibrate_handheld(in_duration_ms);
}

String OS_Web::get_user_data_dir(const String &in_user_dir) const {
	String userfs = "/userfs";
	return userfs.path_join(in_user_dir).replace_char('\\', '/');
}

String OS_Web::get_cache_path() const {
	return "/home/web_user/.cache";
}

String OS_Web::get_config_path() const {
	return "/home/web_user/.config";
}

String OS_Web::get_data_path() const {
	return "/home/web_user/.local/share";
}

void OS_Web::file_access_close_callback(const String &in_file, int in_flags_arg) {
	OS_Web *os = OS_Web::get_singleton();
	if (!(os->is_userfs_persistent() && (in_flags_arg & FileAccess::WRITE))) {
		return; // FS persistence is not working or we are not writing.
	}
	bool is_file_persistent = in_file.begins_with("/userfs");
#ifdef TOOLS_ENABLED
	// Hack for editor persistence (can we track).
	is_file_persistent = is_file_persistent || in_file.begins_with("/home/web_user/");
#endif
	if (is_file_persistent) {
		os->idb_needs_sync = true;
	}
}

void OS_Web::dir_access_remove_callback(const String &in_file) {
	OS_Web *os = OS_Web::get_singleton();
	bool is_file_persistent = in_file.begins_with("/userfs");
#ifdef TOOLS_ENABLED
	// Hack for editor persistence (can we track).
	is_file_persistent = is_file_persistent || in_file.begins_with("/home/web_user/");
#endif
	if (is_file_persistent) {
		os->idb_needs_sync = true;
	}
}

void OS_Web::update_pwa_state_callback() {
	if (OS_Web::get_singleton()) {
		OS_Web::get_singleton()->pwa_is_waiting = true;
	}
	if (JavaScriptBridge::get_singleton()) {
		JavaScriptBridge::get_singleton()->emit_signal("pwa_update_available");
	}
}

void OS_Web::force_fs_sync() {
	if (is_userfs_persistent()) {
		idb_needs_sync = true;
	}
}

Error OS_Web::pwa_update() {
	return orblit_js_pwa_update() ? FAILED : OK;
}

Error OS_Web::move_to_trash(const String &in_path) {
	if (DirAccess::dir_exists_absolute(in_path)) {
		Ref<DirAccess> da = DirAccess::open(in_path);
		RETURN_VALUE_IF(da.is_null(), ERR_BUG);
		Error err = da->erase_contents_recursive();
		if (err) {
			return err;
		}
	}
	return DirAccess::remove_absolute(in_path);
}

bool OS_Web::is_userfs_persistent() const {
	return idb_available;
}

Error OS_Web::get_entropy(uint8_t *out_buffer_arg, int in_bytes_arg) {
	int left = in_bytes_arg;
	int ofs = 0;
	do {
		int chunk = MIN(left, 256);
		RETURN_VALUE_IF(getentropy(out_buffer_arg + ofs, chunk), FAILED);
		left -= chunk;
		ofs += chunk;
	} while (left > 0);
	return OK;
}

Error OS_Web::open_dynamic_library(const String &in_path, void *&in_library_handle, NativeExtensionData *in_data_arg) {
	String path = in_path.get_file();
	in_library_handle = dlopen(path.utf8().get_data(), RTLD_NOW);
	RETURN_VALUE_IF_NULL_MSG(in_library_handle, ERR_CANT_OPEN, vformat("Can't open dynamic library: %s. Error: %s.", in_path, dlerror()));

	if (in_data_arg != nullptr && in_data_arg->out_resolved_path != nullptr) {
		*in_data_arg->out_resolved_path = path;
	}

	return OK;
}

OS_Web *OS_Web::get_singleton() {
	return static_cast<OS_Web *>(OS::get_singleton());
}

void OS_Web::initialize_joypads() {
}

OS_Web::OS_Web() {
	web_pid = orblit_js_config_pid_get();

	char locale_ptr[16];
	orblit_js_config_locale_get(locale_ptr, 16);
	setenv("LANG", locale_ptr, true);

	orblit_js_pwa_cb(&OS_Web::update_pwa_state_callback);

	if (AudioDriverWeb::is_available()) {
		audio_drivers.push_back(heap_new(AudioDriverWorklet));
		audio_drivers.push_back(heap_new(AudioDriverScriptProcessor));
	}
	for (AudioDriverWeb *audio_driver : audio_drivers) {
		AudioDriverManager::add_driver(audio_driver);
	}

	idb_available = orblit_js_os_fs_is_persistent();

	Vector<Logger *> loggers;
	loggers.push_back(heap_new(StdLogger));
	_set_logger(heap_new(CompositeLogger(loggers)));

	FileAccessUnix::close_notification_func = file_access_close_callback;
	DirAccessUnix::remove_notification_func = dir_access_remove_callback;
}
