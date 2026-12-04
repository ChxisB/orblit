/**************************************************************************/
/*  os_android.h                                                          */

#pragma once

#include "audio_driver_opensl.h"

#include "backends/unix/os_unix.h"
#include "core/os/main_loop.h"

class OrblitJavaWrapper;
class OrblitIOJavaWrapper;

struct ANativeWindow;

class OS_Android : public OS_Unix {
private:
	Size2i display_size;

	bool use_apk_expansion;

#if defined(GLES3_ENABLED)
	const char *gl_extensions;
#endif

#if defined(VULKAN_ENABLED)
	ANativeWindow *native_window = nullptr;
#endif

	mutable String data_dir_cache;
	mutable String cache_dir_cache;
	mutable String temp_dir_cache;
	mutable String remote_fs_dir;

	AudioDriverOpenSL audio_driver_android;

	MainLoop *main_loop = nullptr;

	struct FontInfo {
		String font_name;
		HashSet<String> lang;
		HashSet<String> script;
		int weight = 400;
		int stretch = 100;
		bool italic = false;
		int priority = 0;
		String filename;
	};

	mutable HashMap<String, String> font_aliases;
	mutable List<FontInfo> fonts;
	mutable HashSet<String> font_names;
	mutable bool font_config_loaded = false;

	OrblitJavaWrapper *orblit_java = nullptr;
	OrblitIOJavaWrapper *orblit_io_java = nullptr;

	void _load_system_font_config() const;
	String get_system_property(const char *key) const;

public:
	static const char *ANDROID_EXEC_PATH;
	static const int DEFAULT_WINDOW_WIDTH = 760;
	static const int DEFAULT_WINDOW_HEIGHT = 570;

#ifdef TOOLS_ENABLED
	Error sign_apk(const String &in_input_path, const String &in_output_path, const String &in_keystore_path, const String &in_keystore_user, const String &in_keystore_password);
	Error verify_apk(const String &in_apk_path);
#endif

	virtual void initialize_core() override;
	virtual void initialize() override;

	virtual void initialize_joypads() override;

	virtual void set_main_loop(MainLoop *in_main_loop) override;
	virtual void delete_main_loop() override;

	virtual void finalize() override;

	static OS_Android *get_singleton();
	OrblitJavaWrapper *get_orblit_java();
	OrblitIOJavaWrapper *get_orblit_io_java();

	virtual bool request_permission(const String &in_name_arg) override;
	virtual bool request_permissions() override;
	virtual Vector<String> get_granted_permissions() const override;

	virtual void alert(const String &in_alert, const String &in_title) override;

	virtual Error open_dynamic_library(const String &in_path, void *&in_library_handle, NativeExtensionData *in_data_arg = nullptr) override;

	virtual String get_name() const override;
	virtual String get_distribution_name() const override;
	virtual String get_version() const override;
	virtual String get_version_alias() const override;

	virtual MainLoop *get_main_loop() const override;

	void main_loop_begin();
	bool main_loop_iterate(bool *out_should_swap_buffers = nullptr);
	void main_loop_end();
	void main_loop_focusout();
	void main_loop_focusin();

	void set_display_size(const Size2i &in_size_arg);
	Size2i get_display_size() const;

	void set_opengl_extensions(const char *in_gl_extensions);

	void set_native_window(ANativeWindow *in_native_window);
	ANativeWindow *get_native_window() const;

	virtual Error shell_open(const String &in_uri) override;

	virtual Vector<String> get_system_fonts() const override;
	virtual String get_system_font_path(const String &in_font_name, int in_weight = 400, int in_stretch = 100, bool in_italic = false) const override;
	virtual Vector<String> get_system_font_path_for_text(const String &in_font_name, const String &in_text, const String &in_locale = String(), const String &in_script = String(), int in_weight = 400, int in_stretch = 100, bool in_italic = false) const override;
	virtual String get_executable_path() const override;
	virtual String get_user_data_dir(const String &in_user_dir) const override;
	virtual String get_data_path() const override;
	virtual String get_cache_path() const override;
	virtual String get_temp_path() const override;
	virtual String get_resource_dir() const override;
	virtual String get_locale() const override;
	virtual String get_model_name() const override;
	virtual String get_processor_name() const override;

	virtual String get_unique_id() const override;

	virtual String get_system_dir(SystemDir in_dir_arg, bool in_shared_storage = true) const override;

	virtual Error move_to_trash(const String &in_path) override;

	void vibrate_handheld(int in_duration_ms, float in_amplitude = -1.0) override;

	virtual String get_config_path() const override;

	virtual Error execute(const String &in_path, const List<String> &in_arguments, String *out_pipe_arg = nullptr, int *out_exitcode = nullptr, bool read_stderr = false, Mutex *in_pipe_mutex = nullptr, bool in_open_console = false) override;
	virtual Error create_process(const String &in_path, const List<String> &in_arguments, ProcessID *out_child_id = nullptr, bool in_open_console = false) override;
	virtual Error create_instance(const List<String> &in_arguments, ProcessID *out_child_id = nullptr) override;
	virtual Error kill(const ProcessID &in_pid) override;
	virtual String get_system_ca_certificates() override;
	virtual Error get_entropy(uint8_t *out_buffer_arg, int in_bytes_arg) override;

	virtual Error setup_remote_filesystem(const String &in_server_host, int in_port_arg, const String &in_password, String &out_project_path) override;

	virtual void benchmark_begin_measure(const String &in_context_arg, const String &in_what) override;
	virtual void benchmark_end_measure(const String &in_context_arg, const String &in_what) override;
	virtual void benchmark_dump() override;

	virtual void load_platform_native_extensions() const override;

	virtual bool _check_internal_feature_support(const String &in_feature) override;
	OS_Android(OrblitJavaWrapper *in_orblit_java, OrblitIOJavaWrapper *in_orblit_io_java, bool in_use_apk_expansion);
	~OS_Android();

private:
	// Location where we relocate external dynamic libraries to make them accessible.
	String get_dynamic_libraries_path() const;
	// Copy a dynamic library to the given location to make it accessible for loading.
	bool copy_dynamic_library(const String &in_library_path, const String &in_target_dir, String *out_copy_path = nullptr);

#ifdef TOOLS_ENABLED
	static void _on_main_screen_changed(const String &in_screen_name);
	static void _on_distraction_free_mode_changed(bool in_enable);
	static void _show_editor_game_dock();
#endif
};
