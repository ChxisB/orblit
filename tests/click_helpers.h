/**************************************************************************/
/*  click_helpers.h                                                       */

#pragma once

#include "core/object/message_queue.h"
#include "scene/ui/button.h"
#include "tests/display_system_mock.h"

namespace TestClicks {

// The first control of the type under the entity, itself included, that the match accepts.
template <typename T, typename Match>
T *find_where(const Entity *in_from, const Match &in_match) {
	T *self = const_cast<T *>(Object::cast_to<T>(in_from));
	if (self != nullptr && in_match(self)) {
		return self;
	}
	for (int i = 0; i < in_from->get_child_count(); i++) {
		T *found = find_where<T>(in_from->get_child(i), in_match);
		if (found != nullptr) {
			return found;
		}
	}
	return nullptr;
}

template <typename T>
T *find_first(const Entity *in_from) {
	return find_where<T>(in_from, [](const T *) { return true; });
}

// An icon button has no text, so its accessibility name stands in.
inline Button *find_button(const Entity *in_from, const String &in_text) {
	return find_where<Button>(in_from, [&in_text](const Button *in_button) { return in_button->get_text() == in_text || in_button->get_accessibility_name() == in_text; });
}

inline void click(const Point2 &in_at) {
	SEND_GUI_MOUSE_MOTION_EVENT(in_at, MouseButtonMask::NONE, Key::NONE);
	SEND_GUI_MOUSE_BUTTON_EVENT(in_at, MouseButton::LEFT, MouseButtonMask::LEFT, Key::NONE);
	SEND_GUI_MOUSE_BUTTON_RELEASED_EVENT(in_at, MouseButton::LEFT, MouseButtonMask::NONE, Key::NONE);
}

inline void click(const Control *in_control) {
	click(in_control->get_global_rect().get_center());
}

} // namespace TestClicks
