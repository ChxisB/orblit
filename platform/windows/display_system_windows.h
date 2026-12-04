/**************************************************************************/
/*  display_system_windows.h                                              */

#pragma once

#include "core/config/project_settings.h"
#include "core/containers/a_hash_map.h"
#include "core/containers/rb_map.h"
#include "core/input/input_event.h"
#include "core/io/image.h"
#include "core/os/process_id.h"
#include "systems/display/display_system.h"
#include "systems/rendering/renderer_compositor.h"

#ifdef XAUDIO2_ENABLED
#include "backends/xaudio2/audio_driver_xaudio2.h"
#endif

#if defined(RD_ENABLED)
#include "systems/rendering/renderer_rendering_device/renderer_compositor_rendering_device.h"
#include "systems/rendering/rendering_device.h"
#endif

#if defined(GLES3_ENABLED)
#if defined(ANGLE_ENABLED)
#include "gl_manager_windows_angle.h"
#endif // ANGLE_ENABLED
#include "gl_manager_windows_native.h"
#endif // GLES3_ENABLED

#include <windows.h>

#include <io.h>
#include <shobjidl.h>
#include <windowsx.h>

// WinTab API
#define WT_PACKET 0x7FF0
#define WT_PROXIMITY 0x7FF5
#define WT_INFOCHANGE 0x7FF6
#define WT_CSRCHANGE 0x7FF7

#define WTI_DEFSYSCTX 4
#define WTI_DEVICES 100
#define DVC_NPRESSURE 15
#define DVC_TPRESSURE 16
#define DVC_ORIENTATION 17
#define DVC_ROTATION 18

#define CXO_MESSAGES 0x0004
#define PK_STATUS 0x0002
#define PK_NORMAL_PRESSURE 0x0400
#define PK_TANGENT_PRESSURE 0x0800
#define PK_ORIENTATION 0x1000

#define TPS_INVERT 0x0010 /* 1.1 */

typedef struct tagLOGCONTEXTW {
	WCHAR lcName[40];
	UINT lcOptions;
	UINT lcStatus;
	UINT lcLocks;
	UINT lcMsgBase;
	UINT lcDevice;
	UINT lcPktRate;
	DWORD lcPktData;
	DWORD lcPktMode;
	DWORD lcMoveMask;
	DWORD lcBtnDnMask;
	DWORD lcBtnUpMask;
	LONG lcInOrgX;
	LONG lcInOrgY;
	LONG lcInOrgZ;
	LONG lcInExtX;
	LONG lcInExtY;
	LONG lcInExtZ;
	LONG lcOutOrgX;
	LONG lcOutOrgY;
	LONG lcOutOrgZ;
	LONG lcOutExtX;
	LONG lcOutExtY;
	LONG lcOutExtZ;
	DWORD lcSensX;
	DWORD lcSensY;
	DWORD lcSensZ;
	BOOL lcSysMode;
	int lcSysOrgX;
	int lcSysOrgY;
	int lcSysExtX;
	int lcSysExtY;
	DWORD lcSysSensX;
	DWORD lcSysSensY;
} LOGCONTEXTW;

typedef struct tagAXIS {
	LONG axMin;
	LONG axMax;
	UINT axUnits;
	DWORD axResolution;
} AXIS;

typedef struct tagORIENTATION {
	int orAzimuth;
	int orAltitude;
	int orTwist;
} ORIENTATION;

typedef struct tagPACKET {
	int pkStatus;
	int pkNormalPressure;
	int pkTangentPressure;
	ORIENTATION pkOrientation;
} PACKET;

typedef HANDLE(WINAPI *WTOpenPtr)(HWND in_window_arg, LOGCONTEXTW *in_ctx_arg, BOOL in_enable);
typedef BOOL(WINAPI *WTClosePtr)(HANDLE in_ctx_arg);
typedef UINT(WINAPI *WTInfoPtr)(UINT in_category, UINT in_index, LPVOID in_output);
typedef BOOL(WINAPI *WTPacketPtr)(HANDLE in_ctx_arg, UINT in_param, LPVOID in_packets);
typedef BOOL(WINAPI *WTEnablePtr)(HANDLE in_ctx_arg, BOOL in_enable);

enum PreferredAppMode {
	APPMODE_DEFAULT = 0,
	APPMODE_ALLOWDARK = 1,
	APPMODE_FORCEDARK = 2,
	APPMODE_FORCELIGHT = 3,
	APPMODE_MAX = 4
};

typedef const char *(CDECL *WineGetVersionPtr)();
typedef bool(WINAPI *ShouldAppsUseDarkModePtr)();
typedef DWORD(WINAPI *GetImmersiveColorFromColorSetExPtr)(UINT dwImmersiveColorSet, UINT dwImmersiveColorType, bool bIgnoreHighContrast, UINT dwHighContrastCacheMode);
typedef int(WINAPI *GetImmersiveColorTypeFromNamePtr)(const WCHAR *name);
typedef int(WINAPI *GetImmersiveUserColorSetPreferencePtr)(bool bForceCheckRegistry, bool bSkipCheckOnFail);
typedef HRESULT(WINAPI *RtlGetVersionPtr)(OSVERSIONINFOEXW *lpVersionInformation);
typedef bool(WINAPI *AllowDarkModeForAppPtr)(bool darkMode);
typedef PreferredAppMode(WINAPI *SetPreferredAppModePtr)(PreferredAppMode appMode);
typedef void(WINAPI *RefreshImmersiveColorPolicyStatePtr)();
typedef void(WINAPI *FlushMenuThemesPtr)();

typedef struct {
	BYTE bWidth; // Width, in pixels, of the image
	BYTE bHeight; // Height, in pixels, of the image
	BYTE bColorCount; // Number of colors in image (0 if >=8bpp)
	BYTE bReserved; // Reserved ( must be 0)
	WORD wPlanes; // Color Planes
	WORD wBitCount; // Bits per pixel
	DWORD dwBytesInRes; // How many bytes in this resource?
	DWORD dwImageOffset; // Where in the file is this image?
} ICONDIRENTRY, *LPICONDIRENTRY;

typedef struct {
	WORD idReserved; // Reserved (must be 0)
	WORD idType; // Resource Type (1 for icons)
	WORD idCount; // How many images?
	ICONDIRENTRY idEntries[1]; // An entry for each image (idCount of 'em)
} ICONDIR, *LPICONDIR;

class DropTargetWindows;
class NativeMenuWindows;
class TTS_Windows;
class WinRTWindowData;

#ifndef WDA_EXCLUDEFROMCAPTURE
#define WDA_EXCLUDEFROMCAPTURE 0x00000011
#endif

class JoypadSDL;

class DisplaySystemWindows : public DisplaySystem {
	ORBLIT_SOFTCLASS(DisplaySystemWindows, DisplaySystem);

	friend class DropTargetWindows;

	_THREAD_SAFE_CLASS_

	// UXTheme API
	static bool dark_title_available;
	static bool use_legacy_dark_mode_before_20H1;
	static bool ux_theme_available;
	static ShouldAppsUseDarkModePtr ShouldAppsUseDarkMode;
	static GetImmersiveColorFromColorSetExPtr GetImmersiveColorFromColorSetEx;
	static GetImmersiveColorTypeFromNamePtr GetImmersiveColorTypeFromName;
	static GetImmersiveUserColorSetPreferencePtr GetImmersiveUserColorSetPreference;

	// WinTab API
	static bool wintab_available;
	static WTOpenPtr wintab_WTOpen;
	static WTClosePtr wintab_WTClose;
	static WTInfoPtr wintab_WTInfo;
	static WTPacketPtr wintab_WTPacket;
	static WTEnablePtr wintab_WTEnable;

	void _update_tablet_ctx(const String &in_old_driver, const String &in_new_driver);
	String tablet_driver;
	Vector<String> tablet_drivers;
	bool winink_disabled = false;

	enum DriverID {
		DRIVER_ID_COMPAT_OPENGL3 = 1 << 0,
		DRIVER_ID_COMPAT_ANGLE_D3D11 = 1 << 1,
		DRIVER_ID_RD_VULKAN = 1 << 2,
		DRIVER_ID_RD_D3D12 = 1 << 3,
	};
	static BitField<DriverID> tested_drivers;

	enum TimerID {
		TIMER_ID_MOVE_REDRAW = 1,
		TIMER_ID_WINDOW_ACTIVATION = 2,
	};

	OSVERSIONINFOEXW os_ver;

	enum {
		KEY_EVENT_BUFFER_SIZE = 512
	};

	struct KeyEvent {
		DisplaySystemEnums::WindowID window_id;
		bool alt, shift, control, meta, altgr;
		UINT uMsg;
		WPARAM wParam;
		LPARAM lParam;
	};

	DisplaySystemEnums::WindowID window_mouseover_id = DisplaySystemEnums::INVALID_WINDOW_ID;

	KeyEvent key_event_buffer[KEY_EVENT_BUFFER_SIZE];
	int key_event_pos;
	bool legacy_shift_pressed[2] = {};

	bool old_invalid;
	int old_x, old_y;
	Point2i center;

#if defined(GLES3_ENABLED)
#if defined(ANGLE_ENABLED)
	GLManagerANGLE_Windows *gl_manager_angle = nullptr;
#endif
	GLManagerNative_Windows *gl_manager_native = nullptr;
#endif

#if defined(RD_ENABLED)
	RenderingContextDriver *rendering_context = nullptr;
	RenderingDevice *rendering_device = nullptr;
#endif

	RBMap<int, Vector2> touch_state;

	int pressrc;
	HINSTANCE hInstance; // Holds The Instance Of The Application
	String rendering_driver;
	bool app_focused = false;
	bool keep_screen_on = false;
	bool get_object_received = false;
	HANDLE power_request;

	TTS_Windows *tts = nullptr;
	NativeMenuWindows *native_menu = nullptr;
	ITaskbarList3 *taskbar = nullptr;

	bool has_winrt_queue = false;
	void _winrt_adv_color_info_cb(DisplaySystemEnums::WindowID in_id_arg);

	struct WindowData {
		HWND hWnd;
		DisplaySystemEnums::WindowID id;
		WinRTWindowData *wrt_wd = nullptr;

		Vector<Vector2> mpath;
		DisplaySystemEnums::ProgressState progress_state = DisplaySystemEnums::PROGRESS_STATE_NOPROGRESS;
		float progress_value = 0.0;

		bool create_completed = false;
		bool pre_fs_valid = false;
		RECT pre_fs_rect;
		bool maximized = false;
		bool maximized_fs = false;
		bool minimized = false;
		bool fullscreen = false;
		bool multiwindow_fs = false;
		bool borderless = false;
		bool resizable = true;
		bool no_min_btn = false;
		bool no_max_btn = false;
		bool window_focused = false;
		int activate_state = 0;
		bool was_maximized_pre_fs = false;
		bool was_fullscreen_pre_min = false;
		bool first_activation_done = false;
		bool was_maximized = false;
		bool always_on_top = false;
		bool no_focus = false;
		bool exclusive = false;
		bool rendering_context_window_created = false;
		bool gl_native_window_created = false;
#ifdef ANGLE_ENABLED
		bool gl_angle_window_created = false;
#endif
		bool mpass = false;
		bool sharp_corners = false;
		bool hide_from_capture = false;

		// Used to transfer data between events using timer.
		WPARAM saved_wparam;
		LPARAM saved_lparam;

		// Timers.
		uint32_t move_timer_id = 0U;
		uint32_t activate_timer_id = 0U;

		HANDLE wtctx;
		LOGCONTEXTW wtlc;
		int min_pressure;
		int max_pressure;
		bool tilt_supported;
		bool pen_inverted = false;
		bool block_mm = false;

		int last_pressure_update;
		float last_pressure;
		Vector2 last_tilt;
		bool last_pen_inverted = false;

		Size2 min_size;
		Size2 max_size;
		int width = 0, height = 0;
		int width_with_decorations = 0, height_with_decorations = 0;

		Size2 window_rect;
		Point2 last_pos;

		ObjectID instance_id;
		bool icon_set = false;
		Vector<BYTE> icon_buffer_big;
		HICON icon_big = nullptr;
		Vector<BYTE> icon_buffer_small;
		HICON icon_small = nullptr;

		// IME
		HIMC im_himc;
		Vector2i im_position;
		Rect2i im_rect;
		bool ime_active = false;
		bool ime_in_progress = false;
		bool ime_suppress_next_keyup = false;

		bool layered_window = false;

		Callable rect_changed_callback;
		Callable event_callback;
		Callable input_event_callback;
		Callable input_text_callback;
		Callable drop_files_callback;

		// OLE API
		DropTargetWindows *drop_target = nullptr;

		DisplaySystemEnums::WindowID transient_parent = DisplaySystemEnums::INVALID_WINDOW_ID;
		HashSet<DisplaySystemEnums::WindowID> transient_children;

		bool is_popup = false;
		Rect2i parent_safe_rect;

		// HDR
		bool hdr_output_requested = false;
		float hdr_output_reference_luminance = -1.0f;
		float hdr_output_max_luminance = -1.0f;

		bool initialized = false;

		HWND parent_hwnd = nullptr;

		bool no_redirection_bitmap = false;
	};

#ifdef SDL_ENABLED
	JoypadSDL *joypad_sdl = nullptr;
#endif
	HHOOK mouse_monitor = nullptr;
	List<DisplaySystemEnums::WindowID> popup_list;
	uint64_t time_since_popup = 0;

	Error _create_window(DisplaySystemEnums::WindowID in_window_id, DisplaySystemEnums::WindowMode in_mode, uint32_t in_flags_arg, const Rect2i &in_rect_arg, bool in_exclusive, DisplaySystemEnums::WindowID in_transient_parent, HWND in_parent_hwnd, bool in_no_redirection_bitmap);
	void _destroy_window(DisplaySystemEnums::WindowID in_window_id); // Destroys only what was needed to be created for the main window. Does not destroy transient parent dependencies or GL/rendering context windows.

	void _window_set_native_icon(const String &in_filename, DisplaySystemEnums::WindowID in_window_arg);

#ifdef RD_ENABLED
	Error _create_rendering_context_window(DisplaySystemEnums::WindowID in_window_id, const String &in_rendering_driver);
	void _destroy_rendering_context_window(DisplaySystemEnums::WindowID in_window_id);
#endif

#ifdef GLES3_ENABLED
	Error _create_gl_window(DisplaySystemEnums::WindowID in_window_id);
#endif

	DisplaySystemEnums::WindowID window_id_counter = DisplaySystemEnums::MAIN_WINDOW_ID;
	RBMap<DisplaySystemEnums::WindowID, WindowData> windows;

	DisplaySystemEnums::WindowID last_focused_window = DisplaySystemEnums::INVALID_WINDOW_ID;
	DisplaySystemEnums::WindowID last_mouse_button_down_window = DisplaySystemEnums::INVALID_WINDOW_ID;
	HCURSOR hCursor;

	WNDPROC user_proc = nullptr;

	struct IndicatorData {
		RID menu_rid;
		Callable callback;
		Vector<BYTE> icon_buffer;
		HICON icon = nullptr;
	};

	DisplaySystemEnums::IndicatorID indicator_id_counter = 0;
	HashMap<DisplaySystemEnums::IndicatorID, IndicatorData> indicators;

	struct FileDialogData {
		HWND hwnd_owner = nullptr;
		Rect2i wrect;
		String appid;
		String title;
		String current_directory;
		String root;
		String filename;
		bool show_hidden = false;
		DisplaySystemEnums::FileDialogMode mode = DisplaySystemEnums::FileDialogMode::FILE_DIALOG_MODE_OPEN_ANY;
		Vector<String> filters;
		TypedArray<Dictionary> options;
		DisplaySystemEnums::WindowID window_id = DisplaySystemEnums::INVALID_WINDOW_ID;
		Callable callback;
		bool options_in_cb = false;
		Thread listener_thread;
		SafeFlag close_requested;
		SafeFlag finished;
	};
	Mutex file_dialog_mutex;
	List<FileDialogData *> file_dialogs;
	HashMap<HWND, FileDialogData *> file_dialog_wnd;
	struct FileDialogCallback {
		Callable callback;
		Variant status;
		Variant files;
		Variant index;
		Variant options;
		bool opt_in_cb = false;
	};
	List<FileDialogCallback> pending_cbs;
	void process_file_dialog_callbacks();

	static void _thread_fd_monitor(void *in_ud);

	HashMap<int64_t, MouseButton> pointer_prev_button;
	HashMap<int64_t, MouseButton> pointer_button;
	HashMap<int64_t, LONG> pointer_down_time;
	HashMap<int64_t, Vector2> pointer_last_pos;

	void _send_window_event(const WindowData &wd, DisplaySystemEnums::WindowEvent in_event);
	void _get_window_style(bool in_main_window, bool in_initialized, bool in_fullscreen, bool in_multiwindow_fs, bool in_borderless, bool in_resizable, bool in_no_min_btn, bool in_no_max_btn, bool in_minimized, bool in_maximized, bool in_maximized_fs, bool in_no_activate_focus, bool in_embed_child, bool in_no_redirection_bitmap, DWORD &out_style, DWORD &out_style_ex);

	DisplaySystemEnums::MouseMode mouse_mode;
	DisplaySystemEnums::MouseMode mouse_mode_base = DisplaySystemEnums::MOUSE_MODE_VISIBLE;
	DisplaySystemEnums::MouseMode mouse_mode_override = DisplaySystemEnums::MOUSE_MODE_VISIBLE;
	bool mouse_mode_override_enabled = false;
	void _mouse_update_mode();
	int restore_mouse_trails = 0;

	bool use_raw_input = false;
	bool drop_events = false;
	bool in_dispatch_input_event = false;

	WNDCLASSEXW wc;
	HBRUSH window_bkg_brush = nullptr;
	uint32_t window_bkg_brush_color = 0;

	HCURSOR cursors[DisplaySystemEnums::CURSOR_MAX] = { nullptr };
	DisplaySystemEnums::CursorShape cursor_shape = DisplaySystemEnums::CursorShape::CURSOR_ARROW;
	RBMap<DisplaySystemEnums::CursorShape, Vector<Variant>> cursors_cache;

	Callable system_theme_changed;

	void _drag_event(DisplaySystemEnums::WindowID in_window_arg, float in_x_arg, float in_y_arg, int idx);
	void _touch_event(DisplaySystemEnums::WindowID in_window_arg, bool in_pressed, float in_x_arg, float in_y_arg, int idx);

	bool _is_always_on_top_recursive(DisplaySystemEnums::WindowID in_window_arg) const;

	void _update_window_style(DisplaySystemEnums::WindowID in_window_arg, bool in_repaint = true);
	void _update_window_mouse_passthrough(DisplaySystemEnums::WindowID in_window_arg);

	void _update_real_mouse_position(DisplaySystemEnums::WindowID in_window_arg);

	void _set_mouse_mode_impl(DisplaySystemEnums::MouseMode in_mode);
	DisplaySystemEnums::WindowID _get_focused_window_or_popup() const;
	void _register_raw_input_devices(DisplaySystemEnums::WindowID in_target_window);
	bool _has_moving_window() const;

	void _process_activate_event(DisplaySystemEnums::WindowID in_window_id);
	void _process_key_events();

	static void _dispatch_input_events(const Ref<InputEvent> &in_event);
	void _dispatch_input_event(const Ref<InputEvent> &in_event);

	LRESULT _handle_early_window_message(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam);
	Point2i _get_screens_origin() const;

	Vector2i _get_screen_expand_offset(int in_screen) const;

	enum class WinKeyModifierMask {
		ALT_GR = (1 << 1),
		SHIFT = (1 << 2),
		ALT = (1 << 3),
		META = (1 << 4),
		CTRL = (1 << 5),
	};
	BitField<WinKeyModifierMask> _get_mods() const;

	Error _file_dialog_with_options_show(const String &in_title, const String &in_current_directory, const String &in_root, const String &in_filename, bool in_show_hidden, DisplaySystemEnums::FileDialogMode in_mode, const Vector<String> &in_filters, const TypedArray<Dictionary> &in_options, const Callable &in_callback, bool in_options_in_cb, DisplaySystemEnums::WindowID in_window_id);

	String _get_keyboard_layout_display_name(const String &in_klid) const;
	String _get_klid(HKL in_hkl) const;

	struct EmbeddedProcessData {
		HWND window_handle = nullptr;
		HWND parent_window_handle = nullptr;
		bool is_visible = false;
	};
	HashMap<ProcessID, EmbeddedProcessData *> embedded_processes;

	HWND _find_window_from_process_id(ProcessID in_pid, HWND in_current_hwnd);

	void initialize_tts() const;
	bool process_raw_input();
	Vector2 _get_raw_mouse_motion(const RAWINPUT &in_raw, DisplaySystemEnums::WindowID in_window_id);
	void _process_raw_mouse_motion(const Vector2 &in_relative, bool in_left_button_down, DisplaySystemEnums::WindowID in_window_id);
	void _process_raw_input_event(const RAWINPUT &in_raw, DisplaySystemEnums::WindowID in_window_id);
	void _reconcile_shift_state(DisplaySystemEnums::WindowID in_window_id);

	struct ScreenHdrData {
		bool hdr_supported = false;
		float min_luminance = 0.0f;
		float max_luminance = 0.0f;
		float max_average_luminance = 0.0f;
		float sdr_white_level = 0.0f;
	};
	AHashMap<int, ScreenHdrData> hdr_output_cache;

	ScreenHdrData _get_screen_hdr_data(DisplaySystemEnums::WindowID in_window_arg, bool in_include_sdr_white_level) const;
	void _update_hdr_output_for_window(DisplaySystemEnums::WindowID in_window_arg, const WindowData &in_window_data, ScreenHdrData in_screen_data);
	void _legacy_update_hdr_output_for_tracked_windows(bool in_include_sdr_white_level);

	String _get_app_id() const;
	String _get_app_name() const;
	bool _try_create_shortcut();

public:
	LRESULT WndProcFileDialog(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam);
	LRESULT WndProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam);
	LRESULT MouseProc(int code, WPARAM wParam, LPARAM lParam);

	void popup_open(DisplaySystemEnums::WindowID in_window_arg);
	void popup_close(DisplaySystemEnums::WindowID in_window_arg);

	virtual bool has_feature(DisplaySystemEnums::Feature in_feature) const override;
	virtual String get_name() const override;

	virtual bool tts_is_speaking() const override;
	virtual bool tts_is_paused() const override;
	virtual TypedArray<Dictionary> tts_get_voices() const override;

	virtual void tts_speak(const String &in_text, const String &in_voice, int in_volume = 50, float in_pitch = 1.f, float in_rate = 1.f, int64_t in_utterance_id = 0, bool in_interrupt = false) override;
	virtual void tts_pause() override;
	virtual void tts_resume() override;
	virtual void tts_stop() override;

	virtual bool is_dark_mode_supported() const override;
	virtual bool is_dark_mode() const override;
	virtual Color get_accent_color() const override;
	virtual Color get_base_color() const override;
	virtual void set_system_theme_change_callback(const Callable &in_callable) override;

	virtual Error file_dialog_show(const String &in_title, const String &in_current_directory, const String &in_filename, bool in_show_hidden, DisplaySystemEnums::FileDialogMode in_mode, const Vector<String> &in_filters, const Callable &in_callback, DisplaySystemEnums::WindowID in_window_id) override;
	virtual Error file_dialog_with_options_show(const String &in_title, const String &in_current_directory, const String &in_root, const String &in_filename, bool in_show_hidden, DisplaySystemEnums::FileDialogMode in_mode, const Vector<String> &in_filters, const TypedArray<Dictionary> &in_options, const Callable &in_callback, DisplaySystemEnums::WindowID in_window_id) override;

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
	virtual bool clipboard_has() const override;
	virtual bool clipboard_has_image() const override;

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
	virtual Ref<Image> screen_get_image_rect(const Rect2i &in_rect_arg) const override;

	virtual void screen_set_keep_on(bool in_enable) override; //disable screensaver
	virtual bool screen_is_kept_on() const override;

	virtual Vector<DisplaySystemEnums::WindowID> get_window_list() const override;

	virtual DisplaySystemEnums::WindowID create_sub_window(DisplaySystemEnums::WindowMode in_mode, DisplaySystemEnums::VSyncMode in_vsync_mode, uint32_t in_flags_arg, const Rect2i &in_rect_arg = Rect2i(), bool in_exclusive = false, DisplaySystemEnums::WindowID in_transient_parent = DisplaySystemEnums::INVALID_WINDOW_ID) override;
	virtual void show_window(DisplaySystemEnums::WindowID in_window_arg) override;
	virtual void delete_sub_window(DisplaySystemEnums::WindowID in_window_arg) override;

	virtual DisplaySystemEnums::WindowID window_get_active_popup() const override;
	virtual void window_set_popup_safe_rect(DisplaySystemEnums::WindowID in_window_arg, const Rect2i &in_rect_arg) override;
	virtual Rect2i window_get_popup_safe_rect(DisplaySystemEnums::WindowID in_window_arg) const override;

	virtual int64_t window_get_native_handle(DisplaySystemEnums::HandleType in_handle_type, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const override;

	virtual DisplaySystemEnums::WindowID get_window_at_screen_position(const Point2i &in_position) const override;

	virtual void window_attach_instance_id(ObjectID in_instance, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override;
	virtual ObjectID window_get_attached_instance_id(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const override;
	virtual void gl_window_make_current(DisplaySystemEnums::WindowID in_window_id) override;

	virtual void window_set_rect_changed_callback(const Callable &in_callable, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override;

	virtual void window_set_window_event_callback(const Callable &in_callable, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override;
	virtual void window_set_input_event_callback(const Callable &in_callable, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override;
	virtual void window_set_input_text_callback(const Callable &in_callable, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override;

	virtual void window_set_drop_files_callback(const Callable &in_callable, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override;

	virtual void window_set_title(const String &in_title, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override;
	virtual Size2i window_get_title_size(const String &in_title, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const override;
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

	virtual void window_set_icon(const Ref<Image> &in_icon, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override;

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
	virtual void window_set_ime_rect(const Rect2i &in_rect_arg, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override;

	virtual int accessibility_should_increase_contrast() const override;
	virtual int accessibility_should_reduce_animation() const override;
	virtual int accessibility_should_reduce_transparency() const override;
	virtual int accessibility_screen_reader_active() const override;

	virtual Point2i ime_get_selection() const override;
	virtual String ime_get_text() const override;

	virtual void window_set_vsync_mode(DisplaySystemEnums::VSyncMode in_vsync_mode, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override;
	virtual DisplaySystemEnums::VSyncMode window_get_vsync_mode(DisplaySystemEnums::WindowID in_vsync_mode) const override;

	virtual bool window_is_hdr_output_supported(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const override;

	virtual void window_request_hdr_output(const bool in_enable, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override;
	virtual bool window_is_hdr_output_requested(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const override;
	virtual bool window_is_hdr_output_enabled(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const override;

	virtual void window_set_hdr_output_reference_luminance(const float in_reference_luminance, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override;
	virtual float window_get_hdr_output_reference_luminance(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const override;
	virtual float window_get_hdr_output_current_reference_luminance(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const override;

	virtual void window_set_hdr_output_max_luminance(const float in_max_luminance, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override;
	virtual float window_get_hdr_output_max_luminance(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const override;
	virtual float window_get_hdr_output_current_max_luminance(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const override;

	virtual float window_get_output_max_linear_value(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const override;

	virtual void window_start_drag(DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override;
	virtual void window_start_resize(DisplaySystemEnums::WindowResizeEdge in_edge, DisplaySystemEnums::WindowID in_window_arg = DisplaySystemEnums::MAIN_WINDOW_ID) override;

	virtual void cursor_set_shape(DisplaySystemEnums::CursorShape in_shape) override;
	virtual DisplaySystemEnums::CursorShape cursor_get_shape() const override;
	virtual void cursor_set_custom_image(const Ref<Resource> &in_cursor, DisplaySystemEnums::CursorShape in_shape = DisplaySystemEnums::CURSOR_ARROW, const Vector2 &in_hotspot = Vector2()) override;

	virtual DisplaySystemEnums::NotificationID send_toast_notification(const String &in_title, const String &in_text, const Ref<Texture2D> &in_image_arg, const Callable &in_callback) override;
	virtual void hide_toast_notification(DisplaySystemEnums::NotificationID in_id_arg) override;

	virtual bool get_swap_cancel_ok() override;

	virtual void enable_for_stealing_focus(ProcessID pid) override;
	virtual Error embed_process(DisplaySystemEnums::WindowID in_window_arg, ProcessID in_pid, const Rect2i &in_rect_arg, bool in_visible, bool in_grab_focus) override;
	virtual Error request_close_embedded_process(ProcessID in_pid) override;
	virtual Error remove_embedded_process(ProcessID in_pid) override;
	virtual ProcessID get_focused_process_id() override;

	virtual Error dialog_show(String in_title, String in_description, Vector<String> in_buttons, const Callable &in_callback) override;
	virtual Error dialog_input_text(String in_title, String in_description, String in_partial, const Callable &in_callback) override;

	virtual int keyboard_get_layout_count() const override;
	virtual int keyboard_get_current_layout() const override;
	virtual void keyboard_set_current_layout(int in_index) override;
	virtual String keyboard_get_layout_language(int in_index) const override;
	virtual String keyboard_get_layout_name(int in_index) const override;
	virtual Key keyboard_get_keycode_from_physical(Key in_keycode) const override;
	virtual Key keyboard_get_label_from_physical(Key in_keycode) const override;
	virtual void show_emoji_and_symbol_picker() const override;

	virtual int tablet_get_driver_count() const override;
	virtual String tablet_get_driver_name(int in_driver) const override;
	virtual String tablet_get_current_driver() const override;
	virtual void tablet_set_current_driver(const String &in_driver) override;

	virtual void process_events() override;

	virtual void force_process_and_drop_events() override;

	virtual void release_rendering_thread() override;
	virtual void swap_buffers() override;

	virtual void set_native_icon(const String &in_filename) override;
	virtual void set_icon(const Ref<Image> &in_icon) override;

	virtual DisplaySystemEnums::IndicatorID create_status_indicator(const Ref<Texture2D> &in_icon, const String &in_tooltip, const Callable &in_callback) override;
	virtual void status_indicator_set_icon(DisplaySystemEnums::IndicatorID in_id_arg, const Ref<Texture2D> &in_icon) override;
	virtual void status_indicator_set_tooltip(DisplaySystemEnums::IndicatorID in_id_arg, const String &in_tooltip) override;
	virtual void status_indicator_set_menu(DisplaySystemEnums::IndicatorID in_id_arg, const RID &in_rid) override;
	virtual void status_indicator_set_callback(DisplaySystemEnums::IndicatorID in_id_arg, const Callable &in_callback) override;
	virtual Rect2 status_indicator_get_rect(DisplaySystemEnums::IndicatorID in_id_arg) const override;
	virtual void delete_status_indicator(DisplaySystemEnums::IndicatorID in_id_arg) override;

	virtual void set_context(DisplaySystemEnums::Context in_context_arg) override;

	virtual bool is_window_transparency_available() const override;

	static DisplaySystem *create_func(const String &in_rendering_driver, DisplaySystemEnums::WindowMode in_mode, DisplaySystemEnums::VSyncMode in_vsync_mode, uint32_t in_flags_arg, const Vector2i *in_position, const Vector2i &in_resolution, int in_screen, DisplaySystemEnums::Context in_context_arg, int64_t in_parent_window, Error &out_error_arg);
	static Vector<String> get_rendering_drivers_func();
	static void register_windows_driver();

	DisplaySystemWindows(const String &in_rendering_driver, DisplaySystemEnums::WindowMode in_mode, DisplaySystemEnums::VSyncMode in_vsync_mode, uint32_t in_flags_arg, const Vector2i *in_position, const Vector2i &in_resolution, int in_screen, DisplaySystemEnums::Context in_context_arg, int64_t in_parent_window, Error &out_error_arg);
	~DisplaySystemWindows();
};
