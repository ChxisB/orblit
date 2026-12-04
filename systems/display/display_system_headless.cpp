/**************************************************************************/
/*  display_system_headless.cpp                                           */

#include "display_system_headless.h"

#include "core/input/input.h"
#include "core/input/input_event.h"
#include "systems/display/native_menu.h"
#include "systems/rendering/dummy/rasterizer_dummy.h"

DisplaySystem *DisplaySystemHeadless::create_func(const String &in_rendering_driver, DisplaySystemEnums::WindowMode in_mode, DisplaySystemEnums::VSyncMode in_vsync_mode, uint32_t in_flags_arg, const Vector2i *in_position, const Vector2i &in_resolution, int in_screen, DisplaySystemEnums::Context in_context_arg, int64_t in_parent_window, Error &out_error_arg) {
	out_error_arg = OK;
	RasterizerDummy::make_current();
	return heap_new(DisplaySystemHeadless());
}

void DisplaySystemHeadless::_dispatch_input_events(const Ref<InputEvent> &in_event) {
	static_cast<DisplaySystemHeadless *>(get_singleton())->_dispatch_input_event(in_event);
}

void DisplaySystemHeadless::_dispatch_input_event(const Ref<InputEvent> &in_event) {
	if (input_event_callback.is_valid()) {
		input_event_callback.call(in_event);
	}
}

void DisplaySystemHeadless::process_events() {
	Input::get_singleton()->flush_buffered_events();
}

DisplaySystemHeadless::DisplaySystemHeadless() {
	native_menu = heap_new(NativeMenu);
	Input::get_singleton()->set_event_dispatch_function(_dispatch_input_events);
}

DisplaySystemHeadless::~DisplaySystemHeadless() {
	if (native_menu) {
		heap_delete(native_menu);
		native_menu = nullptr;
	}
}
