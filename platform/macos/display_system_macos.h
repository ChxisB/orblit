/**************************************************************************/
/*  display_system_macos.h                                                */

#pragma once

#include "display_system_macos_base.h"

#include "core/os/process_id.h"

#define FontVariation __FontVariation
#define BitMap _QDBitMap // Suppress deprecated QuickDraw definition.

#import <AppKit/AppKit.h>
#import <AppKit/NSCursor.h>
#import <ApplicationServices/ApplicationServices.h>
#import <CoreVideo/CoreVideo.h>
#import <Foundation/Foundation.h>
#import <IOKit/pwr_mgt/IOPMLib.h>

#undef BitMap
#undef FontVariation

@class OrblitWindow;
@class OrblitContentView;
@class OrblitWindowDelegate;
@class OrblitButtonView;
@class OrblitProgressView;

class InputEvent;
class InputEventWithModifiers;
class NativeMenuMacOS;

#ifdef TOOLS_ENABLED
class EmbeddedProcessMacOS;
#endif

#ifdef GLES3_ENABLED
class GLManagerLegacy_MacOS;
#ifdef ANGLE_ENABLED
class GLManagerANGLE_MacOS;
#endif
#endif

class DisplaySystemMacOS : public DisplaySystemMacOSBase {
	ORBLIT_SOFTCLASS(DisplaySystemMacOS, DisplaySystemMacOSBase);

public:
	struct KeyEvent {
		DisplaySystemEnums::WindowID window_id = DisplaySystemEnums::INVALID_WINDOW_ID;
		unsigned int macos_state = false;
		bool pressed = false;
		bool echo = false;
		bool raw = false;
		bool ime = false;
		Key keycode = Key::NONE;
		Key physical_keycode = Key::NONE;
		Key key_label = Key::NONE;
		uint32_t unicode = 0;
		KeyLocation location = KeyLocation::UNSPECIFIED;
	};

	struct WindowData {
		OrblitWindowDelegate *window_delegate;
		OrblitWindow *window_object;
		OrblitContentView *window_view;
		OrblitButtonView *window_button_view;

		Vector<Vector2> mpath;

		CGDirectDisplayID display_id = -1;

		Point2i mouse_pos;
		DisplaySystemEnums::WindowResizeEdge edge = DisplaySystemEnums::WINDOW_EDGE_MAX;

		Size2i min_size;
		Size2i max_size;
		Size2i size;
		Vector2i wb_offset = Vector2i(14, 14);

		NSRect last_frame_rect = NSMakeRect(0, 0, 0, 0);
		NSRect pre_zoom_rect = NSMakeRect(0, 0, 0, 0);

		bool im_active = false;
		Size2i im_position;

		Callable rect_changed_callback;
		Callable event_callback;
		Callable input_event_callback;
		Callable input_text_callback;
		Callable drop_files_callback;

		ObjectID instance_id;
		bool fs_transition = false;
		bool initial_size = true;

		DisplaySystemEnums::WindowID transient_parent = DisplaySystemEnums::INVALID_WINDOW_ID;
		bool exclusive = false;
		HashSet<DisplaySystemEnums::WindowID> transient_children;

		bool layered_window = false;
		bool fullscreen = false;
		bool exclusive_fullscreen = false;
		bool on_top = false;
		bool borderless = false;
		bool resize_disabled = false;
		bool no_min_btn = false;
		bool no_max_btn = false;
		bool no_focus = false;
		bool is_popup = false;
		bool mpass = false;
		bool focused = false;
		bool is_visible = true;
		bool extend_to_title = false;
		bool hide_from_capture = false;

		HDROutput hdr_output;

		Rect2i parent_safe_rect;
	};

	List<DisplaySystemEnums::WindowID> popup_list;
	uint64_t time_since_popup = 0;

	OrblitProgressView *dock_progress = nullptr;

private:
	id screen_observer = nil;

#if defined(GLES3_ENABLED)
	GLManagerLegacy_MacOS *gl_manager_legacy = nullptr;
#if defined(ANGLE_ENABLED)
	GLManagerANGLE_MacOS *gl_manager_angle = nullptr;
#endif
#endif
	String rendering_driver;

	struct WarpEvent {
		NSTimeInterval timestamp;
		NSPoint delta;
	};
	List<WarpEvent> warp_events;
	NSTimeInterval last_warp = 0;
	bool ignore_warp = false;

	Vector<KeyEvent> key_event_buffer;
	int key_event_pos = 0;

	id menu_delegate = nullptr;
	NativeMenuMacOS *native_menu = nullptr;

	void _mouse_apply_mode(DisplaySystemEnums::MouseMode in_prev_mode, DisplaySystemEnums::MouseMode in_new_mode) override;

	HDROutput &_get_hdr_output(DisplaySystemEnums::WindowID in_window_arg) override;
	const HDROutput &_get_hdr_output(DisplaySystemEnums::WindowID in_window_arg) const override;

	bool drop_events = false;
	bool in_dispatch_input_event = false;

	DisplaySystemEnums::WindowID window_mouseover_id = DisplaySystemEnums::INVALID_WINDOW_ID;
	DisplaySystemEnums::WindowID last_focused_window = DisplaySystemEnums::INVALID_WINDOW_ID;
	DisplaySystemEnums::WindowID window_id_counter = DisplaySystemEnums::MAIN_WINDOW_ID;
	float display_max_scale = 1.f;
	mutable Point2i origin;
	mutable bool displays_arrangement_dirty = true;
	bool is_resizing = false;

	NSCursor *cursors[DisplaySystemEnums::CURSOR_MAX];
	HashMap<DisplaySystemEnums::CursorShape, Vector<Variant>> cursors_cache;

	HashMap<DisplaySystemEnums::WindowID, WindowData> windows;

	struct IndicatorData {
		id delegate;
		id item;
	};

	DisplaySystemEnums::IndicatorID indicator_id_counter = 0;
	HashMap<DisplaySystemEnums::IndicatorID, IndicatorData> indicators;

	Callable help_search_callback;
	Callable help_action_callback;

	struct MenuCall {
		Variant tag;
		Callable callback;
	};
	List<MenuCall> deferred_menu_calls;

	DisplaySystemEnums::WindowID _create_window(DisplaySystemEnums::WindowMode in_mode, DisplaySystemEnums::VSyncMode in_vsync_mode, const Rect2i &in_rect_arg);
	void _update_window_style(WindowData in_wd, DisplaySystemEnums::WindowID in_window_arg);

	void _update_displays_arrangement() const;
	Point2i _get_native_screen_position(int in_screen) const;
	static void _displays_arrangement_changed(CGDirectDisplayID display_id, CGDisplayChangeSummaryFlags flags, void *user_info);

	static void _dispatch_input_events(const Ref<InputEvent> &in_event);
	void _dispatch_input_event(const Ref<InputEvent> &in_event);
	void _push_input(const Ref<InputEvent> &in_event);
	void _process_key_events();

	static NSCursor *_cursor_from_selector(SEL in_selector, SEL in_fallback = nil);

	Error _file_dialog_with_options_show(const String &in_title, const String &in_current_directory, const String &in_root, const String &in_filename, bool in_show_hidden, DisplaySystemEnums::FileDialogMode in_mode, const Vector<String> &in_filters, const TypedArray<Dictionary> &in_options, const Callable &in_callback, bool in_options_in_cb, DisplaySystemEnums::WindowID in_window_id);

#ifdef TOOLS_ENABLED
	struct EmbeddedProcessData {
		EmbeddedProcessMacOS *process = nullptr;
		WindowData *wd = nullptr;
		CALayer *layer_host = nil;
	};
	HashMap<ProcessID, EmbeddedProcessData> embedded_processes;
#endif
	void _window_update_display_id(WindowData *in_wd);

public:
	void menu_callback(id in_sender);

	virtual bool has_window(DisplaySystemEnums::WindowID in_window_arg) const override;
	WindowData &get_window(DisplaySystemEnums::WindowID in_window_arg);

	NSImage *_convert_to_nsimg(Ref<Image> &in_image_arg) const;
	Point2i _get_screens_origin() const;

	void set_menu_delegate(NSMenu *in_menu);

	void send_event(NSEvent *in_event);
	void send_window_event(const WindowData &in_wd, DisplaySystemEnums::WindowEvent in_event) const;
	virtual void send_window_event_by_id(DisplaySystemEnums::WindowEvent in_event, DisplaySystemEnums::WindowID in_id_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const override;
	void release_pressed_events();
	void sync_mouse_state();
	void get_key_modifier_state(unsigned int in_macos_state, Ref<InputEventWithModifiers> out_state_arg) const;
	void update_mouse_pos(WindowData &in_wd, NSPoint in_location_in_window);
	void push_to_key_event_buffer(const KeyEvent &in_event);
	void pop_last_key_event();
	void set_last_focused_window(DisplaySystemEnums::WindowID in_window_arg);
	bool mouse_process_popups(bool in_close = false);
	void popup_open(DisplaySystemEnums::WindowID in_window_arg);
	void popup_close(DisplaySystemEnums::WindowID in_window_arg);
	void set_is_resizing(bool in_is_resizing);
	bool get_is_resizing() const;
	void reparent_check(DisplaySystemEnums::WindowID in_window_arg);
	DisplaySystemEnums::WindowID _get_focused_window_or_popup() const;
	void mouse_enter_window(DisplaySystemEnums::WindowID in_window_arg);
	void mouse_exit_window(DisplaySystemEnums::WindowID in_window_arg);
	DisplaySystemEnums::WindowID get_mouseover_window() const { return window_mouseover_id; }
	void update_presentation_mode();

	bool is_always_on_top_recursive(DisplaySystemEnums::WindowID in_window_arg) const;

	/**
	 * Get the display ID of a window.
	 */
	uint32_t window_get_display_id(DisplaySystemEnums::WindowID in_window_arg) const;
	void window_destroy(DisplaySystemEnums::WindowID in_window_arg);
	void window_resize(DisplaySystemEnums::WindowID in_window_arg, int in_width_arg, int in_height_arg);
	void window_set_custom_window_buttons(WindowData &in_wd, bool in_enabled);
	void set_window_per_pixel_transparency_enabled(bool in_enabled, DisplaySystemEnums::WindowID in_window_arg);

	virtual bool has_feature(DisplaySystemEnums::Feature in_feature) const override;
	virtual String get_name() const override;

	virtual void help_set_search_callbacks(const Callable &in_search_callback = Callable(), const Callable &in_action_callback = Callable()) override;
	Callable _help_get_search_callback() const;
	Callable _help_get_action_callback() const;

	virtual Error dialog_show(String in_title, String in_description, Vector<String> in_buttons, const Callable &in_callback) override;
	virtual Error dialog_input_text(String in_title, String in_description, String in_partial, const Callable &in_callback) override;

	virtual Error file_dialog_show(const String &in_title, const String &in_current_directory, const String &in_filename, bool in_show_hidden, DisplaySystemEnums::FileDialogMode in_mode, const Vector<String> &in_filters, const Callable &in_callback, DisplaySystemEnums::WindowID in_window_id) override;
	virtual Error file_dialog_with_options_show(const String &in_title, const String &in_current_directory, const String &in_root, const String &in_filename, bool in_show_hidden, DisplaySystemEnums::FileDialogMode in_mode, const Vector<String> &in_filters, const TypedArray<Dictionary> &in_options, const Callable &in_callback, DisplaySystemEnums::WindowID in_window_id) override;

	bool update_mouse_wrap(WindowData &in_wd, NSPoint &out_delta_arg, NSPoint &out_mpos, NSTimeInterval in_timestamp);
	virtual void warp_mouse(const Point2i &in_position) override;
	virtual Point2i mouse_get_position() const override;
	virtual BitField<MouseButtonMask> mouse_get_button_state() const override;

	virtual TypedArray<Rect2> get_display_cutouts(int in_screen = DisplaySystemEnums::SCREEN_OF_MAIN_WINDOW) const override;
	virtual Rect2i get_display_safe_area(int in_screen = DisplaySystemEnums::SCREEN_OF_MAIN_WINDOW) const override;

	virtual int get_screen_count() const override;
	virtual int get_keyboard_focus_screen() const override;
	virtual Point2i screen_get_position(int in_screen = DisplaySystemEnums::SCREEN_OF_MAIN_WINDOW) const override;
	virtual Size2i screen_get_size(int in_screen = DisplaySystemEnums::SCREEN_OF_MAIN_WINDOW) const override;
	virtual int screen_get_dpi(int in_screen = DisplaySystemEnums::SCREEN_OF_MAIN_WINDOW) const override;
	virtual float screen_get_scale(int in_screen = DisplaySystemEnums::SCREEN_OF_MAIN_WINDOW) const override;
	virtual float screen_get_max_scale() const override;
	virtual Rect2i screen_get_usable_rect(int in_screen = DisplaySystemEnums::SCREEN_OF_MAIN_WINDOW) const override;
	virtual Color screen_get_pixel(const Point2i &in_position) const override;
	virtual Ref<Image> screen_get_image(int in_screen = DisplaySystemEnums::SCREEN_OF_MAIN_WINDOW) const override;
	virtual Ref<Image> screen_get_image_rect(const Rect2i &in_rect_arg) const override;
	virtual Vector<int> get_window_list() const override;

	virtual DisplaySystemEnums::WindowID create_sub_window(DisplaySystemEnums::WindowMode in_mode, DisplaySystemEnums::VSyncMode in_vsync_mode, uint32_t in_flags_arg, const Rect2i &in_rect_arg = Rect2i(), bool in_exclusive = false, DisplaySystemEnums::WindowID in_transient_parent = DisplaySystemEnums::INVALID_WINDOW_ID) override;
	virtual void show_window(DisplaySystemEnums::WindowID in_id_arg) override;
	virtual void delete_sub_window(DisplaySystemEnums::WindowID in_id_arg) override;

	virtual DisplaySystemEnums::WindowID window_get_active_popup() const override;
	virtual void window_set_popup_safe_rect(DisplaySystemEnums::WindowID in_window_arg, const Rect2i &in_rect_arg) override;
	virtual Rect2i window_get_popup_safe_rect(DisplaySystemEnums::WindowID in_window_arg) const override;

	virtual void window_set_rect_changed_callback(const Callable &in_callable, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override;
	virtual void window_set_window_event_callback(const Callable &in_callable, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override;
	virtual void window_set_input_event_callback(const Callable &in_callable, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override;
	virtual void window_set_input_text_callback(const Callable &in_callable, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override;
	virtual void window_set_drop_files_callback(const Callable &in_callable, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override;

	virtual void window_set_title(const String &in_title, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override;
	virtual Size2i window_get_title_size(const String &in_title, DisplaySystemEnums::WindowID in_window_arg) const override;
	virtual void window_set_mouse_passthrough(const Vector<Vector2> &in_region_arg, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override;

	virtual int window_get_current_screen(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const override;
	virtual void window_set_current_screen(int in_screen, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override;

	virtual Point2i window_get_position(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const override;
	virtual Point2i window_get_position_with_decorations(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const override;
	virtual void window_set_position(const Point2i &in_position, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override;

	virtual void window_set_transient(DisplaySystemEnums::WindowID in_window_arg, DisplaySystemEnums::WindowID in_parent) override;
	virtual void window_set_exclusive(DisplaySystemEnums::WindowID in_window_arg, bool in_exclusive) override;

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
	virtual void window_set_taskbar_progress_value(float in_value, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override;
	virtual void window_set_taskbar_progress_state(DisplaySystemEnums::ProgressState in_state_arg, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override;
	virtual void window_move_to_foreground(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override;
	virtual bool window_is_focused(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const override;

	virtual DisplaySystemEnums::WindowID get_focused_window() const override;

	virtual bool window_can_draw(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const override;

	virtual bool can_any_window_draw() const override;

	virtual void window_set_ime_active(const bool in_active, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override;
	virtual void window_set_ime_position(const Point2i &in_pos_arg, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override;

	virtual DisplaySystemEnums::WindowID get_window_at_screen_position(const Point2i &in_position) const override;

	virtual int64_t window_get_native_handle(DisplaySystemEnums::HandleType in_handle_type, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const override;

	virtual void window_attach_instance_id(ObjectID in_instance, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override;
	virtual ObjectID window_get_attached_instance_id(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const override;
	virtual void gl_window_make_current(DisplaySystemEnums::WindowID in_window_id) override;

	virtual void window_set_vsync_mode(DisplaySystemEnums::VSyncMode in_vsync_mode, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override;
	virtual DisplaySystemEnums::VSyncMode window_get_vsync_mode(DisplaySystemEnums::WindowID in_vsync_mode) const override;

public:
	void update_screen_parameters();

	virtual bool window_maximize_on_title_dbl_click() const override;
	virtual bool window_minimize_on_title_dbl_click() const override;

	virtual void window_start_drag(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override;
	virtual void window_start_resize(DisplaySystemEnums::WindowResizeEdge in_edge, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override;

	virtual void window_set_window_buttons_offset(const Vector2i &in_offset_arg, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override;
	virtual Vector3i window_get_safe_title_margins(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const override;

	void cursor_update_shape();
	virtual void cursor_set_shape(DisplaySystemEnums::CursorShape in_shape) override;
	virtual void cursor_set_custom_image(const Ref<Resource> &in_cursor, DisplaySystemEnums::CursorShape in_shape = DisplaySystemEnums::CURSOR_ARROW, const Vector2 &in_hotspot = Vector2()) override;

	virtual bool get_swap_cancel_ok() override;

	virtual void enable_for_stealing_focus(ProcessID pid) override;
#ifdef TOOLS_ENABLED
	Error embed_process_update(DisplaySystemEnums::WindowID in_window_arg, EmbeddedProcessMacOS *in_process);
	virtual Error request_close_embedded_process(ProcessID in_pid) override;
	virtual Error remove_embedded_process(ProcessID in_pid) override;
#endif

	void _process_events(bool in_pump);
	virtual void process_events() override;
	virtual void force_process_and_drop_events() override;

	virtual void release_rendering_thread() override;
	virtual void swap_buffers() override;

	virtual void set_native_icon(const String &in_filename) override;
	virtual void set_icon(const Ref<Image> &in_icon) override;

	virtual DisplaySystemEnums::IndicatorID create_status_indicator(const Ref<Texture2D> &in_icon, const String &in_tooltip, const Callable &in_callback) override;
	virtual void status_indicator_set_icon(DisplaySystemEnums::IndicatorID in_id_arg, const Ref<Texture2D> &in_icon) override;
	virtual void status_indicator_set_tooltip(DisplaySystemEnums::IndicatorID in_id_arg, const String &in_tooltip) override;
	virtual void status_indicator_set_menu(DisplaySystemEnums::IndicatorID in_id_arg, const RID &in_menu_rid) override;
	virtual void status_indicator_set_callback(DisplaySystemEnums::IndicatorID in_id_arg, const Callable &in_callback) override;
	virtual Rect2 status_indicator_get_rect(DisplaySystemEnums::IndicatorID in_id_arg) const override;
	virtual void delete_status_indicator(DisplaySystemEnums::IndicatorID in_id_arg) override;

	virtual bool is_window_transparency_available() const override;

	void window_get_edr_values(DisplaySystemEnums::WindowID in_window_arg, CGFloat *out_max_potential_edr_value, CGFloat *out_max_edr_value) const override;

	static DisplaySystem *create_func(const String &in_rendering_driver, DisplaySystemEnums::WindowMode in_mode, DisplaySystemEnums::VSyncMode in_vsync_mode, uint32_t in_flags_arg, const Vector2i *in_position, const Vector2i &in_resolution, int in_screen, DisplaySystemEnums::Context in_context_arg, int64_t in_parent_window, Error &out_error_arg);
	static Vector<String> get_rendering_drivers_func();

	static void register_macos_driver();

	DisplaySystemMacOS(const String &in_rendering_driver, DisplaySystemEnums::WindowMode in_mode, DisplaySystemEnums::VSyncMode in_vsync_mode, uint32_t in_flags_arg, const Vector2i *in_position, const Vector2i &in_resolution, int in_screen, DisplaySystemEnums::Context in_context_arg, int64_t in_parent_window, Error &out_error_arg);
	~DisplaySystemMacOS();
};
