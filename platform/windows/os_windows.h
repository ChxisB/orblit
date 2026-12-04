/**************************************************************************/
/*  os_windows.h                                                          */

#pragma once

#include "crash_handler_windows.h"

#include "backends/wasapi/audio_driver_wasapi.h"
#include "backends/winmidi/midi_driver_winmidi.h"
#include "core/input/input_event.h"
#include "core/os/os.h"

#ifdef XAUDIO2_ENABLED
#include "backends/xaudio2/audio_driver_xaudio2.h"
#endif

#include <windows.h>

#include <dwrite.h>
#include <dwrite_2.h>
#include <io.h>
#include <shellapi.h>
#include <windowsx.h>

#ifdef DEBUG_ENABLED
// forward error messages to OutputDebugString
#define WINDOWS_DEBUG_OUTPUT_ENABLED
#endif

#ifndef ENABLE_VIRTUAL_TERMINAL_PROCESSING
#define ENABLE_VIRTUAL_TERMINAL_PROCESSING 0x4
#endif

#ifndef SAFE_RELEASE // when Windows Media Device M? is not present
#define SAFE_RELEASE(x) \
	if (x != nullptr) { \
		x->Release(); \
		x = nullptr; \
	}
#endif

template <typename T>
class ComAutoreleaseRef {
public:
	T *reference = nullptr;

	_FORCE_INLINE_ T *operator->() { return reference; }
	_FORCE_INLINE_ const T *operator->() const { return reference; }
	_FORCE_INLINE_ T *operator*() { return reference; }
	_FORCE_INLINE_ const T *operator*() const { return reference; }
	_FORCE_INLINE_ bool is_valid() const { return reference != nullptr; }
	_FORCE_INLINE_ bool is_null() const { return reference == nullptr; }
	ComAutoreleaseRef() {}
	ComAutoreleaseRef(T *in_ref) {
		reference = in_ref;
	}
	~ComAutoreleaseRef() {
		if (reference != nullptr) {
			reference->Release();
			reference = nullptr;
		}
	}
};

class OS_Windows : public OS {
	uint64_t target_ticks = 0;
	uint64_t ticks_start = 0;
	uint64_t ticks_per_second = 0;
	uint64_t delay_resolution = 1000;

	HINSTANCE hInstance;
	MainLoop *main_loop = nullptr;

#ifdef WASAPI_ENABLED
	AudioDriverWASAPI driver_wasapi;
#endif
#ifdef XAUDIO2_ENABLED
	AudioDriverXAudio2 driver_xaudio2;
#endif
#ifdef WINMIDI_ENABLED
	MIDIDriverWinMidi driver_midi;
#endif

	CrashHandler crash_handler;

#ifdef WINDOWS_DEBUG_OUTPUT_ENABLED
	ErrorHandlerList error_handlers;
#endif

	HWND main_window;

	IDWriteFactory *dwrite_factory = nullptr;
	IDWriteFactory2 *dwrite_factory2 = nullptr;
	IDWriteFontCollection *font_collection = nullptr;
	IDWriteFontFallback *system_font_fallback = nullptr;

	bool dwrite_init = false;
	bool dwrite2_init = false;

	HashMap<void *, String> temp_libraries;

	void _remove_temp_library(void *in_library_handle);
	String _get_default_fontname(const String &in_font_name) const;
	DWRITE_FONT_WEIGHT _weight_to_dw(int in_weight) const;
	DWRITE_FONT_STRETCH _stretch_to_dw(int in_stretch) const;

	bool is_using_con_wrapper() const;

	HashMap<String, int> encodings;
	void _init_encodings();

	Vector<String> _get_video_adapter_driver_info_reg(const String &in_name_arg) const;
	Vector<String> _get_video_adapter_driver_info_wmi(const String &in_name_arg) const;

	// functions used by main to initialize/deinitialize the OS
protected:
	virtual void initialize() override;

	virtual void set_main_loop(MainLoop *in_main_loop) override;
	virtual void delete_main_loop() override;

	virtual void finalize() override;
	virtual void finalize_core() override;

	virtual String get_stdin_string(int64_t in_buffer_size = 1024) override;
	virtual PackedByteArray get_stdin_buffer(int64_t in_buffer_size = 1024) override;
	virtual StdHandleType get_stdin_type() const override;
	virtual StdHandleType get_stdout_type() const override;
	virtual StdHandleType get_stderr_type() const override;

	String _quote_command_line_argument(const String &in_text) const;

	struct ProcessInfo {
		STARTUPINFOEX si;
		PROCESS_INFORMATION pi;
		mutable bool is_running = true;
		mutable int exit_code = -1;
	};
	HashMap<ProcessID, ProcessInfo> *process_map = nullptr;
	Mutex process_map_mutex;

public:
	virtual void alert(const String &in_alert, const String &in_title = "ALERT!") override;

	virtual Error get_entropy(uint8_t *out_buffer_arg, int in_bytes_arg) override;

	virtual Error open_dynamic_library(const String &in_path, void *&in_library_handle, NativeExtensionData *in_data_arg = nullptr) override;
	virtual Error close_dynamic_library(void *in_library_handle) override;
	virtual Error get_dynamic_library_symbol_handle(void *in_library_handle, const String &in_name_arg, void *&in_symbol_handle, bool in_optional = false) override;

	virtual MainLoop *get_main_loop() const override;

	virtual String get_name() const override;
	virtual String get_distribution_name() const override;
	virtual String get_version() const override;
	virtual String get_version_alias() const override;

	virtual Vector<String> get_video_adapter_driver_info() const override;
	virtual bool get_user_prefers_integrated_gpu() const override;

	virtual void initialize_joypads() override {}

	virtual DateTime get_datetime(bool in_utc) const override;
	virtual TimeZoneInfo get_time_zone_info() const override;
	virtual double get_unix_time() const override;

	virtual Error set_cwd(const String &in_cwd) override;
	virtual String get_cwd() const override;

	virtual void add_frame_delay(bool in_can_draw, bool in_wake_for_events) override;
	virtual void delay_usec(uint32_t in_usec) const override;
	virtual uint64_t get_ticks_usec() const override;

	virtual Dictionary get_memory_info() const override;

	virtual Error execute(const String &in_path, const List<String> &in_arguments, String *out_pipe_arg = nullptr, int *out_exitcode = nullptr, bool read_stderr = false, Mutex *in_pipe_mutex = nullptr, bool in_open_console = false) override;
	virtual Dictionary execute_with_pipe(const String &in_path, const List<String> &in_arguments, bool in_blocking = true) override;
	virtual Error create_process(const String &in_path, const List<String> &in_arguments, ProcessID *out_child_id = nullptr, bool in_open_console = false) override;
	virtual Error kill(const ProcessID &in_pid) override;
	virtual int get_process_id() const override;
	virtual bool is_process_running(const ProcessID &in_pid) const override;
	virtual int get_process_exit_code(const ProcessID &in_pid) const override;

	virtual bool has_environment(const String &in_var_arg) const override;
	virtual String get_environment(const String &in_var_arg) const override;
	virtual void set_environment(const String &in_var_arg, const String &in_value) const override;
	virtual void unset_environment(const String &in_var_arg) const override;

	virtual Vector<String> get_system_fonts() const override;
	virtual String get_system_font_path(const String &in_font_name, int in_weight = 400, int in_stretch = 100, bool in_italic = false) const override;
	virtual Vector<String> get_system_font_path_for_text(const String &in_font_name, const String &in_text, const String &in_locale = String(), const String &in_script = String(), int in_weight = 400, int in_stretch = 100, bool in_italic = false) const override;

	virtual String get_executable_path() const override;

	virtual String get_locale() const override;
	virtual Vector<String> get_preferred_locales() const override;

	virtual String get_processor_name() const override;

	virtual String get_model_name() const override;

	virtual uint64_t get_embedded_pck_offset() const override;

	virtual String get_config_path() const override;
	virtual String get_data_path() const override;
	virtual String get_cache_path() const override;
	virtual String get_temp_path() const override;
	virtual String get_orblit_dir_name() const override;

	virtual String get_system_dir(SystemDir in_dir_arg, bool in_shared_storage = true) const override;
	virtual String get_user_data_dir(const String &in_user_dir) const override;

	virtual String expand_path(const String &in_path) const override;

	virtual String get_unique_id() const override;

	virtual Error shell_open(const String &in_uri) override;
	virtual Error shell_show_in_file_manager(String in_path, bool in_open_folder) override;

	void run();

	virtual bool _check_internal_feature_support(const String &in_feature) override;

	virtual String multibyte_to_string(const String &in_encoding, const PackedByteArray &in_array) const override;
	virtual PackedByteArray string_to_multibyte(const String &in_encoding, const String &in_string_arg) const override;

	virtual void disable_crash_handler() override;
	virtual bool is_disable_crash_handler() const override;
	virtual void initialize_debugging() override;

	virtual Error move_to_trash(const String &in_path) override;

	virtual String get_system_ca_certificates() override;

	void set_main_window(HWND in_main_window) { main_window = in_main_window; }

	virtual String get_platform_string(PlatformString in_platform_string) const override {
		switch (in_platform_string) {
			case OS::PlatformString::PLATFORM_STRING_FILE_MANAGER_OPEN:
				return ETR("Open in File Explorer");
			case OS::PlatformString::PLATFORM_STRING_FILE_MANAGER_SHOW:
				return ETR("Show in File Explorer");
			default:
				return OS::get_platform_string(in_platform_string);
		}
	}

#ifdef TOOLS_ENABLED
	virtual bool _test_create_rendering_device_and_gl(const String &in_display_driver) const override;
	virtual bool _test_create_rendering_device(const String &in_display_driver) const override;
#endif

	HINSTANCE get_hinstance() { return hInstance; }
	OS_Windows(HINSTANCE _hInstance);
	~OS_Windows();
};
