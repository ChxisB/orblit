/**************************************************************************/
/*  display_system_mock.cpp                                               */

#include "display_system_mock.h"

#include "core/input/input.h"
#include "core/input/input_event.h"
#include "systems/rendering/dummy/rasterizer_dummy.h"

Vector<String> DisplaySystemMock::get_rendering_drivers_func() {
	Vector<String> drivers;
	drivers.push_back("dummy");
	return drivers;
}

void DisplaySystemMock::_set_mouse_position(const Point2i &in_position) {
	if (mouse_position == in_position) {
		return;
	}
	mouse_position = in_position;
	_set_window_over(Rect2i(Point2i(0, 0), window_get_size()).has_point(in_position));
}
void DisplaySystemMock::_set_window_over(bool in_over) {
	if (in_over == window_over) {
		return;
	}
	window_over = in_over;
	_send_window_event(in_over ? DisplaySystemEnums::WINDOW_EVENT_MOUSE_ENTER : DisplaySystemEnums::WINDOW_EVENT_MOUSE_EXIT);
}
void DisplaySystemMock::_send_window_event(DisplaySystemEnums::WindowEvent in_event) {
	if (event_callback.is_valid()) {
		Variant event = int(in_event);
		event_callback.call(event);
	}
}

bool DisplaySystemMock::has_feature(DisplaySystemEnums::Feature in_feature) const {
	switch (in_feature) {
		case DisplaySystemEnums::FEATURE_MOUSE:
		case DisplaySystemEnums::FEATURE_CURSOR_SHAPE:
		case DisplaySystemEnums::FEATURE_CLIPBOARD:
		case DisplaySystemEnums::FEATURE_CLIPBOARD_PRIMARY:
			return true;
		default: {
		}
	}
	return false;
}

DisplaySystem *DisplaySystemMock::create_func(const String &in_rendering_driver, DisplaySystemEnums::WindowMode in_mode, DisplaySystemEnums::VSyncMode in_vsync_mode, uint32_t in_flags_arg, const Vector2i *in_position, const Vector2i &in_resolution, int in_screen, DisplaySystemEnums::Context in_context_arg, int64_t in_parent_window, Error &out_error_arg) {
	out_error_arg = OK;
	RasterizerDummy::make_current();
	return heap_new(DisplaySystemMock());
}

void DisplaySystemMock::simulate_event(Ref<InputEvent> in_event) {
	Ref<InputEvent> event = in_event;
	Ref<InputEventMouse> me = in_event;
	if (me.is_valid()) {
		Ref<InputEventMouseMotion> mm = in_event;
		if (mm.is_valid()) {
			mm->set_relative(mm->get_position() - mouse_position);
			event = mm;
		}
		_set_mouse_position(me->get_position());
	}
	Input::get_singleton()->parse_input_event(event);
}
