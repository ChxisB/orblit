/**************************************************************************/
/*  display_system.h                                                      */

#pragma once

#include "core/input/input_enums.h"
#include "core/io/image.h"
#include "core/io/resource.h"
#include "core/object/object.h"
#include "core/os/keyboard.h"
#include "core/os/process_id.h"
#include "core/variant/callable.h"
#include "core/variant/typed_array.h"
#include "systems/display/display_system_enums.h"

class NativeMenu;
class Texture2D;

#undef CursorShape
namespace InputClassEnums {
enum MouseMode : int;
enum CursorShape : int;
} //namespace InputClassEnums

// Defined here so it can be forward-declared.
struct TTSUtterance {
	String text;
	String voice;
	int volume = 50;
	float pitch = 1.f;
	float rate = 1.f;
	int64_t id = 0;
};

class DisplaySystem : public Object {
	ORBLIT_CLASS(DisplaySystem, Object)

	static DisplaySystem *singleton;

public:
	_FORCE_INLINE_ static DisplaySystem *get_singleton() {
		return singleton;
	}

	/* CREATE */

private:
	enum {
		MAX_SYSTEMS = 64
	};

	typedef DisplaySystem *(*CreateFunction)(const String &, DisplaySystemEnums::WindowMode, DisplaySystemEnums::VSyncMode, uint32_t, const Point2i *, const Size2i &, int in_screen, DisplaySystemEnums::Context, int64_t in_parent_window, Error &out_error_arg);
	typedef Vector<String> (*GetRenderingDriversFunction)();

	struct DisplaySystemCreate {
		const char *name;
		CreateFunction create_function;
		GetRenderingDriversFunction get_rendering_drivers_function;
	};

	static DisplaySystemCreate system_create_functions[MAX_SYSTEMS];
	static int system_create_count;

public:
	static void register_create_function(const char *in_name_arg, CreateFunction in_function, GetRenderingDriversFunction in_get_drivers);
	static int get_create_function_count();
	static const char *get_create_function_name(int in_index);
	static Vector<String> get_create_function_rendering_drivers(int in_index);
	static DisplaySystem *create(int in_index, const String &in_rendering_driver, DisplaySystemEnums::WindowMode in_mode, DisplaySystemEnums::VSyncMode in_vsync_mode, uint32_t in_flags_arg, const Vector2i *in_position, const Vector2i &in_resolution, int in_screen, DisplaySystemEnums::Context in_context_arg, int64_t in_parent_window, Error &out_error_arg);

	DisplaySystem();
	~DisplaySystem();

protected:
	static void register_members();

	/* MAIN */

public:
	virtual String get_name() const = 0;

	virtual void set_context(DisplaySystemEnums::Context in_context_arg);
	virtual void set_native_icon(const String &in_filename);
	virtual void set_icon(const Ref<Image> &in_icon);

	virtual bool has_feature(DisplaySystemEnums::Feature in_feature) const = 0;

	virtual void process_events() = 0;
	virtual void force_process_and_drop_events();

	virtual void release_rendering_thread();
	virtual void swap_buffers();

	virtual void beep() const;

	/* RENDERING DEVICE */

	// Used to cache the result of `can_create_rendering_device()` when RenderingDevice isn't currently being used.
	// This is done as creating a RenderingDevice is quite slow.
	static inline DisplaySystemEnums::RenderingDeviceCreationStatus created_rendering_device = DisplaySystemEnums::RenderingDeviceCreationStatus::UNKNOWN;
	static bool can_create_rendering_device();

	static inline DisplaySystemEnums::RenderingDeviceCreationStatus supported_rendering_device = DisplaySystemEnums::RenderingDeviceCreationStatus::UNKNOWN;
	static bool is_rendering_device_supported();

	/* GLOBAL MENU */

public:
	virtual void help_set_search_callbacks(const Callable &in_search_callback = Callable(), const Callable &in_action_callback = Callable());

	/* TTS */

private:
	Callable utterance_callback[DisplaySystemEnums::TTS_UTTERANCE_MAX];

public:
	virtual bool tts_is_speaking() const;
	virtual bool tts_is_paused() const;
	virtual TypedArray<Dictionary> tts_get_voices() const;
	virtual PackedStringArray tts_get_voices_for_language(const String &in_language) const;

	virtual void tts_speak(const String &in_text, const String &in_voice, int in_volume = 50, float in_pitch = 1.f, float in_rate = 1.f, int64_t in_utterance_id = 0, bool in_interrupt = false);
	virtual void tts_pause();
	virtual void tts_resume();
	virtual void tts_stop();

	virtual void tts_set_utterance_callback(DisplaySystemEnums::TTSUtteranceEvent in_event, const Callable &in_callable);
	virtual void tts_post_utterance_event(DisplaySystemEnums::TTSUtteranceEvent in_event, int64_t in_id_arg, int in_pos_arg = 0);

	/* THEME */

	virtual bool is_dark_mode_supported() const { return false; }
	virtual bool is_dark_mode() const { return false; }
	virtual Color get_accent_color() const { return Color(0, 0, 0, 0); }
	virtual Color get_base_color() const { return Color(0, 0, 0, 0); }
	virtual void set_system_theme_change_callback(const Callable &in_callable) {}
	virtual void set_hardware_keyboard_connection_change_callback(const Callable &in_callable) {}

	/* MOUSE */

private:
	static void _input_set_mouse_mode(InputClassEnums::MouseMode in_mode);
	static InputClassEnums::MouseMode _input_get_mouse_mode();
	static void _input_set_mouse_mode_override(InputClassEnums::MouseMode in_mode);
	static InputClassEnums::MouseMode _input_get_mouse_mode_override();
	static void _input_set_mouse_mode_override_enabled(bool in_enabled);
	static bool _input_is_mouse_mode_override_enabled();
	static void _input_warp(const Vector2 &in_to_pos);
	static InputClassEnums::CursorShape _input_get_current_cursor_shape();
	static void _input_set_custom_mouse_cursor_func(const Ref<Resource> &, InputClassEnums::CursorShape, const Vector2 &in_hotspot);

protected:
	static Ref<Image> _get_cursor_image_from_resource(const Ref<Resource> &in_cursor, const Vector2 &in_hotspot);

public:
	virtual void mouse_set_mode(DisplaySystemEnums::MouseMode in_mode);
	virtual DisplaySystemEnums::MouseMode mouse_get_mode() const;
	virtual void mouse_set_mode_override(DisplaySystemEnums::MouseMode in_mode);
	virtual DisplaySystemEnums::MouseMode mouse_get_mode_override() const;
	virtual void mouse_set_mode_override_enabled(bool in_override_enabled);
	virtual bool mouse_is_mode_override_enabled() const;

	virtual void warp_mouse(const Point2i &in_position);
	virtual Point2i mouse_get_position() const;
	virtual BitField<MouseButtonMask> mouse_get_button_state() const;

	virtual void cursor_set_shape(DisplaySystemEnums::CursorShape in_shape);
	virtual DisplaySystemEnums::CursorShape cursor_get_shape() const;
	virtual void cursor_set_custom_image(const Ref<Resource> &in_cursor, DisplaySystemEnums::CursorShape in_shape = DisplaySystemEnums::CURSOR_ARROW, const Vector2 &in_hotspot = Vector2());

	/* KEYBOARD */

	virtual Point2i ime_get_selection() const;
	virtual String ime_get_text() const;

	virtual void virtual_keyboard_show(const String &in_existing_text, const Rect2 &in_screen_rect = Rect2(), DisplaySystemEnums::VirtualKeyboardType in_type_arg = DisplaySystemEnums::KEYBOARD_TYPE_DEFAULT, int in_max_length = -1, int in_cursor_start = -1, int in_cursor_end = -1);
	virtual void virtual_keyboard_hide();

	// Returns height of the currently shown virtual keyboard (0 if keyboard is hidden).
	virtual int virtual_keyboard_get_height() const;

	virtual bool has_hardware_keyboard() const;

	virtual int keyboard_get_layout_count() const;
	virtual int keyboard_get_current_layout() const;
	virtual void keyboard_set_current_layout(int in_index);
	virtual String keyboard_get_layout_language(int in_index) const;
	virtual String keyboard_get_layout_name(int in_index) const;
	virtual Key keyboard_get_keycode_from_physical(Key in_keycode) const;
	virtual Key keyboard_get_label_from_physical(Key in_keycode) const;

	/* TABLET */

	virtual int tablet_get_driver_count() const { return 1; }
	virtual String tablet_get_driver_name(int in_driver) const { return "default"; }
	virtual String tablet_get_current_driver() const { return "default"; }
	virtual void tablet_set_current_driver(const String &in_driver) {}

	/* CLIPBOARD */

	virtual void clipboard_set(const String &in_text);
	virtual String clipboard_get() const;
	virtual Ref<Image> clipboard_get_image() const;
	virtual bool clipboard_has() const;
	virtual bool clipboard_has_image() const;
	virtual void clipboard_set_primary(const String &in_text);
	virtual String clipboard_get_primary() const;

	/* SCREEN */

	const float SCREEN_REFRESH_RATE_FALLBACK = -1.0; // Returned by screen_get_refresh_rate if the method fails.

	virtual TypedArray<Rect2> get_display_cutouts(int in_screen = DisplaySystemEnums::SCREEN_OF_MAIN_WINDOW) const { return TypedArray<Rect2>(); }
	virtual Rect2i get_display_safe_area(int in_screen = DisplaySystemEnums::SCREEN_OF_MAIN_WINDOW) const { return screen_get_usable_rect(in_screen); }

	int _get_screen_index(int in_screen) const {
		switch (in_screen) {
			case DisplaySystemEnums::SCREEN_WITH_MOUSE_FOCUS: {
				const Rect2i rect = Rect2i(mouse_get_position(), Vector2i(1, 1));
				return get_screen_from_rect(rect);
			} break;
			case DisplaySystemEnums::SCREEN_WITH_KEYBOARD_FOCUS: {
				return get_keyboard_focus_screen();
			} break;
			case DisplaySystemEnums::SCREEN_PRIMARY: {
				return get_primary_screen();
			} break;
			case DisplaySystemEnums::SCREEN_OF_MAIN_WINDOW: {
				return window_get_current_screen(DisplaySystemEnums::MAIN_WINDOW_ID);
			} break;
			default: {
				return in_screen;
			} break;
		}
	}

	virtual int get_screen_count() const = 0;
	virtual int get_primary_screen() const = 0;
	virtual int get_keyboard_focus_screen() const { return get_primary_screen(); }
	virtual int get_screen_from_rect(const Rect2 &in_rect_arg) const;
	virtual Point2i screen_get_position(int in_screen = DisplaySystemEnums::SCREEN_OF_MAIN_WINDOW) const = 0;
	virtual Size2i screen_get_size(int in_screen = DisplaySystemEnums::SCREEN_OF_MAIN_WINDOW) const = 0;
	virtual Rect2i screen_get_usable_rect(int in_screen = DisplaySystemEnums::SCREEN_OF_MAIN_WINDOW) const = 0;
	virtual int screen_get_dpi(int in_screen = DisplaySystemEnums::SCREEN_OF_MAIN_WINDOW) const = 0;
	virtual float screen_get_scale(int in_screen = DisplaySystemEnums::SCREEN_OF_MAIN_WINDOW) const;
	virtual float screen_get_max_scale() const {
		float max_scale = 1.f;
		int screen_count = get_screen_count();
		for (int i = 0; i < screen_count; i++) {
			max_scale = std::fmax(max_scale, screen_get_scale(i));
		}
		return max_scale;
	}
	virtual float screen_get_refresh_rate(int in_screen = DisplaySystemEnums::SCREEN_OF_MAIN_WINDOW) const = 0;
	virtual Color screen_get_pixel(const Point2i &in_position) const { return Color(); }
	virtual Ref<Image> screen_get_image(int in_screen = DisplaySystemEnums::SCREEN_OF_MAIN_WINDOW) const { return Ref<Image>(); }
	virtual Ref<Image> screen_get_image_rect(const Rect2i &in_rect_arg) const { return Ref<Image>(); }
	virtual bool is_touchscreen_available() const;

	virtual void screen_set_orientation(DisplaySystemEnums::ScreenOrientation in_orientation, int in_screen = DisplaySystemEnums::SCREEN_OF_MAIN_WINDOW);
	virtual DisplaySystemEnums::ScreenOrientation screen_get_orientation(int in_screen = DisplaySystemEnums::SCREEN_OF_MAIN_WINDOW) const;

	virtual void screen_set_keep_on(bool in_enable); //disable screensaver
	virtual bool screen_is_kept_on() const;

	/* WINDOW */

private:
	static bool window_early_clear_override_enabled;
	static Color window_early_clear_override_color;

protected:
	static bool _get_window_early_clear_override(Color &out_color_arg);

public:
	static void set_early_window_clear_color_override(bool in_enabled, Color in_color = Color(0, 0, 0, 0));

	virtual Vector<DisplaySystemEnums::WindowID> get_window_list() const = 0;

	virtual DisplaySystemEnums::WindowID create_sub_window(DisplaySystemEnums::WindowMode in_mode, DisplaySystemEnums::VSyncMode in_vsync_mode, uint32_t in_flags_arg, const Rect2i &in_rect_arg = Rect2i(), bool in_exclusive = false, DisplaySystemEnums::WindowID in_transient_parent = DisplaySystemEnums::INVALID_WINDOW_ID);
	virtual void show_window(DisplaySystemEnums::WindowID in_id_arg);
	virtual void delete_sub_window(DisplaySystemEnums::WindowID in_id_arg);

	virtual DisplaySystemEnums::WindowID window_get_active_popup() const { return DisplaySystemEnums::INVALID_WINDOW_ID; }
	virtual void window_set_popup_safe_rect(DisplaySystemEnums::WindowID in_window_arg, const Rect2i &in_rect_arg) {}
	virtual Rect2i window_get_popup_safe_rect(DisplaySystemEnums::WindowID in_window_arg) const { return Rect2i(); }

	virtual int64_t window_get_native_handle(DisplaySystemEnums::HandleType in_handle_type, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const;

	virtual DisplaySystemEnums::WindowID get_window_at_screen_position(const Point2i &in_position) const = 0;

	virtual void window_attach_instance_id(ObjectID in_instance, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) = 0; // Note: internal method used by Window, do not expose.
	virtual ObjectID window_get_attached_instance_id(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const = 0;

	virtual void window_set_rect_changed_callback(const Callable &in_callable, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) = 0;

	virtual void window_set_window_event_callback(const Callable &in_callable, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) = 0;
	virtual void window_set_input_event_callback(const Callable &in_callable, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) = 0;
	virtual void window_set_input_text_callback(const Callable &in_callable, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) = 0;

	virtual void window_set_drop_files_callback(const Callable &in_callable, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) = 0;

	virtual void window_set_title(const String &in_title, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) = 0;
	virtual Size2i window_get_title_size(const String &in_title, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const { return Size2i(); }

	virtual void window_set_mouse_passthrough(const Vector<Vector2> &in_region_arg, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID);

	virtual int window_get_current_screen(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const = 0;
	virtual void window_set_current_screen(int in_screen, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) = 0;

	virtual Point2i window_get_position(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const = 0;
	virtual Point2i window_get_position_with_decorations(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const = 0;
	virtual void window_set_position(const Point2i &in_position, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) = 0;

	virtual void window_set_transient(DisplaySystemEnums::WindowID in_window_arg, DisplaySystemEnums::WindowID in_parent) = 0;
	virtual void window_set_exclusive(DisplaySystemEnums::WindowID in_window_arg, bool in_exclusive);

	virtual void window_set_max_size(const Size2i in_size_arg, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) = 0;
	virtual Size2i window_get_max_size(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const = 0;

	virtual void window_set_min_size(const Size2i in_size_arg, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) = 0;
	virtual Size2i window_get_min_size(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const = 0;

	virtual void window_set_size(const Size2i in_size_arg, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) = 0;
	virtual Size2i window_get_size(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const = 0;
	virtual Size2i window_get_size_with_decorations(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const = 0;

	virtual float window_get_scale(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const {
		int screen = window_get_current_screen(in_window_arg);
		return screen_get_scale(screen);
	}

	virtual void window_set_mode(DisplaySystemEnums::WindowMode in_mode, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) = 0;
	virtual DisplaySystemEnums::WindowMode window_get_mode(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const = 0;

	virtual void window_set_vsync_mode(DisplaySystemEnums::VSyncMode in_vsync_mode, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID);
	virtual DisplaySystemEnums::VSyncMode window_get_vsync_mode(DisplaySystemEnums::WindowID in_window_arg) const;

	virtual bool window_is_hdr_output_supported(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const;

	virtual void window_request_hdr_output(const bool in_enable, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID);
	virtual bool window_is_hdr_output_requested(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const;
	virtual bool window_is_hdr_output_enabled(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const;

	virtual void window_set_hdr_output_reference_luminance(const float in_reference_luminance, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID);
	virtual float window_get_hdr_output_reference_luminance(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const;
	virtual float window_get_hdr_output_current_reference_luminance(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const;

	virtual void window_set_hdr_output_max_luminance(const float in_max_luminance, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID);
	virtual float window_get_hdr_output_max_luminance(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const;
	virtual float window_get_hdr_output_current_max_luminance(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const;

	virtual void window_set_icon(const Ref<Image> &in_icon, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) {}

	virtual float window_get_output_max_linear_value(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const;

	virtual bool window_is_maximize_allowed(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const = 0;

	virtual void window_set_flag(DisplaySystemEnums::WindowFlags p_flag, bool in_enabled, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) = 0;
	virtual bool window_get_flag(DisplaySystemEnums::WindowFlags p_flag, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const = 0;

	virtual void window_request_attention(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) = 0;
	virtual void window_set_taskbar_progress_value(float in_value, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) {}
	virtual void window_set_taskbar_progress_state(DisplaySystemEnums::ProgressState in_state_arg, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) {}
	virtual void window_move_to_foreground(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) = 0;
	virtual bool window_is_focused(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const = 0;

	virtual DisplaySystemEnums::WindowID get_focused_window() const;

	virtual void window_set_window_buttons_offset(const Vector2i &in_offset_arg, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) {}
	virtual Vector3i window_get_safe_title_margins(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const { return Vector3i(); }

	virtual bool window_can_draw(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const = 0;

	virtual bool can_any_window_draw() const = 0;

	virtual void window_set_ime_active(const bool in_active, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID);
	virtual void window_set_ime_position(const Point2i &in_pos_arg, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID);
	virtual void window_set_ime_rect(const Rect2i &in_rect_arg, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) {}

	virtual bool window_maximize_on_title_dbl_click() const { return false; }
	virtual bool window_minimize_on_title_dbl_click() const { return false; }

	virtual void window_start_drag(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) {}

	virtual void window_set_color(const Color &in_color) {}

	virtual void window_start_resize(DisplaySystemEnums::WindowResizeEdge in_edge, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) {}

	// necessary for GL focus, may be able to use one of the existing functions for this, not sure yet
	virtual void gl_window_make_current(DisplaySystemEnums::WindowID in_window_id);

	virtual bool is_window_transparency_available() const { return false; }

	/* PROCESS */

	virtual void enable_for_stealing_focus(ProcessID pid);

	virtual Error embed_process(DisplaySystemEnums::WindowID in_window_arg, ProcessID in_pid, const Rect2i &in_rect_arg, bool in_visible, bool in_grab_focus);
	virtual Error request_close_embedded_process(ProcessID in_pid);
	virtual Error remove_embedded_process(ProcessID in_pid);
	virtual ProcessID get_focused_process_id();

	/* NOTIFICATIONS */

	virtual DisplaySystemEnums::NotificationID send_toast_notification(const String &in_title, const String &in_text, const Ref<Texture2D> &in_image_arg, const Callable &in_callback);
	virtual void hide_toast_notification(DisplaySystemEnums::NotificationID in_id_arg);

	/* DIALOGS */

	virtual bool get_swap_cancel_ok();

	virtual Error dialog_show(String in_title, String in_description, Vector<String> in_buttons, const Callable &in_callback);
	virtual Error dialog_input_text(String in_title, String in_description, String in_partial, const Callable &in_callback);

	virtual Error file_dialog_show(const String &in_title, const String &in_current_directory, const String &in_filename, bool in_show_hidden, DisplaySystemEnums::FileDialogMode in_mode, const Vector<String> &in_filters, const Callable &in_callback, DisplaySystemEnums::WindowID in_window_id = DisplaySystemEnums::MAIN_WINDOW_ID);
	virtual Error file_dialog_with_options_show(const String &in_title, const String &in_current_directory, const String &in_root, const String &in_filename, bool in_show_hidden, DisplaySystemEnums::FileDialogMode in_mode, const Vector<String> &in_filters, const TypedArray<Dictionary> &in_options, const Callable &in_callback, DisplaySystemEnums::WindowID in_window_id = DisplaySystemEnums::MAIN_WINDOW_ID);

	virtual void show_emoji_and_symbol_picker() const;
	virtual bool color_picker(const Callable &in_callback);

	/* STATUS INDICATOR */

	virtual DisplaySystemEnums::IndicatorID create_status_indicator(const Ref<Texture2D> &in_icon, const String &in_tooltip, const Callable &in_callback);
	virtual void status_indicator_set_icon(DisplaySystemEnums::IndicatorID in_id_arg, const Ref<Texture2D> &in_icon);
	virtual void status_indicator_set_tooltip(DisplaySystemEnums::IndicatorID in_id_arg, const String &in_tooltip);
	virtual void status_indicator_set_menu(DisplaySystemEnums::IndicatorID in_id_arg, const RID &in_menu_rid);
	virtual void status_indicator_set_callback(DisplaySystemEnums::IndicatorID in_id_arg, const Callable &in_callback);
	virtual Rect2 status_indicator_get_rect(DisplaySystemEnums::IndicatorID in_id_arg) const;
	virtual void delete_status_indicator(DisplaySystemEnums::IndicatorID in_id_arg);

	/* OUTPUT */

private:
	LocalVector<ObjectID> additional_outputs;

public:
	void register_additional_output(Object *in_output);
	void unregister_additional_output(Object *in_output);
	bool has_additional_outputs() const { return additional_outputs.size() > 0; }

	/* PICTURE_IN_PICTURE */
	virtual bool is_in_pip_mode(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) { return false; }
	virtual void pip_mode_enter(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) {}
	virtual void pip_mode_set_aspect_ratio(int in_numerator, int in_denominator, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) {}
	virtual void pip_mode_set_auto_enter_on_background(bool in_auto_enter_on_background, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) {}

	/* ACCESSIBILITY */

public:
	virtual int accessibility_should_increase_contrast() const { return -1; }
	virtual int accessibility_should_reduce_animation() const { return -1; }
	virtual int accessibility_should_reduce_transparency() const { return -1; }
	virtual int accessibility_screen_reader_active() const { return -1; }
};

VARIANT_ENUM_CAST_EXT(DisplaySystemEnums::Feature, DisplaySystem::Feature)
VARIANT_ENUM_CAST_EXT(DisplaySystemEnums::TTSUtteranceEvent, DisplaySystem::TTSUtteranceEvent)
VARIANT_ENUM_CAST_EXT(DisplaySystemEnums::MouseMode, DisplaySystem::MouseMode)
VARIANT_ENUM_CAST_EXT(DisplaySystemEnums::CursorShape, DisplaySystem::CursorShape)
VARIANT_ENUM_CAST_EXT(DisplaySystemEnums::VirtualKeyboardType, DisplaySystem::VirtualKeyboardType)
VARIANT_ENUM_CAST_EXT(DisplaySystemEnums::ScreenOrientation, DisplaySystem::ScreenOrientation)
VARIANT_ENUM_CAST_EXT(DisplaySystemEnums::SensorOrientation, DisplaySystem::SensorOrientation)
VARIANT_ENUM_CAST_EXT(DisplaySystemEnums::HandleType, DisplaySystem::HandleType)
VARIANT_ENUM_CAST_EXT(DisplaySystemEnums::WindowMode, DisplaySystem::WindowMode)
VARIANT_ENUM_CAST_EXT(DisplaySystemEnums::WindowFlags, DisplaySystem::WindowFlags)
VARIANT_ENUM_CAST_EXT(DisplaySystemEnums::WindowEvent, DisplaySystem::WindowEvent)
VARIANT_ENUM_CAST_EXT(DisplaySystemEnums::WindowResizeEdge, DisplaySystem::WindowResizeEdge)
VARIANT_ENUM_CAST_EXT(DisplaySystemEnums::VSyncMode, DisplaySystem::VSyncMode)
VARIANT_ENUM_CAST_EXT(DisplaySystemEnums::ProgressState, DisplaySystem::ProgressState)
VARIANT_ENUM_CAST_EXT(DisplaySystemEnums::FileDialogMode, DisplaySystem::FileDialogMode)
VARIANT_ENUM_CAST_EXT(DisplaySystemEnums::NotificationStatus, DisplaySystem::NotificationStatus)
