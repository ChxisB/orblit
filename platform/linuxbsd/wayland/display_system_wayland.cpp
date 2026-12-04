/**************************************************************************/
/*  display_system_wayland.cpp                                            */

#include "display_system_wayland.h"

#ifdef WAYLAND_ENABLED

#define WAYLAND_DISPLAY_SYSTEM_DEBUG_LOGS_ENABLED
#ifdef WAYLAND_DISPLAY_SYSTEM_DEBUG_LOGS_ENABLED
#define DEBUG_LOG_WAYLAND(...) print_verbose(__VA_ARGS__)
#else
#define DEBUG_LOG_WAYLAND(...)
#endif

#include "core/config/project_settings.h"
#include "core/input/input.h"
#include "core/input/input_event.h"
#include "core/os/main_loop.h"
#include "core/os/os.h"
#include "systems/display/accessibility_system.h"
#include "systems/display/native_menu.h"
#include "systems/rendering/dummy/rasterizer_dummy.h"
#include "systems/rendering/rendering_system.h"

#ifdef RD_ENABLED
#ifdef VULKAN_ENABLED
#include "wayland/rendering_context_driver_vulkan_wayland.h"
#endif

#include "systems/rendering/renderer_rendering_device/renderer_compositor_rendering_device.h"
#endif

#ifdef GLES3_ENABLED
#include "detect_prime_egl.h"
#include "wayland/egl_manager_wayland.h"
#include "wayland/egl_manager_wayland_gles.h"

#include "backends/egl/egl_manager.h"
#include "backends/opengl/rasterizer_opengl.h"
#include "core/io/file_access.h"
#endif

#ifdef DBUS_ENABLED
#include "freedesktop_at_spi_monitor.h"
#include "freedesktop_portal_desktop.h"
#include "freedesktop_screensaver.h"

#ifdef SOWRAP_ENABLED
#include "dbus-so_wrap.h"
#else
#include <dbus/dbus.h>
#endif
#endif

#ifdef SPEECHD_ENABLED
#include "tts_linux.h"
#endif

#define WAYLAND_MAX_FRAME_TIME_US (1'000'000)
#define WINDOW_READY_TIMEOUT_MS (10'000)

String DisplaySystemWayland::_get_app_id_from_context(DisplaySystemEnums::Context in_context_arg) {
	String app_id;

	switch (in_context_arg) {
		case DisplaySystemEnums::CONTEXT_EDITOR: {
			app_id = "org.orblitengine.Editor";
		} break;

		case DisplaySystemEnums::CONTEXT_PROJECTMAN: {
			app_id = "org.orblitengine.ProjectManager";
		} break;

		case DisplaySystemEnums::CONTEXT_ENGINE:
		default: {
			String config_name = GET_PROJECT_SETTING("application/config/name");
			if (config_name.length() != 0) {
				app_id = config_name;
			} else {
				app_id = "org.orblitengine.Orblit";
			}
		}
	}

	return app_id;
}

void DisplaySystemWayland::_send_window_event(DisplaySystemEnums::WindowEvent in_event, DisplaySystemEnums::WindowID in_window_id) {
	RETURN_IF(!windows.has(in_window_id));

	WindowData &wd = windows[in_window_id];

	if (wd.window_event_callback.is_valid()) {
		Variant event = int(in_event);
		wd.window_event_callback.call(event);
	}
}

void DisplaySystemWayland::dispatch_input_events(const Ref<InputEvent> &in_event) {
	static_cast<DisplaySystemWayland *>(get_singleton())->_dispatch_input_event(in_event);
}

void DisplaySystemWayland::_dispatch_input_event(const Ref<InputEvent> &in_event) {
	Ref<InputEventFromWindow> event_from_window = in_event;

	if (event_from_window.is_valid()) {
		DisplaySystemEnums::WindowID window_id = event_from_window->get_window_id();

		Ref<InputEventKey> key_event = in_event;
		if (!popup_menu_list.is_empty() && key_event.is_valid()) {
			// Redirect to the highest popup menu.
			window_id = popup_menu_list.back()->get();
		}

		// Send to a single window.
		if (windows.has(window_id)) {
			Ref<InputEventMouse> iev_mouse = in_event;
			if (iev_mouse.is_valid()) {
				mouse_pos = iev_mouse->get_position() + windows[window_id].rect.position;
			}

			Callable callable = windows[window_id].input_event_callback;
			if (callable.is_valid()) {
				callable.call(in_event);
			}
		}
	} else {
		// Send to all windows. Copy all pending callbacks, since callback can erase window.
		Vector<Callable> cbs;
		for (KeyValue<DisplaySystemEnums::WindowID, WindowData> &E : windows) {
			Callable callable = E.value.input_event_callback;
			if (callable.is_valid()) {
				cbs.push_back(callable);
			}
		}

		for (const Callable &cb : cbs) {
			cb.call(in_event);
		}
	}
}

void DisplaySystemWayland::_delete_window(DisplaySystemEnums::WindowID in_window_id) {
	RETURN_IF(!windows.has(in_window_id));
	WindowData &wd = windows[in_window_id];

	RETURN_IF(!windows.has(wd.root_id));
	WindowData &root_wd = windows[wd.root_id];

	// We need to clear the hovered window now. By the time we'll get a hover
	// change from the thread, it will be already gone and we won't have anywhere
	// to send the mouse exit event to.
	if (hovered_window_id == in_window_id) {
		_hover_window(DisplaySystemEnums::INVALID_WINDOW_ID);
	}

	// The XDG shell specification requires us to clear all popups in reverse order.
	while (!root_wd.popup_stack.is_empty() && root_wd.popup_stack.back()->get() != in_window_id) {
		_send_window_event(DisplaySystemEnums::WINDOW_EVENT_FORCE_CLOSE, root_wd.popup_stack.back()->get());
	}

	if (root_wd.popup_stack.back() && root_wd.popup_stack.back()->get() == in_window_id) {
		root_wd.popup_stack.pop_back();
	}

	if (popup_menu_list.back() && popup_menu_list.back()->get() == in_window_id) {
		popup_menu_list.pop_back();
	}

	AccessibilitySystem::get_singleton()->window_destroy(in_window_id);

	if (wd.visible) {
#ifdef VULKAN_ENABLED
		if (rendering_device) {
			rendering_device->screen_free(in_window_id);
		}

		if (rendering_context) {
			rendering_context->window_destroy(in_window_id);
		}
#endif

#ifdef GLES3_ENABLED
		if (egl_manager) {
			egl_manager->window_destroy(in_window_id);
		}
#endif
	}

	if (wd.created) {
		wayland_thread.window_destroy(in_window_id);
	}

	windows.erase(in_window_id);

	DEBUG_LOG_WAYLAND(vformat("Destroyed window %d", in_window_id));
}

void DisplaySystemWayland::_update_window_rect(const Rect2i &in_rect_arg, DisplaySystemEnums::WindowID in_window_id) {
	RETURN_IF(!windows.has(in_window_id));

	WindowData &wd = windows[in_window_id];

	if (wd.rect == in_rect_arg) {
		return;
	}

	wd.rect = in_rect_arg;

#ifdef RD_ENABLED
	if (wd.visible && rendering_context) {
		rendering_context->window_set_size(in_window_id, wd.rect.size.width, wd.rect.size.height);
	}
#endif

#ifdef GLES3_ENABLED
	if (wd.visible && egl_manager) {
		wl_egl_window_resize(wd.wl_egl_window, wd.rect.size.width, wd.rect.size.height, 0, 0);
	}
#endif

	if (wd.rect_changed_callback.is_valid()) {
		wd.rect_changed_callback.call(wd.rect);
	}
}

void DisplaySystemWayland::_hover_window(DisplaySystemEnums::WindowID in_window_id) {
	if (hovered_window_id == in_window_id) {
		return;
	}

	// NOTE: _send_window_event invokes callbacks and might have side effects!
	// (e.g. a popup indirectly calling this method again). Make sure to do all of
	// your bookkeping BEFORE sending window events!

	DisplaySystemEnums::WindowID old_hover = hovered_window_id;

	if (old_hover != DisplaySystemEnums::INVALID_WINDOW_ID) {
		hovered_window_id = DisplaySystemEnums::INVALID_WINDOW_ID;

		DEBUG_LOG_WAYLAND(vformat("[DEBUG] Notifying mouse exit to window %d.", old_hover));
		_send_window_event(DisplaySystemEnums::WINDOW_EVENT_MOUSE_EXIT, old_hover);
	}

	// The window might have been destroyed in the meantime.
	if (in_window_id != DisplaySystemEnums::INVALID_WINDOW_ID && windows.has(in_window_id)) {
		hovered_window_id = in_window_id;

		DEBUG_LOG_WAYLAND(vformat("[DEBUG] Notifying mouse enter to window %d.", in_window_id));
		_send_window_event(DisplaySystemEnums::WINDOW_EVENT_MOUSE_ENTER, in_window_id);
	}
}

// Interface methods.

bool DisplaySystemWayland::has_feature(DisplaySystemEnums::Feature in_feature) const {
	switch (in_feature) {
		case DisplaySystemEnums::FEATURE_TOUCHSCREEN:
		case DisplaySystemEnums::FEATURE_MOUSE:
		case DisplaySystemEnums::FEATURE_MOUSE_WARP:
		case DisplaySystemEnums::FEATURE_CLIPBOARD:
		case DisplaySystemEnums::FEATURE_CURSOR_SHAPE:
		case DisplaySystemEnums::FEATURE_CUSTOM_CURSOR_SHAPE:
		case DisplaySystemEnums::FEATURE_WINDOW_TRANSPARENCY:
		case DisplaySystemEnums::FEATURE_ICON:
		case DisplaySystemEnums::FEATURE_HIDPI:
		case DisplaySystemEnums::FEATURE_SWAP_BUFFERS:
		case DisplaySystemEnums::FEATURE_KEEP_SCREEN_ON:
		case DisplaySystemEnums::FEATURE_IME:
		case DisplaySystemEnums::FEATURE_WINDOW_DRAG:
		case DisplaySystemEnums::FEATURE_CLIPBOARD_PRIMARY:
		case DisplaySystemEnums::FEATURE_SUBWINDOWS:
		case DisplaySystemEnums::FEATURE_WINDOW_EMBEDDING:
		case DisplaySystemEnums::FEATURE_SELF_FITTING_WINDOWS:
		case DisplaySystemEnums::FEATURE_HDR_OUTPUT: {
			return true;
		} break;

		//case DisplaySystemEnums::FEATURE_NATIVE_DIALOG:
		//case DisplaySystemEnums::FEATURE_NATIVE_DIALOG_INPUT:
#ifdef DBUS_ENABLED
		case DisplaySystemEnums::FEATURE_NATIVE_DIALOG_FILE:
		case DisplaySystemEnums::FEATURE_NATIVE_DIALOG_FILE_EXTRA:
		case DisplaySystemEnums::FEATURE_NATIVE_DIALOG_FILE_MIME: {
			return (portal_desktop && portal_desktop->is_supported() && portal_desktop->is_file_chooser_supported());
		} break;
		case DisplaySystemEnums::FEATURE_NATIVE_COLOR_PICKER: {
			return (portal_desktop && portal_desktop->is_supported() && portal_desktop->is_screenshot_supported());
		} break;
#endif

#ifdef SPEECHD_ENABLED
		case DisplaySystemEnums::FEATURE_TEXT_TO_SPEECH: {
			return true;
		} break;
#endif

		case DisplaySystemEnums::FEATURE_ACCESSIBILITY_SCREEN_READER: {
			return AccessibilitySystem::get_singleton()->is_supported();
		} break;

		default: {
			return false;
		}
	}
}

String DisplaySystemWayland::get_name() const {
	return "Wayland";
}

#ifdef SPEECHD_ENABLED

void DisplaySystemWayland::initialize_tts() const {
	const_cast<DisplaySystemWayland *>(this)->tts = heap_new(TTS_Linux);
}

bool DisplaySystemWayland::tts_is_speaking() const {
	if (unlikely(!tts)) {
		initialize_tts();
	}
	RETURN_VALUE_IF_NULL(tts, false);
	return tts->is_speaking();
}

bool DisplaySystemWayland::tts_is_paused() const {
	if (unlikely(!tts)) {
		initialize_tts();
	}
	RETURN_VALUE_IF_NULL(tts, false);
	return tts->is_paused();
}

TypedArray<Dictionary> DisplaySystemWayland::tts_get_voices() const {
	if (unlikely(!tts)) {
		initialize_tts();
	}
	RETURN_VALUE_IF_NULL(tts, TypedArray<Dictionary>());
	return tts->get_voices();
}

void DisplaySystemWayland::tts_speak(const String &in_text, const String &in_voice, int in_volume, float in_pitch, float in_rate, int64_t in_utterance_id, bool in_interrupt) {
	if (unlikely(!tts)) {
		initialize_tts();
	}
	RETURN_IF_NULL(tts);
	tts->speak(in_text, in_voice, in_volume, in_pitch, in_rate, in_utterance_id, in_interrupt);
}

void DisplaySystemWayland::tts_pause() {
	if (unlikely(!tts)) {
		initialize_tts();
	}
	RETURN_IF_NULL(tts);
	tts->pause();
}

void DisplaySystemWayland::tts_resume() {
	if (unlikely(!tts)) {
		initialize_tts();
	}
	RETURN_IF_NULL(tts);
	tts->resume();
}

void DisplaySystemWayland::tts_stop() {
	if (unlikely(!tts)) {
		initialize_tts();
	}
	RETURN_IF_NULL(tts);
	tts->stop();
}

#endif

#ifdef DBUS_ENABLED

bool DisplaySystemWayland::is_dark_mode_supported() const {
	return portal_desktop && portal_desktop->is_supported() && portal_desktop->is_settings_supported();
}

bool DisplaySystemWayland::is_dark_mode() const {
	if (!is_dark_mode_supported()) {
		return false;
	}
	switch (portal_desktop->get_appearance_color_scheme()) {
		case 1:
			// Prefers dark theme.
			return true;
		case 2:
			// Prefers light theme.
			return false;
		default:
			// Preference unknown.
			return false;
	}
}

Color DisplaySystemWayland::get_accent_color() const {
	if (!portal_desktop) {
		return Color();
	}
	return portal_desktop->get_appearance_accent_color();
}

void DisplaySystemWayland::set_system_theme_change_callback(const Callable &in_callable) {
	RETURN_IF(!portal_desktop);
	portal_desktop->set_system_theme_change_callback(in_callable);
}

Error DisplaySystemWayland::file_dialog_show(const String &in_title, const String &in_current_directory, const String &in_filename, bool in_show_hidden, DisplaySystemEnums::FileDialogMode in_mode, const Vector<String> &in_filters, const Callable &in_callback, DisplaySystemEnums::WindowID in_window_id) {
	RETURN_VALUE_IF(!portal_desktop, ERR_UNAVAILABLE);
	MutexLock mutex_lock(wayland_thread.mutex);

	DisplaySystemEnums::WindowID window_id = in_window_id;
	if (!windows.has(window_id) || window_get_flag(DisplaySystemEnums::WINDOW_FLAG_POPUP_WM_HINT, window_id)) {
		window_id = DisplaySystemEnums::MAIN_WINDOW_ID;
	}

	WaylandThread::WindowState *ws = wayland_thread.window_get_state(window_id);
	RETURN_VALUE_IF_NULL(ws, ERR_BUG);

	return portal_desktop->file_dialog_show(window_id, (ws ? ws->exported_handle : String()), in_title, in_current_directory, String(), in_filename, in_mode, in_filters, TypedArray<Dictionary>(), in_callback, false);
}

Error DisplaySystemWayland::file_dialog_with_options_show(const String &in_title, const String &in_current_directory, const String &in_root, const String &in_filename, bool in_show_hidden, DisplaySystemEnums::FileDialogMode in_mode, const Vector<String> &in_filters, const TypedArray<Dictionary> &in_options, const Callable &in_callback, DisplaySystemEnums::WindowID in_window_id) {
	RETURN_VALUE_IF(!portal_desktop, ERR_UNAVAILABLE);
	MutexLock mutex_lock(wayland_thread.mutex);

	DisplaySystemEnums::WindowID window_id = in_window_id;
	if (!windows.has(window_id) || window_get_flag(DisplaySystemEnums::WINDOW_FLAG_POPUP_WM_HINT, window_id)) {
		window_id = DisplaySystemEnums::MAIN_WINDOW_ID;
	}

	WaylandThread::WindowState *ws = wayland_thread.window_get_state(window_id);
	RETURN_VALUE_IF_NULL(ws, ERR_BUG);

	return portal_desktop->file_dialog_show(window_id, (ws ? ws->exported_handle : String()), in_title, in_current_directory, in_root, in_filename, in_mode, in_filters, in_options, in_callback, true);
}

#endif

void DisplaySystemWayland::beep() const {
	wayland_thread.beep();
}

void DisplaySystemWayland::_mouse_update_mode() {
	DisplaySystemEnums::MouseMode wanted_mouse_mode = mouse_mode_override_enabled
			? mouse_mode_override
			: mouse_mode_base;

	if (wanted_mouse_mode == mouse_mode) {
		return;
	}

	MutexLock mutex_lock(wayland_thread.mutex);

	bool show_cursor = (wanted_mouse_mode == DisplaySystemEnums::MOUSE_MODE_VISIBLE || wanted_mouse_mode == DisplaySystemEnums::MOUSE_MODE_CONFINED);

	wayland_thread.cursor_set_visible(show_cursor);

	WaylandThread::PointerConstraint constraint = WaylandThread::PointerConstraint::NONE;

	switch (wanted_mouse_mode) {
		case DisplaySystemEnums::MOUSE_MODE_CAPTURED: {
			constraint = WaylandThread::PointerConstraint::LOCKED;
		} break;

		case DisplaySystemEnums::MOUSE_MODE_CONFINED:
		case DisplaySystemEnums::MOUSE_MODE_CONFINED_HIDDEN: {
			constraint = WaylandThread::PointerConstraint::CONFINED;
		} break;

		default: {
		}
	}

	wayland_thread.pointer_set_constraint(constraint);

	mouse_mode = wanted_mouse_mode;
}

void DisplaySystemWayland::mouse_set_mode(DisplaySystemEnums::MouseMode in_mode) {
	RETURN_IF_BAD_INDEX(in_mode, DisplaySystemEnums::MouseMode::MOUSE_MODE_MAX);
	if (in_mode == mouse_mode_base) {
		return;
	}
	mouse_mode_base = in_mode;
	_mouse_update_mode();
}

DisplaySystemEnums::MouseMode DisplaySystemWayland::mouse_get_mode() const {
	return mouse_mode;
}

void DisplaySystemWayland::mouse_set_mode_override(DisplaySystemEnums::MouseMode in_mode) {
	RETURN_IF_BAD_INDEX(in_mode, DisplaySystemEnums::MouseMode::MOUSE_MODE_MAX);
	if (in_mode == mouse_mode_override) {
		return;
	}
	mouse_mode_override = in_mode;
	_mouse_update_mode();
}

DisplaySystemEnums::MouseMode DisplaySystemWayland::mouse_get_mode_override() const {
	return mouse_mode_override;
}

void DisplaySystemWayland::mouse_set_mode_override_enabled(bool in_override_enabled) {
	if (in_override_enabled == mouse_mode_override_enabled) {
		return;
	}
	mouse_mode_override_enabled = in_override_enabled;
	_mouse_update_mode();
}

bool DisplaySystemWayland::mouse_is_mode_override_enabled() const {
	return mouse_mode_override_enabled;
}

void DisplaySystemWayland::warp_mouse(const Point2i &in_to) {
	MutexLock mutex_lock(wayland_thread.mutex);
	wayland_thread.pointer_warp(in_to);
}

Point2i DisplaySystemWayland::mouse_get_position() const {
	MutexLock mutex_lock(wayland_thread.mutex);

	return mouse_pos;
}

BitField<MouseButtonMask> DisplaySystemWayland::mouse_get_button_state() const {
	MutexLock mutex_lock(wayland_thread.mutex);

	// Are we sure this is the only way? This seems sus.
	// TODO: Handle tablets properly.
	//mouse_button_mask.set_flag(MouseButtonMask((int64_t)wls.current_seat->tablet_tool_data.pressed_button_mask));

	return wayland_thread.pointer_get_button_mask();
}

// NOTE: According to the Wayland specification, this method will only do
// anything if the user has interacted with the application by sending a
// "recent enough" input event.
// TODO: Add this limitation to the documentation.
void DisplaySystemWayland::clipboard_set(const String &in_text) {
	MutexLock mutex_lock(wayland_thread.mutex);

	wayland_thread.selection_set_text(in_text);
}

String DisplaySystemWayland::clipboard_get() const {
	MutexLock mutex_lock(wayland_thread.mutex);

	Vector<uint8_t> data;

	const String text_mimes[] = {
		"text/plain;charset=utf-8",
		"text/plain",
	};

	for (String mime : text_mimes) {
		if (wayland_thread.selection_has_mime(mime)) {
			print_verbose(vformat("Selecting media type \"%s\" from offered types.", mime));
			data = wayland_thread.selection_get_mime(mime);
			break;
		}
	}

	return String::utf8((const char *)data.ptr(), data.size());
}

Ref<Image> DisplaySystemWayland::clipboard_get_image() const {
	MutexLock mutex_lock(wayland_thread.mutex);

	Ref<Image> image;
	image.instantiate();

	Error err = OK;

	// TODO: Fallback to next media type on missing module or parse error.
	if (wayland_thread.selection_has_mime("image/png")) {
		err = image->load_png_from_buffer(wayland_thread.selection_get_mime("image/png"));
	} else if (wayland_thread.selection_has_mime("image/jpeg")) {
		err = image->load_jpg_from_buffer(wayland_thread.selection_get_mime("image/jpeg"));
	} else if (wayland_thread.selection_has_mime("image/webp")) {
		err = image->load_webp_from_buffer(wayland_thread.selection_get_mime("image/webp"));
	} else if (wayland_thread.selection_has_mime("image/svg+xml")) {
		err = image->load_svg_from_buffer(wayland_thread.selection_get_mime("image/svg+xml"));
	} else if (wayland_thread.selection_has_mime("image/bmp")) {
		err = image->load_bmp_from_buffer(wayland_thread.selection_get_mime("image/bmp"));
	} else if (wayland_thread.selection_has_mime("image/x-tga")) {
		err = image->load_tga_from_buffer(wayland_thread.selection_get_mime("image/x-tga"));
	} else if (wayland_thread.selection_has_mime("image/x-targa")) {
		err = image->load_tga_from_buffer(wayland_thread.selection_get_mime("image/x-targa"));
	} else if (wayland_thread.selection_has_mime("image/ktx")) {
		err = image->load_ktx_from_buffer(wayland_thread.selection_get_mime("image/ktx"));
	} else if (wayland_thread.selection_has_mime("image/x-exr")) {
		err = image->load_exr_from_buffer(wayland_thread.selection_get_mime("image/x-exr"));
	}

	RETURN_VALUE_IF(err != OK, Ref<Image>());

	return image;
}

bool DisplaySystemWayland::clipboard_has_image() const {
	MutexLock mutex_lock(wayland_thread.mutex);

	return wayland_thread.selection_has_mime("image/png") ||
			wayland_thread.selection_has_mime("image/jpeg") ||
			wayland_thread.selection_has_mime("image/webp") ||
			wayland_thread.selection_has_mime("image/svg+xml") ||
			wayland_thread.selection_has_mime("image/bmp") ||
			wayland_thread.selection_has_mime("image/x-tga") ||
			wayland_thread.selection_has_mime("image/x-targa") ||
			wayland_thread.selection_has_mime("image/ktx") ||
			wayland_thread.selection_has_mime("image/x-exr");
}

void DisplaySystemWayland::clipboard_set_primary(const String &in_text) {
	MutexLock mutex_lock(wayland_thread.mutex);

	wayland_thread.primary_set_text(in_text);
}

String DisplaySystemWayland::clipboard_get_primary() const {
	MutexLock mutex_lock(wayland_thread.mutex);

	Vector<uint8_t> data;

	const String text_mimes[] = {
		"text/plain;charset=utf-8",
		"text/plain",
	};

	for (String mime : text_mimes) {
		if (wayland_thread.primary_has_mime(mime)) {
			print_verbose(vformat("Selecting media type \"%s\" from offered types.", mime));
			data = wayland_thread.primary_get_mime(mime);
			break;
		}
	}

	return String::utf8((const char *)data.ptr(), data.size());
}

int DisplaySystemWayland::get_screen_count() const {
	MutexLock mutex_lock(wayland_thread.mutex);
	return wayland_thread.get_screen_count();
}

int DisplaySystemWayland::get_primary_screen() const {
	// AFAIK Wayland doesn't allow knowing (nor we care) about which screen is
	// primary.
	return 0;
}

Point2i DisplaySystemWayland::screen_get_position(int in_screen) const {
	MutexLock mutex_lock(wayland_thread.mutex);

	in_screen = _get_screen_index(in_screen);
	int screen_count = get_screen_count();
	RETURN_VALUE_IF_BAD_INDEX(in_screen, screen_count, Point2i());

	return wayland_thread.screen_get_data(in_screen).position;
}

Size2i DisplaySystemWayland::screen_get_size(int in_screen) const {
	MutexLock mutex_lock(wayland_thread.mutex);

	in_screen = _get_screen_index(in_screen);
	int screen_count = get_screen_count();
	RETURN_VALUE_IF_BAD_INDEX(in_screen, screen_count, Size2i());

	return wayland_thread.screen_get_data(in_screen).size;
}

Rect2i DisplaySystemWayland::screen_get_usable_rect(int in_screen) const {
	in_screen = _get_screen_index(in_screen);
	int screen_count = get_screen_count();
	RETURN_VALUE_IF_BAD_INDEX(in_screen, screen_count, Rect2i());

	return Rect2i(screen_get_position(in_screen), screen_get_size(in_screen));
}

int DisplaySystemWayland::screen_get_dpi(int in_screen) const {
	MutexLock mutex_lock(wayland_thread.mutex);

	in_screen = _get_screen_index(in_screen);
	int screen_count = get_screen_count();
	RETURN_VALUE_IF_BAD_INDEX(in_screen, screen_count, 96);

	const WaylandThread::ScreenData &data = wayland_thread.screen_get_data(in_screen);

	int width_mm = data.physical_size.width;
	int height_mm = data.physical_size.height;

	double xdpi = (width_mm ? data.size.width / (double)width_mm * 25.4 : 0);
	double ydpi = (height_mm ? data.size.height / (double)height_mm * 25.4 : 0);

	if (xdpi || ydpi) {
		return (xdpi + ydpi) / (xdpi && ydpi ? 2 : 1);
	}

	// Could not get DPI.
	return 96;
}

float DisplaySystemWayland::screen_get_scale(int in_screen) const {
	MutexLock mutex_lock(wayland_thread.mutex);

	if (in_screen == DisplaySystemEnums::SCREEN_OF_MAIN_WINDOW) {
		// Wayland does not expose fractional scale factors at the screen-level, but
		// some code relies on it. Since this special screen is the default and a lot
		// of code relies on it, we'll return the window's scale, which is what we
		// really care about. After all, we have very little use of the actual screen
		// enumeration APIs and we're (for now) in single-window mode anyways.
		struct wl_surface *wl_surface = wayland_thread.window_get_wl_surface(DisplaySystemEnums::MAIN_WINDOW_ID);
		WaylandThread::WindowState *ws = wayland_thread.wl_surface_get_window_state(wl_surface);

		return wayland_thread.window_state_get_scale_factor(ws);
	}

	in_screen = _get_screen_index(in_screen);
	int screen_count = get_screen_count();
	RETURN_VALUE_IF_BAD_INDEX(in_screen, screen_count, 1.0f);

	return wayland_thread.screen_get_data(in_screen).scale;
}

float DisplaySystemWayland::screen_get_refresh_rate(int in_screen) const {
	MutexLock mutex_lock(wayland_thread.mutex);

	in_screen = _get_screen_index(in_screen);
	int screen_count = get_screen_count();
	RETURN_VALUE_IF_BAD_INDEX(in_screen, screen_count, SCREEN_REFRESH_RATE_FALLBACK);

	return wayland_thread.screen_get_data(in_screen).refresh_rate;
}

bool DisplaySystemWayland::is_touchscreen_available() const {
	MutexLock mutex_lock(wayland_thread.mutex);

	return wayland_thread.input_has_touch() || (Input::get_singleton() && Input::get_singleton()->is_emulating_touch_from_mouse());
}

void DisplaySystemWayland::screen_set_keep_on(bool in_enable) {
	MutexLock mutex_lock(wayland_thread.mutex);

	// FIXME: For some reason this does not also windows from the wayland thread.

	if (screen_is_kept_on() == in_enable) {
		return;
	}

	wayland_thread.window_set_idle_inhibition(DisplaySystemEnums::MAIN_WINDOW_ID, in_enable);

#ifdef DBUS_ENABLED
	if (portal_desktop && portal_desktop->is_inhibit_supported()) {
		if (in_enable) {
			// Attach the inhibit request to the main window, not the last focused window,
			// on the basis that inhibiting the screensaver is global state for the application.
			DisplaySystemEnums::WindowID window_id = DisplaySystemEnums::MAIN_WINDOW_ID;
			WaylandThread::WindowState *ws = wayland_thread.wl_surface_get_window_state(wayland_thread.window_get_wl_surface(window_id));
			screensaver_inhibited = portal_desktop->inhibit(ws ? ws->exported_handle : String());
		} else {
			portal_desktop->uninhibit();
			screensaver_inhibited = false;
		}
	} else if (screensaver) {
		if (in_enable) {
			screensaver->inhibit();
		} else {
			screensaver->uninhibit();
		}

		screensaver_inhibited = in_enable;
	}
#endif
}

bool DisplaySystemWayland::screen_is_kept_on() const {
	// FIXME: Multiwindow support.
#ifdef DBUS_ENABLED
	return wayland_thread.window_get_idle_inhibition(DisplaySystemEnums::MAIN_WINDOW_ID) || screensaver_inhibited;
#else
	return wayland_thread.window_get_idle_inhibition(DisplaySystemEnums::MAIN_WINDOW_ID);
#endif
}

Vector<DisplaySystemEnums::WindowID> DisplaySystemWayland::get_window_list() const {
	MutexLock mutex_lock(wayland_thread.mutex);

	Vector<int> ret;
	for (const KeyValue<DisplaySystemEnums::WindowID, WindowData> &E : windows) {
		ret.push_back(E.key);
	}
	return ret;
}

DisplaySystemEnums::WindowID DisplaySystemWayland::create_sub_window(DisplaySystemEnums::WindowMode in_mode, DisplaySystemEnums::VSyncMode in_vsync_mode, uint32_t in_flags_arg, const Rect2i &in_rect_arg, bool in_exclusive, DisplaySystemEnums::WindowID in_transient_parent) {
	DisplaySystemEnums::WindowID id = ++window_id_counter;
	WindowData &wd = windows[id];

	wd.id = id;
	wd.mode = in_mode;
	wd.flags = in_flags_arg;
	wd.vsync_mode = in_vsync_mode;

	if (!AccessibilitySystem::get_singleton()->window_create(wd.id, nullptr)) {
		if (OS::get_singleton()->is_stdout_verbose()) {
			PRINT_ERROR("Can't create an accessibility adapter for window, accessibility support disabled!");
		}
	}

	// NOTE: Remember to clear its position if this window will be a toplevel. We
	// can only know once we show it.
	wd.rect = in_rect_arg;

	wd.title = "Orblit";
	wd.parent_id = in_transient_parent;
	return id;
}

void DisplaySystemWayland::show_window(DisplaySystemEnums::WindowID in_window_id) {
	MutexLock mutex_lock(wayland_thread.mutex);

	RETURN_IF(!windows.has(in_window_id));

	WindowData &wd = windows[in_window_id];

	if (!wd.created) {
		DEBUG_LOG_WAYLAND(vformat("Showing window %d", in_window_id));
		// Showing this window will reset its mode with whatever the compositor
		// reports. We'll save the mode beforehand so that we can reapply it later.
		// TODO: Fix/Port/Move/Whatever to `WaylandThread` APIs.
		DisplaySystemEnums::WindowMode setup_mode = wd.mode;

		// Let's determine the closest toplevel. For toplevels it will be themselves,
		// for popups the first toplevel ancestor it finds.
		DisplaySystemEnums::WindowID root_id = wd.id;
		while (root_id != DisplaySystemEnums::INVALID_WINDOW_ID && window_get_flag(DisplaySystemEnums::WINDOW_FLAG_POPUP_WM_HINT, root_id)) {
			root_id = windows[root_id].parent_id;
		}
		RETURN_IF(root_id == DisplaySystemEnums::INVALID_WINDOW_ID);

		wd.root_id = root_id;

		if (!window_get_flag(DisplaySystemEnums::WINDOW_FLAG_POPUP_WM_HINT, in_window_id)) {
			// NOTE: DO **NOT** KEEP THE POSITION SET FOR TOPLEVELS. Wayland does not
			// track them and we're gonna get our events transformed in unexpected ways.
			wd.rect.position = Point2i();

			DEBUG_LOG_WAYLAND(vformat("Creating regular window of size %s", wd.rect.size));
			wayland_thread.window_create(in_window_id, wd.rect.size, wd.parent_id);
			wayland_thread.window_set_min_size(in_window_id, wd.min_size);
			wayland_thread.window_set_max_size(in_window_id, wd.max_size);
			wayland_thread.window_set_app_id(in_window_id, _get_app_id_from_context(context));
			wayland_thread.window_set_borderless(in_window_id, window_get_flag(DisplaySystemEnums::WINDOW_FLAG_BORDERLESS, in_window_id));

			// Since it can't have a position. Let's tell the window node the news by
			// sending the actual rect to it.
			if (wd.rect_changed_callback.is_valid()) {
				wd.rect_changed_callback.call(wd.rect);
			}
		} else {
			DEBUG_LOG_WAYLAND("!!!!! Making popup !!!!!");

			windows[root_id].popup_stack.push_back(in_window_id);

			if (window_get_flag(DisplaySystemEnums::WINDOW_FLAG_POPUP, in_window_id)) {
				// Reroutes all input to it.
				popup_menu_list.push_back(in_window_id);
			}

			wayland_thread.window_create_popup(in_window_id, wd.parent_id, wd.rect);
		}

		wd.created = true;

		bool ready = wayland_thread.window_wait_ready(in_window_id, WINDOW_READY_TIMEOUT_MS);
		if (!ready) {
			PRINT_ERROR(vformat("Could not create window %d: timeout.", in_window_id));
			_send_window_event(DisplaySystemEnums::WINDOW_EVENT_FORCE_CLOSE, in_window_id);

			return;
		}

		// NOTE: The XDG shell protocol is built in a way that causes the window to
		// be immediately shown as soon as a valid buffer is assigned to it. Hence,
		// the only acceptable way of implementing window showing is to move the
		// graphics context window creation logic here.
#ifdef RD_ENABLED
		if (rendering_context) {
			union {
#ifdef VULKAN_ENABLED
				RenderingContextDriverVulkanWayland::WindowPlatformData vulkan;
#endif
			} wpd;
#ifdef VULKAN_ENABLED
			if (rendering_driver == "vulkan") {
				wpd.vulkan.surface = wayland_thread.window_get_wl_surface(wd.id);
				RETURN_IF_NULL(wpd.vulkan.surface);
				wpd.vulkan.display = wayland_thread.get_wl_display();
			}
#endif
			Error err = rendering_context->window_create(wd.id, &wpd);
			RETURN_IF_MSG(err != OK, vformat("Can't create a %s window", rendering_driver));

			rendering_context->window_set_size(wd.id, wd.rect.size.width, wd.rect.size.height);

			// NOTE: Looks like we have to set the vsync mode before creating the screen
			// or it won't work. Resist any temptation.
			window_set_vsync_mode(wd.vsync_mode, in_window_id);
		}

		if (rendering_device) {
			rendering_device->screen_create(wd.id);
		}
#endif

#ifdef GLES3_ENABLED
		if (egl_manager) {
			struct wl_surface *wl_surface = wayland_thread.window_get_wl_surface(wd.id);
			RETURN_IF_NULL(wl_surface);
			wd.wl_egl_window = wl_egl_window_create(wl_surface, wd.rect.size.width, wd.rect.size.height);

			Error err = egl_manager->window_create(in_window_id, wayland_thread.get_wl_display(), wd.wl_egl_window, wd.rect.size.width, wd.rect.size.height);
			RETURN_IF_MSG(err == ERR_CANT_CREATE, "Can't show a GLES3 window.");

			window_set_vsync_mode(wd.vsync_mode, in_window_id);
		}
#endif

		// NOTE: Some public window-handling methods might depend on this flag being
		// set. Make sure the method you're calling does not depend on it before this
		// assignment.
		wd.visible = true;

		// Actually try to apply the window's mode now that it's visible.
		window_set_mode(setup_mode, wd.id);

		wayland_thread.window_set_title(in_window_id, wd.title);
	}
}

void DisplaySystemWayland::delete_sub_window(DisplaySystemEnums::WindowID in_window_id) {
	MutexLock mutex_lock(wayland_thread.mutex);

	RETURN_IF_MSG(in_window_id == DisplaySystemEnums::MAIN_WINDOW_ID, "Main window can't be deleted");

	_delete_window(in_window_id);
}

DisplaySystemEnums::WindowID DisplaySystemWayland::window_get_active_popup() const {
	MutexLock mutex_lock(wayland_thread.mutex);

	if (!popup_menu_list.is_empty()) {
		return popup_menu_list.back()->get();
	}

	return DisplaySystemEnums::INVALID_WINDOW_ID;
}

void DisplaySystemWayland::window_set_popup_safe_rect(DisplaySystemEnums::WindowID in_window_arg, const Rect2i &in_rect_arg) {
	MutexLock mutex_lock(wayland_thread.mutex);

	RETURN_IF(!windows.has(in_window_arg));

	windows[in_window_arg].safe_rect = in_rect_arg;
}

Rect2i DisplaySystemWayland::window_get_popup_safe_rect(DisplaySystemEnums::WindowID in_window_arg) const {
	MutexLock mutex_lock(wayland_thread.mutex);

	RETURN_VALUE_IF(!windows.has(in_window_arg), Rect2i());

	return windows[in_window_arg].safe_rect;
}

int64_t DisplaySystemWayland::window_get_native_handle(DisplaySystemEnums::HandleType in_handle_type, DisplaySystemEnums::WindowID in_window_arg) const {
	MutexLock mutex_lock(wayland_thread.mutex);

	switch (in_handle_type) {
		case DisplaySystemEnums::DISPLAY_HANDLE: {
			return (int64_t)wayland_thread.get_wl_display();
		} break;

		case DisplaySystemEnums::WINDOW_HANDLE: {
			return (int64_t)wayland_thread.window_get_wl_surface(in_window_arg);
		} break;

		case DisplaySystemEnums::WINDOW_VIEW: {
			return 0; // Not supported.
		} break;

#ifdef GLES3_ENABLED
		case DisplaySystemEnums::OPENGL_CONTEXT: {
			if (egl_manager) {
				return (int64_t)egl_manager->get_context(in_window_arg);
			}
			return 0;
		} break;
		case DisplaySystemEnums::EGL_DISPLAY: {
			if (egl_manager) {
				return (int64_t)egl_manager->get_display(in_window_arg);
			}
			return 0;
		}
		case DisplaySystemEnums::EGL_CONFIG: {
			if (egl_manager) {
				return (int64_t)egl_manager->get_config(in_window_arg);
			}
			return 0;
		}
#endif // GLES3_ENABLED

		default: {
			return 0;
		} break;
	}
}

DisplaySystemEnums::WindowID DisplaySystemWayland::get_window_at_screen_position(const Point2i &in_position) const {
	// Standard Wayland APIs don't support this.
	return DisplaySystemEnums::MAIN_WINDOW_ID;
}

void DisplaySystemWayland::window_attach_instance_id(ObjectID in_instance, DisplaySystemEnums::WindowID in_window_id) {
	MutexLock mutex_lock(wayland_thread.mutex);

	RETURN_IF(!windows.has(in_window_id));

	windows[in_window_id].instance_id = in_instance;
}

ObjectID DisplaySystemWayland::window_get_attached_instance_id(DisplaySystemEnums::WindowID in_window_id) const {
	MutexLock mutex_lock(wayland_thread.mutex);

	RETURN_VALUE_IF(!windows.has(in_window_id), ObjectID());

	return windows[in_window_id].instance_id;
}

void DisplaySystemWayland::window_set_title(const String &in_title, DisplaySystemEnums::WindowID in_window_id) {
	MutexLock mutex_lock(wayland_thread.mutex);

	RETURN_IF(!windows.has(in_window_id));

	WindowData &wd = windows[in_window_id];

	wd.title = in_title;

	if (wd.created) {
		wayland_thread.window_set_title(in_window_id, wd.title);
	}
}

void DisplaySystemWayland::window_set_mouse_passthrough(const Vector<Vector2> &in_region_arg, DisplaySystemEnums::WindowID in_window_id) {
	MutexLock mutex_lock(wayland_thread.mutex);

	RETURN_IF(!windows.has(in_window_id));

	WindowData &wd = windows[in_window_id];
	if (wd.mpass_region == in_region_arg) {
		return;
	}

	wd.mpass_region = in_region_arg;

	wayland_thread.window_set_input_region(in_window_id, window_get_flag(DisplaySystemEnums::WINDOW_FLAG_MOUSE_PASSTHROUGH), wd.mpass_region);
}

void DisplaySystemWayland::window_set_rect_changed_callback(const Callable &in_callable, DisplaySystemEnums::WindowID in_window_id) {
	MutexLock mutex_lock(wayland_thread.mutex);

	RETURN_IF(!windows.has(in_window_id));

	windows[in_window_id].rect_changed_callback = in_callable;
}

void DisplaySystemWayland::window_set_window_event_callback(const Callable &in_callable, DisplaySystemEnums::WindowID in_window_id) {
	MutexLock mutex_lock(wayland_thread.mutex);

	RETURN_IF(!windows.has(in_window_id));

	windows[in_window_id].window_event_callback = in_callable;
}

void DisplaySystemWayland::window_set_input_event_callback(const Callable &in_callable, DisplaySystemEnums::WindowID in_window_id) {
	MutexLock mutex_lock(wayland_thread.mutex);

	RETURN_IF(!windows.has(in_window_id));

	windows[in_window_id].input_event_callback = in_callable;
}

void DisplaySystemWayland::window_set_input_text_callback(const Callable &in_callable, DisplaySystemEnums::WindowID in_window_id) {
	MutexLock mutex_lock(wayland_thread.mutex);

	RETURN_IF(!windows.has(in_window_id));

	windows[in_window_id].input_text_callback = in_callable;
}

void DisplaySystemWayland::window_set_drop_files_callback(const Callable &in_callable, DisplaySystemEnums::WindowID in_window_id) {
	MutexLock mutex_lock(wayland_thread.mutex);

	RETURN_IF(!windows.has(in_window_id));

	windows[in_window_id].drop_files_callback = in_callable;
}

int DisplaySystemWayland::window_get_current_screen(DisplaySystemEnums::WindowID in_window_id) const {
	RETURN_VALUE_IF(!windows.has(in_window_id), DisplaySystemEnums::INVALID_SCREEN);
	// Standard Wayland APIs don't support getting the screen of a window.
	return 0;
}

void DisplaySystemWayland::window_set_current_screen(int in_screen, DisplaySystemEnums::WindowID in_window_id) {
	// Standard Wayland APIs don't support setting the screen of a window.
}

Point2i DisplaySystemWayland::window_get_position(DisplaySystemEnums::WindowID in_window_id) const {
	MutexLock mutex_lock(wayland_thread.mutex);

	return windows[in_window_id].rect.position;
}

Point2i DisplaySystemWayland::window_get_position_with_decorations(DisplaySystemEnums::WindowID in_window_id) const {
	MutexLock mutex_lock(wayland_thread.mutex);

	return windows[in_window_id].rect.position;
}

void DisplaySystemWayland::window_set_position(const Point2i &in_position, DisplaySystemEnums::WindowID in_window_id) {
	// Unsupported with toplevels.
}

void DisplaySystemWayland::window_set_max_size(const Size2i in_size_arg, DisplaySystemEnums::WindowID in_window_id) {
	MutexLock mutex_lock(wayland_thread.mutex);

	DEBUG_LOG_WAYLAND(vformat("window max size set to %s", in_size_arg));

	if (in_size_arg.x < 0 || in_size_arg.y < 0) {
		RETURN_AFTER_ERROR_MSG("Maximum window size can't be negative!");
	}

	RETURN_IF(!windows.has(in_window_id));
	WindowData &wd = windows[in_window_id];

	// FIXME: Is `in_size_arg.x < wd.min_size.x || in_size_arg.y < wd.min_size.y` == `in_size_arg < wd.min_size`?
	if ((in_size_arg != Size2i()) && ((in_size_arg.x < wd.min_size.x) || (in_size_arg.y < wd.min_size.y))) {
		PRINT_ERROR("Maximum window size can't be smaller than minimum window size!");
		return;
	}

	wd.max_size = in_size_arg;

	if (wd.created) {
		wayland_thread.window_set_max_size(in_window_id, in_size_arg);
	}
}

Size2i DisplaySystemWayland::window_get_max_size(DisplaySystemEnums::WindowID in_window_id) const {
	MutexLock mutex_lock(wayland_thread.mutex);

	RETURN_VALUE_IF(!windows.has(in_window_id), Size2i());
	return windows[in_window_id].max_size;
}

void DisplaySystemWayland::gl_window_make_current(DisplaySystemEnums::WindowID in_window_id) {
#ifdef GLES3_ENABLED
	if (egl_manager) {
		egl_manager->window_make_current(in_window_id);
	}
#endif
}

void DisplaySystemWayland::window_set_transient(DisplaySystemEnums::WindowID in_window_id, DisplaySystemEnums::WindowID in_parent) {
	MutexLock mutex_lock(wayland_thread.mutex);

	RETURN_IF(!windows.has(in_window_id));
	WindowData &wd = windows[in_window_id];

	RETURN_IF(wd.parent_id == in_parent);

	if (in_parent != DisplaySystemEnums::INVALID_WINDOW_ID) {
		RETURN_IF(!windows.has(in_parent));
		RETURN_IF_MSG(wd.parent_id != DisplaySystemEnums::INVALID_WINDOW_ID, "Window already has a transient parent");
		wd.parent_id = in_parent;

		// NOTE: Looks like live unparenting is not really practical unfortunately.
		// See WaylandThread::window_set_parent for more info.
		if (wd.created) {
			wayland_thread.window_set_parent(in_window_id, in_parent);
		}
	}
}

void DisplaySystemWayland::window_set_min_size(const Size2i in_size_arg, DisplaySystemEnums::WindowID in_window_id) {
	MutexLock mutex_lock(wayland_thread.mutex);

	DEBUG_LOG_WAYLAND(vformat("window minsize set to %s", in_size_arg));

	RETURN_IF(!windows.has(in_window_id));
	WindowData &wd = windows[in_window_id];

	if (in_size_arg.x < 0 || in_size_arg.y < 0) {
		RETURN_AFTER_ERROR_MSG("Minimum window size can't be negative!");
	}

	// FIXME: Is `in_size_arg.x > wd.max_size.x || in_size_arg.y > wd.max_size.y` == `in_size_arg > wd.max_size`?
	if ((in_size_arg != Size2i()) && (wd.max_size != Size2i()) && ((in_size_arg.x > wd.max_size.x) || (in_size_arg.y > wd.max_size.y))) {
		PRINT_ERROR("Minimum window size can't be larger than maximum window size!");
		return;
	}

	wd.min_size = in_size_arg;

	if (wd.created) {
		wayland_thread.window_set_min_size(in_window_id, in_size_arg);
	}
}

Size2i DisplaySystemWayland::window_get_min_size(DisplaySystemEnums::WindowID in_window_id) const {
	MutexLock mutex_lock(wayland_thread.mutex);

	RETURN_VALUE_IF(!windows.has(in_window_id), Size2i());
	return windows[in_window_id].min_size;
}

void DisplaySystemWayland::window_set_size(const Size2i in_size_arg, DisplaySystemEnums::WindowID in_window_id) {
	MutexLock mutex_lock(wayland_thread.mutex);

	RETURN_IF(!windows.has(in_window_id));
	WindowData &wd = windows[in_window_id];

	if (wd.rect.size == in_size_arg) {
		return;
	}

	Size2i new_size = in_size_arg;
	new_size = in_size_arg.maxi(1);

	if (wd.created) {
		new_size = wayland_thread.window_set_size(in_window_id, in_size_arg);
	}

	_update_window_rect(Rect2i(wd.rect.position, new_size), in_window_id);
}

Size2i DisplaySystemWayland::window_get_size(DisplaySystemEnums::WindowID in_window_id) const {
	MutexLock mutex_lock(wayland_thread.mutex);

	RETURN_VALUE_IF(!windows.has(in_window_id), Size2i());
	return windows[in_window_id].rect.size;
}

Size2i DisplaySystemWayland::window_get_size_with_decorations(DisplaySystemEnums::WindowID in_window_id) const {
	MutexLock mutex_lock(wayland_thread.mutex);

	// I don't think there's a way of actually knowing the size of the window
	// decoration in Wayland, at least in the case of SSDs, nor that it would be
	// that useful in this case. We'll just return the main window's size.
	RETURN_VALUE_IF(!windows.has(in_window_id), Size2i());
	return windows[in_window_id].rect.size;
}

float DisplaySystemWayland::window_get_scale(DisplaySystemEnums::WindowID in_window_id) const {
	MutexLock mutex_lock(wayland_thread.mutex);

	const WaylandThread::WindowState *ws = wayland_thread.window_get_state(in_window_id);
	RETURN_VALUE_IF_NULL(ws, 1);

	return wayland_thread.window_state_get_scale_factor(ws);
}

void DisplaySystemWayland::window_set_mode(DisplaySystemEnums::WindowMode in_mode, DisplaySystemEnums::WindowID in_window_id) {
	MutexLock mutex_lock(wayland_thread.mutex);

	RETURN_IF(!windows.has(in_window_id));
	WindowData &wd = windows[in_window_id];

	if (!wd.created) {
		return;
	}

	wayland_thread.window_try_set_mode(in_window_id, in_mode);
}

void DisplaySystemWayland::window_set_icon(const Ref<Image> &in_icon, DisplaySystemEnums::WindowID in_window_id) {
	MutexLock mutex_lock(wayland_thread.mutex);

	RETURN_IF(!windows.has(in_window_id));
	wayland_thread.set_icon(in_icon, in_window_id);
}

DisplaySystemEnums::WindowMode DisplaySystemWayland::window_get_mode(DisplaySystemEnums::WindowID in_window_id) const {
	MutexLock mutex_lock(wayland_thread.mutex);

	RETURN_VALUE_IF(!windows.has(in_window_id), DisplaySystemEnums::WINDOW_MODE_WINDOWED);
	const WindowData &wd = windows[in_window_id];

	if (!wd.created) {
		return DisplaySystemEnums::WINDOW_MODE_WINDOWED;
	}

	return wayland_thread.window_get_mode(in_window_id);
}

bool DisplaySystemWayland::window_is_maximize_allowed(DisplaySystemEnums::WindowID in_window_id) const {
	MutexLock mutex_lock(wayland_thread.mutex);

	return wayland_thread.window_can_set_mode(in_window_id, DisplaySystemEnums::WINDOW_MODE_MAXIMIZED);
}

void DisplaySystemWayland::window_set_flag(DisplaySystemEnums::WindowFlags p_flag, bool in_enabled, DisplaySystemEnums::WindowID in_window_id) {
	MutexLock mutex_lock(wayland_thread.mutex);

	RETURN_IF(!windows.has(in_window_id));
	WindowData &wd = windows[in_window_id];

	DEBUG_LOG_WAYLAND(vformat("Window set flag %d", p_flag));

	switch (p_flag) {
		case DisplaySystemEnums::WINDOW_FLAG_BORDERLESS: {
			wayland_thread.window_set_borderless(in_window_id, in_enabled);
		} break;

		case DisplaySystemEnums::WINDOW_FLAG_POPUP: {
			RETURN_IF_MSG(in_window_id == DisplaySystemEnums::MAIN_WINDOW_ID, "Main window can't be popup.");
			RETURN_IF_MSG(wd.created && (wd.flags & DisplaySystemEnums::WINDOW_FLAG_POPUP_BIT) != in_enabled, "Popup flag can't changed while window is opened.");
		} break;

		case DisplaySystemEnums::WINDOW_FLAG_POPUP_WM_HINT: {
			RETURN_IF_MSG(in_window_id == DisplaySystemEnums::MAIN_WINDOW_ID, "Main window can't have popup hint.");
			RETURN_IF_MSG(wd.created && (wd.flags & DisplaySystemEnums::WINDOW_FLAG_POPUP_WM_HINT_BIT) != in_enabled, "Popup hint can't changed while window is opened.");
		} break;

		case DisplaySystemEnums::WINDOW_FLAG_MOUSE_PASSTHROUGH: {
			wayland_thread.window_set_input_region(in_window_id, in_enabled, wd.mpass_region);
		} break;

		default: {
		}
	}

	if (in_enabled) {
		wd.flags |= 1 << p_flag;
	} else {
		wd.flags &= ~(1 << p_flag);
	}
}

bool DisplaySystemWayland::window_get_flag(DisplaySystemEnums::WindowFlags p_flag, DisplaySystemEnums::WindowID in_window_id) const {
	MutexLock mutex_lock(wayland_thread.mutex);

	RETURN_VALUE_IF(!windows.has(in_window_id), false);
	return windows[in_window_id].flags & (1 << p_flag);
}

void DisplaySystemWayland::window_request_attention(DisplaySystemEnums::WindowID in_window_id) {
	MutexLock mutex_lock(wayland_thread.mutex);

	DEBUG_LOG_WAYLAND("Requested attention.");

	wayland_thread.window_request_attention(in_window_id, false);
}

void DisplaySystemWayland::window_move_to_foreground(DisplaySystemEnums::WindowID in_window_id) {
	wayland_thread.window_request_attention(in_window_id, true);
}

bool DisplaySystemWayland::window_is_focused(DisplaySystemEnums::WindowID in_window_id) const {
	MutexLock mutex_lock(wayland_thread.mutex);

	return wayland_thread.pointer_get_pointed_window_id() == in_window_id;
}

bool DisplaySystemWayland::window_can_draw(DisplaySystemEnums::WindowID in_window_id) const {
	MutexLock mutex_lock(wayland_thread.mutex);

	uint64_t last_frame_time = wayland_thread.window_get_last_frame_time(in_window_id);
	uint64_t time_since_frame = OS::get_singleton()->get_ticks_usec() - last_frame_time;

	if (time_since_frame > WAYLAND_MAX_FRAME_TIME_US) {
		return false;
	}

	if (wayland_thread.window_is_suspended(in_window_id)) {
		return false;
	}

	return suspend_state == SuspendState::NONE;
}

bool DisplaySystemWayland::can_any_window_draw() const {
	return suspend_state == SuspendState::NONE;
}

void DisplaySystemWayland::window_set_ime_active(const bool in_active, DisplaySystemEnums::WindowID in_window_id) {
	MutexLock mutex_lock(wayland_thread.mutex);

	wayland_thread.window_set_ime_active(in_active, in_window_id);
}

void DisplaySystemWayland::window_set_ime_position(const Point2i &in_pos_arg, DisplaySystemEnums::WindowID in_window_id) {
	MutexLock mutex_lock(wayland_thread.mutex);

	wayland_thread.window_set_ime_position(in_pos_arg, in_window_id);
}

int DisplaySystemWayland::accessibility_should_increase_contrast() const {
#ifdef DBUS_ENABLED
	if (!portal_desktop) {
		return -1;
	}
	return portal_desktop->get_high_contrast();
#endif
	return -1;
}

int DisplaySystemWayland::accessibility_screen_reader_active() const {
#ifdef DBUS_ENABLED
	if (atspi_monitor && atspi_monitor->is_supported()) {
		return atspi_monitor->is_active();
	}
#endif
	return -1;
}

Point2i DisplaySystemWayland::ime_get_selection() const {
	return ime_selection;
}

String DisplaySystemWayland::ime_get_text() const {
	return ime_text;
}

// NOTE: While Wayland is supposed to be tear-free, wayland-protocols version
// 1.30 added a protocol for allowing async flips which is supposed to be
// handled by drivers such as Vulkan. We can then just ask to disable v-sync and
// hope for the best. See: https://gitlab.freedesktop.org/wayland/wayland-protocols/-/commit/6394f0b4f3be151076f10a845a2fb131eeb56706
void DisplaySystemWayland::window_set_vsync_mode(DisplaySystemEnums::VSyncMode in_vsync_mode, DisplaySystemEnums::WindowID in_window_id) {
	MutexLock mutex_lock(wayland_thread.mutex);

	WindowData &wd = windows[in_window_id];

#ifdef RD_ENABLED
	if (rendering_context) {
		rendering_context->window_set_vsync_mode(in_window_id, in_vsync_mode);

		wd.emulate_vsync = (!wayland_thread.is_fifo_available() && rendering_context->window_get_vsync_mode(in_window_id) == DisplaySystemEnums::VSYNC_ENABLED);

		if (wd.emulate_vsync) {
			print_verbose("VSYNC: manually throttling frames using MAILBOX.");
			rendering_context->window_set_vsync_mode(in_window_id, DisplaySystemEnums::VSYNC_MAILBOX);
		}
	}
#endif // VULKAN_ENABLED

#ifdef GLES3_ENABLED
	if (egl_manager) {
		egl_manager->set_use_vsync(in_vsync_mode != DisplaySystemEnums::VSYNC_DISABLED);

		// NOTE: Mesa's EGL implementation does not seem to make use of fifo_v1 so
		// we'll have to always emulate V-Sync.
		wd.emulate_vsync = egl_manager->is_using_vsync();

		if (wd.emulate_vsync) {
			print_verbose("VSYNC: manually throttling frames with swap delay 0.");
			egl_manager->set_use_vsync(false);
		}
	}
#endif // GLES3_ENABLED
}

DisplaySystemEnums::VSyncMode DisplaySystemWayland::window_get_vsync_mode(DisplaySystemEnums::WindowID in_window_id) const {
	const WindowData &wd = windows[in_window_id];
	if (wd.emulate_vsync) {
		return DisplaySystemEnums::VSYNC_ENABLED;
	}

#ifdef VULKAN_ENABLED
	if (rendering_context) {
		return rendering_context->window_get_vsync_mode(in_window_id);
	}
#endif // VULKAN_ENABLED

#ifdef GLES3_ENABLED
	if (egl_manager) {
		return egl_manager->is_using_vsync() ? DisplaySystemEnums::VSYNC_ENABLED : DisplaySystemEnums::VSYNC_DISABLED;
	}
#endif // GLES3_ENABLED

	return DisplaySystemEnums::VSYNC_ENABLED;
}

void DisplaySystemWayland::window_start_drag(DisplaySystemEnums::WindowID in_window_arg) {
	MutexLock mutex_lock(wayland_thread.mutex);

	wayland_thread.window_start_drag(in_window_arg);
}

void DisplaySystemWayland::window_start_resize(DisplaySystemEnums::WindowResizeEdge in_edge, DisplaySystemEnums::WindowID in_window_arg) {
	MutexLock mutex_lock(wayland_thread.mutex);

	RETURN_IF_BAD_INDEX(int(in_edge), DisplaySystemEnums::WINDOW_EDGE_MAX);
	wayland_thread.window_start_resize(in_edge, in_window_arg);
}

void DisplaySystemWayland::_window_update_hdr_state(WindowData &in_window_arg) {
#if defined(RD_ENABLED)
	if (rendering_context) {
		DisplaySystemEnums::WindowID window_id = in_window_arg.id;
		// The `display/window/hdr/request_hdr_output` project setting makes the main window "request" HDR.
		// On Windows, this means enable HDR for the main window if it is on an HDR screen.
		// Since all screens support HDR on Wayland, we use whether the window "prefers" HDR or not instead.
		bool hdr_preferred = in_window_arg.color_profile.target_max_luminance > in_window_arg.color_profile.reference_luminance;
		bool hdr_desired = wayland_thread.supports_hdr() && hdr_preferred && in_window_arg.hdr_requested;

		if (rendering_context->window_get_hdr_output_enabled(window_id) != hdr_desired) {
			rendering_context->window_set_hdr_output_enabled(window_id, hdr_desired);
			_send_window_event(DisplaySystemEnums::WINDOW_EVENT_OUTPUT_MAX_LINEAR_VALUE_CHANGED, window_id);
		}

		if (hdr_desired) {
			rendering_context->window_set_hdr_output_max_luminance(window_id, in_window_arg.color_profile.target_max_luminance);
			rendering_context->window_set_hdr_output_reference_luminance(window_id, in_window_arg.color_profile.reference_luminance);
			rendering_context->window_set_hdr_output_linear_luminance_scale(window_id, in_window_arg.color_profile.target_max_luminance);

			in_window_arg.color_profile.named_primary = WP_COLOR_MANAGER_V1_PRIMARIES_SRGB;
			in_window_arg.color_profile.named_transfer_function = WP_COLOR_MANAGER_V1_TRANSFER_FUNCTION_EXT_LINEAR;
		} else {
			in_window_arg.color_profile.named_primary = WP_COLOR_MANAGER_V1_PRIMARIES_SRGB;
			in_window_arg.color_profile.named_transfer_function = WP_COLOR_MANAGER_V1_TRANSFER_FUNCTION_GAMMA22;
		}

		if (in_window_arg.visible) {
			MutexLock mutex_lock(wayland_thread.mutex);
			wayland_thread.window_set_color_profile(window_id, in_window_arg.color_profile);
		}
	}
#endif
}

bool DisplaySystemWayland::window_is_hdr_output_supported(DisplaySystemEnums::WindowID in_window_id) const {
	RETURN_VALUE_IF(!windows.has(in_window_id), false);
	bool renderer_supports_hdr_output = false;
	bool surface_supports_hdr_output = false;
#if defined(RD_ENABLED)
	if (rendering_device && rendering_device->has_feature(RenderingDevice::Features::SUPPORTS_HDR_OUTPUT)) {
		renderer_supports_hdr_output = true;
		surface_supports_hdr_output = rendering_device->screen_get_hdr_output_supported(in_window_id);
	}
#endif
	if (!renderer_supports_hdr_output) {
		return false;
	}

	if (!surface_supports_hdr_output) {
		return false;
	}

	const WindowData &wd = windows[in_window_id];

	return wd.color_profile.target_max_luminance > wd.color_profile.reference_luminance;
}

void DisplaySystemWayland::window_request_hdr_output(const bool in_enabled, DisplaySystemEnums::WindowID in_window_id) {
	if (in_enabled) {
		bool renderer_supports_hdr_output = false;
		bool surface_supports_hdr_output = false;
#if defined(RD_ENABLED)
		if (rendering_device && rendering_device->has_feature(RenderingDevice::Features::SUPPORTS_HDR_OUTPUT)) {
			renderer_supports_hdr_output = true;
			surface_supports_hdr_output = rendering_device->screen_get_hdr_output_supported(in_window_id);
		}
#endif
		if (!renderer_supports_hdr_output) {
			PRINT_WARNING("HDR output requested, but is not supported by the renderer or rendering device driver.");
			return;
		}

		if (!surface_supports_hdr_output) {
			PRINT_WARNING("HDR output requested, but the window does not support an HDR format.");
			return;
		}
	}

	RETURN_IF(!windows.has(in_window_id));
	WindowData &wd = windows[in_window_id];
	wd.hdr_requested = in_enabled;

	_window_update_hdr_state(wd);
}

bool DisplaySystemWayland::window_is_hdr_output_requested(DisplaySystemEnums::WindowID in_window_id) const {
	RETURN_VALUE_IF(!windows.has(in_window_id), false);
	const WindowData &wd = windows[in_window_id];
	return wd.hdr_requested;
}

bool DisplaySystemWayland::window_is_hdr_output_enabled(DisplaySystemEnums::WindowID in_window_id) const {
	RETURN_VALUE_IF(!windows.has(in_window_id), false);
#if defined(RD_ENABLED)
	if (rendering_context) {
		return rendering_context->window_get_hdr_output_enabled(in_window_id);
	}
#endif
	return false;
}

void DisplaySystemWayland::window_set_hdr_output_reference_luminance(const float in_reference_luminance, DisplaySystemEnums::WindowID in_window_id) {
	RETURN_IF(!windows.has(in_window_id));
	if (in_reference_luminance >= 0.0f) {
		PRINT_ERROR_ONCE("Manually setting reference white luminance is not supported on Linux devices, as they provide a user-facing brightness setting that directly controls reference white luminance.");
	}
}

float DisplaySystemWayland::window_get_hdr_output_reference_luminance(DisplaySystemEnums::WindowID in_window_id) const {
	return -1.0;
}

float DisplaySystemWayland::window_get_hdr_output_current_reference_luminance(DisplaySystemEnums::WindowID in_window_id) const {
	RETURN_VALUE_IF(!windows.has(in_window_id), 0.0);
#if defined(RD_ENABLED)
	if (rendering_context) {
		return rendering_context->window_get_hdr_output_reference_luminance(in_window_id);
	}
#endif
	return 0.0f;
}

void DisplaySystemWayland::window_set_hdr_output_max_luminance(const float in_max_luminance, DisplaySystemEnums::WindowID in_window_id) {
	RETURN_IF(!windows.has(in_window_id));
	if (in_max_luminance >= 0.0f) {
		PRINT_ERROR_ONCE("Manually setting max luminance is not supported on Linux devices as they provide a built-in method of calibrating max luminance without the need for additional apps or tools.");
	}
}

float DisplaySystemWayland::window_get_hdr_output_max_luminance(DisplaySystemEnums::WindowID in_window_id) const {
	return -1.0;
}

float DisplaySystemWayland::window_get_hdr_output_current_max_luminance(DisplaySystemEnums::WindowID in_window_id) const {
	RETURN_VALUE_IF(!windows.has(in_window_id), 0.0);
#if defined(RD_ENABLED)
	if (rendering_context) {
		return rendering_context->window_get_hdr_output_max_luminance(in_window_id);
	}
#endif
	return 0.0f;
}

float DisplaySystemWayland::window_get_output_max_linear_value(DisplaySystemEnums::WindowID in_window_id) const {
	RETURN_VALUE_IF(!windows.has(in_window_id), 1.0);
#if defined(RD_ENABLED)
	if (rendering_context) {
		return rendering_context->window_get_output_max_linear_value(in_window_id);
	}
#endif

	return 1.0f;
}

void DisplaySystemWayland::cursor_set_shape(DisplaySystemEnums::CursorShape in_shape) {
	RETURN_IF_BAD_INDEX(in_shape, DisplaySystemEnums::CURSOR_MAX);

	MutexLock mutex_lock(wayland_thread.mutex);

	if (in_shape == cursor_shape) {
		return;
	}

	cursor_shape = in_shape;

	if (mouse_mode != DisplaySystemEnums::MOUSE_MODE_VISIBLE && mouse_mode != DisplaySystemEnums::MOUSE_MODE_CONFINED) {
		// Hidden.
		return;
	}

	wayland_thread.cursor_set_shape(in_shape);
}

DisplaySystemEnums::CursorShape DisplaySystemWayland::cursor_get_shape() const {
	MutexLock mutex_lock(wayland_thread.mutex);

	return cursor_shape;
}

void DisplaySystemWayland::cursor_set_custom_image(const Ref<Resource> &in_cursor, DisplaySystemEnums::CursorShape in_shape, const Vector2 &in_hotspot) {
	MutexLock mutex_lock(wayland_thread.mutex);

	if (in_cursor.is_valid()) {
		HashMap<DisplaySystemEnums::CursorShape, CustomCursor>::Iterator cursor_c = custom_cursors.find(in_shape);

		if (cursor_c) {
			if (cursor_c->value.resource == in_cursor && cursor_c->value.hotspot == in_hotspot) {
				// We have a cached cursor. Nice.
				wayland_thread.cursor_set_shape(in_shape);
				return;
			}

			// We're changing this cursor; we'll have to rebuild it.
			custom_cursors.erase(in_shape);
			wayland_thread.cursor_shape_clear_custom_image(in_shape);
		}

		Ref<Image> image = _get_cursor_image_from_resource(in_cursor, in_hotspot);
		RETURN_IF(image.is_null());

		CustomCursor &cursor = custom_cursors[in_shape];

		cursor.resource = in_cursor;
		cursor.hotspot = in_hotspot;

		wayland_thread.cursor_shape_set_custom_image(in_shape, image, in_hotspot);

		wayland_thread.cursor_set_shape(in_shape);
	} else {
		// Clear cache and reset to default system cursor.
		wayland_thread.cursor_shape_clear_custom_image(in_shape);

		if (cursor_shape == in_shape) {
			wayland_thread.cursor_set_shape(in_shape);
		}

		if (custom_cursors.has(in_shape)) {
			custom_cursors.erase(in_shape);
		}
	}
}

bool DisplaySystemWayland::get_swap_cancel_ok() {
	return swap_cancel_ok;
}

Error DisplaySystemWayland::embed_process(DisplaySystemEnums::WindowID in_window_arg, ProcessID in_pid, const Rect2i &in_rect_arg, bool in_visible, bool in_grab_focus) {
	MutexLock mutex_lock(wayland_thread.mutex);

	struct orblit_embedding_compositor *ec = wayland_thread.get_embedding_compositor();
	RETURN_VALUE_IF_NULL_MSG(ec, ERR_BUG, "Missing embedded compositor interface");

	struct WaylandThread::EmbeddingCompositorState *ecs = WaylandThread::orblit_embedding_compositor_get_state(ec);
	RETURN_VALUE_IF_NULL(ecs, ERR_BUG);

	if (!ecs->mapped_clients.has(in_pid)) {
		return ERR_DOES_NOT_EXIST;
	}

	struct orblit_embedded_client *embedded_client = ecs->mapped_clients[in_pid];
	WaylandThread::EmbeddedClientState *client_data = (WaylandThread::EmbeddedClientState *)orblit_embedded_client_get_user_data(embedded_client);
	RETURN_VALUE_IF_NULL(client_data, ERR_BUG);

	if (in_grab_focus) {
		orblit_embedded_client_focus_window(embedded_client);
	}

	if (in_visible) {
		WaylandThread::WindowState *ws = wayland_thread.window_get_state(in_window_arg);
		RETURN_VALUE_IF_NULL(ws, ERR_BUG);

		struct xdg_toplevel *toplevel = ws->xdg_toplevel;
#ifdef LIBDECOR_ENABLED
		if (toplevel == nullptr && ws->libdecor_frame) {
			toplevel = libdecor_frame_get_xdg_toplevel(ws->libdecor_frame);
		}
#endif

		RETURN_VALUE_IF_NULL(toplevel, ERR_CANT_CREATE);

		orblit_embedded_client_set_embedded_window_parent(embedded_client, toplevel);

		double window_scale = WaylandThread::window_state_get_scale_factor(ws);

		Rect2i scaled_rect = in_rect_arg;
		scaled_rect.position = WaylandThread::scale_vector2i(scaled_rect.position, 1 / window_scale);
		scaled_rect.size = WaylandThread::scale_vector2i(scaled_rect.size, 1 / window_scale);

		print_verbose(vformat("Scaling embedded rect down by %f from %s to %s.", window_scale, in_rect_arg, scaled_rect));

		orblit_embedded_client_set_embedded_window_rect(embedded_client, scaled_rect.position.x, scaled_rect.position.y, scaled_rect.size.width, scaled_rect.size.height);
	} else {
		orblit_embedded_client_set_embedded_window_parent(embedded_client, nullptr);
	}

	return OK;
}

Error DisplaySystemWayland::request_close_embedded_process(ProcessID in_pid) {
	MutexLock mutex_lock(wayland_thread.mutex);

	struct orblit_embedding_compositor *ec = wayland_thread.get_embedding_compositor();
	RETURN_VALUE_IF_NULL_MSG(ec, ERR_BUG, "Missing embedded compositor interface");

	struct WaylandThread::EmbeddingCompositorState *ecs = WaylandThread::orblit_embedding_compositor_get_state(ec);
	RETURN_VALUE_IF_NULL(ecs, ERR_BUG);

	if (!ecs->mapped_clients.has(in_pid)) {
		return ERR_DOES_NOT_EXIST;
	}

	struct orblit_embedded_client *embedded_client = ecs->mapped_clients[in_pid];
	WaylandThread::EmbeddedClientState *client_data = (WaylandThread::EmbeddedClientState *)orblit_embedded_client_get_user_data(embedded_client);
	RETURN_VALUE_IF_NULL(client_data, ERR_BUG);

	orblit_embedded_client_embedded_window_request_close(embedded_client);
	return OK;
}

Error DisplaySystemWayland::remove_embedded_process(ProcessID in_pid) {
	return request_close_embedded_process(in_pid);
}

ProcessID DisplaySystemWayland::get_focused_process_id() {
	MutexLock mutex_lock(wayland_thread.mutex);

	ProcessID embedded_pid = wayland_thread.embedded_compositor_get_focused_pid();

	if (embedded_pid < 0) {
		return OS::get_singleton()->get_process_id();
	}

	return embedded_pid;
}

int DisplaySystemWayland::keyboard_get_layout_count() const {
	MutexLock mutex_lock(wayland_thread.mutex);

	return wayland_thread.keyboard_get_layout_count();
}

int DisplaySystemWayland::keyboard_get_current_layout() const {
	MutexLock mutex_lock(wayland_thread.mutex);

	return wayland_thread.keyboard_get_current_layout_index();
}

void DisplaySystemWayland::keyboard_set_current_layout(int in_index) {
	MutexLock mutex_lock(wayland_thread.mutex);

	wayland_thread.keyboard_set_current_layout_index(in_index);
}

String DisplaySystemWayland::keyboard_get_layout_language(int in_index) const {
	MutexLock mutex_lock(wayland_thread.mutex);

	// xkbcommon exposes only the layout's name, which looks like it overlaps with
	// its language.
	return wayland_thread.keyboard_get_layout_name(in_index);
}

String DisplaySystemWayland::keyboard_get_layout_name(int in_index) const {
	MutexLock mutex_lock(wayland_thread.mutex);

	return wayland_thread.keyboard_get_layout_name(in_index);
}

Key DisplaySystemWayland::keyboard_get_keycode_from_physical(Key in_keycode) const {
	MutexLock mutex_lock(wayland_thread.mutex);

	Key key = wayland_thread.keyboard_get_key_from_physical(in_keycode);

	// If not found, fallback to QWERTY.
	// This should match the behavior of the event pump.
	if (key == Key::NONE) {
		return in_keycode;
	}

	if (key >= Key::A + 32 && key <= Key::Z + 32) {
		key -= 'a' - 'A';
	}

	// Make it consistent with the keys returned by `Input`.
	if (key == Key::BACKTAB) {
		key = Key::TAB;
	}

	return key;
}

Key DisplaySystemWayland::keyboard_get_label_from_physical(Key in_keycode) const {
	MutexLock mutex_lock(wayland_thread.mutex);

	return wayland_thread.keyboard_get_label_from_physical(in_keycode);
}

bool DisplaySystemWayland::color_picker(const Callable &in_callback) {
#ifdef DBUS_ENABLED
	if (!portal_desktop) {
		return false;
	}
	MutexLock mutex_lock(wayland_thread.mutex);
	DisplaySystemEnums::WindowID window_id = DisplaySystemEnums::MAIN_WINDOW_ID;
	// TODO: Use window IDs for multiwindow support.
	WaylandThread::WindowState *ws = wayland_thread.wl_surface_get_window_state(wayland_thread.window_get_wl_surface(window_id));
	return portal_desktop->color_picker((ws ? ws->exported_handle : String()), in_callback);
#else
	return false;
#endif
}

void DisplaySystemWayland::try_suspend() {
	// Due to various reasons, we manually handle display synchronization by
	// waiting for a frame event (request to draw) or, if available, the actual
	// window's suspend status. When a window is suspended, we can avoid drawing
	// altogether, either because the compositor told us that we don't need to or
	// because the pace of the frame events became unreliable.
	bool frame = wayland_thread.wait_frame_suspend_ms(WAYLAND_MAX_FRAME_TIME_US / 1000);
	if (!frame) {
		suspend_state = SuspendState::TIMEOUT;
	}
}

void DisplaySystemWayland::process_events() {
	wayland_thread.mutex.lock();

	// Some behavior depends on the progress of the main thread.
	wayland_thread.main_loop_callback();

	while (wayland_thread.has_message()) {
		Ref<WaylandThread::Message> msg = wayland_thread.pop_message();

		Ref<WaylandThread::WindowHoverMessage> winhov_msg = msg;
		if (winhov_msg.is_valid()) {
			DisplaySystemEnums::WindowID winhov_id = winhov_msg->id;
			if (winhov_id != DisplaySystemEnums::INVALID_WINDOW_ID && !windows.has(winhov_id)) {
				// The window got deleted in the meantime. We can't depend on this message
				// as we likely done all the relevant handling ourselves here, in the main
				// thread.
				continue;
			}

			_hover_window(winhov_id);

			continue;
		}

		// The following `WindowMessage`s do not accept invalid windows. We can thus
		// consolidate everything in a single check.
		Ref<WaylandThread::WindowMessage> win_msg = msg;
		if (win_msg.is_valid()) {
			CONTINUE_IF_MSG(win_msg->id == DisplaySystemEnums::INVALID_WINDOW_ID, "Invalid window ID received from Wayland thread.");

			if (!windows.has(win_msg->id)) {
				// Window got probably deleted.
				continue;
			}
		}

		Ref<WaylandThread::WindowRectMessage> winrect_msg = msg;
		if (winrect_msg.is_valid()) {
			int scale = winrect_msg->buffer_scale;

			WaylandThread::WindowState *ws = wayland_thread.window_get_state(winrect_msg->id);
			CONTINUE_IF(ws == nullptr);

			if (scale == 0) {
				// This should *never* happen. We fallback to the latest scale but it might
				// have changed in the meantime to something invalid (non-integer divisor),
				// leading to a protocol error.
				PRINT_ERROR("Wayland Thread did not report buffer scale at the time of resize.");
				scale = wayland_thread.window_state_get_preferred_buffer_scale(ws);
			}

			wayland_thread.window_state_set_buffer_scale(ws, scale);

			_update_window_rect(winrect_msg->rect, winrect_msg->id);

			continue;
		}

		Ref<WaylandThread::WindowEventMessage> winev_msg = msg;
		if (winev_msg.is_valid() && windows.has(winev_msg->id)) {
			_send_window_event(winev_msg->event, winev_msg->id);

			if (winev_msg->event == DisplaySystemEnums::WINDOW_EVENT_FOCUS_IN) {
				AccessibilitySystem::get_singleton()->set_window_focused(winev_msg->id, true);
				if (OS::get_singleton()->get_main_loop()) {
					OS::get_singleton()->get_main_loop()->notification(MainLoop::NOTIFICATION_APPLICATION_FOCUS_IN);
				}
			} else if (winev_msg->event == DisplaySystemEnums::WINDOW_EVENT_FOCUS_OUT) {
				AccessibilitySystem::get_singleton()->set_window_focused(winev_msg->id, false);
				if (OS::get_singleton()->get_main_loop()) {
					OS::get_singleton()->get_main_loop()->notification(MainLoop::NOTIFICATION_APPLICATION_FOCUS_OUT);
				}
				Input::get_singleton()->release_pressed_events();
			}
			continue;
		}

		Ref<WaylandThread::InputEventMessage> inputev_msg = msg;
		if (inputev_msg.is_valid()) {
			bool process_popups = false;
			Point2 position;
			DisplaySystemEnums::WindowID window_id = DisplaySystemEnums::INVALID_WINDOW_ID;

			Ref<InputEventMouseButton> mb = inputev_msg->event;
			if (mb.is_valid()) {
				process_popups = (mb->is_pressed() && mb->get_button_mask() != last_mouse_monitor_mask);
				position = mb->get_position();
				window_id = mb->get_window_id();

				last_mouse_monitor_mask = mb->get_button_mask();
			}

			Ref<InputEventScreenTouch> st = inputev_msg->event;
			if (st.is_valid()) {
				process_popups = st->is_pressed() && (st->is_pressed() != last_touch_monitor_pressed);
				position = st->get_position();
				window_id = st->get_window_id();

				last_touch_monitor_pressed = st->is_pressed();
			}

			bool handled = false;

			if (!popup_menu_list.is_empty() && process_popups) {
				List<DisplaySystemEnums::WindowID>::Element *E = popup_menu_list.back();
				List<DisplaySystemEnums::WindowID>::Element *C = nullptr;

				Point2 global_pos = position + window_get_position(window_id);

				// Looking for the oldest popup to close.
				while (E) {
					WindowData &wd = windows[E->get()];
					if (wd.rect.has_point(global_pos)) {
						break;
					} else if (wd.safe_rect.has_point(global_pos)) {
						break;
					}

					C = E;
					E = E->prev();
				}

				if (C) {
					handled = true;
					_send_window_event(DisplaySystemEnums::WINDOW_EVENT_CLOSE_REQUEST, C->get());
				}
			}

			if (!handled) {
				Input::get_singleton()->parse_input_event(inputev_msg->event);
			}

			continue;
		}

		Ref<WaylandThread::DropFilesEventMessage> dropfiles_msg = msg;
		if (dropfiles_msg.is_valid()) {
			WindowData wd = windows[dropfiles_msg->id];

			if (wd.drop_files_callback.is_valid()) {
				Variant v_files = dropfiles_msg->files;
				const Variant *v_args[1] = { &v_files };
				Variant ret;
				Callable::CallError ce;
				wd.drop_files_callback.callp((const Variant **)&v_args, 1, ret, ce);
				if (ce.error != Callable::CallError::CALL_OK) {
					PRINT_ERROR(vformat("Failed to execute drop files callback: %s.", Variant::get_callable_error_text(wd.drop_files_callback, v_args, 1, ce)));
				}
			}
			continue;
		}

		Ref<WaylandThread::IMECommitEventMessage> ime_commit_msg = msg;
		if (ime_commit_msg.is_valid()) {
			for (int i = 0; i < ime_commit_msg->text.length(); i++) {
				const char32_t codepoint = ime_commit_msg->text[i];

				Ref<InputEventKey> ke;
				ke.instantiate();
				ke->set_window_id(ime_commit_msg->id);
				ke->set_pressed(true);
				ke->set_echo(false);
				ke->set_keycode(Key::NONE);
				ke->set_physical_keycode(Key::NONE);
				ke->set_key_label(Key::NONE);
				ke->set_unicode(codepoint);

				Input::get_singleton()->parse_input_event(ke);
			}
			ime_text = String();
			ime_selection = Vector2i();

			OS::get_singleton()->get_main_loop()->notification(MainLoop::NOTIFICATION_OS_IME_UPDATE);
			continue;
		}

		Ref<WaylandThread::IMEUpdateEventMessage> ime_update_msg = msg;
		if (ime_update_msg.is_valid()) {
			if (ime_text != ime_update_msg->text || ime_selection != ime_update_msg->selection) {
				ime_text = ime_update_msg->text;
				ime_selection = ime_update_msg->selection;

				OS::get_singleton()->get_main_loop()->notification(MainLoop::NOTIFICATION_OS_IME_UPDATE);
			}
			continue;
		}

		Ref<WaylandThread::ColorProfileMessage> color_profile_msg = msg;
		if (color_profile_msg.is_valid()) {
			WindowData &wd = windows[color_profile_msg->id];
			wd.color_profile = color_profile_msg->color_profile;

			_window_update_hdr_state(wd);
			_send_window_event(DisplaySystemEnums::WINDOW_EVENT_OUTPUT_MAX_LINEAR_VALUE_CHANGED, wd.id);
			continue;
		}
	}

	switch (suspend_state) {
		case SuspendState::NONE: {
			bool emulate_vsync = false;
			for (KeyValue<DisplaySystemEnums::WindowID, WindowData> &pair : windows) {
				if (pair.value.emulate_vsync) {
					emulate_vsync = true;
					break;
				}
			}

			if (emulate_vsync) {
				// Due to the way legacy suspension works, we have to treat low processor
				// usage mode very differently than the regular one.
				if (OS::get_singleton()->is_in_low_processor_usage_mode()) {
					// NOTE: We must avoid committing a surface if we expect a new frame, as we
					// might otherwise commit some inconsistent data (e.g. buffer scale). Note
					// that if a new frame is expected it's going to be committed by the renderer
					// soon anyways.
					if (!RenderingSystem::get_singleton()->has_changed()) {
						// We _can't_ commit in a different thread (such as in the frame callback
						// itself) because we would risk to step on the renderer's feet, which would
						// cause subtle but severe issues, such as crashes on setups with explicit
						// sync. This isn't normally a problem, as the renderer commits at every
						// frame (which is what we need for atomic surface updates anyways), but in
						// low processor usage mode that expectation is broken. When it's on, our
						// frame rate stops being constant. This also reflects in the frame
						// information we use for legacy suspension. In order to avoid issues, let's
						// manually commit all surfaces, so that we can get fresh frame data.
						wayland_thread.commit_surfaces();
						try_suspend();
					}
				} else {
					try_suspend();
				}
			}

			if (wayland_thread.is_suspended()) {
				suspend_state = SuspendState::CAPABILITY;
			}

			if (suspend_state == SuspendState::TIMEOUT) {
				DEBUG_LOG_WAYLAND("Suspending. Reason: timeout.");
			} else if (suspend_state == SuspendState::CAPABILITY) {
				DEBUG_LOG_WAYLAND("Suspending. Reason: capability.");
			}
		} break;

		case SuspendState::TIMEOUT: {
			// Certain compositors might not report the "suspended" wm_capability flag.
			// Because of this we'll wake up at the next frame event, indicating the
			// desire for the compositor to let us repaint.
			if (wayland_thread.get_reset_frame()) {
				suspend_state = SuspendState::NONE;
				DEBUG_LOG_WAYLAND("Unsuspending from timeout.");
			}

			// Since we're not rendering, nothing is committing the windows'
			// surfaces. We have to do it ourselves.
			wayland_thread.commit_surfaces();
		} break;

		case SuspendState::CAPABILITY: {
			// If we suspended by capability we can assume that it will be reset when
			// the compositor wants us to repaint.
			if (!wayland_thread.is_suspended()) {
				suspend_state = SuspendState::NONE;
				DEBUG_LOG_WAYLAND("Unsuspending from capability.");
			}
		} break;
	}

#ifdef DBUS_ENABLED
	if (portal_desktop) {
		portal_desktop->process_callbacks();
	}
#endif

	wayland_thread.mutex.unlock();

	Input::get_singleton()->flush_buffered_events();
}

void DisplaySystemWayland::release_rendering_thread() {
#ifdef GLES3_ENABLED
	if (egl_manager) {
		egl_manager->release_current();
	}
#endif
}

void DisplaySystemWayland::swap_buffers() {
#ifdef GLES3_ENABLED
	if (egl_manager) {
		egl_manager->swap_buffers();
	}
#endif
}

void DisplaySystemWayland::set_icon(const Ref<Image> &in_icon) {
	MutexLock mutex_lock(wayland_thread.mutex);

	wayland_thread.set_default_icon(in_icon);
}

void DisplaySystemWayland::set_context(DisplaySystemEnums::Context in_context_arg) {
	MutexLock mutex_lock(wayland_thread.mutex);

	DEBUG_LOG_WAYLAND(vformat("Setting context %d.", in_context_arg));

	context = in_context_arg;

	String app_id = _get_app_id_from_context(in_context_arg);
	wayland_thread.window_set_app_id(DisplaySystemEnums::MAIN_WINDOW_ID, app_id);
}

bool DisplaySystemWayland::is_window_transparency_available() const {
#if defined(RD_ENABLED)
	if (rendering_device && !rendering_device->is_composite_alpha_supported()) {
		return false;
	}
#endif
	return OS::get_singleton()->is_layered_allowed();
}

Vector<String> DisplaySystemWayland::get_rendering_drivers_func() {
	Vector<String> drivers;

#ifdef VULKAN_ENABLED
	drivers.push_back("vulkan");
#endif

#ifdef GLES3_ENABLED
	drivers.push_back("opengl3");
	drivers.push_back("opengl3_es");
#endif
	drivers.push_back("dummy");

	return drivers;
}

DisplaySystem *DisplaySystemWayland::create_func(const String &in_rendering_driver, DisplaySystemEnums::WindowMode in_mode, DisplaySystemEnums::VSyncMode in_vsync_mode, uint32_t in_flags_arg, const Point2i *in_position, const Size2i &in_resolution, int in_screen, DisplaySystemEnums::Context in_context_arg, int64_t in_parent_window, Error &out_error_arg) {
	DisplaySystem *ds = heap_new(DisplaySystemWayland(in_rendering_driver, in_mode, in_vsync_mode, in_flags_arg, in_resolution, in_context_arg, in_parent_window, out_error_arg));
	if (out_error_arg != OK) {
		PRINT_ERROR("Can't create the Wayland display server.");
		heap_delete(ds);

		return nullptr;
	}
	return ds;
}

DisplaySystemWayland::DisplaySystemWayland(const String &in_rendering_driver, DisplaySystemEnums::WindowMode in_mode, DisplaySystemEnums::VSyncMode in_vsync_mode, uint32_t in_flags_arg, const Vector2i &in_resolution, DisplaySystemEnums::Context in_context_arg, int64_t in_parent_window, Error &out_error_arg) {
#if defined(GLES3_ENABLED) || defined(DBUS_ENABLED)
#ifdef SOWRAP_ENABLED
#ifdef DEBUG_ENABLED
	int dylibloader_verbose = 1;
#else
	int dylibloader_verbose = 0;
#endif // DEBUG_ENABLED
#endif // SOWRAP_ENABLED
#endif // defined(GLES3_ENABLED) || defined(DBUS_ENABLED)

	out_error_arg = ERR_UNAVAILABLE;
	context = in_context_arg;

	String current_desk = OS::get_singleton()->get_environment("XDG_CURRENT_DESKTOP").to_lower();
	String session_desk = OS::get_singleton()->get_environment("XDG_SESSION_DESKTOP").to_lower();
	swap_cancel_ok = (current_desk.contains("kde") || session_desk.contains("kde") || current_desk.contains("lxqt") || session_desk.contains("lxqt"));

	MutexLock mutex_lock(wayland_thread.mutex);

	Error thread_err = wayland_thread.init();

	if (thread_err != OK) {
		out_error_arg = thread_err;
		RETURN_AFTER_ERROR_MSG("Could not initialize the Wayland thread.");
	}

	// Input.
	Input::get_singleton()->set_event_dispatch_function(dispatch_input_events);

	native_menu = heap_new(NativeMenu);

#ifdef SPEECHD_ENABLED
	// Init TTS
	bool tts_enabled = GET_PROJECT_SETTING("audio/general/text_to_speech");
	if (tts_enabled) {
		initialize_tts();
	}
#endif

	rendering_driver = in_rendering_driver;

	bool driver_found = false;
	String executable_name = OS::get_singleton()->get_executable_path().get_file();

	if (rendering_driver == "dummy") {
		RasterizerDummy::make_current();
		driver_found = true;
	}

#ifdef RD_ENABLED
#ifdef VULKAN_ENABLED
	if (rendering_driver == "vulkan") {
		rendering_context = heap_new(RenderingContextDriverVulkanWayland);
	}
#endif // VULKAN_ENABLED

	if (rendering_context) {
		if (rendering_context->initialize() != OK) {
			heap_delete(rendering_context);
			rendering_context = nullptr;
#if defined(GLES3_ENABLED)
			bool fallback_to_opengl3 = GET_PROJECT_SETTING("rendering/rendering_device/fallback_to_opengl3");
			if (fallback_to_opengl3 && rendering_driver != "opengl3") {
				PRINT_WARNING("Your video card drivers seem not to support the required Vulkan version, switching to OpenGL 3.");
				rendering_driver = "opengl3";
				OS::get_singleton()->set_current_rendering_method("gl_compatibility", OS::RENDERING_SOURCE_FALLBACK);
				OS::get_singleton()->set_current_rendering_driver_name(rendering_driver, OS::RENDERING_SOURCE_FALLBACK);
			} else
#endif // GLES3_ENABLED
			{
				out_error_arg = ERR_CANT_CREATE;

				if (in_rendering_driver == "vulkan") {
					OS::get_singleton()->alert(
							vformat("Your video card drivers seem not to support the required Vulkan version.\n\n"
									"If possible, consider updating your video card drivers or using the OpenGL 3 driver.\n\n"
									"You can enable the OpenGL 3 driver by starting the engine from the\n"
									"command line with the command:\n\n    \"%s\" --rendering-driver opengl3\n\n"
									"If you recently updated your video card drivers, try rebooting.",
									executable_name),
							"Unable to initialize Vulkan video driver");
				}

				RETURN_AFTER_ERROR_MSG(vformat("Could not initialize %s", rendering_driver));
			}
		}

		driver_found = true;
	}
#endif // RD_ENABLED

#ifdef GLES3_ENABLED
	if (rendering_driver == "opengl3" || rendering_driver == "opengl3_es") {
#ifdef SOWRAP_ENABLED
		if (initialize_wayland_egl(dylibloader_verbose) != 0) {
			PRINT_WARNING("Can't load the Wayland EGL library.");
			return;
		}
#endif // SOWRAP_ENABLED

		if (getenv("DRI_PRIME") == nullptr) {
			int prime_idx = -1;

			if (getenv("PRIMUS_DISPLAY") ||
					getenv("PRIMUS_libGLd") ||
					getenv("PRIMUS_libGLa") ||
					getenv("PRIMUS_libGL") ||
					getenv("PRIMUS_LOAD_GLOBAL") ||
					getenv("BUMBLEBEE_SOCKET") ||
					getenv("__NV_PRIME_RENDER_OFFLOAD")) {
				print_verbose("Optirun/primusrun detected. Skipping GPU detection");
				prime_idx = 0;
			}

			// Some tools use fake libGL libraries and have them override the real one using
			// LD_LIBRARY_PATH, so we skip them. *But* Steam also sets LD_LIBRARY_PATH for its
			// runtime and includes system `/lib` and `/lib64`... so ignore Steam.
			if (prime_idx == -1 && getenv("LD_LIBRARY_PATH") && !getenv("STEAM_RUNTIME_LIBRARY_PATH")) {
				String ld_library_path(getenv("LD_LIBRARY_PATH"));
				Vector<String> libraries = ld_library_path.split(":");

				for (int i = 0; i < libraries.size(); ++i) {
					if (FileAccess::exists(libraries[i] + "/libGL.so.1") ||
							FileAccess::exists(libraries[i] + "/libGL.so")) {
						print_verbose("Custom libGL override detected. Skipping GPU detection");
						prime_idx = 0;
					}
				}
			}

			if (prime_idx == -1) {
				print_verbose("Detecting GPUs, set DRI_PRIME in the environment to override GPU detection logic.");
				prime_idx = DetectPrimeEGL::detect_prime(EGL_PLATFORM_WAYLAND_KHR);
			}

			if (prime_idx) {
				print_line(vformat("Found discrete GPU, setting DRI_PRIME=%d to use it.", prime_idx));
				print_line("Note: Set DRI_PRIME=0 in the environment to disable Orblit from using the discrete GPU.");
				setenv("DRI_PRIME", itos(prime_idx).utf8().ptr(), 1);
			}
		}

		if (rendering_driver == "opengl3") {
			egl_manager = heap_new(EGLManagerWayland);

			if (egl_manager->initialize(wayland_thread.get_wl_display()) != OK || egl_manager->open_display(wayland_thread.get_wl_display()) != OK) {
				heap_delete(egl_manager);
				egl_manager = nullptr;

				bool fallback = GET_PROJECT_SETTING("rendering/gl_compatibility/fallback_to_gles");
				if (fallback) {
					PRINT_WARNING("Your video card drivers seem not to support the required OpenGL version, switching to OpenGLES.");
					rendering_driver = "opengl3_es";
					OS::get_singleton()->set_current_rendering_driver_name(rendering_driver, OS::RENDERING_SOURCE_FALLBACK);
				} else {
					out_error_arg = ERR_UNAVAILABLE;

					OS::get_singleton()->alert(
							vformat("Your video card drivers seem not to support the required OpenGL 3.3 version.\n\n"
									"If possible, consider updating your video card drivers or using the Vulkan driver.\n\n"
									"You can enable the Vulkan driver by starting the engine from the\n"
									"command line with the command:\n\n    \"%s\" --rendering-driver vulkan\n\n"
									"If you recently updated your video card drivers, try rebooting.",
									executable_name),
							"Unable to initialize OpenGL video driver");

					RETURN_AFTER_ERROR_MSG("Could not initialize OpenGL.");
				}
			} else {
				RasterizerGLES3::make_current(true);
				driver_found = true;
			}
		}

		if (rendering_driver == "opengl3_es") {
			egl_manager = heap_new(EGLManagerWaylandGLES);

			if (egl_manager->initialize(wayland_thread.get_wl_display()) != OK || egl_manager->open_display(wayland_thread.get_wl_display()) != OK) {
				heap_delete(egl_manager);
				egl_manager = nullptr;
				out_error_arg = ERR_CANT_CREATE;

				OS::get_singleton()->alert(
						vformat("Your video card drivers seem not to support the required OpenGL ES 3.0 version.\n\n"
								"If possible, consider updating your video card drivers or using the Vulkan driver.\n\n"
								"You can enable the Vulkan driver by starting the engine from the\n"
								"command line with the command:\n\n    \"%s\" --rendering-driver vulkan\n\n"
								"If you recently updated your video card drivers, try rebooting.",
								executable_name),
						"Unable to initialize OpenGL ES video driver");

				RETURN_AFTER_ERROR_MSG("Could not initialize OpenGL ES.");
			}

			RasterizerGLES3::make_current(false);
			driver_found = true;
		}
	}
#endif // GLES3_ENABLED

	if (!driver_found) {
		out_error_arg = ERR_UNAVAILABLE;
		RETURN_AFTER_ERROR_MSG("Video driver not found.");
	}

	cursor_set_shape(DisplaySystemEnums::CURSOR_BUSY);

	WindowData &wd = windows[DisplaySystemEnums::MAIN_WINDOW_ID];

	wd.id = DisplaySystemEnums::MAIN_WINDOW_ID;
	wd.mode = in_mode;
	wd.flags = in_flags_arg;
	wd.vsync_mode = in_vsync_mode;
	wd.rect.size = in_resolution;
	wd.title = "Orblit";

	if (!AccessibilitySystem::get_singleton()->window_create(wd.id, nullptr)) {
		if (OS::get_singleton()->is_stdout_verbose()) {
			PRINT_ERROR("Can't create an accessibility adapter for window, accessibility support disabled!");
		}
	}

	show_window(DisplaySystemEnums::MAIN_WINDOW_ID);

	if (!windows.has(DisplaySystemEnums::MAIN_WINDOW_ID) || !windows[DisplaySystemEnums::MAIN_WINDOW_ID].visible) {
		PRINT_ERROR("Could not map the main window.");
		out_error_arg = ERR_CANT_CREATE;
		return;
	}

#ifdef RD_ENABLED
	if (rendering_context) {
		rendering_device = heap_new(RenderingDevice);
		if (rendering_device->initialize(rendering_context, DisplaySystemEnums::MAIN_WINDOW_ID) != OK) {
			heap_delete(rendering_device);
			rendering_device = nullptr;
			heap_delete(rendering_context);
			rendering_context = nullptr;
			out_error_arg = ERR_UNAVAILABLE;
			return;
		}
		rendering_device->screen_create(DisplaySystemEnums::MAIN_WINDOW_ID);

		RendererCompositorRD::make_current();
	}
#endif // RD_ENABLED

#ifdef DBUS_ENABLED
	bool dbus_ok = true;
#ifdef SOWRAP_ENABLED
	if (initialize_dbus(dylibloader_verbose) != 0) {
		print_verbose("Failed to load DBus library!");
		dbus_ok = false;
	}
#endif
	if (dbus_ok) {
		bool ver_ok = false;
		int version_major = 0;
		int version_minor = 0;
		int version_rev = 0;
		dbus_get_version(&version_major, &version_minor, &version_rev);
		ver_ok = (version_major == 1 && version_minor >= 10) || (version_major > 1); // 1.10.0
		print_verbose(vformat("DBus %d.%d.%d detected.", version_major, version_minor, version_rev));
		if (!ver_ok) {
			print_verbose("Unsupported DBus library version!");
			dbus_ok = false;
		}
	}
	if (dbus_ok) {
		screensaver = heap_new(FreeDesktopScreenSaver);
		portal_desktop = heap_new(FreeDesktopPortalDesktop);
		atspi_monitor = heap_new(FreeDesktopAtSPIMonitor);
	}
#endif // DBUS_ENABLED

	screen_set_keep_on(GET_PROJECT_SETTING("display/window/energy_saving/keep_screen_on"));

	out_error_arg = OK;
}

DisplaySystemWayland::~DisplaySystemWayland() {
	wayland_thread.mutex.lock();

	if (native_menu) {
		heap_delete(native_menu);
		native_menu = nullptr;
	}

	// Iterating on the window map while we delete stuff from it is a bit
	// uncomfortable, plus we can't even delete /all/ windows in an arbitrary order
	// (due to popups).
	List<DisplaySystemEnums::WindowID> toplevels;

	for (const KeyValue<DisplaySystemEnums::WindowID, WindowData> &pair : windows) {
		DisplaySystemEnums::WindowID id = pair.key;

		if (!window_get_flag(DisplaySystemEnums::WINDOW_FLAG_POPUP_WM_HINT, id)) {
			toplevels.push_back(id);
		} else {
			AccessibilitySystem::get_singleton()->window_destroy(id);
		}
	}

	for (DisplaySystemEnums::WindowID &id : toplevels) {
		_delete_window(id);
	}
	windows.clear();

	// The thread needs the mutex to clean up. We're not going to touch Wayland
	// stuff anymore from now on anyways.
	wayland_thread.mutex.unlock();
	wayland_thread.destroy();

	// Destroy all drivers.
#ifdef RD_ENABLED
	heap_delete(rendering_device);
	heap_delete(rendering_context);
#endif

#ifdef SPEECHD_ENABLED
	heap_delete(tts);
#endif

#ifdef DBUS_ENABLED
	heap_delete(portal_desktop);
	heap_delete(screensaver);
	heap_delete(atspi_monitor);
#endif
}

void DisplaySystemWayland::register_wayland_driver() {
	register_create_function("wayland", create_func, get_rendering_drivers_func);
}

#endif //WAYLAND_ENABLED
