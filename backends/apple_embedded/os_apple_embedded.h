/**************************************************************************/
/*  os_apple_embedded.h                                                   */

#pragma once

#ifdef APPLE_EMBEDDED_ENABLED

#import "backends/apple_embedded/apple_embedded.h"
#import "backends/coreaudio/audio_driver_coreaudio.h"
#include "backends/unix/os_unix.h"
#include "systems/audio/audio_system.h"
#include "systems/rendering/renderer_compositor.h"

#if defined(RD_ENABLED)
#include "systems/rendering/rendering_device.h"

#if defined(VULKAN_ENABLED)
#import "backends/apple_embedded/rendering_context_driver_vulkan_apple_embedded.h"
#endif
#endif

class JoypadSDL;

class OS_AppleEmbedded : public OS_Unix {
private:
	static HashMap<String, void *> dynamic_symbol_lookup_table;
	friend void register_dynamic_symbol(char *name, void *address);

	AudioDriverCoreAudio audio_driver;

	AppleEmbedded *apple_embedded = nullptr;

#ifdef SDL_ENABLED
	JoypadSDL *joypad_sdl = nullptr;
#endif

	MainLoop *main_loop = nullptr;

	virtual void initialize_core() override;
	virtual void initialize() override;

	virtual void initialize_joypads() override;

	virtual void set_main_loop(MainLoop *in_main_loop) override;
	virtual MainLoop *get_main_loop() const override;

	virtual void delete_main_loop() override;

	virtual void finalize() override;

	bool is_focused = false;

	CGFloat _weight_to_ct(int in_weight) const;
	CGFloat _stretch_to_ct(int in_stretch) const;
	String _get_default_fontname(const String &in_font_name) const;

	static _FORCE_INLINE_ String get_framework_executable(const String &in_path);

	void deinitialize_modules();

	mutable String remote_fs_dir;

public:
	static OS_AppleEmbedded *get_singleton();

	OS_AppleEmbedded();
	~OS_AppleEmbedded();

	void initialize_modules();

	bool iterate();

	void start();

	virtual Error get_entropy(uint8_t *out_buffer_arg, int in_bytes_arg) override;
	virtual void alert(const String &in_alert, const String &in_title = "ALERT!") override;

	virtual Vector<String> get_system_fonts() const override;
	virtual Vector<String> get_system_font_path_for_text(const String &in_font_name, const String &in_text, const String &in_locale = String(), const String &in_script = String(), int in_weight = 400, int in_stretch = 100, bool in_italic = false) const override;
	virtual String get_system_font_path(const String &in_font_name, int in_weight = 400, int in_stretch = 100, bool in_italic = false) const override;

	virtual Error open_dynamic_library(const String &in_path, void *&in_library_handle, NativeExtensionData *in_data_arg = nullptr) override;
	virtual Error close_dynamic_library(void *in_library_handle) override;
	virtual Error get_dynamic_library_symbol_handle(void *in_library_handle, const String &in_name_arg, void *&in_symbol_handle, bool in_optional = false) override;

	virtual String get_distribution_name() const override;
	virtual String get_version() const override;
	virtual String get_model_name() const override;

	virtual Error shell_open(const String &in_uri) override;

	virtual String get_user_data_dir(const String &in_user_dir) const override;

	virtual String get_cache_path() const override;
	virtual String get_temp_path() const override;
	virtual String get_resource_dir() const override;
	virtual String get_bundle_resource_dir() const override;

	virtual String get_locale() const override;
	virtual Vector<String> get_preferred_locales() const override;

	virtual String get_unique_id() const override;
	virtual String get_processor_name() const override;

	virtual void vibrate_handheld(int in_duration_ms = 500, float in_amplitude = -1.0) override;

	virtual bool _check_internal_feature_support(const String &in_feature) override;

	virtual Error setup_remote_filesystem(const String &in_server_host, int in_port_arg, const String &in_password, String &out_project_path) override;

	void audio_driver_start();
	void audio_driver_stop();

	void on_focus_out();
	void on_focus_in();

	void on_enter_background();
	void on_exit_background();

	virtual Rect2 calculate_boot_screen_rect(const Size2 &in_window_size, const Size2 &in_imgrect_size) const override;

	virtual bool request_permission(const String &in_name_arg) override;
	virtual Vector<String> get_granted_permissions() const override;

	virtual String get_platform_string(PlatformString in_platform_string) const override {
		switch (in_platform_string) {
			case OS::PlatformString::PLATFORM_STRING_FILE_MANAGER_OPEN:
				return ETR("Open in Files");
			case OS::PlatformString::PLATFORM_STRING_FILE_MANAGER_SHOW:
				return ETR("Show in Files");
			default:
				return OS::get_platform_string(in_platform_string);
		}
	}
};

#endif // APPLE_EMBEDDED_ENABLED
