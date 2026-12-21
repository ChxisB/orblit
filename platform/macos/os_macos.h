/**************************************************************************/
/*  os_macos.h                                                            */

#pragma once

#include "crash_handler_macos.h"

#import "backends/coreaudio/audio_driver_coreaudio.h"
#import "backends/coremidi/midi_driver_coremidi.h"
#include "backends/unix/os_unix.h"
#include "core/containers/rb_map.h"
#include "core/input/input_event.h"
#include "systems/audio/audio_system.h"

class DisplaySystem;
class DisplaySystemMacOS;
class JoypadSDL;

class OS_MacOS : public OS_Unix {
#ifdef COREAUDIO_ENABLED
	AudioDriverCoreAudio audio_driver;
#endif
#ifdef COREMIDI_ENABLED
	MIDIDriverCoreMidi midi_driver;
#endif

	CrashHandler crash_handler;

	List<String> launch_service_args;

protected:
	const char *execpath = nullptr;
	int argc = 0;
	char **argv = nullptr;

#ifdef SDL_ENABLED
	JoypadSDL *joypad_sdl = nullptr;
#endif
	MainLoop *main_loop = nullptr;
	CFRunLoopTimerRef wait_timer = nil;

	void release_wait_timer();

	mutable FILE *shell_env_pipe = nullptr;

	virtual void initialize_core() override;
	virtual void initialize() override;
	virtual void finalize() override;

	virtual void initialize_joypads() override;
	void process_joypad_events();

	// Runs Main::setup. Returns false, with the exit code set, when it failed.
	bool setup_engine();
	// Initializes the main loop and calls the step until it returns true, then finalizes the loop.
	void run_engine_loop(bool (^in_step)());

	virtual void set_main_loop(MainLoop *in_main_loop) override;
	virtual void delete_main_loop() override;

public:
	static inline const char *headless_args[] = {
		"--headless",
		"-h",
		"--help",
		"/?",
		"--version",
		"--dump-native-extension-interface",
		"--dump-extension-api",
		"--dump-native-extension-interface-json",
		"--dump-extension-api-with-docs",
		"--validate-extension-api",
		"--doctool",
		"--test",
	};

	virtual void add_frame_delay(bool in_can_draw, bool in_wake_for_events) override;

	virtual void set_cmdline_platform_args(const List<String> &in_args);
	virtual List<String> get_cmdline_platform_args() const override;

	virtual void start_shell_environment_load() const override;
	virtual void finish_shell_environment_load() const override;

	virtual String get_name() const override;
	virtual String get_distribution_name() const override;
	virtual String get_version() const override;
	virtual String get_version_alias() const override;

	virtual void alert(const String &in_alert, const String &in_title = "ALERT!") override;

	virtual Error open_dynamic_library(const String &in_path, void *&in_library_handle, NativeExtensionData *in_data_arg = nullptr) override;

	virtual MainLoop *get_main_loop() const override;

	virtual String get_config_path() const override;
	virtual String get_data_path() const override;
	virtual String get_cache_path() const override;
	virtual String get_temp_path() const override;
	virtual String get_bundle_resource_dir() const override;
	virtual String get_bundle_icon_path() const override;
	virtual String get_bundle_icon_name() const override;
	virtual String get_orblit_dir_name() const override;
	String get_bundle_or_executable_path() const;

	virtual String get_system_dir(SystemDir in_dir_arg, bool in_shared_storage = true) const override;
	virtual Error get_entropy(uint8_t *out_buffer_arg, int in_bytes_arg) override;

	virtual Error shell_open(const String &in_uri) override;
	virtual Error shell_show_in_file_manager(String in_path, bool in_open_folder) override;

	virtual String get_locale() const override;
	virtual Vector<String> get_preferred_locales() const override;

	virtual Vector<String> get_system_fonts() const override;
	virtual String get_system_font_path(const String &in_font_name, int in_weight = 400, int in_stretch = 100, bool in_italic = false) const override;
	virtual Vector<String> get_system_font_path_for_text(const String &in_font_name, const String &in_text, const String &in_locale = String(), const String &in_script = String(), int in_weight = 400, int in_stretch = 100, bool in_italic = false) const override;
	virtual String get_executable_path() const override;
	virtual Error create_process(const String &in_path, const List<String> &in_arguments, ProcessID *out_child_id = nullptr, bool in_open_console = false) override;
	virtual Error create_instance(const List<String> &in_arguments, ProcessID *out_child_id = nullptr) override;
	virtual Error open_with_program(const String &in_program_path, const List<String> &in_paths) override;
	virtual bool is_process_running(const ProcessID &in_pid) const override;

	virtual String get_unique_id() const override;
	virtual String get_processor_name() const override;

	virtual String get_model_name() const override;

	virtual bool is_sandboxed() const override;
	virtual bool request_permission(const String &in_name_arg) override;
	virtual Vector<String> get_granted_permissions() const override;
	virtual void revoke_granted_permissions() override;

#ifdef TOOLS_ENABLED
	static bool is_debugger_attached();
	void wait_for_debugger(uint32_t in_msec);
#endif

	virtual bool _check_internal_feature_support(const String &in_feature) override;

	virtual void disable_crash_handler() override;
	virtual bool is_disable_crash_handler() const override;

	virtual Error move_to_trash(const String &in_path) override;

	virtual String get_system_ca_certificates() override;
	virtual OS::PreferredTextureFormat get_preferred_texture_format() const override;

	virtual void run() = 0;

	virtual String get_platform_string(PlatformString in_platform_string) const override {
		switch (in_platform_string) {
			case OS::PlatformString::PLATFORM_STRING_FILE_MANAGER_OPEN:
				return ETR("Open in Finder");
			case OS::PlatformString::PLATFORM_STRING_FILE_MANAGER_SHOW:
				return ETR("Show in Finder");
			default:
				return OS::get_platform_string(in_platform_string);
		}
	}

	OS_MacOS(const char *in_execpath, int in_argc, char **in_argv);
};

class OS_MacOS_NSApp : public OS_MacOS {
	id delegate = nullptr;
	bool should_terminate = false;
	bool main_started = false;
	bool runs_app = false;

	CFRunLoopObserverRef pre_wait_observer = nil;

	void terminate();
	void install_frame_observer();
	void process_frame(DisplaySystem *in_display, DisplaySystemMacOS *in_display_macos);

public:
	void start_main(); // Initializes and runs Orblit main loop.
	void cleanup();
	bool os_should_terminate() const { return should_terminate; }
	bool is_running_app() const { return runs_app; }
	int get_cmd_argc() const { return argc; }

	virtual void run() override;

	OS_MacOS_NSApp(const char *in_execpath, int in_argc, char **in_argv);
};

class OS_MacOS_Headless : public OS_MacOS {
public:
	virtual void alert(const String &in_alert, const String &in_title) override;

	virtual void run() override;

	OS_MacOS_Headless(const char *in_execpath, int in_argc, char **in_argv);
};

#ifdef TOOLS_ENABLED

class OS_MacOS_Embedded : public OS_MacOS {
public:
	virtual void alert(const String &in_alert, const String &in_title) override;

	virtual void run() override;

	OS_MacOS_Embedded(const char *in_execpath, int in_argc, char **in_argv);
};

#endif
