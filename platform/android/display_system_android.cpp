/**************************************************************************/
/*  display_system_android.cpp                                            */

#include "display_system_android.h"

#include "java_io_wrapper.h"
#include "java_wrapper.h"
#include "os_android.h"
#include "tts_android.h"

#include "core/config/project_settings.h"
#include "core/input/input.h"
#include "core/input/input_event.h"
#include "core/os/os.h"
#include "systems/display/accessibility_system.h"
#include "systems/display/native_menu.h"

#if defined(RD_ENABLED)
#include "systems/rendering/renderer_rendering_device/renderer_compositor_rendering_device.h"
#include "systems/rendering/rendering_device.h"

#if defined(VULKAN_ENABLED)
#include "rendering_context_driver_vulkan_android.h"
#endif
#endif

#ifdef GLES3_ENABLED
#include "backends/opengl/rasterizer_opengl.h"

#include <EGL/egl.h>
#endif

#if defined(RD_ENABLED)
static RenderingContextDriver *rendering_context_global = nullptr;
static bool rendering_context_global_checked = false;
#endif

DisplaySystemAndroid *DisplaySystemAndroid::get_singleton() {
	return static_cast<DisplaySystemAndroid *>(DisplaySystem::get_singleton());
}

bool DisplaySystemAndroid::has_feature(DisplaySystemEnums::Feature in_feature) const {
	switch (in_feature) {
		case DisplaySystemEnums::FEATURE_PIP_MODE: {
			OrblitJavaWrapper *orblit_java = OS_Android::get_singleton()->get_orblit_java();
			RETURN_VALUE_IF_NULL(orblit_java, false);
			return orblit_java->is_pip_mode_supported();
		} break;

		case DisplaySystemEnums::FEATURE_CURSOR_SHAPE:
		//case DisplaySystemEnums::FEATURE_CUSTOM_CURSOR_SHAPE:
		//case DisplaySystemEnums::FEATURE_HIDPI:
		//case DisplaySystemEnums::FEATURE_ICON:
		//case DisplaySystemEnums::FEATURE_IME:
		case DisplaySystemEnums::FEATURE_MOUSE:
		//case DisplaySystemEnums::FEATURE_MOUSE_WARP:
		case DisplaySystemEnums::FEATURE_NATIVE_DIALOG:
		case DisplaySystemEnums::FEATURE_NATIVE_DIALOG_INPUT:
		case DisplaySystemEnums::FEATURE_NATIVE_DIALOG_FILE:
		//case DisplaySystemEnums::FEATURE_NATIVE_DIALOG_FILE_EXTRA:
		case DisplaySystemEnums::FEATURE_NATIVE_DIALOG_FILE_MIME:
		//case DisplaySystemEnums::FEATURE_NATIVE_ICON:
		case DisplaySystemEnums::FEATURE_WINDOW_TRANSPARENCY:
		case DisplaySystemEnums::FEATURE_CLIPBOARD:
		case DisplaySystemEnums::FEATURE_KEEP_SCREEN_ON:
		case DisplaySystemEnums::FEATURE_ORIENTATION:
		case DisplaySystemEnums::FEATURE_TOUCHSCREEN:
		case DisplaySystemEnums::FEATURE_VIRTUAL_KEYBOARD:
		case DisplaySystemEnums::FEATURE_TEXT_TO_SPEECH:
			return true;
		case DisplaySystemEnums::FEATURE_ACCESSIBILITY_SCREEN_READER:
			return AccessibilitySystem::get_singleton()->is_supported();
		default:
			return false;
	}
}

String DisplaySystemAndroid::get_name() const {
	return "Android";
}

int DisplaySystemAndroid::accessibility_should_increase_contrast() const {
	OrblitJavaWrapper *orblit_java = OS_Android::get_singleton()->get_orblit_java();
	RETURN_VALUE_IF_NULL(orblit_java, -1);
	return orblit_java->is_high_contrast_active();
}

int DisplaySystemAndroid::accessibility_screen_reader_active() const {
	OrblitJavaWrapper *orblit_java = OS_Android::get_singleton()->get_orblit_java();
	RETURN_VALUE_IF_NULL(orblit_java, -1);
	return orblit_java->is_screen_reader_active();
}

int DisplaySystemAndroid::accessibility_should_reduce_animation() const {
	OrblitJavaWrapper *orblit_java = OS_Android::get_singleton()->get_orblit_java();
	RETURN_VALUE_IF_NULL(orblit_java, -1);
	return orblit_java->is_animation_disabled();
}

bool DisplaySystemAndroid::tts_is_speaking() const {
	return TTS_Android::is_speaking();
}

bool DisplaySystemAndroid::tts_is_paused() const {
	return TTS_Android::is_paused();
}

TypedArray<Dictionary> DisplaySystemAndroid::tts_get_voices() const {
	return TTS_Android::get_voices();
}

void DisplaySystemAndroid::tts_speak(const String &in_text, const String &in_voice, int in_volume, float in_pitch, float in_rate, int64_t in_utterance_id, bool in_interrupt) {
	TTS_Android::speak(in_text, in_voice, in_volume, in_pitch, in_rate, in_utterance_id, in_interrupt);
}

void DisplaySystemAndroid::tts_pause() {
	TTS_Android::pause();
}

void DisplaySystemAndroid::tts_resume() {
	TTS_Android::resume();
}

void DisplaySystemAndroid::tts_stop() {
	TTS_Android::stop();
}

bool DisplaySystemAndroid::is_dark_mode_supported() const {
	OrblitJavaWrapper *orblit_java = OS_Android::get_singleton()->get_orblit_java();
	RETURN_VALUE_IF_NULL(orblit_java, false);

	return orblit_java->is_dark_mode_supported();
}

bool DisplaySystemAndroid::is_dark_mode() const {
	OrblitJavaWrapper *orblit_java = OS_Android::get_singleton()->get_orblit_java();
	RETURN_VALUE_IF_NULL(orblit_java, false);

	return orblit_java->is_dark_mode();
}

void DisplaySystemAndroid::set_system_theme_change_callback(const Callable &in_callable) {
	system_theme_changed = in_callable;
}

void DisplaySystemAndroid::emit_system_theme_changed() {
	if (system_theme_changed.is_valid()) {
		system_theme_changed.call_deferred();
	}
}

void DisplaySystemAndroid::set_hardware_keyboard_connection_change_callback(const Callable &in_callable) {
	hardware_keyboard_connection_changed = in_callable;
}

void DisplaySystemAndroid::emit_hardware_keyboard_connection_changed(bool in_connected) {
	if (hardware_keyboard_connection_changed.is_valid()) {
		hardware_keyboard_connection_changed.call_deferred(in_connected);
	}
}

void DisplaySystemAndroid::clipboard_set(const String &in_text) {
	OrblitJavaWrapper *orblit_java = OS_Android::get_singleton()->get_orblit_java();
	RETURN_IF_NULL(orblit_java);

	if (orblit_java->has_set_clipboard()) {
		orblit_java->set_clipboard(in_text);
	} else {
		DisplaySystem::clipboard_set(in_text);
	}
}

String DisplaySystemAndroid::clipboard_get() const {
	OrblitJavaWrapper *orblit_java = OS_Android::get_singleton()->get_orblit_java();
	RETURN_VALUE_IF_NULL(orblit_java, String());

	if (orblit_java->has_get_clipboard()) {
		return orblit_java->get_clipboard();
	} else {
		return DisplaySystem::clipboard_get();
	}
}

bool DisplaySystemAndroid::clipboard_has() const {
	OrblitJavaWrapper *orblit_java = OS_Android::get_singleton()->get_orblit_java();
	RETURN_VALUE_IF_NULL(orblit_java, false);

	if (orblit_java->has_has_clipboard()) {
		return orblit_java->has_clipboard();
	} else {
		return DisplaySystem::clipboard_has();
	}
}

Error DisplaySystemAndroid::dialog_show(String in_title, String in_description, Vector<String> in_buttons, const Callable &in_callback) {
	OrblitJavaWrapper *orblit_java = OS_Android::get_singleton()->get_orblit_java();
	RETURN_VALUE_IF_NULL(orblit_java, FAILED);
	dialog_callback = in_callback;
	return orblit_java->show_dialog(in_title, in_description, in_buttons);
}

void DisplaySystemAndroid::emit_dialog_callback(int in_button_index) {
	if (dialog_callback.is_valid()) {
		dialog_callback.call_deferred(in_button_index);
	}
}

Error DisplaySystemAndroid::dialog_input_text(String in_title, String in_description, String in_partial, const Callable &in_callback) {
	OrblitJavaWrapper *orblit_java = OS_Android::get_singleton()->get_orblit_java();
	RETURN_VALUE_IF_NULL(orblit_java, FAILED);
	input_dialog_callback = in_callback;
	return orblit_java->show_input_dialog(in_title, in_description, in_partial);
}

void DisplaySystemAndroid::emit_input_dialog_callback(String in_text) {
	if (input_dialog_callback.is_valid()) {
		input_dialog_callback.call_deferred(in_text);
	}
}

Error DisplaySystemAndroid::file_dialog_show(const String &in_title, const String &in_current_directory, const String &in_filename, bool in_show_hidden, DisplaySystemEnums::FileDialogMode in_mode, const Vector<String> &in_filters, const Callable &in_callback, DisplaySystemEnums::WindowID in_window_id) {
	RETURN_VALUE_IF(in_window_id != DisplaySystemEnums::MAIN_WINDOW_ID, ERR_UNAVAILABLE);
	OrblitJavaWrapper *orblit_java = OS_Android::get_singleton()->get_orblit_java();
	RETURN_VALUE_IF_NULL(orblit_java, FAILED);
	file_picker_callback = in_callback;
	return orblit_java->show_file_picker(in_current_directory, in_filename, in_mode, in_filters);
}

void DisplaySystemAndroid::emit_file_picker_callback(bool in_ok_arg, const Vector<String> &in_selected_paths) {
	if (file_picker_callback.is_valid()) {
		file_picker_callback.call_deferred(in_ok_arg, in_selected_paths, 0);
	}
}

Color DisplaySystemAndroid::get_accent_color() const {
	OrblitJavaWrapper *orblit_java = OS_Android::get_singleton()->get_orblit_java();
	RETURN_VALUE_IF_NULL(orblit_java, Color(0, 0, 0, 0));
	return orblit_java->get_accent_color();
}

Color DisplaySystemAndroid::get_base_color() const {
	OrblitJavaWrapper *orblit_java = OS_Android::get_singleton()->get_orblit_java();
	RETURN_VALUE_IF_NULL(orblit_java, Color(0, 0, 0, 0));
	return orblit_java->get_base_color();
}

TypedArray<Rect2> DisplaySystemAndroid::get_display_cutouts(int in_screen) const {
	in_screen = _get_screen_index(in_screen);
	int screen_count = get_screen_count();
	RETURN_VALUE_IF_BAD_INDEX(in_screen, screen_count, TypedArray<Rect2>());

	OrblitIOJavaWrapper *orblit_io_java = OS_Android::get_singleton()->get_orblit_io_java();
	RETURN_VALUE_IF_NULL(orblit_io_java, Array());
	return orblit_io_java->get_display_cutouts();
}

Rect2i DisplaySystemAndroid::get_display_safe_area(int in_screen) const {
	in_screen = _get_screen_index(in_screen);
	int screen_count = get_screen_count();
	RETURN_VALUE_IF_BAD_INDEX(in_screen, screen_count, Rect2i());

	OrblitIOJavaWrapper *orblit_io_java = OS_Android::get_singleton()->get_orblit_io_java();
	RETURN_VALUE_IF_NULL(orblit_io_java, Rect2i());
	return orblit_io_java->get_display_safe_area();
}

void DisplaySystemAndroid::screen_set_keep_on(bool in_enable) {
	OrblitJavaWrapper *orblit_java = OS_Android::get_singleton()->get_orblit_java();
	RETURN_IF_NULL(orblit_java);

	orblit_java->set_keep_screen_on(in_enable);
	keep_screen_on = in_enable;
}

bool DisplaySystemAndroid::screen_is_kept_on() const {
	return keep_screen_on;
}

void DisplaySystemAndroid::screen_set_orientation(DisplaySystemEnums::ScreenOrientation in_orientation, int in_screen) {
	in_screen = _get_screen_index(in_screen);
	int screen_count = get_screen_count();
	RETURN_IF_BAD_INDEX(in_screen, screen_count);

	OrblitIOJavaWrapper *orblit_io_java = OS_Android::get_singleton()->get_orblit_io_java();
	RETURN_IF_NULL(orblit_io_java);

	orblit_io_java->set_screen_orientation(in_orientation);
}

DisplaySystemEnums::ScreenOrientation DisplaySystemAndroid::screen_get_orientation(int in_screen) const {
	in_screen = _get_screen_index(in_screen);
	int screen_count = get_screen_count();
	RETURN_VALUE_IF_BAD_INDEX(in_screen, screen_count, DisplaySystemEnums::SCREEN_LANDSCAPE);

	OrblitIOJavaWrapper *orblit_io_java = OS_Android::get_singleton()->get_orblit_io_java();
	RETURN_VALUE_IF_NULL(orblit_io_java, DisplaySystemEnums::SCREEN_LANDSCAPE);

	const int orientation = orblit_io_java->get_screen_orientation();
	RETURN_VALUE_IF_BAD_INDEX_MSG(orientation, 7, DisplaySystemEnums::SCREEN_LANDSCAPE, "Unrecognized screen orientation");
	return (DisplaySystemEnums::ScreenOrientation)orientation;
}

int DisplaySystemAndroid::get_display_rotation() const {
	OrblitIOJavaWrapper *orblit_io_java = OS_Android::get_singleton()->get_orblit_io_java();
	RETURN_VALUE_IF_NULL(orblit_io_java, 0);

	return orblit_io_java->get_display_rotation();
}

int DisplaySystemAndroid::get_screen_count() const {
	return 1;
}

int DisplaySystemAndroid::get_primary_screen() const {
	return 0;
}

Point2i DisplaySystemAndroid::screen_get_position(int in_screen) const {
	in_screen = _get_screen_index(in_screen);
	int screen_count = get_screen_count();
	RETURN_VALUE_IF_BAD_INDEX(in_screen, screen_count, Point2i());

	return Point2i(0, 0);
}

Size2i DisplaySystemAndroid::screen_get_size(int in_screen) const {
	in_screen = _get_screen_index(in_screen);
	int screen_count = get_screen_count();
	RETURN_VALUE_IF_BAD_INDEX(in_screen, screen_count, Size2i());

	return OS_Android::get_singleton()->get_display_size();
}

Rect2i DisplaySystemAndroid::screen_get_usable_rect(int in_screen) const {
	in_screen = _get_screen_index(in_screen);
	int screen_count = get_screen_count();
	RETURN_VALUE_IF_BAD_INDEX(in_screen, screen_count, Rect2i());

	Size2i display_size = OS_Android::get_singleton()->get_display_size();
	return Rect2i(0, 0, display_size.width, display_size.height);
}

int DisplaySystemAndroid::screen_get_dpi(int in_screen) const {
	in_screen = _get_screen_index(in_screen);
	int screen_count = get_screen_count();
	RETURN_VALUE_IF_BAD_INDEX(in_screen, screen_count, 160);

	OrblitIOJavaWrapper *orblit_io_java = OS_Android::get_singleton()->get_orblit_io_java();
	RETURN_VALUE_IF_NULL(orblit_io_java, 160);

	return orblit_io_java->get_screen_dpi();
}

float DisplaySystemAndroid::screen_get_scale(int in_screen) const {
	in_screen = _get_screen_index(in_screen);
	int screen_count = get_screen_count();
	RETURN_VALUE_IF_BAD_INDEX(in_screen, screen_count, 1.0f);

	OrblitIOJavaWrapper *orblit_io_java = OS_Android::get_singleton()->get_orblit_io_java();
	RETURN_VALUE_IF_NULL(orblit_io_java, 1.0f);

	float screen_scale = orblit_io_java->get_scaled_density();

	// Update the scale to avoid cropping.
	Size2i screen_size = screen_get_size(in_screen);
	if (screen_size != Size2i()) {
		bool is_portrait = screen_size.height > screen_size.width;
		float width_scale = screen_size.width / (float)(is_portrait ? OS_Android::DEFAULT_WINDOW_HEIGHT : OS_Android::DEFAULT_WINDOW_WIDTH);
		float height_scale = screen_size.height / (float)(is_portrait ? OS_Android::DEFAULT_WINDOW_WIDTH : OS_Android::DEFAULT_WINDOW_HEIGHT);
		screen_scale = MIN(screen_scale, MIN(width_scale, height_scale));
	}

	return screen_scale;
}

float DisplaySystemAndroid::screen_get_refresh_rate(int in_screen) const {
	in_screen = _get_screen_index(in_screen);
	int screen_count = get_screen_count();
	RETURN_VALUE_IF_BAD_INDEX(in_screen, screen_count, SCREEN_REFRESH_RATE_FALLBACK);

	OrblitIOJavaWrapper *orblit_io_java = OS_Android::get_singleton()->get_orblit_io_java();
	if (!orblit_io_java) {
		PRINT_ERROR("An error occurred while trying to get the screen refresh rate.");
		return SCREEN_REFRESH_RATE_FALLBACK;
	}

	return orblit_io_java->get_screen_refresh_rate(SCREEN_REFRESH_RATE_FALLBACK);
}

bool DisplaySystemAndroid::is_touchscreen_available() const {
	return true;
}

void DisplaySystemAndroid::virtual_keyboard_show(const String &in_existing_text, const Rect2 &in_screen_rect, DisplaySystemEnums::VirtualKeyboardType in_type_arg, int in_max_length, int in_cursor_start, int in_cursor_end) {
	OrblitIOJavaWrapper *orblit_io_java = OS_Android::get_singleton()->get_orblit_io_java();
	RETURN_IF_NULL(orblit_io_java);

	if (orblit_io_java->has_vk()) {
		orblit_io_java->show_vk(in_existing_text, (int)in_type_arg, in_max_length, in_cursor_start, in_cursor_end);
	} else {
		PRINT_ERROR("Virtual keyboard not available");
	}
}

void DisplaySystemAndroid::virtual_keyboard_hide() {
	OrblitIOJavaWrapper *orblit_io_java = OS_Android::get_singleton()->get_orblit_io_java();
	RETURN_IF_NULL(orblit_io_java);

	if (orblit_io_java->has_vk()) {
		orblit_io_java->hide_vk();
	} else {
		PRINT_ERROR("Virtual keyboard not available");
	}
}

int DisplaySystemAndroid::virtual_keyboard_get_height() const {
	OrblitIOJavaWrapper *orblit_io_java = OS_Android::get_singleton()->get_orblit_io_java();
	RETURN_VALUE_IF_NULL(orblit_io_java, 0);

	return orblit_io_java->get_vk_height();
}

bool DisplaySystemAndroid::has_hardware_keyboard() const {
	OrblitIOJavaWrapper *orblit_io_java = OS_Android::get_singleton()->get_orblit_io_java();
	RETURN_VALUE_IF_NULL(orblit_io_java, false);

	return orblit_io_java->has_hardware_keyboard();
}

void DisplaySystemAndroid::window_set_window_event_callback(const Callable &in_callable, DisplaySystemEnums::WindowID in_window_arg) {
	RETURN_IF(in_window_arg != DisplaySystemEnums::MAIN_WINDOW_ID);
	window_event_callback = in_callable;
}

void DisplaySystemAndroid::window_set_input_event_callback(const Callable &in_callable, DisplaySystemEnums::WindowID in_window_arg) {
	RETURN_IF(in_window_arg != DisplaySystemEnums::MAIN_WINDOW_ID);
	input_event_callback = in_callable;
}

void DisplaySystemAndroid::window_set_input_text_callback(const Callable &in_callable, DisplaySystemEnums::WindowID in_window_arg) {
	RETURN_IF(in_window_arg != DisplaySystemEnums::MAIN_WINDOW_ID);
	input_text_callback = in_callable;
}

void DisplaySystemAndroid::window_set_rect_changed_callback(const Callable &in_callable, DisplaySystemEnums::WindowID in_window_arg) {
	RETURN_IF(in_window_arg != DisplaySystemEnums::MAIN_WINDOW_ID);
	rect_changed_callback = in_callable;
}

void DisplaySystemAndroid::window_set_drop_files_callback(const Callable &in_callable, DisplaySystemEnums::WindowID in_window_arg) {
	// Not supported on Android.
}

template <typename... Args>
void DisplaySystemAndroid::_window_callback(const Callable &in_callable, bool in_deferred, const Args &...in_rest_args) const {
	if (in_callable.is_valid()) {
		if (in_deferred) {
			in_callable.call_deferred(in_rest_args...);
		} else {
			in_callable.call(in_rest_args...);
		}
	}
}

void DisplaySystemAndroid::send_window_event(DisplaySystemEnums::WindowEvent in_event, bool in_deferred) const {
	_window_callback(window_event_callback, in_deferred, int(in_event));
}

void DisplaySystemAndroid::send_input_event(const Ref<InputEvent> &in_event) const {
	_window_callback(input_event_callback, false, in_event);
}

void DisplaySystemAndroid::send_input_text(const String &in_text) const {
	_window_callback(input_text_callback, false, in_text, false);
}

void DisplaySystemAndroid::_dispatch_input_events(const Ref<InputEvent> &in_event) {
	DisplaySystemAndroid::get_singleton()->send_input_event(in_event);
}

Vector<DisplaySystemEnums::WindowID> DisplaySystemAndroid::get_window_list() const {
	Vector<DisplaySystemEnums::WindowID> ret;
	ret.push_back(DisplaySystemEnums::MAIN_WINDOW_ID);
	return ret;
}

DisplaySystemEnums::WindowID DisplaySystemAndroid::get_window_at_screen_position(const Point2i &in_position) const {
	return DisplaySystemEnums::MAIN_WINDOW_ID;
}

int64_t DisplaySystemAndroid::window_get_native_handle(DisplaySystemEnums::HandleType in_handle_type, DisplaySystemEnums::WindowID in_window_arg) const {
	RETURN_VALUE_IF(in_window_arg != DisplaySystemEnums::MAIN_WINDOW_ID, 0);
	switch (in_handle_type) {
		case DisplaySystemEnums::WINDOW_HANDLE: {
			return reinterpret_cast<int64_t>(static_cast<OS_Android *>(OS::get_singleton())->get_orblit_java()->get_activity());
		}
		case DisplaySystemEnums::WINDOW_VIEW: {
			return 0; // Not supported.
		}
#ifdef GLES3_ENABLED
		case DisplaySystemEnums::DISPLAY_HANDLE: {
			if (rendering_driver == "opengl3") {
				return reinterpret_cast<int64_t>(eglGetCurrentDisplay());
			}
			return 0;
		}
		case DisplaySystemEnums::OPENGL_CONTEXT: {
			if (rendering_driver == "opengl3") {
				return reinterpret_cast<int64_t>(eglGetCurrentContext());
			}
			return 0;
		}
		case DisplaySystemEnums::EGL_DISPLAY: {
			// @todo Find a way to get this from the Java side.
			return 0;
		}
		case DisplaySystemEnums::EGL_CONFIG: {
			// @todo Find a way to get this from the Java side.
			return 0;
		}
#endif
		default: {
			return 0;
		}
	}
}

void DisplaySystemAndroid::window_attach_instance_id(ObjectID in_instance, DisplaySystemEnums::WindowID in_window_arg) {
	RETURN_IF(in_window_arg != DisplaySystemEnums::MAIN_WINDOW_ID);
	window_attached_instance_id = in_instance;
}

ObjectID DisplaySystemAndroid::window_get_attached_instance_id(DisplaySystemEnums::WindowID in_window_arg) const {
	RETURN_VALUE_IF(in_window_arg != DisplaySystemEnums::MAIN_WINDOW_ID, ObjectID());
	return window_attached_instance_id;
}

void DisplaySystemAndroid::window_set_title(const String &in_title, DisplaySystemEnums::WindowID in_window_arg) {
	// Not supported on Android.
}

int DisplaySystemAndroid::window_get_current_screen(DisplaySystemEnums::WindowID in_window_arg) const {
	RETURN_VALUE_IF(in_window_arg != DisplaySystemEnums::MAIN_WINDOW_ID, DisplaySystemEnums::INVALID_SCREEN);
	return 0;
}

void DisplaySystemAndroid::window_set_current_screen(int in_screen, DisplaySystemEnums::WindowID in_window_arg) {
	// Not supported on Android.
}

Point2i DisplaySystemAndroid::window_get_position(DisplaySystemEnums::WindowID in_window_arg) const {
	return Point2i();
}

Point2i DisplaySystemAndroid::window_get_position_with_decorations(DisplaySystemEnums::WindowID in_window_arg) const {
	return Point2i();
}

void DisplaySystemAndroid::window_set_position(const Point2i &in_position, DisplaySystemEnums::WindowID in_window_arg) {
	// Not supported on Android.
}

void DisplaySystemAndroid::window_set_transient(DisplaySystemEnums::WindowID in_window_arg, DisplaySystemEnums::WindowID in_parent) {
	// Not supported on Android.
}

void DisplaySystemAndroid::window_set_max_size(const Size2i in_size_arg, DisplaySystemEnums::WindowID in_window_arg) {
	// Not supported on Android.
}

Size2i DisplaySystemAndroid::window_get_max_size(DisplaySystemEnums::WindowID in_window_arg) const {
	return Size2i();
}

void DisplaySystemAndroid::window_set_min_size(const Size2i in_size_arg, DisplaySystemEnums::WindowID in_window_arg) {
	// Not supported on Android.
}

Size2i DisplaySystemAndroid::window_get_min_size(DisplaySystemEnums::WindowID in_window_arg) const {
	return Size2i();
}

void DisplaySystemAndroid::window_set_size(const Size2i in_size_arg, DisplaySystemEnums::WindowID in_window_arg) {
	// Not supported on Android.
}

Size2i DisplaySystemAndroid::window_get_size(DisplaySystemEnums::WindowID in_window_arg) const {
	return OS_Android::get_singleton()->get_display_size();
}

Size2i DisplaySystemAndroid::window_get_size_with_decorations(DisplaySystemEnums::WindowID in_window_arg) const {
	return OS_Android::get_singleton()->get_display_size();
}

void DisplaySystemAndroid::window_set_mode(DisplaySystemEnums::WindowMode in_mode, DisplaySystemEnums::WindowID in_window_arg) {
	OS_Android::get_singleton()->get_orblit_java()->enable_immersive_mode(in_mode == DisplaySystemEnums::WINDOW_MODE_FULLSCREEN || in_mode == DisplaySystemEnums::WINDOW_MODE_EXCLUSIVE_FULLSCREEN);
}

DisplaySystemEnums::WindowMode DisplaySystemAndroid::window_get_mode(DisplaySystemEnums::WindowID in_window_arg) const {
	if (OS_Android::get_singleton()->get_orblit_java()->is_in_immersive_mode()) {
		return DisplaySystemEnums::WINDOW_MODE_FULLSCREEN;
	} else {
		return DisplaySystemEnums::WINDOW_MODE_MAXIMIZED;
	}
}

bool DisplaySystemAndroid::window_is_maximize_allowed(DisplaySystemEnums::WindowID in_window_arg) const {
	return false;
}

void DisplaySystemAndroid::window_set_flag(DisplaySystemEnums::WindowFlags p_flag, bool in_enabled, DisplaySystemEnums::WindowID in_window_arg) {
	// Not supported on Android.
}

bool DisplaySystemAndroid::window_get_flag(DisplaySystemEnums::WindowFlags p_flag, DisplaySystemEnums::WindowID in_window_arg) const {
	RETURN_VALUE_IF(in_window_arg != DisplaySystemEnums::MAIN_WINDOW_ID, false);
	switch (p_flag) {
		case DisplaySystemEnums::WindowFlags::WINDOW_FLAG_TRANSPARENT:
			return is_window_transparency_available();

		default:
			return false;
	}
}

void DisplaySystemAndroid::window_request_attention(DisplaySystemEnums::WindowID in_window_arg) {
	// Not supported on Android.
}

void DisplaySystemAndroid::window_move_to_foreground(DisplaySystemEnums::WindowID in_window_arg) {
	// Not supported on Android.
}

bool DisplaySystemAndroid::window_is_focused(DisplaySystemEnums::WindowID in_window_arg) const {
	return true;
}

bool DisplaySystemAndroid::window_can_draw(DisplaySystemEnums::WindowID in_window_arg) const {
	return true;
}

bool DisplaySystemAndroid::can_any_window_draw() const {
	return true;
}

void DisplaySystemAndroid::window_set_color(const Color &in_color) {
	OrblitJavaWrapper *orblit_java = OS_Android::get_singleton()->get_orblit_java();
	RETURN_IF_NULL(orblit_java);
	orblit_java->set_window_color(in_color);
}

void DisplaySystemAndroid::process_events() {
	Input::get_singleton()->flush_buffered_events();
}

Vector<String> DisplaySystemAndroid::get_rendering_drivers_func() {
	Vector<String> drivers;

#ifdef GLES3_ENABLED
	drivers.push_back("opengl3");
#endif
#ifdef VULKAN_ENABLED
	drivers.push_back("vulkan");
#endif

	return drivers;
}

DisplaySystem *DisplaySystemAndroid::create_func(const String &in_rendering_driver, DisplaySystemEnums::WindowMode in_mode, DisplaySystemEnums::VSyncMode in_vsync_mode, uint32_t in_flags_arg, const Vector2i *in_position, const Vector2i &in_resolution, int in_screen, DisplaySystemEnums::Context in_context_arg, int64_t in_parent_window, Error &out_error_arg) {
	DisplaySystem *ds = heap_new(DisplaySystemAndroid(in_rendering_driver, in_mode, in_vsync_mode, in_flags_arg, in_position, in_resolution, in_screen, in_context_arg, in_parent_window, out_error_arg));
	if (out_error_arg != OK) {
		if (in_rendering_driver == "vulkan") {
			OS::get_singleton()->alert(
					"Your device seems not to support the required Vulkan version.\n\n"
					"Please try exporting your game using the 'gl_compatibility' renderer.",
					"Unable to initialize Vulkan video driver");
		} else {
			OS::get_singleton()->alert(
					"Your device seems not to support the required OpenGL ES 3.0 version.",
					"Unable to initialize OpenGL video driver");
		}
	}
	return ds;
}

void DisplaySystemAndroid::register_android_driver() {
	register_create_function("android", create_func, get_rendering_drivers_func);
}

#ifdef VULKAN_ENABLED
bool DisplaySystemAndroid::check_vulkan_global_context(bool in_vulkan_requirements_met) {
	if (!rendering_context_global_checked) {
		bool fallback_to_opengl3 = GET_PROJECT_SETTING("rendering/rendering_device/fallback_to_opengl3");
		Error err = ERR_CANT_CREATE;
		if (in_vulkan_requirements_met) {
			rendering_context_global = heap_new(RenderingContextDriverVulkanAndroid);
			err = rendering_context_global->initialize();
		}

		if (err != OK) {
			if (rendering_context_global != nullptr) {
				heap_delete(rendering_context_global);
				rendering_context_global = nullptr;
			}

#if defined(GLES3_ENABLED)
			if (fallback_to_opengl3) {
				PRINT_WARNING("Your device does not seem to support Vulkan, switching to OpenGL 3.");
				OS::get_singleton()->set_current_rendering_driver_name("opengl3", OS::RENDERING_SOURCE_FALLBACK);
				OS::get_singleton()->set_current_rendering_method("gl_compatibility", OS::RENDERING_SOURCE_FALLBACK);
			} else
#endif
			{
				PRINT_ERROR("Failed to initialize Vulkan context.");
			}
		}

		rendering_context_global_checked = true;
	}

	return rendering_context_global != nullptr;
}

void DisplaySystemAndroid::free_vulkan_global_context() {
	if (rendering_context_global != nullptr) {
		heap_delete(rendering_context_global);
		rendering_context_global = nullptr;
		rendering_context_global_checked = false;
	}
}
#endif

void DisplaySystemAndroid::reset_window() {
#if defined(RD_ENABLED)
	if (rendering_context_global) {
		if (rendering_device) {
			rendering_device->screen_free(DisplaySystemEnums::MAIN_WINDOW_ID);
		}

		DisplaySystemEnums::VSyncMode last_vsync_mode = rendering_context_global->window_get_vsync_mode(DisplaySystemEnums::MAIN_WINDOW_ID);
		rendering_context_global->window_destroy(DisplaySystemEnums::MAIN_WINDOW_ID);

		union {
#ifdef VULKAN_ENABLED
			RenderingContextDriverVulkanAndroid::WindowPlatformData vulkan;
#endif
		} wpd;
#ifdef VULKAN_ENABLED
		if (rendering_driver == "vulkan") {
			ANativeWindow *native_window = OS_Android::get_singleton()->get_native_window();
			RETURN_IF_NULL(native_window);
			wpd.vulkan.window = native_window;
		}
#endif

		if (rendering_context_global->window_create(DisplaySystemEnums::MAIN_WINDOW_ID, &wpd) != OK) {
			PRINT_ERROR(vformat("Failed to reset %s window.", rendering_driver));
			return;
		}

		Size2i display_size = OS_Android::get_singleton()->get_display_size();
		rendering_context_global->window_set_size(DisplaySystemEnums::MAIN_WINDOW_ID, display_size.width, display_size.height);
		rendering_context_global->window_set_vsync_mode(DisplaySystemEnums::MAIN_WINDOW_ID, last_vsync_mode);

		if (rendering_device) {
			rendering_device->screen_create(DisplaySystemEnums::MAIN_WINDOW_ID);
		}
	}
#endif
}

void DisplaySystemAndroid::notify_surface_changed(int in_width_arg, int in_height_arg) {
	if (rect_changed_callback.is_valid()) {
		rect_changed_callback.call(Rect2i(0, 0, in_width_arg, in_height_arg));
	}
}

void DisplaySystemAndroid::notify_application_paused() {
#if defined(RD_ENABLED)
	if (rendering_device && rendering_device->is_pipeline_cache_enabled()) {
		rendering_device->update_pipeline_cache();
	}
#endif // defined(RD_ENABLED)
}

DisplaySystemAndroid::DisplaySystemAndroid(const String &in_rendering_driver, DisplaySystemEnums::WindowMode in_mode, DisplaySystemEnums::VSyncMode in_vsync_mode, uint32_t in_flags_arg, const Vector2i *in_position, const Vector2i &in_resolution, int in_screen, DisplaySystemEnums::Context in_context_arg, int64_t in_parent_window, Error &out_error_arg) {
	rendering_driver = in_rendering_driver;

	keep_screen_on = GET_PROJECT_SETTING("display/window/energy_saving/keep_screen_on");

	native_menu = heap_new(NativeMenu);

#ifdef VULKAN_ENABLED
	if (rendering_driver == "vulkan") {
		check_vulkan_global_context(true);
		if (rendering_context_global == nullptr) {
			PRINT_ERROR("Can't initialize display server with Vulkan driver because no Vulkan context is available.");
			out_error_arg = ERR_UNAVAILABLE;
			return;
		}

		ANativeWindow *native_window = OS_Android::get_singleton()->get_native_window();
		RETURN_IF_NULL(native_window);

		RenderingContextDriverVulkanAndroid::WindowPlatformData wpd;
		wpd.window = native_window;

		if (rendering_context_global->window_create(DisplaySystemEnums::MAIN_WINDOW_ID, &wpd) != OK) {
			PRINT_ERROR(vformat("Failed to create %s window.", rendering_driver));
			out_error_arg = ERR_UNAVAILABLE;
			return;
		}

		Size2i display_size = OS_Android::get_singleton()->get_display_size();
		rendering_context_global->window_set_size(DisplaySystemEnums::MAIN_WINDOW_ID, display_size.width, display_size.height);
		rendering_context_global->window_set_vsync_mode(DisplaySystemEnums::MAIN_WINDOW_ID, in_vsync_mode);

		rendering_device = heap_new(RenderingDevice);
		if (rendering_device->initialize(rendering_context_global, DisplaySystemEnums::MAIN_WINDOW_ID) != OK) {
			rendering_device = nullptr;
			out_error_arg = ERR_UNAVAILABLE;
			return;
		}

		rendering_device->screen_create(DisplaySystemEnums::MAIN_WINDOW_ID);

		RendererCompositorRD::make_current();
	}
#endif

#if defined(GLES3_ENABLED)
	if (rendering_driver == "opengl3") {
		RasterizerGLES3::make_current(false);
	}
#endif

	Input::get_singleton()->set_event_dispatch_function(_dispatch_input_events);

	out_error_arg = OK;
}

DisplaySystemAndroid::~DisplaySystemAndroid() {
	if (native_menu) {
		heap_delete(native_menu);
		native_menu = nullptr;
	}

#if defined(RD_ENABLED)
	heap_delete(rendering_device);

	free_vulkan_global_context();
#endif
}

void DisplaySystemAndroid::process_accelerometer(const Vector3 &in_accelerometer) {
	Input::get_singleton()->set_accelerometer(in_accelerometer);
}

void DisplaySystemAndroid::process_gravity(const Vector3 &in_gravity) {
	Input::get_singleton()->set_gravity(in_gravity);
}

void DisplaySystemAndroid::process_magnetometer(const Vector3 &in_magnetometer) {
	Input::get_singleton()->set_magnetometer(in_magnetometer);
}

void DisplaySystemAndroid::process_gyroscope(const Vector3 &in_gyroscope) {
	Input::get_singleton()->set_gyroscope(in_gyroscope);
}

void DisplaySystemAndroid::process_device_orientation(const Quaternion &in_orientation) {
	Input::get_singleton()->set_device_orientation(in_orientation);
}

void DisplaySystemAndroid::_mouse_update_mode() {
	DisplaySystemEnums::MouseMode wanted_mouse_mode = mouse_mode_override_enabled
			? mouse_mode_override
			: mouse_mode_base;

	if (!OS_Android::get_singleton()->get_orblit_java()->get_orblit_view()->can_update_pointer_icon() || !OS_Android::get_singleton()->get_orblit_java()->get_orblit_view()->can_capture_pointer()) {
		return;
	}
	if (mouse_mode == wanted_mouse_mode) {
		return;
	}

	if (wanted_mouse_mode == DisplaySystemEnums::MouseMode::MOUSE_MODE_HIDDEN) {
		OS_Android::get_singleton()->get_orblit_java()->get_orblit_view()->set_pointer_icon(CURSOR_TYPE_NULL);
	} else {
		cursor_set_shape(cursor_shape);
	}

	if (wanted_mouse_mode == DisplaySystemEnums::MouseMode::MOUSE_MODE_CAPTURED) {
		OS_Android::get_singleton()->get_orblit_java()->get_orblit_view()->request_pointer_capture();
	} else {
		OS_Android::get_singleton()->get_orblit_java()->get_orblit_view()->release_pointer_capture();
	}

	mouse_mode = wanted_mouse_mode;
}

void DisplaySystemAndroid::mouse_set_mode(DisplaySystemEnums::MouseMode in_mode) {
	RETURN_IF_BAD_INDEX(in_mode, DisplaySystemEnums::MouseMode::MOUSE_MODE_MAX);
	if (in_mode == mouse_mode_base) {
		return;
	}
	mouse_mode_base = in_mode;
	_mouse_update_mode();
}

DisplaySystemEnums::MouseMode DisplaySystemAndroid::mouse_get_mode() const {
	return mouse_mode;
}

void DisplaySystemAndroid::mouse_set_mode_override(DisplaySystemEnums::MouseMode in_mode) {
	RETURN_IF_BAD_INDEX(in_mode, DisplaySystemEnums::MouseMode::MOUSE_MODE_MAX);
	if (in_mode == mouse_mode_override) {
		return;
	}
	mouse_mode_override = in_mode;
	_mouse_update_mode();
}

DisplaySystemEnums::MouseMode DisplaySystemAndroid::mouse_get_mode_override() const {
	return mouse_mode_override;
}

void DisplaySystemAndroid::mouse_set_mode_override_enabled(bool in_override_enabled) {
	mouse_mode_override_enabled = in_override_enabled;
	_mouse_update_mode();
}

bool DisplaySystemAndroid::mouse_is_mode_override_enabled() const {
	return mouse_mode_override_enabled;
}

Point2i DisplaySystemAndroid::mouse_get_position() const {
	return Input::get_singleton()->get_mouse_position();
}

BitField<MouseButtonMask> DisplaySystemAndroid::mouse_get_button_state() const {
	return Input::get_singleton()->get_mouse_button_mask();
}

void DisplaySystemAndroid::_cursor_set_shape_helper(DisplaySystemEnums::CursorShape in_shape, bool force) {
	if (!OS_Android::get_singleton()->get_orblit_java()->get_orblit_view()->can_update_pointer_icon()) {
		return;
	}
	if (cursor_shape == in_shape && !force) {
		return;
	}

	cursor_shape = in_shape;

	if (mouse_mode == DisplaySystemEnums::MouseMode::MOUSE_MODE_VISIBLE || mouse_mode == DisplaySystemEnums::MouseMode::MOUSE_MODE_CONFINED) {
		OS_Android::get_singleton()->get_orblit_java()->get_orblit_view()->set_pointer_icon(android_cursors[cursor_shape]);
	}
}

void DisplaySystemAndroid::cursor_set_shape(DisplaySystemEnums::CursorShape in_shape) {
	RETURN_IF_BAD_INDEX(in_shape, DisplaySystemEnums::CURSOR_MAX);
	_cursor_set_shape_helper(in_shape);
}

DisplaySystemEnums::CursorShape DisplaySystemAndroid::cursor_get_shape() const {
	return cursor_shape;
}

void DisplaySystemAndroid::cursor_set_custom_image(const Ref<Resource> &in_cursor, DisplaySystemEnums::CursorShape in_shape, const Vector2 &in_hotspot) {
	RETURN_IF_BAD_INDEX(in_shape, DisplaySystemEnums::CURSOR_MAX);
	String cursor_path = in_cursor.is_valid() ? in_cursor->get_path() : "";
	if (!cursor_path.is_empty()) {
		cursor_path = ProjectSettings::get_singleton()->globalize_path(cursor_path);
	}
	OS_Android::get_singleton()->get_orblit_java()->get_orblit_view()->configure_pointer_icon(android_cursors[cursor_shape], cursor_path, in_hotspot);
	_cursor_set_shape_helper(in_shape, true);
}

void DisplaySystemAndroid::window_set_vsync_mode(DisplaySystemEnums::VSyncMode in_vsync_mode, DisplaySystemEnums::WindowID in_window_arg) {
#if defined(RD_ENABLED)
	if (rendering_context_global) {
		rendering_context_global->window_set_vsync_mode(in_window_arg, in_vsync_mode);
	}
#endif
}

DisplaySystemEnums::VSyncMode DisplaySystemAndroid::window_get_vsync_mode(DisplaySystemEnums::WindowID in_window_arg) const {
#if defined(RD_ENABLED)
	if (rendering_context_global) {
		return rendering_context_global->window_get_vsync_mode(in_window_arg);
	}
#endif
	return DisplaySystemEnums::VSYNC_ENABLED;
}

void DisplaySystemAndroid::reset_swap_buffers_flag() {
	swap_buffers_flag = false;
}

bool DisplaySystemAndroid::should_swap_buffers() const {
	return swap_buffers_flag;
}

void DisplaySystemAndroid::swap_buffers() {
	swap_buffers_flag = true;
}

void DisplaySystemAndroid::set_native_icon(const String &in_filename) {
	// NOT SUPPORTED
}

void DisplaySystemAndroid::set_icon(const Ref<Image> &in_icon) {
	// NOT SUPPORTED
}

bool DisplaySystemAndroid::is_window_transparency_available() const {
	return GET_PROJECT_SETTING_CACHED(bool, "display/window/per_pixel_transparency/allowed");
}

bool DisplaySystemAndroid::is_in_pip_mode(DisplaySystemEnums::WindowID in_window_arg) {
	RETURN_VALUE_IF(in_window_arg != DisplaySystemEnums::MAIN_WINDOW_ID, false);
	OrblitJavaWrapper *orblit_java = OS_Android::get_singleton()->get_orblit_java();
	RETURN_VALUE_IF_NULL(orblit_java, false);
	return orblit_java->is_in_pip_mode();
}

void DisplaySystemAndroid::pip_mode_enter(DisplaySystemEnums::WindowID in_window_arg) {
	RETURN_IF(in_window_arg != DisplaySystemEnums::MAIN_WINDOW_ID);
	OrblitJavaWrapper *orblit_java = OS_Android::get_singleton()->get_orblit_java();
	RETURN_IF_NULL(orblit_java);
	orblit_java->enter_pip_mode();
}

void DisplaySystemAndroid::pip_mode_set_aspect_ratio(int in_numerator, int in_denominator, DisplaySystemEnums::WindowID in_window_arg) {
	RETURN_IF(in_window_arg != DisplaySystemEnums::MAIN_WINDOW_ID);
	OrblitJavaWrapper *orblit_java = OS_Android::get_singleton()->get_orblit_java();
	RETURN_IF_NULL(orblit_java);
	orblit_java->set_pip_mode_aspect_ratio(in_numerator, in_denominator);
}

void DisplaySystemAndroid::pip_mode_set_auto_enter_on_background(bool in_auto_enter_on_background, DisplaySystemEnums::WindowID in_window_arg) {
	RETURN_IF(in_window_arg != DisplaySystemEnums::MAIN_WINDOW_ID);
	OrblitJavaWrapper *orblit_java = OS_Android::get_singleton()->get_orblit_java();
	RETURN_IF_NULL(orblit_java);
	orblit_java->set_auto_enter_pip_mode_on_background(in_auto_enter_on_background);
}
