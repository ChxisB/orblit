/**************************************************************************/
/*  os_web.h                                                              */

#pragma once

#include "audio_driver_web.h"
#include "js.h"
#include "webmidi_driver.h"

#include "backends/unix/os_unix.h"
#include "core/input/input_event.h"

#include <emscripten/html5.h>

class OS_Web : public OS_Unix {
	MainLoop *main_loop = nullptr;
	List<AudioDriverWeb *> audio_drivers;

	MIDIDriverWebMidi midi_driver;

	ProcessID web_pid = 0;
	bool idb_is_syncing = false;
	bool idb_available = false;
	bool idb_needs_sync = false;
	bool pwa_is_waiting = false;

	WASM_EXPORT static void main_loop_callback();

	WASM_EXPORT static void file_access_close_callback(const String &in_file, int in_flags_arg);
	WASM_EXPORT static void dir_access_remove_callback(const String &in_file);
	WASM_EXPORT static void fs_sync_callback();
	WASM_EXPORT static void update_pwa_state_callback();

protected:
	void initialize() override;

	void set_main_loop(MainLoop *in_main_loop) override;
	void delete_main_loop() override;

	void finalize() override;

	bool _check_internal_feature_support(const String &in_feature) override;

public:
	// Override return type to make writing static callbacks less tedious.
	static OS_Web *get_singleton();

	bool pwa_needs_update() const { return pwa_is_waiting; }
	Error pwa_update();
	void force_fs_sync();

	void initialize_joypads() override;

	MainLoop *get_main_loop() const override;
	bool main_loop_iterate();

	Error execute(const String &in_path, const List<String> &in_arguments, String *out_pipe_arg = nullptr, int *out_exitcode = nullptr, bool read_stderr = false, Mutex *in_pipe_mutex = nullptr, bool in_open_console = false) override;
	Dictionary execute_with_pipe(const String &in_path, const List<String> &in_arguments, bool in_blocking = true) override;
	Error create_process(const String &in_path, const List<String> &in_arguments, ProcessID *out_child_id = nullptr, bool in_open_console = false) override;
	Error kill(const ProcessID &in_pid) override;
	int get_process_id() const override;
	bool is_process_running(const ProcessID &in_pid) const override;
	int get_process_exit_code(const ProcessID &in_pid) const override;
	int get_processor_count() const override;
	String get_unique_id() const override;
	int get_default_thread_pool_size() const override;

	String get_executable_path() const override;
	Error shell_open(const String &in_uri) override;
	String get_name() const override;

	// Override default OS implementation which would block the main thread with delay_usec.
	// Implemented in web_main.cpp loop callback instead.
	void add_frame_delay(bool in_can_draw, bool in_wake_for_events) override;

	void vibrate_handheld(int in_duration_ms, float in_amplitude) override;

	String get_cache_path() const override;
	String get_config_path() const override;
	String get_data_path() const override;
	String get_user_data_dir(const String &in_user_dir) const override;

	bool is_userfs_persistent() const override;

	Error get_entropy(uint8_t *out_buffer_arg, int in_bytes_arg) override;

	void alert(const String &in_alert, const String &in_title = "ALERT!") override;

	Error open_dynamic_library(const String &in_path, void *&in_library_handle, NativeExtensionData *in_data_arg = nullptr) override;

	Error move_to_trash(const String &in_path) override;

	void resume_audio();

	OS_Web();
};
