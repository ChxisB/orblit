/**************************************************************************/
/*  display_system_x11.h                                                  */

#pragma once

#ifdef X11_ENABLED

#include "core/containers/local_vector.h"
#include "core/input/input_enums.h"
#include "core/os/mutex.h"
#include "core/os/process_id.h"
#include "core/os/thread.h"
#include "core/os/thread_safe.h"
#include "systems/display/display_system.h"

#ifdef SOWRAP_ENABLED
#include "x11/dynwrappers/xcursor-so_wrap.h"
#include "x11/dynwrappers/xinput2-so_wrap.h"
#include "x11/dynwrappers/xlib-so_wrap.h"
#include "x11/dynwrappers/xrandr-so_wrap.h"

#ifdef XKB_ENABLED
#include "xkbcommon-so_wrap.h"
#endif
#else // !SOWRAP_ENABLED
#include <X11/Xcursor/Xcursor.h>
#include <X11/Xlib.h>
#include <X11/extensions/XInput2.h>
#include <X11/extensions/Xrandr.h>

#ifdef XKB_ENABLED
#include <xkbcommon/xkbcommon-compose.h>
#include <xkbcommon/xkbcommon.h>
#endif
#endif

#undef CursorShape // Xlib macro conflicting with our type.

class InputEvent;
class InputEventWithModifiers;
class NativeMenu;

#ifdef RD_ENABLED
class RenderingDevice;
class RenderingContextDriver;
#endif

#ifdef GLES3_ENABLED
class GLManager_X11;
class GLManagerEGL_X11;
#endif

#ifdef DBUS_ENABLED
class FreeDesktopPortalDesktop;
class FreeDesktopAtSPIMonitor;
class FreeDesktopScreenSaver;
#endif

#ifdef SPEECHD_ENABLED
class TTS_Linux;
#endif

typedef struct _xrr_monitor_info {
	Atom name;
	Bool primary = false;
	Bool automatic = false;
	int noutput = 0;
	int x = 0;
	int y = 0;
	int width = 0;
	int height = 0;
	int mwidth = 0;
	int mheight = 0;
	RROutput *outputs = nullptr;
} xrr_monitor_info;

class DisplaySystemX11 : public DisplaySystem {
	ORBLIT_SOFTCLASS(DisplaySystemX11, DisplaySystem);

	_THREAD_SAFE_CLASS_

	Atom wm_delete = None;
	Atom xdnd_enter = None;
	Atom xdnd_position = None;
	Atom xdnd_status = None;
	Atom xdnd_action_copy = None;
	Atom xdnd_drop = None;
	Atom xdnd_finished = None;
	Atom xdnd_selection = None;
	Atom xdnd_aware = None;
	Atom requested = None;
	int xdnd_version = 5;

#if defined(GLES3_ENABLED)
	GLManager_X11 *gl_manager = nullptr;
	GLManagerEGL_X11 *gl_manager_egl = nullptr;
#endif
#if defined(RD_ENABLED)
	RenderingContextDriver *rendering_context = nullptr;
	RenderingDevice *rendering_device = nullptr;
#endif

#if defined(DBUS_ENABLED)
	FreeDesktopScreenSaver *screensaver = nullptr;
	bool keep_screen_on = false;
#endif

#ifdef SPEECHD_ENABLED
	TTS_Linux *tts = nullptr;
#endif
	NativeMenu *native_menu = nullptr;

#if defined(DBUS_ENABLED)
	FreeDesktopPortalDesktop *portal_desktop = nullptr;
	FreeDesktopAtSPIMonitor *atspi_monitor = nullptr;
#endif

	struct WindowData {
		Window x11_window = None;
		Window x11_xim_window = None;
		::XIC xic = nullptr;
		bool ime_active = false;
		bool ime_in_progress = false;
		bool ime_suppress_next_keyup = false;
#ifdef XKB_ENABLED
		xkb_compose_state *xkb_state = nullptr;
#endif
		Ref<Image> icon;
		bool icon_set = false;

		Size2i min_size;
		Size2i max_size;
		Point2i position;
		Size2i size;
		Callable rect_changed_callback;
		Callable event_callback;
		Callable input_event_callback;
		Callable input_text_callback;
		Callable drop_files_callback;

		Vector<Vector2> mpath;

		DisplaySystemEnums::WindowID transient_parent = DisplaySystemEnums::INVALID_WINDOW_ID;
		HashSet<DisplaySystemEnums::WindowID> transient_children;

		ObjectID instance_id;

		bool no_focus = false;

		//better to guess on the fly, given WM can change it
		//DisplaySystemEnums::WindowMode mode;
		bool fullscreen = false; //OS can't exit from this mode
		bool exclusive_fullscreen = false;
		bool on_top = false;
		bool borderless = false;
		bool resize_disabled = false;
		bool no_min_btn = false;
		bool no_max_btn = false;
		bool focused = true;
		bool minimized = false;
		bool maximized = false;
		bool is_popup = false;
		bool layered_window = false;
		bool mpass = false;

		Window embed_parent = 0;

		Rect2i parent_safe_rect;

		unsigned int focus_order = 0;
	};

	Point2i im_selection;
	String im_text;

#ifdef XKB_ENABLED
	bool xkb_loaded_v05p = false;
	bool xkb_loaded_v08p = false;
	xkb_context *xkb_ctx = nullptr;
	xkb_compose_table *dead_tbl = nullptr;
#endif

	HashMap<DisplaySystemEnums::WindowID, WindowData> windows;

	unsigned int last_mouse_monitor_mask = 0;
	uint64_t time_since_popup = 0;

	List<DisplaySystemEnums::WindowID> popup_list;

	DisplaySystemEnums::WindowID window_mouseover_id = DisplaySystemEnums::INVALID_WINDOW_ID;
	DisplaySystemEnums::WindowID last_focused_window = DisplaySystemEnums::INVALID_WINDOW_ID;

	DisplaySystemEnums::WindowID window_id_counter = DisplaySystemEnums::MAIN_WINDOW_ID;
	void _create_xic(WindowData &wd);
	DisplaySystemEnums::WindowID _create_window(DisplaySystemEnums::WindowMode in_mode, DisplaySystemEnums::VSyncMode in_vsync_mode, uint32_t in_flags_arg, const Rect2i &in_rect_arg, Window in_parent_window);

	String internal_clipboard;
	String internal_clipboard_primary;
	Window xdnd_source_window = 0;
	::Display *x11_display = nullptr;
	char *xmbstring = nullptr;
	int xmblen = 0;
	unsigned long last_timestamp = 0;
	::Time last_keyrelease_time = 0;
	::XIM xim = nullptr;
	::XIMStyle xim_style = 0;
	bool warn_xim_just_stopped = true;

	static int _xim_preedit_start_callback(::XIM xim, ::XPointer client_data,
			::XPointer call_data);
	static void _xim_preedit_done_callback(::XIM xim, ::XPointer client_data,
			::XPointer call_data);
	static void _xim_preedit_draw_callback(::XIM xim, ::XPointer client_data,
			::XIMPreeditDrawCallbackStruct *call_data);
	static void _xim_preedit_caret_callback(::XIM xim, ::XPointer client_data,
			::XIMPreeditCaretCallbackStruct *call_data);
	static void _xim_destroy_callback(::XIM im, ::XPointer client_data,
			::XPointer call_data);
	static void _xim_instantiate_callback(::Display *display, ::XPointer client_data,
			::XPointer call_data);

	Point2i last_mouse_pos;
	bool last_mouse_pos_valid = false;
	Point2i last_click_pos = Point2i(-100, -100);
	uint64_t last_click_ms = 0;
	MouseButton last_click_button_index = MouseButton::NONE;
	bool app_focused = false;
	uint64_t time_since_no_focus = 0;

	struct {
		int opcode = 0;
		Vector<int> touch_devices;
		HashMap<int, Vector2> absolute_devices;
		HashMap<int, Vector2> pen_pressure_range;
		HashMap<int, Vector2> pen_tilt_x_range;
		HashMap<int, Vector2> pen_tilt_y_range;
		HashMap<int, bool> pen_inverted_devices;
		HashMap<int, Vector2> state;
		double pressure = 0.0;
		bool pressure_supported = false;
		bool pen_inverted = false;
		Vector2 tilt;
		Vector2 mouse_pos_to_filter;
		Vector2 relative_motion;
		Vector2 raw_pos;
		Vector2 old_raw_pos;
		::Time last_relative_time = 0;
	} xi;

	Ref<Image> icon;
	void _update_window_icon(WindowData &in_wd);

	static bool g_set_icon_error;
	static int set_icon_errorhandler(Display *dpy, XErrorEvent *ev);

	bool _refresh_device_info();

	Rect2i _screen_get_rect(int in_screen) const;

	void _get_key_modifier_state(unsigned int in_x11_state, Ref<InputEventWithModifiers> state);
	void _flush_mouse_motion();

	DisplaySystemEnums::MouseMode mouse_mode = DisplaySystemEnums::MOUSE_MODE_VISIBLE;
	DisplaySystemEnums::MouseMode mouse_mode_base = DisplaySystemEnums::MOUSE_MODE_VISIBLE;
	DisplaySystemEnums::MouseMode mouse_mode_override = DisplaySystemEnums::MOUSE_MODE_VISIBLE;
	bool mouse_mode_override_enabled = false;
	void _mouse_update_mode();

	Point2i center;

	void _handle_key_event(DisplaySystemEnums::WindowID in_window_arg, XKeyEvent *in_event, LocalVector<XEvent> &in_events, uint32_t &in_event_index, bool in_echo = false);

	Atom _process_selection_request_target(Atom in_target, Window in_requestor, Atom in_property, Atom in_selection) const;
	void _handle_selection_request_event(XSelectionRequestEvent *in_event) const;
	void _update_window_mouse_passthrough(DisplaySystemEnums::WindowID in_window_arg);

	String _clipboard_get_impl(Atom in_source, Window x11_window, Atom target) const;
	String _clipboard_get(Atom in_source, Window x11_window) const;
	Atom _clipboard_get_image_target(Atom in_source, Window x11_window) const;
	void _clipboard_transfer_ownership(Atom in_source, Window x11_window) const;

	bool do_mouse_warp = false;

	const char *cursor_theme = nullptr;
	int cursor_size = 0;
	XcursorImage *cursor_img[DisplaySystemEnums::CURSOR_MAX] = {};
	Cursor cursors[DisplaySystemEnums::CURSOR_MAX] = {};
	Cursor null_cursor = None;
	DisplaySystemEnums::CursorShape current_cursor = DisplaySystemEnums::CURSOR_ARROW;
	HashMap<DisplaySystemEnums::CursorShape, Vector<Variant>> cursors_cache;

	String rendering_driver;
	void set_wm_fullscreen(bool in_enabled);
	void set_wm_above(bool in_enabled);

	typedef xrr_monitor_info *(*xrr_get_monitors_t)(Display *dpy, Window window, Bool get_active, int *nmonitors);
	typedef void (*xrr_free_monitors_t)(xrr_monitor_info *monitors);
	xrr_get_monitors_t xrr_get_monitors = nullptr;
	xrr_free_monitors_t xrr_free_monitors = nullptr;
	void *xrandr_handle = nullptr;
	bool xrandr_ext_ok = true;
	bool xinerama_ext_ok = true;
	bool xshaped_ext_ok = true;
	bool xwayland = false;
	bool kde5_embed_workaround = false; // Workaround embedded game visibility on KDE 5 (GH-102043).

	struct Property {
		unsigned char *data = nullptr;
		int format = 0;
		int nitems = 0;
		Atom type = None;
	};
	static Property _read_property(Display *in_display, Window in_window_arg, Atom in_property);

	void _update_real_mouse_position(const WindowData &wd);
	bool _window_maximize_check(DisplaySystemEnums::WindowID in_window_arg, const char *in_atom_name) const;
	bool _window_fullscreen_check(DisplaySystemEnums::WindowID in_window_arg) const;
	bool _window_minimize_check(DisplaySystemEnums::WindowID in_window_arg) const;
	void _validate_fullscreen_on_map(DisplaySystemEnums::WindowID in_window_arg);
	void _update_size_hints(DisplaySystemEnums::WindowID in_window_arg);
	void _update_motif_wm_hints(DisplaySystemEnums::WindowID in_window_arg);
	void _update_wm_state_hints(DisplaySystemEnums::WindowID in_window_arg);
	void _set_wm_fullscreen(DisplaySystemEnums::WindowID in_window_arg, bool in_enabled, bool in_exclusive);
	void _set_wm_maximized(DisplaySystemEnums::WindowID in_window_arg, bool in_enabled);
	void _set_wm_minimized(DisplaySystemEnums::WindowID in_window_arg, bool in_enabled);

	void _update_context(WindowData &wd);

	DisplaySystemEnums::Context context = DisplaySystemEnums::CONTEXT_ENGINE;
	bool swap_cancel_ok = false;

	DisplaySystemEnums::WindowID _get_focused_window_or_popup() const;
	bool _window_focus_check();

	void _send_window_event(const WindowData &wd, DisplaySystemEnums::WindowEvent in_event);
	static void _dispatch_input_events(const Ref<InputEvent> &in_event);
	void _dispatch_input_event(const Ref<InputEvent> &in_event);
	void _set_input_focus(Window in_window_arg, int in_revert_to);

	mutable Mutex events_mutex;
	Thread events_thread;
	SafeFlag events_thread_done;
	LocalVector<XEvent> polled_events;
	static void _poll_events_thread(void *ud);
	bool _wait_for_events(int timeout_seconds = 1, int timeout_microseconds = 0) const;
	void _poll_events();
	void _check_pending_events(LocalVector<XEvent> &out_events);

	static Bool _predicate_all_events(Display *display, XEvent *event, XPointer arg);
	static Bool _predicate_clipboard_selection(Display *display, XEvent *event, XPointer arg);
	static Bool _predicate_clipboard_incr(Display *display, XEvent *event, XPointer arg);
	static Bool _predicate_clipboard_save_targets(Display *display, XEvent *event, XPointer arg);

	struct EmbeddedProcessData {
		Window process_window = 0;
		bool visible = true;
	};
	HashMap<ProcessID, EmbeddedProcessData *> embedded_processes;

	Point2i _get_window_position(Window in_window_arg) const;
	Rect2i _get_window_rect(Window in_window_arg) const;
	void _set_external_window_settings(Window in_window_arg, Window in_parent_transient, DisplaySystemEnums::WindowMode in_mode, uint32_t in_flags_arg, const Rect2i &in_rect_arg);
	void _set_window_taskbar_pager_enabled(Window in_window_arg, bool in_enabled);
	Rect2i _screens_get_full_rect() const;

	void initialize_tts() const;

protected:
	void _window_changed(XEvent *event);

public:
	bool mouse_process_popups();
	void popup_open(DisplaySystemEnums::WindowID in_window_arg);
	void popup_close(DisplaySystemEnums::WindowID in_window_arg);

	virtual bool has_feature(DisplaySystemEnums::Feature in_feature) const override;
	virtual String get_name() const override;

#ifdef SPEECHD_ENABLED
	virtual bool tts_is_speaking() const override;
	virtual bool tts_is_paused() const override;
	virtual TypedArray<Dictionary> tts_get_voices() const override;

	virtual void tts_speak(const String &in_text, const String &in_voice, int in_volume = 50, float in_pitch = 1.f, float in_rate = 1.f, int64_t in_utterance_id = 0, bool in_interrupt = false) override;
	virtual void tts_pause() override;
	virtual void tts_resume() override;
	virtual void tts_stop() override;
#endif

#if defined(DBUS_ENABLED)
	virtual bool is_dark_mode_supported() const override;
	virtual bool is_dark_mode() const override;
	virtual Color get_accent_color() const override;
	virtual void set_system_theme_change_callback(const Callable &in_callable) override;

	virtual Error file_dialog_show(const String &in_title, const String &in_current_directory, const String &in_filename, bool in_show_hidden, DisplaySystemEnums::FileDialogMode in_mode, const Vector<String> &in_filters, const Callable &in_callback, DisplaySystemEnums::WindowID in_window_id) override;
	virtual Error file_dialog_with_options_show(const String &in_title, const String &in_current_directory, const String &in_root, const String &in_filename, bool in_show_hidden, DisplaySystemEnums::FileDialogMode in_mode, const Vector<String> &in_filters, const TypedArray<Dictionary> &in_options, const Callable &in_callback, DisplaySystemEnums::WindowID in_window_id) override;
#endif

	virtual void beep() const override;

	virtual void mouse_set_mode(DisplaySystemEnums::MouseMode in_mode) override;
	virtual DisplaySystemEnums::MouseMode mouse_get_mode() const override;
	virtual void mouse_set_mode_override(DisplaySystemEnums::MouseMode in_mode) override;
	virtual DisplaySystemEnums::MouseMode mouse_get_mode_override() const override;
	virtual void mouse_set_mode_override_enabled(bool in_override_enabled) override;
	virtual bool mouse_is_mode_override_enabled() const override;

	virtual void warp_mouse(const Point2i &in_position) override;
	virtual Point2i mouse_get_position() const override;
	virtual BitField<MouseButtonMask> mouse_get_button_state() const override;

	virtual void clipboard_set(const String &in_text) override;
	virtual String clipboard_get() const override;
	virtual Ref<Image> clipboard_get_image() const override;
	virtual bool clipboard_has_image() const override;
	virtual void clipboard_set_primary(const String &in_text) override;
	virtual String clipboard_get_primary() const override;

	virtual int get_screen_count() const override;
	virtual int get_primary_screen() const override;
	virtual int get_keyboard_focus_screen() const override;
	virtual Point2i screen_get_position(int in_screen = DisplaySystemEnums::SCREEN_OF_MAIN_WINDOW) const override;
	virtual Size2i screen_get_size(int in_screen = DisplaySystemEnums::SCREEN_OF_MAIN_WINDOW) const override;
	virtual Rect2i screen_get_usable_rect(int in_screen = DisplaySystemEnums::SCREEN_OF_MAIN_WINDOW) const override;
	virtual int screen_get_dpi(int in_screen = DisplaySystemEnums::SCREEN_OF_MAIN_WINDOW) const override;
	virtual float screen_get_scale(int in_screen = DisplaySystemEnums::SCREEN_OF_MAIN_WINDOW) const override;
	virtual float screen_get_refresh_rate(int in_screen = DisplaySystemEnums::SCREEN_OF_MAIN_WINDOW) const override;
	virtual Color screen_get_pixel(const Point2i &in_position) const override;
	virtual Ref<Image> screen_get_image(int in_screen = DisplaySystemEnums::SCREEN_OF_MAIN_WINDOW) const override;

#if defined(DBUS_ENABLED)
	virtual void screen_set_keep_on(bool in_enable) override;
	virtual bool screen_is_kept_on() const override;
#endif

	virtual Vector<DisplaySystemEnums::WindowID> get_window_list() const override;

	virtual DisplaySystemEnums::WindowID create_sub_window(DisplaySystemEnums::WindowMode in_mode, DisplaySystemEnums::VSyncMode in_vsync_mode, uint32_t in_flags_arg, const Rect2i &in_rect_arg = Rect2i(), bool in_exclusive = false, DisplaySystemEnums::WindowID in_transient_parent = DisplaySystemEnums::INVALID_WINDOW_ID) override;
	virtual void show_window(DisplaySystemEnums::WindowID in_id_arg) override;
	virtual void delete_sub_window(DisplaySystemEnums::WindowID in_id_arg) override;

	virtual DisplaySystemEnums::WindowID window_get_active_popup() const override;
	virtual void window_set_popup_safe_rect(DisplaySystemEnums::WindowID in_window_arg, const Rect2i &in_rect_arg) override;
	virtual Rect2i window_get_popup_safe_rect(DisplaySystemEnums::WindowID in_window_arg) const override;

	virtual DisplaySystemEnums::WindowID get_window_at_screen_position(const Point2i &in_position) const override;

	virtual int64_t window_get_native_handle(DisplaySystemEnums::HandleType in_handle_type, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const override;

	virtual void window_attach_instance_id(ObjectID in_instance, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override;
	virtual ObjectID window_get_attached_instance_id(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const override;

	virtual void window_set_title(const String &in_title, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override;
	virtual void window_set_mouse_passthrough(const Vector<Vector2> &in_region_arg, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override;

	virtual void window_set_rect_changed_callback(const Callable &in_callable, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override;
	virtual void window_set_window_event_callback(const Callable &in_callable, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override;
	virtual void window_set_input_event_callback(const Callable &in_callable, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override;
	virtual void window_set_input_text_callback(const Callable &in_callable, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override;
	virtual void window_set_drop_files_callback(const Callable &in_callable, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override;

	virtual int window_get_current_screen(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const override;
	virtual void window_set_current_screen(int in_screen, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override;

	virtual Point2i window_get_position(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const override;
	virtual Point2i window_get_position_with_decorations(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const override;
	virtual void window_set_position(const Point2i &in_position, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override;

	virtual void window_set_max_size(const Size2i in_size_arg, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override;
	virtual Size2i window_get_max_size(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const override;
	virtual void gl_window_make_current(DisplaySystemEnums::WindowID in_window_id) override;

	virtual void window_set_transient(DisplaySystemEnums::WindowID in_window_arg, DisplaySystemEnums::WindowID in_parent) override;

	virtual void window_set_min_size(const Size2i in_size_arg, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override;
	virtual Size2i window_get_min_size(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const override;

	virtual void window_set_size(const Size2i in_size_arg, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override;
	virtual Size2i window_get_size(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const override;
	virtual Size2i window_get_size_with_decorations(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const override;

	virtual void window_set_mode(DisplaySystemEnums::WindowMode in_mode, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override;
	virtual DisplaySystemEnums::WindowMode window_get_mode(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const override;

	virtual void window_set_icon(const Ref<Image> &in_icon, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override;

	virtual bool window_is_maximize_allowed(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const override;

	virtual void window_set_flag(DisplaySystemEnums::WindowFlags p_flag, bool in_enabled, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override;
	virtual bool window_get_flag(DisplaySystemEnums::WindowFlags p_flag, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const override;

	virtual void window_request_attention(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override;

	virtual void window_move_to_foreground(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override;
	virtual bool window_is_focused(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const override;

	virtual DisplaySystemEnums::WindowID get_focused_window() const override;

	virtual bool window_can_draw(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const override;

	virtual bool can_any_window_draw() const override;

	virtual void window_set_ime_active(const bool in_active, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override;
	virtual void window_set_ime_position(const Point2i &in_pos_arg, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override;

	virtual int accessibility_should_increase_contrast() const override;
	virtual int accessibility_screen_reader_active() const override;

	virtual Point2i ime_get_selection() const override;
	virtual String ime_get_text() const override;

	virtual void window_set_vsync_mode(DisplaySystemEnums::VSyncMode in_vsync_mode, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override;
	virtual DisplaySystemEnums::VSyncMode window_get_vsync_mode(DisplaySystemEnums::WindowID in_vsync_mode) const override;

	virtual void window_start_drag(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override;
	virtual void window_start_resize(DisplaySystemEnums::WindowResizeEdge in_edge, DisplaySystemEnums::WindowID in_window_arg) override;

	virtual Error embed_process(DisplaySystemEnums::WindowID in_window_arg, ProcessID in_pid, const Rect2i &in_rect_arg, bool in_visible, bool in_grab_focus) override;
	virtual Error request_close_embedded_process(ProcessID in_pid) override;
	virtual Error remove_embedded_process(ProcessID in_pid) override;
	virtual ProcessID get_focused_process_id() override;

	virtual void cursor_set_shape(DisplaySystemEnums::CursorShape in_shape) override;
	virtual DisplaySystemEnums::CursorShape cursor_get_shape() const override;
	virtual void cursor_set_custom_image(const Ref<Resource> &in_cursor, DisplaySystemEnums::CursorShape in_shape, const Vector2 &in_hotspot) override;

	virtual bool get_swap_cancel_ok() override;

	virtual int keyboard_get_layout_count() const override;
	virtual int keyboard_get_current_layout() const override;
	virtual void keyboard_set_current_layout(int in_index) override;
	virtual String keyboard_get_layout_language(int in_index) const override;
	virtual String keyboard_get_layout_name(int in_index) const override;
	virtual Key keyboard_get_keycode_from_physical(Key in_keycode) const override;
	virtual Key keyboard_get_label_from_physical(Key in_keycode) const override;

	virtual bool color_picker(const Callable &in_callback) override;

	virtual void process_events() override;

	virtual void release_rendering_thread() override;
	virtual void swap_buffers() override;

	virtual void set_context(DisplaySystemEnums::Context in_context_arg) override;

	virtual bool is_window_transparency_available() const override;

	virtual void set_native_icon(const String &in_filename) override;
	virtual void set_icon(const Ref<Image> &in_icon) override;

	static DisplaySystem *create_func(const String &in_rendering_driver, DisplaySystemEnums::WindowMode in_mode, DisplaySystemEnums::VSyncMode in_vsync_mode, uint32_t in_flags_arg, const Vector2i *in_position, const Vector2i &in_resolution, int in_screen, DisplaySystemEnums::Context in_context_arg, int64_t in_parent_window, Error &out_error_arg);
	static Vector<String> get_rendering_drivers_func();

	static void register_x11_driver();

	DisplaySystemX11(const String &in_rendering_driver, DisplaySystemEnums::WindowMode in_mode, DisplaySystemEnums::VSyncMode in_vsync_mode, uint32_t in_flags_arg, const Vector2i *in_position, const Vector2i &in_resolution, int in_screen, DisplaySystemEnums::Context in_context_arg, int64_t in_parent_window, Error &out_error_arg);
	~DisplaySystemX11();
};

#endif // X11_ENABLED
