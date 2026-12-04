/**************************************************************************/
/*  display_system_visionos.mm                                            */

#import "display_system_visionos.h"

#import "app_delegate_service_visionos.h"
#import "gc_keyboard_handler.h"

#import "core/os/os.h"

DisplaySystemVisionOS *DisplaySystemVisionOS::get_singleton() {
	return (DisplaySystemVisionOS *)DisplaySystemAppleEmbedded::get_singleton();
}

DisplaySystemVisionOS::DisplaySystemVisionOS(const String &in_rendering_driver, DisplaySystemEnums::WindowMode in_mode, DisplaySystemEnums::VSyncMode in_vsync_mode, uint32_t in_flags_arg, const Vector2i *in_position, const Vector2i &in_resolution, int in_screen, DisplaySystemEnums::Context in_context_arg, int64_t in_parent_window, Error &out_error_arg) :
		DisplaySystemAppleEmbedded(in_rendering_driver, in_mode, in_vsync_mode, in_flags_arg, in_position, in_resolution, in_screen, in_context_arg, in_parent_window, out_error_arg) {
	String rendering_method = OS::get_singleton()->get_current_rendering_method();
	GDTRenderMode app_delegate_render_mode = GDTAppDelegateServiceVisionOS.renderMode;
	if (app_delegate_render_mode == GDTRenderModeCompositorServices && rendering_method == "forward_plus") {
		PRINT_WARNING_ONCE("visionOS in immersive mode doesn't support the Forward+ renderer, switching to the Mobile renderer.");
		OS::get_singleton()->set_current_rendering_method("mobile", OS::RENDERING_SOURCE_FALLBACK);
	}

	// In Compositor Services mode, there is no UIViewController to receive UIPress
	// events, so we use the Game Controller framework's GCKeyboard API instead.
	if (app_delegate_render_mode == GDTRenderModeCompositorServices) {
		gc_keyboard = heap_new(GCKeyboardHandler);
		gc_keyboard->start();
	}
}

DisplaySystemVisionOS::~DisplaySystemVisionOS() {
	if (gc_keyboard) {
		heap_delete(gc_keyboard);
		gc_keyboard = nullptr;
	}
}

DisplaySystem *DisplaySystemVisionOS::create_func(const String &in_rendering_driver, DisplaySystemEnums::WindowMode in_mode, DisplaySystemEnums::VSyncMode in_vsync_mode, uint32_t in_flags_arg, const Vector2i *in_position, const Vector2i &in_resolution, int in_screen, DisplaySystemEnums::Context in_context_arg, int64_t in_parent_window, Error &out_error_arg) {
	return heap_new(DisplaySystemVisionOS(in_rendering_driver, in_mode, in_vsync_mode, in_flags_arg, in_position, in_resolution, in_screen, in_context_arg, in_parent_window, out_error_arg));
}

void DisplaySystemVisionOS::register_visionos_driver() {
	register_create_function("visionOS", create_func, get_rendering_drivers_func);
}

String DisplaySystemVisionOS::get_name() const {
	return "visionOS";
}

int DisplaySystemVisionOS::screen_get_dpi(int in_screen) const {
	in_screen = _get_screen_index(in_screen);
	int screen_count = get_screen_count();
	RETURN_VALUE_IF_BAD_INDEX(in_screen, screen_count, 72);

	// TODO(Apple): Compute this properly from SwiftUI Metric APIs
	return 72;
}

float DisplaySystemVisionOS::screen_get_refresh_rate(int in_screen) const {
	in_screen = _get_screen_index(in_screen);
	int screen_count = get_screen_count();
	RETURN_VALUE_IF_BAD_INDEX(in_screen, screen_count, SCREEN_REFRESH_RATE_FALLBACK);

	return 90;
}

float DisplaySystemVisionOS::screen_get_scale(int in_screen) const {
	in_screen = _get_screen_index(in_screen);
	int screen_count = get_screen_count();
	RETURN_VALUE_IF_BAD_INDEX(in_screen, screen_count, 1.0f);

	return 1;
}

bool DisplaySystemVisionOS::_screen_hdr_is_supported() const {
	return true;
}

float DisplaySystemVisionOS::_screen_potential_edr_headroom() const {
	// Current Apple Vision Pro hardware supports an EDR headroom of 2.0 (two times the SDR range).
	// See https://developer.apple.com/videos/play/wwdc2023/10089?time=603
	return 2.0f;
}

float DisplaySystemVisionOS::_screen_current_edr_headroom() const {
	// Current Apple Vision Pro hardware  supports an EDR headroom of 2.0 (two times the SDR range).
	// See https://developer.apple.com/videos/play/wwdc2023/10089?time=603
	return 2.0f;
}
