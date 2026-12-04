/**************************************************************************/
/*  display_system_headless.h                                             */

#pragma once

#include "systems/display/display_system.h"

class InputEvent;
class NativeMenu;

class DisplaySystemHeadless : public DisplaySystem {
	ORBLIT_SOFTCLASS(DisplaySystemHeadless, DisplaySystem);

private:
	friend class DisplaySystem;

	static Vector<String> get_rendering_drivers_func() {
		Vector<String> drivers;
		drivers.push_back("dummy");
		return drivers;
	}

	static DisplaySystem *create_func(const String &in_rendering_driver, DisplaySystemEnums::WindowMode in_mode, DisplaySystemEnums::VSyncMode in_vsync_mode, uint32_t in_flags_arg, const Vector2i *in_position, const Vector2i &in_resolution, int in_screen, DisplaySystemEnums::Context in_context_arg, int64_t in_parent_window, Error &out_error_arg);

	static void _dispatch_input_events(const Ref<InputEvent> &in_event);
	void _dispatch_input_event(const Ref<InputEvent> &in_event);

	NativeMenu *native_menu = nullptr;
	Callable input_event_callback;

public:
	bool has_feature(DisplaySystemEnums::Feature in_feature) const override { return false; }
	String get_name() const override { return "headless"; }

	// Stub implementations to prevent warnings from being printed for methods
	// that don't affect the project's behavior in headless mode.

	int get_screen_count() const override { return 0; }
	int get_primary_screen() const override { return 0; }
	Point2i screen_get_position(int in_screen = DisplaySystemEnums::SCREEN_OF_MAIN_WINDOW) const override { return Point2i(); }
	Size2i screen_get_size(int in_screen = DisplaySystemEnums::SCREEN_OF_MAIN_WINDOW) const override { return Size2i(); }
	Rect2i screen_get_usable_rect(int in_screen = DisplaySystemEnums::SCREEN_OF_MAIN_WINDOW) const override { return Rect2i(); }
	int screen_get_dpi(int in_screen = DisplaySystemEnums::SCREEN_OF_MAIN_WINDOW) const override { return 96; /* 0 might cause issues */ }
	float screen_get_scale(int in_screen = DisplaySystemEnums::SCREEN_OF_MAIN_WINDOW) const override { return 1; }
	float screen_get_max_scale() const override { return 1; }
	float screen_get_refresh_rate(int in_screen = DisplaySystemEnums::SCREEN_OF_MAIN_WINDOW) const override { return SCREEN_REFRESH_RATE_FALLBACK; }
	void screen_set_orientation(DisplaySystemEnums::ScreenOrientation in_orientation, int in_screen = DisplaySystemEnums::SCREEN_OF_MAIN_WINDOW) override {}
	void screen_set_keep_on(bool in_enable) override {}

	Vector<DisplaySystemEnums::WindowID> get_window_list() const override { return Vector<DisplaySystemEnums::WindowID>(); }

	DisplaySystemEnums::WindowID create_sub_window(DisplaySystemEnums::WindowMode in_mode, DisplaySystemEnums::VSyncMode in_vsync_mode, uint32_t in_flags_arg, const Rect2i &in_rect_arg = Rect2i(), bool in_exclusive = false, DisplaySystemEnums::WindowID in_transient_parent = DisplaySystemEnums::INVALID_WINDOW_ID) override { return 0; }
	void show_window(DisplaySystemEnums::WindowID in_id_arg) override {}
	void delete_sub_window(DisplaySystemEnums::WindowID in_id_arg) override {}

	DisplaySystemEnums::WindowID get_window_at_screen_position(const Point2i &in_position) const override { return 0; }

	void window_attach_instance_id(ObjectID in_instance, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override {}
	ObjectID window_get_attached_instance_id(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const override { return ObjectID(); }

	void window_set_rect_changed_callback(const Callable &in_callable, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override {}

	void window_set_window_event_callback(const Callable &in_callable, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override {}

	void window_set_input_event_callback(const Callable &in_callable, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override {
		input_event_callback = in_callable;
	}

	void window_set_input_text_callback(const Callable &in_callable, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override {}
	void window_set_drop_files_callback(const Callable &in_callable, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override {}

	void window_set_title(const String &in_title, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override {}

	void window_set_mouse_passthrough(const Vector<Vector2> &in_region_arg, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override {}

	int window_get_current_screen(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const override { return DisplaySystemEnums::INVALID_SCREEN; }
	void window_set_current_screen(int in_screen, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override {}

	Point2i window_get_position(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const override { return Point2i(); }
	Point2i window_get_position_with_decorations(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const override { return Point2i(); }
	void window_set_position(const Point2i &in_position, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override {}

	void window_set_transient(DisplaySystemEnums::WindowID in_window_arg, DisplaySystemEnums::WindowID in_parent) override {}

	void window_set_max_size(const Size2i in_size_arg, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override {}
	Size2i window_get_max_size(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const override { return Size2i(); }

	void window_set_min_size(const Size2i in_size_arg, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override {}
	Size2i window_get_min_size(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const override { return Size2i(); }

	void window_set_size(const Size2i in_size_arg, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override {}
	Size2i window_get_size(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const override { return Size2i(); }
	Size2i window_get_size_with_decorations(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const override { return Size2i(); }

	void window_set_mode(DisplaySystemEnums::WindowMode in_mode, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override {}
	DisplaySystemEnums::WindowMode window_get_mode(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const override { return DisplaySystemEnums::WINDOW_MODE_MINIMIZED; }

	void window_set_vsync_mode(DisplaySystemEnums::VSyncMode in_vsync_mode, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override {}
	DisplaySystemEnums::VSyncMode window_get_vsync_mode(DisplaySystemEnums::WindowID in_window_arg) const override { return DisplaySystemEnums::VSyncMode::VSYNC_ENABLED; }

	bool window_is_maximize_allowed(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const override { return false; }

	void window_set_flag(DisplaySystemEnums::WindowFlags p_flag, bool in_enabled, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override {}
	bool window_get_flag(DisplaySystemEnums::WindowFlags p_flag, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const override { return false; }

	void window_request_attention(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override {}
	void window_set_taskbar_progress_value(float in_value, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override {}
	void window_set_taskbar_progress_state(DisplaySystemEnums::ProgressState in_state_arg, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override {}
	void window_move_to_foreground(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override {}
	bool window_is_focused(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const override { return true; }

	bool window_can_draw(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const override { return false; }

	bool can_any_window_draw() const override { return false; }

	void window_set_ime_active(const bool in_active, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override {}
	void window_set_ime_position(const Point2i &in_pos_arg, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override {}
	void window_set_ime_rect(const Rect2i &in_rect_arg, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override {}

	int64_t window_get_native_handle(DisplaySystemEnums::HandleType in_handle_type, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const override { return 0; }

	void process_events() override;

	void set_native_icon(const String &in_filename) override {}
	void set_icon(const Ref<Image> &in_icon) override {}

	void help_set_search_callbacks(const Callable &in_search_callback = Callable(), const Callable &in_action_callback = Callable()) override {}

	bool tts_is_speaking() const override { return false; }
	bool tts_is_paused() const override { return false; }
	TypedArray<Dictionary> tts_get_voices() const override { return TypedArray<Dictionary>(); }
	void tts_speak(const String &in_text, const String &in_voice, int in_volume = 50, float in_pitch = 1.0f, float in_rate = 1.0f, int64_t in_utterance_id = 0, bool in_interrupt = false) override {}
	void tts_pause() override {}
	void tts_resume() override {}
	void tts_stop() override {}

	void mouse_set_mode(DisplaySystemEnums::MouseMode in_mode) override {}
	void mouse_set_mode_override(DisplaySystemEnums::MouseMode in_mode) override {}
	void mouse_set_mode_override_enabled(bool in_override_enabled) override {}
	Point2i mouse_get_position() const override { return Point2i(); }
	void clipboard_set(const String &in_text) override {}
	void clipboard_set_primary(const String &in_text) override {}

	void virtual_keyboard_show(const String &in_existing_text, const Rect2 &in_screen_rect = Rect2(), DisplaySystemEnums::VirtualKeyboardType in_type_arg = DisplaySystemEnums::KEYBOARD_TYPE_DEFAULT, int in_max_length = -1, int in_cursor_start = -1, int in_cursor_end = -1) override {}
	void virtual_keyboard_hide() override {}

	void cursor_set_shape(DisplaySystemEnums::CursorShape in_shape) override {}
	void cursor_set_custom_image(const Ref<Resource> &in_cursor, DisplaySystemEnums::CursorShape in_shape = DisplaySystemEnums::CURSOR_ARROW, const Vector2 &in_hotspot = Vector2()) override {}

	Error dialog_show(String in_title, String in_description, Vector<String> in_buttons, const Callable &in_callback) override { return ERR_UNAVAILABLE; }
	Error dialog_input_text(String in_title, String in_description, String in_partial, const Callable &in_callback) override { return ERR_UNAVAILABLE; }
	Error file_dialog_show(const String &in_title, const String &in_current_directory, const String &in_filename, bool in_show_hidden, DisplaySystemEnums::FileDialogMode in_mode, const Vector<String> &in_filters, const Callable &in_callback, DisplaySystemEnums::WindowID in_window_id) override { return ERR_UNAVAILABLE; }
	Error file_dialog_with_options_show(const String &in_title, const String &in_current_directory, const String &in_root, const String &in_filename, bool in_show_hidden, DisplaySystemEnums::FileDialogMode in_mode, const Vector<String> &in_filters, const TypedArray<Dictionary> &in_options, const Callable &in_callback, DisplaySystemEnums::WindowID in_window_id) override { return ERR_UNAVAILABLE; }

	void release_rendering_thread() override {}
	void swap_buffers() override {}

	DisplaySystemEnums::IndicatorID create_status_indicator(const Ref<Texture2D> &in_icon, const String &in_tooltip, const Callable &in_callback) override { return DisplaySystemEnums::INVALID_INDICATOR_ID; }
	void status_indicator_set_icon(DisplaySystemEnums::IndicatorID in_id_arg, const Ref<Texture2D> &in_icon) override {}
	void status_indicator_set_tooltip(DisplaySystemEnums::IndicatorID in_id_arg, const String &in_tooltip) override {}
	void status_indicator_set_callback(DisplaySystemEnums::IndicatorID in_id_arg, const Callable &in_callback) override {}
	void delete_status_indicator(DisplaySystemEnums::IndicatorID in_id_arg) override {}

	DisplaySystemHeadless();
	~DisplaySystemHeadless();
};
