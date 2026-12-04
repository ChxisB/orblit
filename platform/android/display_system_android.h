/**************************************************************************/
/*  display_system_android.h                                              */

#pragma once

#include "systems/display/display_system.h"

class InputEvent;
class NativeMenu;

#if defined(RD_ENABLED)
class RenderingContextDriver;
class RenderingDevice;
#endif

class DisplaySystemAndroid : public DisplaySystem {
	ORBLIT_SOFTCLASS(DisplaySystemAndroid, DisplaySystem);

	String rendering_driver;

	// https://developer.android.com/reference/android/view/PointerIcon
	// mapping between Orblit's cursor shape to Android's'
	int android_cursors[DisplaySystemEnums::CURSOR_MAX] = {
		1000, //DisplaySystemEnums::CURSOR_ARROW
		1008, //DisplaySystemEnums::CURSOR_IBEAM
		1002, //DisplaySystemEnums::CURSOR_POINTIN
		1007, //DisplaySystemEnums::CURSOR_CROSS
		1004, //DisplaySystemEnums::CURSOR_WAIT
		1004, //DisplaySystemEnums::CURSOR_BUSY
		1021, //DisplaySystemEnums::CURSOR_DRAG
		1021, //DisplaySystemEnums::CURSOR_CAN_DRO
		1000, //DisplaySystemEnums::CURSOR_FORBIDD (no corresponding icon in Android's icon so fallback to default)
		1015, //DisplaySystemEnums::CURSOR_VSIZE
		1014, //DisplaySystemEnums::CURSOR_HSIZE
		1017, //DisplaySystemEnums::CURSOR_BDIAGSI
		1016, //DisplaySystemEnums::CURSOR_FDIAGSI
		1020, //DisplaySystemEnums::CURSOR_MOVE
		1015, //DisplaySystemEnums::CURSOR_VSPLIT
		1014, //DisplaySystemEnums::CURSOR_HSPLIT
		1003, //DisplaySystemEnums::CURSOR_HELP
	};
	const int CURSOR_TYPE_NULL = 0;
	DisplaySystemEnums::MouseMode mouse_mode = DisplaySystemEnums::MouseMode::MOUSE_MODE_VISIBLE;
	DisplaySystemEnums::MouseMode mouse_mode_base = DisplaySystemEnums::MouseMode::MOUSE_MODE_VISIBLE;
	DisplaySystemEnums::MouseMode mouse_mode_override = DisplaySystemEnums::MouseMode::MOUSE_MODE_VISIBLE;
	bool mouse_mode_override_enabled = false;
	void _mouse_update_mode();

	bool keep_screen_on;
	bool swap_buffers_flag;

	DisplaySystemEnums::CursorShape cursor_shape = DisplaySystemEnums::CursorShape::CURSOR_ARROW;

#if defined(RD_ENABLED)
	RenderingDevice *rendering_device = nullptr;
#endif
	NativeMenu *native_menu = nullptr;

	ObjectID window_attached_instance_id;

	Callable window_event_callback;
	Callable input_event_callback;
	Callable input_text_callback;
	Callable rect_changed_callback;

	Callable system_theme_changed;
	Callable hardware_keyboard_connection_changed;

	Callable dialog_callback;
	Callable input_dialog_callback;

	Callable file_picker_callback;

	template <typename... Args>
	void _window_callback(const Callable &in_callable, bool in_deferred, const Args &...in_rest_args) const;

	static void _dispatch_input_events(const Ref<InputEvent> &in_event);

public:
	static DisplaySystemAndroid *get_singleton();

	virtual bool has_feature(DisplaySystemEnums::Feature in_feature) const override;
	virtual String get_name() const override;

	virtual int accessibility_should_increase_contrast() const override;
	virtual int accessibility_screen_reader_active() const override;
	virtual int accessibility_should_reduce_animation() const override;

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
	void emit_system_theme_changed();

	virtual void clipboard_set(const String &in_text) override;
	virtual String clipboard_get() const override;
	virtual bool clipboard_has() const override;

	virtual Error dialog_show(String in_title, String in_description, Vector<String> in_buttons, const Callable &in_callback) override;
	void emit_dialog_callback(int in_button_index);

	virtual Error dialog_input_text(String in_title, String in_description, String in_partial, const Callable &in_callback) override;
	void emit_input_dialog_callback(String in_text);

	virtual Error file_dialog_show(const String &in_title, const String &in_current_directory, const String &in_filename, bool in_show_hidden, const DisplaySystemEnums::FileDialogMode in_mode, const Vector<String> &in_filters, const Callable &in_callback, DisplaySystemEnums::WindowID in_window_id) override;
	void emit_file_picker_callback(bool in_ok_arg, const Vector<String> &in_selected_paths);

	virtual Color get_accent_color() const override;
	virtual Color get_base_color() const override;

	virtual TypedArray<Rect2> get_display_cutouts(int in_screen = DisplaySystemEnums::SCREEN_OF_MAIN_WINDOW) const override;
	virtual Rect2i get_display_safe_area(int in_screen = DisplaySystemEnums::SCREEN_OF_MAIN_WINDOW) const override;

	virtual void screen_set_keep_on(bool in_enable) override;
	virtual bool screen_is_kept_on() const override;

	virtual void screen_set_orientation(DisplaySystemEnums::ScreenOrientation in_orientation, int in_screen = DisplaySystemEnums::SCREEN_OF_MAIN_WINDOW) override;
	virtual DisplaySystemEnums::ScreenOrientation screen_get_orientation(int in_screen = DisplaySystemEnums::SCREEN_OF_MAIN_WINDOW) const override;
	int get_display_rotation() const;

	virtual int get_screen_count() const override;
	virtual int get_primary_screen() const override;
	virtual Point2i screen_get_position(int in_screen = DisplaySystemEnums::SCREEN_OF_MAIN_WINDOW) const override;
	virtual Size2i screen_get_size(int in_screen = DisplaySystemEnums::SCREEN_OF_MAIN_WINDOW) const override;
	virtual Rect2i screen_get_usable_rect(int in_screen = DisplaySystemEnums::SCREEN_OF_MAIN_WINDOW) const override;
	virtual int screen_get_dpi(int in_screen = DisplaySystemEnums::SCREEN_OF_MAIN_WINDOW) const override;
	virtual float screen_get_scale(int in_screen = DisplaySystemEnums::SCREEN_OF_MAIN_WINDOW) const override;
	virtual float screen_get_refresh_rate(int in_screen = DisplaySystemEnums::SCREEN_OF_MAIN_WINDOW) const override;
	virtual bool is_touchscreen_available() const override;

	virtual void virtual_keyboard_show(const String &in_existing_text, const Rect2 &in_screen_rect = Rect2(), DisplaySystemEnums::VirtualKeyboardType in_type_arg = DisplaySystemEnums::KEYBOARD_TYPE_DEFAULT, int in_max_length = -1, int in_cursor_start = -1, int in_cursor_end = -1) override;
	virtual void virtual_keyboard_hide() override;
	virtual int virtual_keyboard_get_height() const override;
	virtual bool has_hardware_keyboard() const override;
	virtual void set_hardware_keyboard_connection_change_callback(const Callable &in_callable) override;
	void emit_hardware_keyboard_connection_changed(bool in_connected);

	virtual void window_set_window_event_callback(const Callable &in_callable, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override;
	virtual void window_set_input_event_callback(const Callable &in_callable, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override;
	virtual void window_set_input_text_callback(const Callable &in_callable, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override;
	virtual void window_set_rect_changed_callback(const Callable &in_callable, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override;
	virtual void window_set_drop_files_callback(const Callable &in_callable, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override;

	void send_window_event(DisplaySystemEnums::WindowEvent in_event, bool in_deferred = false) const;
	void send_input_event(const Ref<InputEvent> &in_event) const;
	void send_input_text(const String &in_text) const;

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

	virtual bool window_can_draw(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const override;

	virtual bool can_any_window_draw() const override;

	virtual void window_set_vsync_mode(DisplaySystemEnums::VSyncMode in_vsync_mode, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override;
	virtual DisplaySystemEnums::VSyncMode window_get_vsync_mode(DisplaySystemEnums::WindowID in_vsync_mode) const override;

	virtual void window_set_color(const Color &in_color) override;

	virtual void process_events() override;

	void process_accelerometer(const Vector3 &in_accelerometer);
	void process_gravity(const Vector3 &in_gravity);
	void process_magnetometer(const Vector3 &in_magnetometer);
	void process_gyroscope(const Vector3 &in_gyroscope);
	void process_device_orientation(const Quaternion &in_orientation);

	void _cursor_set_shape_helper(DisplaySystemEnums::CursorShape in_shape, bool force = false);
	virtual void cursor_set_shape(DisplaySystemEnums::CursorShape in_shape) override;
	virtual DisplaySystemEnums::CursorShape cursor_get_shape() const override;
	virtual void cursor_set_custom_image(const Ref<Resource> &in_cursor, DisplaySystemEnums::CursorShape in_shape = DisplaySystemEnums::CURSOR_ARROW, const Vector2 &in_hotspot = Vector2()) override;

	virtual void mouse_set_mode(DisplaySystemEnums::MouseMode in_mode) override;
	virtual DisplaySystemEnums::MouseMode mouse_get_mode() const override;
	virtual void mouse_set_mode_override(DisplaySystemEnums::MouseMode in_mode) override;
	virtual DisplaySystemEnums::MouseMode mouse_get_mode_override() const override;
	virtual void mouse_set_mode_override_enabled(bool in_override_enabled) override;
	virtual bool mouse_is_mode_override_enabled() const override;

	static DisplaySystem *create_func(const String &in_rendering_driver, DisplaySystemEnums::WindowMode in_mode, DisplaySystemEnums::VSyncMode in_vsync_mode, uint32_t in_flags_arg, const Vector2i *in_position, const Vector2i &in_resolution, int in_screen, DisplaySystemEnums::Context in_context_arg, int64_t in_parent_window, Error &out_error_arg);
	static Vector<String> get_rendering_drivers_func();
	static void register_android_driver();

#ifdef VULKAN_ENABLED
	static bool check_vulkan_global_context(bool in_vulkan_requirements_met);
	static void free_vulkan_global_context();
#endif

	void reset_window();
	void notify_surface_changed(int in_width_arg, int in_height_arg);
	void notify_application_paused();

	virtual Point2i mouse_get_position() const override;
	virtual BitField<MouseButtonMask> mouse_get_button_state() const override;

	void reset_swap_buffers_flag();
	bool should_swap_buffers() const;
	virtual void swap_buffers() override;

	virtual void set_native_icon(const String &in_filename) override;
	virtual void set_icon(const Ref<Image> &in_icon) override;

	virtual bool is_window_transparency_available() const override;

	virtual bool is_in_pip_mode(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override;
	virtual void pip_mode_enter(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override;
	virtual void pip_mode_set_aspect_ratio(int in_numerator, int in_denominator, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override;
	virtual void pip_mode_set_auto_enter_on_background(bool in_auto_enter_on_background, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override;

	DisplaySystemAndroid(const String &in_rendering_driver, DisplaySystemEnums::WindowMode in_mode, DisplaySystemEnums::VSyncMode in_vsync_mode, uint32_t in_flags_arg, const Vector2i *in_position, const Vector2i &in_resolution, int in_screen, DisplaySystemEnums::Context in_context_arg, int64_t in_parent_window, Error &out_error_arg);
	~DisplaySystemAndroid();
};
