/**************************************************************************/
/*  os.h                                                                  */

#pragma once

#include "core/config/engine.h"
#include "core/containers/list.h"
#include "core/containers/vector.h"
#include "core/io/logger.h"
#include "core/io/remote_filesystem_client.h"
#include "core/os/process_id.h"
#include "core/os/time_enums.h"
#include "core/string/ustring.h"

#include <cstdlib>

class MainLoop;

class OS {
public:
	typedef void (*ImeCallback)(void *in_inp, const String &in_text, Point2 in_selection);
	typedef bool (*HasServerFeatureCallback)(const String &in_feature);

	enum RenderThreadMode {
		RENDER_THREAD_UNSAFE,
		RENDER_THREAD_SAFE,
		RENDER_SEPARATE_THREAD,
	};

	enum StdHandleType {
		STD_HANDLE_INVALID,
		STD_HANDLE_CONSOLE,
		STD_HANDLE_FILE,
		STD_HANDLE_PIPE,
		STD_HANDLE_UNKNOWN,
	};

	enum RenderingSource {
		RENDERING_SOURCE_DEFAULT,
		RENDERING_SOURCE_PROJECT_SETTING,
		RENDERING_SOURCE_COMMANDLINE,
		RENDERING_SOURCE_FALLBACK
	};

	enum PlatformString {
		PLATFORM_STRING_FILE_MANAGER_OPEN,
		PLATFORM_STRING_FILE_MANAGER_SHOW,
	};

private:
	static OS *singleton;
	static uint64_t target_ticks;
	String _execpath;
	List<String> _cmdline;
	List<String> _user_args;
	bool _keep_screen_on = true; // set default value to true, because this had been true before orblit 2.0.
	bool low_processor_usage_mode = false;
	int low_processor_usage_mode_sleep_usec = 10000;
	bool _delta_smoothing_enabled = false;
	bool _verbose_stdout = false;
	bool _debug_stdout = false;
	String _local_clipboard;
	// Assume success by default, all failure cases need to set EXIT_FAILURE explicitly.
	int _exit_code = EXIT_SUCCESS;
	bool _allow_hidpi = false;
	bool _allow_layered = false;
	bool _stdout_enabled = true;
	bool _stderr_enabled = true;
	bool _writing_movie = false;
	bool _in_editor = false;
	bool _embedded_in_editor = false;

	CompositeLogger *_logger = nullptr;

	bool restart_on_exit = false;
	List<String> restart_commandline;

	String _current_rendering_driver_name;
	RenderingSource _current_rendering_driver_name_source = RENDERING_SOURCE_DEFAULT;
	String _current_rendering_method;
	RenderingSource _current_rendering_method_source = RENDERING_SOURCE_DEFAULT;
	bool _is_gles_over_gl = false;

	RemoteFilesystemClient default_rfs;

	// For tracking benchmark data
	bool use_benchmark = false;
	String benchmark_file;
	HashMap<Pair<String, String>, uint64_t> benchmark_marks_from;
	HashMap<Pair<String, String>, double> benchmark_marks_final;

protected:
	void _set_logger(CompositeLogger *in_logger);

	friend class Main;
	// Needed by tests to setup command-line args.
	friend int test_main(int in_argc, char *in_argv[]);

	HasServerFeatureCallback has_server_feature_callback = nullptr;
	bool _separate_thread_render = false;
	bool _silent_crash_handler = false;

	// Functions used by Main to initialize/deinitialize the OS.

	virtual void initialize() = 0;
	virtual void initialize_joypads() = 0;

	virtual void set_main_loop(MainLoop *in_main_loop) = 0;
	virtual void delete_main_loop() = 0;

	virtual void finalize() = 0;
	virtual void finalize_core() = 0;

	virtual void set_cmdline(const char *in_execpath, const List<String> &in_args, const List<String> &in_user_args);

	virtual bool _check_internal_feature_support(const String &in_feature) = 0;

public:
	static OS *get_singleton();

	static bool prefer_meta_over_ctrl();

	void set_current_rendering_driver_name(const String &in_driver_name, RenderingSource in_source) {
		_current_rendering_driver_name = in_driver_name;
		_current_rendering_driver_name_source = in_source;
	}
	void set_current_rendering_method(const String &in_name_arg, RenderingSource in_source) {
		_current_rendering_method = in_name_arg;
		_current_rendering_method_source = in_source;
	}
	void set_gles_over_gl(bool in_enabled) { _is_gles_over_gl = in_enabled; }

	String get_current_rendering_driver_name() const { return _current_rendering_driver_name; }
	String get_current_rendering_method() const { return _current_rendering_method; }
	RenderingSource get_current_rendering_driver_name_source() const { return _current_rendering_driver_name_source; }
	RenderingSource get_current_rendering_method_source() const { return _current_rendering_method_source; }
	bool get_gles_over_gl() const { return _is_gles_over_gl; }

	virtual Vector<String> get_video_adapter_driver_info() const = 0;
	virtual bool get_user_prefers_integrated_gpu() const { return false; }

	void print_error(const char *in_function, const char *in_file, int in_line, const char *in_code_arg, const char *in_rationale, bool in_editor_notify = false, Logger::ErrorType in_type_arg = Logger::ERR_ERROR, const Vector<Ref<ScriptBacktrace>> &in_script_backtraces = {});
	void print(const char *in_format_arg, ...) _PRINTF_FORMAT_ATTRIBUTE_2_3;
	void print_rich(const char *in_format_arg, ...) _PRINTF_FORMAT_ATTRIBUTE_2_3;
	void printerr(const char *in_format_arg, ...) _PRINTF_FORMAT_ATTRIBUTE_2_3;

	virtual String get_stdin_string(int64_t in_buffer_size = 1024) = 0;
	virtual PackedByteArray get_stdin_buffer(int64_t in_buffer_size = 1024) = 0;

	virtual StdHandleType get_stdin_type() const { return STD_HANDLE_UNKNOWN; }
	virtual StdHandleType get_stdout_type() const { return STD_HANDLE_UNKNOWN; }
	virtual StdHandleType get_stderr_type() const { return STD_HANDLE_UNKNOWN; }

	virtual Error get_entropy(uint8_t *out_buffer_arg, int in_bytes_arg) = 0; // Should return cryptographically-safe random bytes.
	virtual String get_system_ca_certificates() { return ""; } // Concatenated certificates in PEM format.

	virtual PackedStringArray get_connected_midi_inputs();
	virtual void open_midi_inputs();
	virtual void close_midi_inputs();

	virtual Rect2 calculate_boot_screen_rect(const Size2 &in_window_size, const Size2 &in_imgrect_size) const;

	virtual void alert(const String &in_alert, const String &in_title = "ALERT!");

	struct NativeExtensionData {
		bool also_set_library_path = false;
		String *out_resolved_path = nullptr;
		bool generate_temp_files = false;
		PackedStringArray *library_dependencies = nullptr;
	};

	virtual Error open_dynamic_library(const String &in_path, void *&in_library_handle, NativeExtensionData *in_data_arg = nullptr) { return ERR_UNAVAILABLE; }
	virtual Error close_dynamic_library(void *in_library_handle) { return ERR_UNAVAILABLE; }
	virtual Error get_dynamic_library_symbol_handle(void *in_library_handle, const String &in_name_arg, void *&in_symbol_handle, bool in_optional = false) { return ERR_UNAVAILABLE; }

	virtual void set_low_processor_usage_mode(bool in_enabled);
	virtual bool is_in_low_processor_usage_mode() const;
	virtual void set_low_processor_usage_mode_sleep_usec(int in_usec);
	virtual int get_low_processor_usage_mode_sleep_usec() const;

	void set_delta_smoothing(bool in_enabled);
	bool is_delta_smoothing_enabled() const;

	virtual Vector<String> get_system_fonts() const { return Vector<String>(); }
	virtual String get_system_font_path(const String &in_font_name, int in_weight = 400, int in_stretch = 100, bool in_italic = false) const { return String(); }
	virtual Vector<String> get_system_font_path_for_text(const String &in_font_name, const String &in_text, const String &in_locale = String(), const String &in_script = String(), int in_weight = 400, int in_stretch = 100, bool in_italic = false) const { return Vector<String>(); }
	virtual String get_executable_path() const;
	virtual Error execute(const String &in_path, const List<String> &in_arguments, String *out_pipe_arg = nullptr, int *out_exitcode = nullptr, bool in_read_stderr = false, Mutex *in_pipe_mutex = nullptr, bool in_open_console = false) = 0;
	virtual Dictionary execute_with_pipe(const String &in_path, const List<String> &in_arguments, bool in_blocking = true) { return Dictionary(); }
	virtual Error create_process(const String &in_path, const List<String> &in_arguments, ProcessID *out_child_id = nullptr, bool in_open_console = false) = 0;
	virtual Error create_instance(const List<String> &in_arguments, ProcessID *out_child_id = nullptr) { return create_process(get_executable_path(), in_arguments, out_child_id); }
	virtual Error open_with_program(const String &in_program_path, const List<String> &in_paths) { return create_process(in_program_path, in_paths); }
	virtual Error kill(const ProcessID &in_pid) = 0;
	virtual int get_process_id() const;
	virtual bool is_process_running(const ProcessID &in_pid) const = 0;
	virtual int get_process_exit_code(const ProcessID &in_pid) const = 0;
	virtual void vibrate_handheld(int in_duration_ms = 500, float in_amplitude = -1.0) {}

	virtual Error shell_open(const String &in_uri);
	virtual Error shell_show_in_file_manager(String in_path, bool in_open_folder = true);
	virtual Error set_cwd(const String &in_cwd);
	virtual String get_cwd() const;

	virtual bool has_environment(const String &in_var_arg) const = 0;
	virtual String get_environment(const String &in_var_arg) const = 0;
	virtual void set_environment(const String &in_var_arg, const String &in_value) const = 0;
	virtual void unset_environment(const String &in_var_arg) const = 0;
	// The load runs in a child process, so the start returns at once. The finish waits for it and
	// sets the variables. Call the finish before anything that reads the environment.
	virtual void start_shell_environment_load() const {}
	virtual void finish_shell_environment_load() const {}

	virtual String get_name() const = 0;
	virtual String get_identifier() const;
	virtual String get_distribution_name() const = 0;
	virtual String get_version() const = 0;
	virtual String get_version_alias() const { return get_version(); }
	virtual List<String> get_cmdline_args() const { return List<String>(_cmdline); }
	virtual List<String> get_cmdline_user_args() const { return List<String>(_user_args); }
	virtual List<String> get_cmdline_platform_args() const { return List<String>(); }
	virtual String get_model_name() const;

	bool is_layered_allowed() const { return _allow_layered; }
	bool is_hidpi_allowed() const { return _allow_hidpi; }

	void ensure_user_data_dir();

	// NOTE: MainLoop is forward-declared in OS and should be included to use this.
	virtual MainLoop *get_main_loop() const = 0;

	virtual void yield();

	struct DateTime {
		int64_t year;
		Month month;
		uint8_t day;
		Weekday weekday;
		uint8_t hour;
		uint8_t minute;
		uint8_t second;
		bool dst;
	};

	struct TimeZoneInfo {
		int bias;
		String name;
	};

	virtual DateTime get_datetime(bool in_utc = false) const = 0;
	virtual TimeZoneInfo get_time_zone_info() const = 0;
	virtual double get_unix_time() const;

	virtual void delay_usec(uint32_t in_usec) const = 0;
	virtual void add_frame_delay(bool in_can_draw, bool in_wake_for_events);
	virtual uint64_t get_frame_delay(bool in_can_draw) const;

	virtual uint64_t get_ticks_usec() const = 0;
	uint64_t get_ticks_msec() const;

	virtual bool is_userfs_persistent() const { return true; }

	bool is_stdout_verbose() const;
	bool is_stdout_debug_enabled() const;

	bool is_stdout_enabled() const;
	bool is_stderr_enabled() const;
	void set_stdout_enabled(bool in_enabled);
	void set_stderr_enabled(bool in_enabled);

	virtual void set_crash_handler_silent() { _silent_crash_handler = true; }
	virtual bool is_crash_handler_silent() { return _silent_crash_handler; }

	virtual String multibyte_to_string(const String &in_encoding, const PackedByteArray &in_array) const;
	virtual PackedByteArray string_to_multibyte(const String &in_encoding, const String &in_string_arg) const;

	virtual void disable_crash_handler() {}
	virtual bool is_disable_crash_handler() const { return false; }
	virtual void initialize_debugging() {}

	virtual uint64_t get_static_memory_usage() const;
	virtual uint64_t get_static_memory_peak_usage() const;
	virtual Dictionary get_memory_info() const;

	bool is_separate_thread_rendering_enabled() const { return _separate_thread_render; }

	virtual String get_locale() const;
	virtual Vector<String> get_preferred_locales() const { return Vector<String>{ get_locale() }; }
	String get_locale_language() const;

	virtual uint64_t get_embedded_pck_offset() const;

	String get_safe_dir_name(const String &in_dir_name, bool in_allow_paths = false) const;
	virtual String get_orblit_dir_name() const;

	virtual String get_data_path() const;
	virtual String get_config_path() const;
	virtual String get_cache_path() const;
	virtual String get_temp_path() const;
	virtual String get_bundle_resource_dir() const;
	virtual String get_bundle_icon_path() const;
	virtual String get_bundle_icon_name() const;

	virtual String get_user_data_dir(const String &in_user_dir) const;
	virtual String get_user_data_dir() const;
	virtual String get_resource_dir() const;

	enum SystemDir {
		SYSTEM_DIR_DESKTOP,
		SYSTEM_DIR_DCIM,
		SYSTEM_DIR_DOCUMENTS,
		SYSTEM_DIR_DOWNLOADS,
		SYSTEM_DIR_MOVIES,
		SYSTEM_DIR_MUSIC,
		SYSTEM_DIR_PICTURES,
		SYSTEM_DIR_RINGTONES,
	};

	virtual String get_system_dir(SystemDir in_dir_arg, bool in_shared_storage = true) const;

	virtual String expand_path(const String &in_path) const;

	virtual Error move_to_trash(const String &in_path) { return FAILED; }

	void create_lock_file();
	void remove_lock_file();

	virtual int get_exit_code() const;
	// `set_exit_code` should only be used from `Stage` (or from a similar
	// level, e.g. from the `Main::start` if leaving without creating a `Stage`).
	// For other components, `Stage.quit()` should be used instead.
	virtual void set_exit_code(int in_code_arg);

	virtual int get_processor_count() const;
	virtual String get_processor_name() const;
	virtual int get_default_thread_pool_size() const { return get_processor_count(); }

	virtual String get_unique_id() const;

	bool has_feature(const String &in_feature);

	virtual bool is_sandboxed() const;

	void set_has_server_feature_callback(HasServerFeatureCallback in_callback);

	void set_restart_on_exit(bool in_restart, const List<String> &in_restart_arguments);
	bool is_restart_on_exit_set() const;
	List<String> get_restart_on_exit_arguments() const;

	virtual bool request_permission(const String &in_name_arg) { return true; }
	virtual bool request_permissions() { return true; }
	virtual Vector<String> get_granted_permissions() const { return Vector<String>(); }
	virtual void revoke_granted_permissions() {}

	// For recording / measuring benchmark data. Only enabled with tools
	void set_use_benchmark(bool in_use_benchmark);
	bool is_use_benchmark_set();
	void set_benchmark_file(const String &in_benchmark_file);
	String get_benchmark_file();
	virtual void benchmark_begin_measure(const String &in_context_arg, const String &in_what);
	virtual void benchmark_end_measure(const String &in_context_arg, const String &in_what);
	virtual void benchmark_dump();

	virtual Error setup_remote_filesystem(const String &in_server_host, int in_port_arg, const String &in_password, String &out_project_path);

	void add_logger(Logger *in_logger);

	enum PreferredTextureFormat {
		PREFERRED_TEXTURE_FORMAT_S3TC_BPTC,
		PREFERRED_TEXTURE_FORMAT_ETC2_ASTC
	};

	virtual PreferredTextureFormat get_preferred_texture_format() const;

	// Load NativeExtensions specific to this platform.
	// This is invoked by the NativeExtensionManager after loading NativeExtensions specified by the project.
	virtual void load_platform_native_extensions() const {}

	virtual String get_platform_string(PlatformString in_platform_string) const {
		switch (in_platform_string) {
			case PlatformString::PLATFORM_STRING_FILE_MANAGER_OPEN:
				return ETR("Open in File Manager");
			case PlatformString::PLATFORM_STRING_FILE_MANAGER_SHOW:
				return ETR("Show in File Manager");
			default:
				RETURN_VALUE_AFTER_ERROR_MSG("", vformat("Couldn't find a string for platform string: %d.", in_platform_string));
		}
	}

#ifdef TOOLS_ENABLED
	// Tests OpenGL context and Rendering Device simultaneous creation. This function is expected to crash on some NVIDIA drivers.
	virtual bool _test_create_rendering_device_and_gl(const String &in_display_driver) const { return true; }
	virtual bool _test_create_rendering_device(const String &in_display_driver) const { return true; }
#endif

	OS();
	virtual ~OS();
};
