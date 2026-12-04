/**************************************************************************/
/*  display_system_apple_embedded.mm                                      */

#import "display_system_apple_embedded.h"

#import "backends/apple_embedded/app_delegate_service_apple_embedded.h"
#import "backends/apple_embedded/apple_embedded.h"
#import "backends/apple_embedded/key_mapping_apple_embedded.h"
#import "backends/apple_embedded/keyboard_input_view.h"
#import "backends/apple_embedded/os_apple_embedded.h"
#import "backends/apple_embedded/tts_apple_embedded.h"
#import "backends/apple_embedded/view_apple_embedded.h"
#import "backends/apple_embedded/view_controller.h"
#include "core/config/project_settings.h"
#include "core/input/input.h"
#include "core/io/file_access_pack.h"
#include "core/os/os.h"
#include "systems/display/accessibility_system.h"
#include "systems/display/native_menu.h"

#import <GameController/GameController.h>

static const float kDisplaySystemIOSAcceleration = 1.f;

DisplaySystemAppleEmbedded *DisplaySystemAppleEmbedded::get_singleton() {
	return (DisplaySystemAppleEmbedded *)DisplaySystem::get_singleton();
}

DisplaySystemAppleEmbedded::DisplaySystemAppleEmbedded(const String &in_rendering_driver, DisplaySystemEnums::WindowMode in_mode, DisplaySystemEnums::VSyncMode in_vsync_mode, uint32_t in_flags_arg, const Vector2i *in_position, const Vector2i &in_resolution, int in_screen, DisplaySystemEnums::Context in_context_arg, int64_t in_parent_window, Error &out_error_arg) {
	KeyMappingAppleEmbedded::initialize();

	rendering_driver = in_rendering_driver;

	// Init TTS
	bool tts_enabled = GET_PROJECT_SETTING("audio/general/text_to_speech");
	if (tts_enabled) {
		initialize_tts();
	}
	native_menu = heap_new(NativeMenu);

	bool has_made_render_compositor_current = false;

#if defined(RD_ENABLED)
	rendering_context = nullptr;
	rendering_device = nullptr;

	CALayer *layer = nullptr;

	union {
#ifdef VULKAN_ENABLED
		RenderingContextDriverVulkanAppleEmbedded::WindowPlatformData vulkan;
#endif
#ifdef METAL_ENABLED
		ORBLIT_CLANG_WARNING_PUSH_AND_IGNORE("-Wunguarded-availability")
		// Eliminate "RenderingContextDriverMetal is only available on iOS 14.0 or newer".
		RenderingContextDriverMetal::WindowPlatformData metal;
		ORBLIT_CLANG_WARNING_POP
#endif
	} wpd;

#if defined(VULKAN_ENABLED)
	if (rendering_driver == "vulkan") {
		layer = [GDTAppDelegateService.viewController.orblitView initializeRenderingForDriver:@"vulkan"];
		if (!layer) {
			RETURN_AFTER_ERROR_MSG("Failed to create iOS Vulkan rendering layer.");
		}
		wpd.vulkan.layer_ptr = (CAMetalLayer *const *)&layer;
		rendering_context = heap_new(RenderingContextDriverVulkanAppleEmbedded);
	}
#endif
#ifdef METAL_ENABLED
	if (rendering_driver == "metal") {
		if (@available(iOS 14.0, *)) {
			layer = [GDTAppDelegateService.viewController.orblitView initializeRenderingForDriver:@"metal"];
			wpd.metal.layer = (__bridge CA::MetalLayer *)layer;
			rendering_context = heap_new(RenderingContextDriverMetal);
		} else {
			OS::get_singleton()->alert("Metal is only supported on iOS 14.0 and later.");
			out_error_arg = ERR_UNAVAILABLE;
			return;
		}
	}
#endif
	if (rendering_context) {
		if (rendering_context->initialize() != OK) {
			heap_delete(rendering_context);
			rendering_context = nullptr;
#if defined(GLES3_ENABLED)
			bool fallback_to_opengl3 = GET_PROJECT_SETTING("rendering/rendering_device/fallback_to_opengl3");
			if (fallback_to_opengl3 && rendering_driver != "opengl3") {
				PRINT_WARNING("Your device does not seem to support MoltenVK or Metal, switching to OpenGL 3.");
				rendering_driver = "opengl3";
				OS::get_singleton()->set_current_rendering_method("gl_compatibility", OS::RENDERING_SOURCE_FALLBACK);
				OS::get_singleton()->set_current_rendering_driver_name(rendering_driver, OS::RENDERING_SOURCE_FALLBACK);
			} else
#endif
			{
				PRINT_ERROR(vformat("Failed to initialize %s context", rendering_driver));
				out_error_arg = ERR_UNAVAILABLE;
				return;
			}
		}
	}

	if (rendering_context) {
		if (rendering_context->window_create(DisplaySystemEnums::MAIN_WINDOW_ID, &wpd) != OK) {
			PRINT_ERROR(vformat("Failed to create %s window.", rendering_driver));
			heap_delete(rendering_context);
			rendering_context = nullptr;
			out_error_arg = ERR_UNAVAILABLE;
			return;
		}

		double scale = 1.0;
#ifdef IOS_ENABLED
		scale = [UIScreen mainScreen].scale;
#endif
		Size2i size = Size2i(layer.bounds.size.width, layer.bounds.size.height) * scale;
		rendering_context->window_set_size(DisplaySystemEnums::MAIN_WINDOW_ID, size.width, size.height);
		rendering_context->window_set_vsync_mode(DisplaySystemEnums::MAIN_WINDOW_ID, in_vsync_mode);

		rendering_device = heap_new(RenderingDevice);
		if (rendering_device->initialize(rendering_context, DisplaySystemEnums::MAIN_WINDOW_ID) != OK) {
			rendering_device = nullptr;
			heap_delete(rendering_context);
			rendering_context = nullptr;
			out_error_arg = ERR_UNAVAILABLE;
			return;
		}
		rendering_device->screen_create(DisplaySystemEnums::MAIN_WINDOW_ID);

		RendererCompositorRD::make_current();
		has_made_render_compositor_current = true;
	}
#endif

#if defined(GLES3_ENABLED)
	if (rendering_driver == "opengl3") {
		CALayer *layer = [GDTAppDelegateService.viewController.orblitView initializeRenderingForDriver:@"opengl3"];

		if (!layer) {
			RETURN_AFTER_ERROR_MSG("Failed to create iOS OpenGLES rendering layer.");
		}

		RasterizerGLES3::make_current(false);
		has_made_render_compositor_current = true;
	}
#endif

	RETURN_IF_MSG(!has_made_render_compositor_current, vformat("Failed to make RendererCompositor current for rendering driver %s", rendering_driver));

	bool keep_screen_on = bool(GET_PROJECT_SETTING("display/window/energy_saving/keep_screen_on"));
	screen_set_keep_on(keep_screen_on);

	Input::get_singleton()->set_event_dispatch_function(_dispatch_input_events);

	GDTView *orblit_view = GDTAppDelegateService.viewController.orblitView;
	if (orblit_view && AccessibilitySystem::get_singleton()) {
		if (!AccessibilitySystem::get_singleton()->window_create(DisplaySystemEnums::MAIN_WINDOW_ID, (__bridge void *)orblit_view)) {
			if (OS::get_singleton()->is_stdout_verbose()) {
				PRINT_ERROR("Can't create an accessibility adapter for window, accessibility support disabled!");
			}
		}
	}

	out_error_arg = OK;
}

DisplaySystemAppleEmbedded::~DisplaySystemAppleEmbedded() {
	if (AccessibilitySystem::get_singleton()) {
		AccessibilitySystem::get_singleton()->window_destroy(DisplaySystemEnums::MAIN_WINDOW_ID);
	}

	if (native_menu) {
		heap_delete(native_menu);
		native_menu = nullptr;
	}

#if defined(RD_ENABLED)
	if (rendering_device) {
		rendering_device->screen_free(DisplaySystemEnums::MAIN_WINDOW_ID);
		heap_delete(rendering_device);
		rendering_device = nullptr;
	}

	if (rendering_context) {
		rendering_context->window_destroy(DisplaySystemEnums::MAIN_WINDOW_ID);
		heap_delete(rendering_context);
		rendering_context = nullptr;
	}
#endif
}

Vector<String> DisplaySystemAppleEmbedded::get_rendering_drivers_func() {
	Vector<String> drivers;

#if defined(VULKAN_ENABLED)
	drivers.push_back("vulkan");
#endif
#if defined(METAL_ENABLED)
	if (@available(ios 14.0, *)) {
		drivers.push_back("metal");
	}
#endif
#if defined(GLES3_ENABLED)
	drivers.push_back("opengl3");
#endif

	return drivers;
}

// MARK: Events

void DisplaySystemAppleEmbedded::window_set_rect_changed_callback(const Callable &in_callable, DisplaySystemEnums::WindowID in_window_arg) {
	window_resize_callback = in_callable;
}

void DisplaySystemAppleEmbedded::window_set_window_event_callback(const Callable &in_callable, DisplaySystemEnums::WindowID in_window_arg) {
	window_event_callback = in_callable;
}
void DisplaySystemAppleEmbedded::window_set_input_event_callback(const Callable &in_callable, DisplaySystemEnums::WindowID in_window_arg) {
	input_event_callback = in_callable;
}

void DisplaySystemAppleEmbedded::window_set_input_text_callback(const Callable &in_callable, DisplaySystemEnums::WindowID in_window_arg) {
	input_text_callback = in_callable;
}

void DisplaySystemAppleEmbedded::window_set_drop_files_callback(const Callable &in_callable, DisplaySystemEnums::WindowID in_window_arg) {
	// Probably not supported for iOS
}

void DisplaySystemAppleEmbedded::process_events() {
	Input::get_singleton()->flush_buffered_events();
}

void DisplaySystemAppleEmbedded::_dispatch_input_events(const Ref<InputEvent> &in_event) {
	DisplaySystemAppleEmbedded::get_singleton()->send_input_event(in_event);
}

void DisplaySystemAppleEmbedded::send_input_event(const Ref<InputEvent> &in_event) const {
	_window_callback(input_event_callback, in_event);
}

void DisplaySystemAppleEmbedded::send_input_text(const String &in_text) const {
	_window_callback(input_text_callback, in_text);
}

void DisplaySystemAppleEmbedded::send_window_event(DisplaySystemEnums::WindowEvent in_event) const {
	_window_callback(window_event_callback, int(in_event));
}

void DisplaySystemAppleEmbedded::_window_callback(const Callable &in_callable, const Variant &in_arg) const {
	if (in_callable.is_valid()) {
		in_callable.call(in_arg);
	}
}

// MARK: - Input

// MARK: Touches

void DisplaySystemAppleEmbedded::touch_press(int in_idx_arg, int in_x_arg, int in_y_arg, bool in_pressed, bool in_double_click, bool in_long_press) {
	Ref<InputEventScreenTouch> ev;
	ev.instantiate();

	ev->set_index(in_idx_arg);
	ev->set_pressed(in_pressed);
	ev->set_position(Vector2(in_x_arg, in_y_arg));
	ev->set_double_tap(in_double_click);
	ev->set_long_press(in_long_press);
	perform_event(ev);
}

void DisplaySystemAppleEmbedded::touch_drag(int in_idx_arg, int in_prev_x, int in_prev_y, int in_x_arg, int in_y_arg, float in_pressure, Vector2 in_tilt) {
	Ref<InputEventScreenDrag> ev;
	ev.instantiate();
	ev->set_index(in_idx_arg);
	ev->set_pressure(in_pressure);
	ev->set_tilt(in_tilt);
	ev->set_position(Vector2(in_x_arg, in_y_arg));
	ev->set_relative(Vector2(in_x_arg - in_prev_x, in_y_arg - in_prev_y));
	ev->set_relative_screen_position(ev->get_relative());
	perform_event(ev);
}

void DisplaySystemAppleEmbedded::perform_event(const Ref<InputEvent> &in_event) {
	Input *input_singleton = Input::get_singleton();
	if (input_singleton == nullptr) {
		return;
	}

	input_singleton->parse_input_event(in_event);
}

void DisplaySystemAppleEmbedded::touches_canceled(int in_idx_arg) {
	touch_press(in_idx_arg, -1, -1, false, false, false);
}

// MARK: Keyboard

void DisplaySystemAppleEmbedded::key(Key in_key, char32_t in_char, Key in_unshifted, Key in_physical, NSInteger in_modifier, bool in_pressed, KeyLocation in_location) {
	Ref<InputEventKey> ev;
	ev.instantiate();
	ev->set_echo(false);
	ev->set_pressed(in_pressed);
	ev->set_keycode(fix_keycode(in_char, in_key));
	if (@available(iOS 13.4, *)) {
		if (in_key != Key::SHIFT) {
			ev->set_shift_pressed(in_modifier & UIKeyModifierShift);
		}
		if (in_key != Key::CTRL) {
			ev->set_ctrl_pressed(in_modifier & UIKeyModifierControl);
		}
		if (in_key != Key::ALT) {
			ev->set_alt_pressed(in_modifier & UIKeyModifierAlternate);
		}
		if (in_key != Key::META) {
			ev->set_meta_pressed(in_modifier & UIKeyModifierCommand);
		}
	}
	ev->set_key_label(in_unshifted);
	ev->set_physical_keycode(in_physical);
	ev->set_unicode(fix_unicode(in_char));
	ev->set_location(in_location);
	perform_event(ev);
}

// MARK: Motion

void DisplaySystemAppleEmbedded::update_gravity(const Vector3 &in_gravity) {
	Input::get_singleton()->set_gravity(in_gravity);
}

void DisplaySystemAppleEmbedded::update_accelerometer(const Vector3 &in_accelerometer) {
	Input::get_singleton()->set_accelerometer(in_accelerometer / kDisplaySystemIOSAcceleration);
}

void DisplaySystemAppleEmbedded::update_magnetometer(const Vector3 &in_magnetometer) {
	Input::get_singleton()->set_magnetometer(in_magnetometer);
}

void DisplaySystemAppleEmbedded::update_gyroscope(const Vector3 &in_gyroscope) {
	Input::get_singleton()->set_gyroscope(in_gyroscope);
}

void DisplaySystemAppleEmbedded::update_device_orientation(const Quaternion &in_orientation) {
	Input::get_singleton()->set_device_orientation(in_orientation);
}

// MARK: -

bool DisplaySystemAppleEmbedded::has_feature(DisplaySystemEnums::Feature in_feature) const {
	switch (in_feature) {
		// case DisplaySystemEnums::FEATURE_CURSOR_SHAPE:
		// case DisplaySystemEnums::FEATURE_CUSTOM_CURSOR_SHAPE:
		// case DisplaySystemEnums::FEATURE_HIDPI:
		// case DisplaySystemEnums::FEATURE_ICON:
		// case DisplaySystemEnums::FEATURE_IME:
		// case DisplaySystemEnums::FEATURE_MOUSE:
		// case DisplaySystemEnums::FEATURE_MOUSE_WARP:
		// case DisplaySystemEnums::FEATURE_NATIVE_DIALOG:
		// case DisplaySystemEnums::FEATURE_NATIVE_DIALOG_INPUT:
		// case DisplaySystemEnums::FEATURE_NATIVE_DIALOG_FILE:
		// case DisplaySystemEnums::FEATURE_NATIVE_DIALOG_FILE_EXTRA:
		// case DisplaySystemEnums::FEATURE_NATIVE_DIALOG_FILE_MIME:
		// case DisplaySystemEnums::FEATURE_NATIVE_ICON:
		// case DisplaySystemEnums::FEATURE_WINDOW_TRANSPARENCY:
		case DisplaySystemEnums::FEATURE_CLIPBOARD:
		case DisplaySystemEnums::FEATURE_HDR_OUTPUT:
		case DisplaySystemEnums::FEATURE_KEEP_SCREEN_ON:
		case DisplaySystemEnums::FEATURE_ORIENTATION:
		case DisplaySystemEnums::FEATURE_TOUCHSCREEN:
		case DisplaySystemEnums::FEATURE_VIRTUAL_KEYBOARD:
		case DisplaySystemEnums::FEATURE_TEXT_TO_SPEECH:
			return true;
		case DisplaySystemEnums::FEATURE_ACCESSIBILITY_SCREEN_READER: {
			return AccessibilitySystem::get_singleton()->is_supported();
		} break;
		default:
			return false;
	}
}

int DisplaySystemAppleEmbedded::accessibility_screen_reader_active() const {
	return UIAccessibilityIsVoiceOverRunning() ? 1 : 0;
}

void DisplaySystemAppleEmbedded::initialize_tts() const {
	const_cast<DisplaySystemAppleEmbedded *>(this)->tts = [[GDTTTS alloc] init];
}

bool DisplaySystemAppleEmbedded::tts_is_speaking() const {
	if (unlikely(!tts)) {
		initialize_tts();
	}
	RETURN_VALUE_IF_NULL(tts, false);
	return [tts isSpeaking];
}

bool DisplaySystemAppleEmbedded::tts_is_paused() const {
	if (unlikely(!tts)) {
		initialize_tts();
	}
	RETURN_VALUE_IF_NULL(tts, false);
	return [tts isPaused];
}

TypedArray<Dictionary> DisplaySystemAppleEmbedded::tts_get_voices() const {
	if (unlikely(!tts)) {
		initialize_tts();
	}
	RETURN_VALUE_IF_NULL(tts, TypedArray<Dictionary>());
	return [tts getVoices];
}

void DisplaySystemAppleEmbedded::tts_speak(const String &in_text, const String &in_voice, int in_volume, float in_pitch, float in_rate, int64_t in_utterance_id, bool in_interrupt) {
	if (unlikely(!tts)) {
		initialize_tts();
	}
	RETURN_IF_NULL(tts);
	[tts speak:in_text voice:in_voice volume:in_volume pitch:in_pitch rate:in_rate utterance_id:in_utterance_id interrupt:in_interrupt];
}

void DisplaySystemAppleEmbedded::tts_pause() {
	if (unlikely(!tts)) {
		initialize_tts();
	}
	RETURN_IF_NULL(tts);
	[tts pauseSpeaking];
}

void DisplaySystemAppleEmbedded::tts_resume() {
	if (unlikely(!tts)) {
		initialize_tts();
	}
	RETURN_IF_NULL(tts);
	[tts resumeSpeaking];
}

void DisplaySystemAppleEmbedded::tts_stop() {
	if (unlikely(!tts)) {
		initialize_tts();
	}
	RETURN_IF_NULL(tts);
	[tts stopSpeaking];
}

bool DisplaySystemAppleEmbedded::is_dark_mode_supported() const {
	if (@available(iOS 13.0, *)) {
		return true;
	} else {
		return false;
	}
}

bool DisplaySystemAppleEmbedded::is_dark_mode() const {
	if (@available(iOS 13.0, *)) {
		return [UITraitCollection currentTraitCollection].userInterfaceStyle == UIUserInterfaceStyleDark;
	} else {
		return false;
	}
}

void DisplaySystemAppleEmbedded::set_system_theme_change_callback(const Callable &in_callable) {
	system_theme_changed = in_callable;
}

void DisplaySystemAppleEmbedded::emit_system_theme_changed() {
	if (system_theme_changed.is_valid()) {
		Variant ret;
		Callable::CallError ce;
		system_theme_changed.callp(nullptr, 0, ret, ce);
		if (ce.error != Callable::CallError::CALL_OK) {
			PRINT_ERROR(vformat("Failed to execute system theme changed callback: %s.", Variant::get_callable_error_text(system_theme_changed, nullptr, 0, ce)));
		}
	}
}

Rect2i DisplaySystemAppleEmbedded::get_display_safe_area(int in_screen) const {
	in_screen = _get_screen_index(in_screen);
	int screen_count = get_screen_count();
	RETURN_VALUE_IF_BAD_INDEX(in_screen, screen_count, Rect2i());

	UIEdgeInsets insets = UIEdgeInsetsZero;
	UIView *view = GDTAppDelegateService.viewController.orblitView;
	if ([view respondsToSelector:@selector(safeAreaInsets)]) {
		insets = [view safeAreaInsets];
	}
	float scale = screen_get_scale();
	Size2i insets_position = Size2i(insets.left, insets.top) * scale;
	Size2i insets_size = Size2i(insets.left + insets.right, insets.top + insets.bottom) * scale;
	return Rect2i(screen_get_position() + insets_position, screen_get_size() - insets_size);
}

int DisplaySystemAppleEmbedded::get_screen_count() const {
	return 1;
}

int DisplaySystemAppleEmbedded::get_primary_screen() const {
	return 0;
}

Point2i DisplaySystemAppleEmbedded::screen_get_position(int in_screen) const {
	in_screen = _get_screen_index(in_screen);
	int screen_count = get_screen_count();
	RETURN_VALUE_IF_BAD_INDEX(in_screen, screen_count, Point2i());

	return Point2i(0, 0);
}

Size2i DisplaySystemAppleEmbedded::screen_get_size(int in_screen) const {
	in_screen = _get_screen_index(in_screen);
	int screen_count = get_screen_count();
	RETURN_VALUE_IF_BAD_INDEX(in_screen, screen_count, Size2i());

	CALayer *layer = GDTAppDelegateService.viewController.orblitView.renderingLayer;

	if (!layer) {
		return Size2i();
	}

	return Size2i(layer.bounds.size.width, layer.bounds.size.height) * screen_get_scale(in_screen);
}

Rect2i DisplaySystemAppleEmbedded::screen_get_usable_rect(int in_screen) const {
	in_screen = _get_screen_index(in_screen);
	int screen_count = get_screen_count();
	RETURN_VALUE_IF_BAD_INDEX(in_screen, screen_count, Rect2i());

	return Rect2i(screen_get_position(in_screen), screen_get_size(in_screen));
}

Vector<DisplaySystemEnums::WindowID> DisplaySystemAppleEmbedded::get_window_list() const {
	Vector<DisplaySystemEnums::WindowID> list;
	list.push_back(DisplaySystemEnums::MAIN_WINDOW_ID);
	return list;
}

DisplaySystemEnums::WindowID DisplaySystemAppleEmbedded::get_window_at_screen_position(const Point2i &in_position) const {
	return DisplaySystemEnums::MAIN_WINDOW_ID;
}

int64_t DisplaySystemAppleEmbedded::window_get_native_handle(DisplaySystemEnums::HandleType in_handle_type, DisplaySystemEnums::WindowID in_window_arg) const {
	RETURN_VALUE_IF(in_window_arg != DisplaySystemEnums::MAIN_WINDOW_ID, 0);
	switch (in_handle_type) {
		case DisplaySystemEnums::DISPLAY_HANDLE: {
			return 0; // Not supported.
		}
		case DisplaySystemEnums::WINDOW_HANDLE: {
			return (int64_t)GDTAppDelegateService.viewController;
		}
		case DisplaySystemEnums::WINDOW_VIEW: {
			return (int64_t)GDTAppDelegateService.viewController.orblitView;
		}
		default: {
			return 0;
		}
	}
}

void DisplaySystemAppleEmbedded::window_attach_instance_id(ObjectID in_instance, DisplaySystemEnums::WindowID in_window_arg) {
	window_attached_instance_id = in_instance;
}

ObjectID DisplaySystemAppleEmbedded::window_get_attached_instance_id(DisplaySystemEnums::WindowID in_window_arg) const {
	return window_attached_instance_id;
}

void DisplaySystemAppleEmbedded::window_set_title(const String &in_title, DisplaySystemEnums::WindowID in_window_arg) {
	// Probably not supported for iOS
}

int DisplaySystemAppleEmbedded::window_get_current_screen(DisplaySystemEnums::WindowID in_window_arg) const {
	RETURN_VALUE_IF(in_window_arg != DisplaySystemEnums::MAIN_WINDOW_ID, DisplaySystemEnums::INVALID_SCREEN);
	return 0;
}

void DisplaySystemAppleEmbedded::window_set_current_screen(int in_screen, DisplaySystemEnums::WindowID in_window_arg) {
	// Probably not supported for iOS
}

Point2i DisplaySystemAppleEmbedded::window_get_position(DisplaySystemEnums::WindowID in_window_arg) const {
	return Point2i();
}

Point2i DisplaySystemAppleEmbedded::window_get_position_with_decorations(DisplaySystemEnums::WindowID in_window_arg) const {
	return Point2i();
}

void DisplaySystemAppleEmbedded::window_set_position(const Point2i &in_position, DisplaySystemEnums::WindowID in_window_arg) {
	// Probably not supported for single window iOS app
}

void DisplaySystemAppleEmbedded::window_set_transient(DisplaySystemEnums::WindowID in_window_arg, DisplaySystemEnums::WindowID in_parent) {
	// Probably not supported for iOS
}

void DisplaySystemAppleEmbedded::window_set_max_size(const Size2i in_size_arg, DisplaySystemEnums::WindowID in_window_arg) {
	// Probably not supported for iOS
}

Size2i DisplaySystemAppleEmbedded::window_get_max_size(DisplaySystemEnums::WindowID in_window_arg) const {
	return Size2i();
}

void DisplaySystemAppleEmbedded::window_set_min_size(const Size2i in_size_arg, DisplaySystemEnums::WindowID in_window_arg) {
	// Probably not supported for iOS
}

Size2i DisplaySystemAppleEmbedded::window_get_min_size(DisplaySystemEnums::WindowID in_window_arg) const {
	return Size2i();
}

void DisplaySystemAppleEmbedded::window_set_size(const Size2i in_size_arg, DisplaySystemEnums::WindowID in_window_arg) {
	// Probably not supported for iOS
}

Size2i DisplaySystemAppleEmbedded::window_get_size(DisplaySystemEnums::WindowID in_window_arg) const {
	CGRect viewBounds = GDTAppDelegateService.viewController.view.bounds;
	return Size2i(viewBounds.size.width, viewBounds.size.height) * screen_get_max_scale();
}

Size2i DisplaySystemAppleEmbedded::window_get_size_with_decorations(DisplaySystemEnums::WindowID in_window_arg) const {
	return window_get_size(in_window_arg);
}

void DisplaySystemAppleEmbedded::window_set_mode(DisplaySystemEnums::WindowMode in_mode, DisplaySystemEnums::WindowID in_window_arg) {
	// Probably not supported for iOS
}

DisplaySystemEnums::WindowMode DisplaySystemAppleEmbedded::window_get_mode(DisplaySystemEnums::WindowID in_window_arg) const {
	return DisplaySystemEnums::WindowMode::WINDOW_MODE_FULLSCREEN;
}

bool DisplaySystemAppleEmbedded::window_is_maximize_allowed(DisplaySystemEnums::WindowID in_window_arg) const {
	return false;
}

void DisplaySystemAppleEmbedded::window_set_flag(DisplaySystemEnums::WindowFlags p_flag, bool in_enabled, DisplaySystemEnums::WindowID in_window_arg) {
	// Probably not supported for iOS
}

bool DisplaySystemAppleEmbedded::window_get_flag(DisplaySystemEnums::WindowFlags p_flag, DisplaySystemEnums::WindowID in_window_arg) const {
	return false;
}

void DisplaySystemAppleEmbedded::window_request_attention(DisplaySystemEnums::WindowID in_window_arg) {
	// Probably not supported for iOS
}

void DisplaySystemAppleEmbedded::window_move_to_foreground(DisplaySystemEnums::WindowID in_window_arg) {
	// Probably not supported for iOS
}

bool DisplaySystemAppleEmbedded::window_is_focused(DisplaySystemEnums::WindowID in_window_arg) const {
	return true;
}

float DisplaySystemAppleEmbedded::screen_get_max_scale() const {
	return screen_get_scale(DisplaySystemEnums::SCREEN_OF_MAIN_WINDOW);
}

void DisplaySystemAppleEmbedded::screen_set_orientation(DisplaySystemEnums::ScreenOrientation in_orientation, int in_screen) {
	in_screen = _get_screen_index(in_screen);
	int screen_count = get_screen_count();
	RETURN_IF_BAD_INDEX(in_screen, screen_count);

	screen_orientation = in_orientation;
#ifdef IOS_ENABLED
	// Under the SwiftUI app lifecycle, GDTViewController is wrapped by a UIHostingController
	// that is the window's root VC. iOS queries the root VC for orientation preferences, so we
	// must install the selectors on the hosting class before requesting an orientation update.
	GDTViewController *vc = GDTAppDelegateService.viewController;
	if (!vc) {
		return;
	}
	[vc propagateUIPreferencesToRootViewController];

	UIViewController *rootViewController = vc.view.window.rootViewController ?: vc;
	if (@available(iOS 16.0, *)) {
		[rootViewController setNeedsUpdateOfSupportedInterfaceOrientations];
		UIWindowScene *windowScene = rootViewController.view.window.windowScene;
		if (windowScene) {
			UIWindowSceneGeometryPreferencesIOS *preferences = [[UIWindowSceneGeometryPreferencesIOS alloc] initWithInterfaceOrientations:[rootViewController supportedInterfaceOrientations]];
			[windowScene requestGeometryUpdateWithPreferences:preferences errorHandler:nil];
		}
	} else {
		[UIViewController attemptRotationToDeviceOrientation];
	}
#endif
}

DisplaySystemEnums::ScreenOrientation DisplaySystemAppleEmbedded::screen_get_orientation(int in_screen) const {
	in_screen = _get_screen_index(in_screen);
	int screen_count = get_screen_count();
	RETURN_VALUE_IF_BAD_INDEX(in_screen, screen_count, DisplaySystemEnums::SCREEN_LANDSCAPE);

	return screen_orientation;
}

bool DisplaySystemAppleEmbedded::window_can_draw(DisplaySystemEnums::WindowID in_window_arg) const {
	return true;
}

bool DisplaySystemAppleEmbedded::can_any_window_draw() const {
	return true;
}

bool DisplaySystemAppleEmbedded::is_touchscreen_available() const {
	return true;
}

_FORCE_INLINE_ int _convert_utf32_offset_to_utf16(const String &in_existing_text, int in_pos_arg) {
	int limit = in_pos_arg;
	for (int i = 0; i < MIN(in_existing_text.length(), in_pos_arg); i++) {
		if (in_existing_text[i] > 0xffff) {
			limit++;
		}
	}
	return limit;
}

void DisplaySystemAppleEmbedded::virtual_keyboard_show(const String &in_existing_text, const Rect2 &in_screen_rect, DisplaySystemEnums::VirtualKeyboardType in_type_arg, int in_max_length, int in_cursor_start, int in_cursor_end) {
	NSString *existingString = [[NSString alloc] initWithUTF8String:in_existing_text.utf8().get_data()];

	GDTAppDelegateService.viewController.keyboardView.keyboardType = UIKeyboardTypeDefault;
	GDTAppDelegateService.viewController.keyboardView.textContentType = nil;
	switch (in_type_arg) {
		case DisplaySystemEnums::KEYBOARD_TYPE_DEFAULT: {
			GDTAppDelegateService.viewController.keyboardView.keyboardType = UIKeyboardTypeDefault;
		} break;
		case DisplaySystemEnums::KEYBOARD_TYPE_MULTILINE: {
			GDTAppDelegateService.viewController.keyboardView.keyboardType = UIKeyboardTypeDefault;
		} break;
		case DisplaySystemEnums::KEYBOARD_TYPE_NUMBER: {
			GDTAppDelegateService.viewController.keyboardView.keyboardType = UIKeyboardTypeNumberPad;
		} break;
		case DisplaySystemEnums::KEYBOARD_TYPE_NUMBER_DECIMAL: {
			GDTAppDelegateService.viewController.keyboardView.keyboardType = UIKeyboardTypeDecimalPad;
		} break;
		case DisplaySystemEnums::KEYBOARD_TYPE_PHONE: {
			GDTAppDelegateService.viewController.keyboardView.keyboardType = UIKeyboardTypePhonePad;
			GDTAppDelegateService.viewController.keyboardView.textContentType = UITextContentTypeTelephoneNumber;
		} break;
		case DisplaySystemEnums::KEYBOARD_TYPE_EMAIL_ADDRESS: {
			GDTAppDelegateService.viewController.keyboardView.keyboardType = UIKeyboardTypeEmailAddress;
			GDTAppDelegateService.viewController.keyboardView.textContentType = UITextContentTypeEmailAddress;
		} break;
		case DisplaySystemEnums::KEYBOARD_TYPE_PASSWORD: {
			GDTAppDelegateService.viewController.keyboardView.keyboardType = UIKeyboardTypeDefault;
			GDTAppDelegateService.viewController.keyboardView.textContentType = UITextContentTypePassword;
		} break;
		case DisplaySystemEnums::KEYBOARD_TYPE_URL: {
			GDTAppDelegateService.viewController.keyboardView.keyboardType = UIKeyboardTypeWebSearch;
			GDTAppDelegateService.viewController.keyboardView.textContentType = UITextContentTypeURL;
		} break;
	}

	[GDTAppDelegateService.viewController.keyboardView
			becomeFirstResponderWithString:existingString
							   cursorStart:_convert_utf32_offset_to_utf16(in_existing_text, in_cursor_start)
								 cursorEnd:_convert_utf32_offset_to_utf16(in_existing_text, in_cursor_end)];
}

bool DisplaySystemAppleEmbedded::is_keyboard_active() const {
	return [GDTAppDelegateService.viewController.keyboardView isFirstResponder];
}

void DisplaySystemAppleEmbedded::virtual_keyboard_hide() {
	[GDTAppDelegateService.viewController.keyboardView resignFirstResponder];
}

void DisplaySystemAppleEmbedded::virtual_keyboard_set_height(int height) {
	virtual_keyboard_height = height * screen_get_max_scale();
}

int DisplaySystemAppleEmbedded::virtual_keyboard_get_height() const {
	return virtual_keyboard_height;
}

bool DisplaySystemAppleEmbedded::has_hardware_keyboard() const {
	if (@available(iOS 14.0, *)) {
		return [GCKeyboard coalescedKeyboard];
	} else {
		return false;
	}
}

void DisplaySystemAppleEmbedded::clipboard_set(const String &in_text) {
	[UIPasteboard generalPasteboard].string = [NSString stringWithUTF8String:in_text.utf8().get_data()];
}

String DisplaySystemAppleEmbedded::clipboard_get() const {
	NSString *text = [UIPasteboard generalPasteboard].string;

	return String::utf8([text UTF8String]);
}

void DisplaySystemAppleEmbedded::screen_set_keep_on(bool in_enable) {
	[UIApplication sharedApplication].idleTimerDisabled = in_enable;
}

bool DisplaySystemAppleEmbedded::screen_is_kept_on() const {
	return [UIApplication sharedApplication].idleTimerDisabled;
}

void DisplaySystemAppleEmbedded::resize_window(CGSize viewSize) {
	Size2i size = Size2i(viewSize.width, viewSize.height) * screen_get_max_scale();

#if defined(RD_ENABLED)
	if (rendering_context) {
		rendering_context->window_set_size(DisplaySystemEnums::MAIN_WINDOW_ID, size.x, size.y);
	}
#endif

	Variant resize_rect = Rect2i(Point2i(), size);
	_window_callback(window_resize_callback, resize_rect);
}

void DisplaySystemAppleEmbedded::window_set_vsync_mode(DisplaySystemEnums::VSyncMode in_vsync_mode, DisplaySystemEnums::WindowID in_window_arg) {
	_THREAD_SAFE_METHOD_
#if defined(RD_ENABLED)
	if (rendering_context) {
		rendering_context->window_set_vsync_mode(in_window_arg, in_vsync_mode);
	}
#endif
}

DisplaySystemEnums::VSyncMode DisplaySystemAppleEmbedded::window_get_vsync_mode(DisplaySystemEnums::WindowID in_window_arg) const {
	_THREAD_SAFE_METHOD_
#if defined(RD_ENABLED)
	if (rendering_context) {
		return rendering_context->window_get_vsync_mode(in_window_arg);
	}
#endif
	return DisplaySystemEnums::VSYNC_ENABLED;
}

// MARK: - HDR / EDR

void DisplaySystemAppleEmbedded::_update_hdr_output(bool edr_headroom_changed) {
#ifdef RD_ENABLED
	if (!rendering_context) {
		return;
	}

	bool desired = edr_requested && _screen_hdr_is_supported();
	bool hdr_state_changed = rendering_context->window_get_hdr_output_enabled(DisplaySystemEnums::MAIN_WINDOW_ID) != desired;
	if (hdr_state_changed) {
		rendering_context->window_set_hdr_output_enabled(DisplaySystemEnums::MAIN_WINDOW_ID, desired);
	}

	float reference_luminance = _calculate_current_reference_luminance();
	rendering_context->window_set_hdr_output_reference_luminance(DisplaySystemEnums::MAIN_WINDOW_ID, reference_luminance);
	rendering_context->window_set_hdr_output_linear_luminance_scale(DisplaySystemEnums::MAIN_WINDOW_ID, reference_luminance);

	float max_luminance = _screen_potential_edr_headroom() * hardware_reference_luminance_nits;
	rendering_context->window_set_hdr_output_max_luminance(DisplaySystemEnums::MAIN_WINDOW_ID, max_luminance);

	if (hdr_state_changed || edr_headroom_changed) {
		send_window_event(DisplaySystemEnums::WINDOW_EVENT_OUTPUT_MAX_LINEAR_VALUE_CHANGED);
	}
#endif
}

void DisplaySystemAppleEmbedded::current_edr_headroom_changed() {
	_update_hdr_output(true);
}

bool DisplaySystemAppleEmbedded::window_is_hdr_output_supported(DisplaySystemEnums::WindowID in_window_arg) const {
	bool renderer_supports_hdr_output = false;
	bool surface_supports_hdr_output = false;
#if defined(RD_ENABLED)
	if (rendering_device && rendering_device->has_feature(RenderingDevice::Features::SUPPORTS_HDR_OUTPUT)) {
		renderer_supports_hdr_output = true;
		surface_supports_hdr_output = rendering_device->screen_get_hdr_output_supported(in_window_arg);
	}
#endif
	if (!renderer_supports_hdr_output) {
		return false;
	}

	if (!surface_supports_hdr_output) {
		return false;
	}

	return _screen_hdr_is_supported();
}

void DisplaySystemAppleEmbedded::window_request_hdr_output(const bool in_enabled, DisplaySystemEnums::WindowID in_window_arg) {
	if (in_enabled) {
		bool renderer_supports_hdr_output = false;
		bool surface_supports_hdr_output = false;
#if defined(RD_ENABLED)
		if (rendering_device && rendering_device->has_feature(RenderingDevice::Features::SUPPORTS_HDR_OUTPUT)) {
			renderer_supports_hdr_output = true;
			surface_supports_hdr_output = rendering_device->screen_get_hdr_output_supported(in_window_arg);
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

	edr_requested = in_enabled;
	_update_hdr_output(false);
}

bool DisplaySystemAppleEmbedded::window_is_hdr_output_requested(DisplaySystemEnums::WindowID in_window_arg) const {
	return edr_requested;
}

bool DisplaySystemAppleEmbedded::window_is_hdr_output_enabled(DisplaySystemEnums::WindowID in_window_arg) const {
#if defined(RD_ENABLED)
	if (rendering_context) {
		return rendering_context->window_get_hdr_output_enabled(in_window_arg);
	}
#endif
	return false;
}

void DisplaySystemAppleEmbedded::window_set_hdr_output_reference_luminance(const float in_reference_luminance, DisplaySystemEnums::WindowID in_window_arg) {
	PRINT_ERROR_ONCE("Manually setting reference white luminance is not supported on Apple devices, as they provide a user-facing brightness setting that directly controls reference white luminance.");
}

float DisplaySystemAppleEmbedded::window_get_hdr_output_reference_luminance(DisplaySystemEnums::WindowID in_window_arg) const {
	return -1.0f; // Always auto-adjusted by the OS on Apple platforms.
}

float DisplaySystemAppleEmbedded::_calculate_current_reference_luminance() const {
	float potential = _screen_potential_edr_headroom();
	float current = _screen_current_edr_headroom();
	return potential * hardware_reference_luminance_nits / current;
}

float DisplaySystemAppleEmbedded::window_get_hdr_output_current_reference_luminance(DisplaySystemEnums::WindowID in_window_arg) const {
#if defined(RD_ENABLED)
	if (rendering_context) {
		return rendering_context->window_get_hdr_output_reference_luminance(in_window_arg);
	}
#endif
	return 200.0f;
}

void DisplaySystemAppleEmbedded::window_set_hdr_output_max_luminance(const float in_max_luminance, DisplaySystemEnums::WindowID in_window_arg) {
	PRINT_ERROR_ONCE("Manually setting max luminance is not supported on Apple embedded devices as they provide accurate max luminance values for their built-in screens.");
}

float DisplaySystemAppleEmbedded::window_get_hdr_output_max_luminance(DisplaySystemEnums::WindowID in_window_arg) const {
	return -1.0f;
}

float DisplaySystemAppleEmbedded::window_get_hdr_output_current_max_luminance(DisplaySystemEnums::WindowID in_window_arg) const {
	return _screen_potential_edr_headroom() * hardware_reference_luminance_nits;
}

float DisplaySystemAppleEmbedded::window_get_output_max_linear_value(DisplaySystemEnums::WindowID in_window_arg) const {
#if defined(RD_ENABLED)
	if (rendering_context) {
		return rendering_context->window_get_output_max_linear_value(in_window_arg);
	}
#endif
	return 1.0f;
}

void DisplaySystemAppleEmbedded::set_native_icon(const String &in_filename) {
	// Not supported on Apple embedded platforms.
}

void DisplaySystemAppleEmbedded::set_icon(const Ref<Image> &in_icon) {
	// Not supported on Apple embedded platforms.
}
