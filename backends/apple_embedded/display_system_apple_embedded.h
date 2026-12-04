/**************************************************************************/
/*  display_system_apple_embedded.h                                       */

#pragma once

#include "core/os/thread_safe.h"
#include "systems/display/display_system.h"

#if defined(RD_ENABLED)
#include "systems/rendering/renderer_rendering_device/renderer_compositor_rendering_device.h"
#include "systems/rendering/rendering_device.h"

#if defined(VULKAN_ENABLED)
#import "backends/apple_embedded/rendering_context_driver_vulkan_apple_embedded.h"

#include <backends/vulkan/vulkan.h>
#endif // VULKAN_ENABLED

#if defined(METAL_ENABLED)
#import "backends/metal/rendering_context_driver_metal.h"
#endif // METAL_ENABLED
#endif // RD_ENABLED

#if defined(GLES3_ENABLED)
#include "backends/opengl/rasterizer_opengl.h"
#endif // GLES3_ENABLED

#import <Foundation/Foundation.h>
#import <QuartzCore/CAMetalLayer.h>

class InputEvent;
class NativeMenu;

/// "Embedded" as in "Embedded Device".
class DisplaySystemAppleEmbedded : public DisplaySystem {
	ORBLIT_SOFTCLASS(DisplaySystemAppleEmbedded, DisplaySystem);

	_THREAD_SAFE_CLASS_

#if defined(RD_ENABLED)
	RenderingContextDriver *rendering_context = nullptr;
	RenderingDevice *rendering_device = nullptr;
#endif
	NativeMenu *native_menu = nullptr;

	id tts = nullptr;

	DisplaySystemEnums::ScreenOrientation screen_orientation;

	ObjectID window_attached_instance_id;

	Callable window_event_callback;
	Callable window_resize_callback;
	Callable input_event_callback;
	Callable input_text_callback;

	Callable system_theme_changed;

	int virtual_keyboard_height = 0;

	void perform_event(const Ref<InputEvent> &in_event);

	void initialize_tts() const;

	bool edr_requested = false;
	void _update_hdr_output(bool edr_headroom_changed);
	float _calculate_current_reference_luminance() const;

protected:
	virtual bool _screen_hdr_is_supported() const { return false; }
	virtual float _screen_potential_edr_headroom() const { return 1.0f; }
	virtual float _screen_current_edr_headroom() const { return 1.0f; }
	float hardware_reference_luminance_nits = 100.0f;

	DisplaySystemAppleEmbedded(const String &in_rendering_driver, DisplaySystemEnums::WindowMode in_mode, DisplaySystemEnums::VSyncMode in_vsync_mode, uint32_t in_flags_arg, const Vector2i *in_position, const Vector2i &in_resolution, int in_screen, DisplaySystemEnums::Context in_context_arg, int64_t in_parent_window, Error &out_error_arg);
	~DisplaySystemAppleEmbedded();

public:
	String rendering_driver;

	static DisplaySystemAppleEmbedded *get_singleton();

	static Vector<String> get_rendering_drivers_func();

	// MARK: - Events

	virtual void process_events() override;

	virtual void window_set_rect_changed_callback(const Callable &in_callable, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override;
	virtual void window_set_window_event_callback(const Callable &in_callable, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override;
	virtual void window_set_input_event_callback(const Callable &in_callable, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override;
	virtual void window_set_input_text_callback(const Callable &in_callable, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override;
	virtual void window_set_drop_files_callback(const Callable &in_callable, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override;

	static void _dispatch_input_events(const Ref<InputEvent> &in_event);
	void send_input_event(const Ref<InputEvent> &in_event) const;
	void send_input_text(const String &in_text) const;
	void send_window_event(DisplaySystemEnums::WindowEvent in_event) const;
	void _window_callback(const Callable &in_callable, const Variant &in_arg) const;

	void emit_system_theme_changed();

	// MARK: - Input

	// MARK: Touches and Apple Pencil

	void touch_press(int in_idx_arg, int in_x_arg, int in_y_arg, bool in_pressed, bool in_double_click, bool in_long_press);
	void touch_drag(int in_idx_arg, int in_prev_x, int in_prev_y, int in_x_arg, int in_y_arg, float in_pressure, Vector2 in_tilt);
	void touches_canceled(int in_idx_arg);

	// MARK: Keyboard

	void key(Key in_key, char32_t in_char, Key in_unshifted, Key in_physical, NSInteger in_modifier, bool in_pressed, KeyLocation in_location);
	bool is_keyboard_active() const;

	// MARK: Motion

	void update_gravity(const Vector3 &in_gravity);
	void update_accelerometer(const Vector3 &in_accelerometer);
	void update_magnetometer(const Vector3 &in_magnetometer);
	void update_gyroscope(const Vector3 &in_gyroscope);
	void update_device_orientation(const Quaternion &in_orientation);

	// MARK: -

	virtual bool has_feature(DisplaySystemEnums::Feature in_feature) const override;
	virtual int accessibility_screen_reader_active() const override;

	virtual bool tts_is_speaking() const override;
	virtual bool tts_is_paused() const override;
	virtual TypedArray<Dictionary> tts_get_voices() const override;

	virtual void tts_speak(const String &in_text, const String &in_voice, int in_volume = 50, float in_pitch = 1.f, float in_rate = 1.f, int64_t in_utterance_id = 0, bool in_interrupt = false) override;
	virtual void tts_pause() override;
	virtual void tts_resume() override;
	virtual void tts_stop() override;

	virtual bool is_dark_mode_supported() const override;
	virtual bool is_dark_mode() const override;
	virtual void set_system_theme_change_callback(const Callable &in_callable) override;

	virtual Rect2i get_display_safe_area(int in_screen = DisplaySystemEnums::SCREEN_OF_MAIN_WINDOW) const override;

	virtual int get_screen_count() const override;
	virtual int get_primary_screen() const override;
	virtual Point2i screen_get_position(int in_screen = DisplaySystemEnums::SCREEN_OF_MAIN_WINDOW) const override;
	virtual Size2i screen_get_size(int in_screen = DisplaySystemEnums::SCREEN_OF_MAIN_WINDOW) const override;
	virtual Rect2i screen_get_usable_rect(int in_screen = DisplaySystemEnums::SCREEN_OF_MAIN_WINDOW) const override;

	virtual Vector<DisplaySystemEnums::WindowID> get_window_list() const override;

	virtual DisplaySystemEnums::WindowID get_window_at_screen_position(const Point2i &in_position) const override;

	virtual int64_t window_get_native_handle(DisplaySystemEnums::HandleType in_handle_type, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const override;

	virtual void window_attach_instance_id(ObjectID in_instance, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override;
	virtual ObjectID window_get_attached_instance_id(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const override;

	virtual void window_set_title(const String &in_title, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override;

	virtual int window_get_current_screen(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const override;
	virtual void window_set_current_screen(int in_screen, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override;

	virtual Point2i window_get_position(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const override;
	virtual Point2i window_get_position_with_decorations(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const override;
	virtual void window_set_position(const Point2i &in_position, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override;

	virtual void window_set_transient(DisplaySystemEnums::WindowID in_window_arg, DisplaySystemEnums::WindowID in_parent) override;

	virtual void window_set_max_size(const Size2i in_size_arg, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override;
	virtual Size2i window_get_max_size(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const override;

	virtual void window_set_min_size(const Size2i in_size_arg, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override;
	virtual Size2i window_get_min_size(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const override;

	virtual void window_set_size(const Size2i in_size_arg, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override;
	virtual Size2i window_get_size(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const override;
	virtual Size2i window_get_size_with_decorations(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const override;

	virtual void window_set_mode(DisplaySystemEnums::WindowMode in_mode, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override;
	virtual DisplaySystemEnums::WindowMode window_get_mode(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const override;

	virtual bool window_is_maximize_allowed(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const override;

	virtual void window_set_flag(DisplaySystemEnums::WindowFlags p_flag, bool in_enabled, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override;
	virtual bool window_get_flag(DisplaySystemEnums::WindowFlags p_flag, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const override;

	virtual void window_request_attention(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override;
	virtual void window_move_to_foreground(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override;
	virtual bool window_is_focused(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const override;

	virtual float screen_get_max_scale() const override;

	virtual void screen_set_orientation(DisplaySystemEnums::ScreenOrientation in_orientation, int in_screen) override;
	virtual DisplaySystemEnums::ScreenOrientation screen_get_orientation(int in_screen) const override;

	virtual bool window_can_draw(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const override;

	virtual bool can_any_window_draw() const override;

	virtual void window_set_vsync_mode(DisplaySystemEnums::VSyncMode in_vsync_mode, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override;
	virtual DisplaySystemEnums::VSyncMode window_get_vsync_mode(DisplaySystemEnums::WindowID in_vsync_mode) const override;

	virtual bool is_touchscreen_available() const override;

	virtual void virtual_keyboard_show(const String &in_existing_text, const Rect2 &in_screen_rect, DisplaySystemEnums::VirtualKeyboardType in_type_arg, int in_max_length, int in_cursor_start, int in_cursor_end) override;
	virtual void virtual_keyboard_hide() override;

	void virtual_keyboard_set_height(int height);
	virtual int virtual_keyboard_get_height() const override;
	virtual bool has_hardware_keyboard() const override;

	virtual void clipboard_set(const String &in_text) override;
	virtual String clipboard_get() const override;

	virtual void screen_set_keep_on(bool in_enable) override;
	virtual bool screen_is_kept_on() const override;

	// MARK: - HDR / EDR

	void current_edr_headroom_changed();
	virtual bool window_is_hdr_output_supported(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const override;
	virtual void window_request_hdr_output(const bool in_enabled, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override;
	virtual bool window_is_hdr_output_requested(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const override;
	virtual bool window_is_hdr_output_enabled(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const override;

	virtual void window_set_hdr_output_reference_luminance(const float in_reference_luminance, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override;
	virtual float window_get_hdr_output_reference_luminance(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const override;
	virtual float window_get_hdr_output_current_reference_luminance(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const override;

	virtual void window_set_hdr_output_max_luminance(const float in_max_luminance, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override;
	virtual float window_get_hdr_output_max_luminance(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const override;
	virtual float window_get_hdr_output_current_max_luminance(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const override;

	virtual float window_get_output_max_linear_value(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const override;

	void resize_window(CGSize size);
	virtual void swap_buffers() override {}

	virtual void set_native_icon(const String &in_filename) override;
	virtual void set_icon(const Ref<Image> &in_icon) override;
};
