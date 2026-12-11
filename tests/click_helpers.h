/**************************************************************************/
/*  click_helpers.h                                                       */

#pragma once

#include "core/object/message_queue.h"
#include "scene/ui/button.h"
#include "tests/display_system_mock.h"

namespace TestClicks {

// The first control of the type under the entity, itself included, that the match accepts.
template <typename T, typename Match>
T *find_where(const Entity *p_from, const Match &p_match) {
	T *self = const_cast<T *>(Object::cast_to<T>(p_from));
	if (self != nullptr && p_match(self)) {
		return self;
	}
	for (int i = 0; i < p_from->get_child_count(); i++) {
		T *found = find_where<T>(p_from->get_child(i), p_match);
		if (found != nullptr) {
			return found;
		}
	}
	return nullptr;
}

template <typename T>
T *find_first(const Entity *p_from) {
	return find_where<T>(p_from, [](const T *) { return true; });
}

// An icon button has no text, so its accessibility name stands in.
inline Button *find_button(const Entity *p_from, const String &p_text) {
	return find_where<Button>(p_from, [&p_text](const Button *p_button) { return p_button->get_text() == p_text || p_button->get_accessibility_name() == p_text; });
}

inline void click(const Point2 &p_at) {
	SEND_GUI_MOUSE_MOTION_EVENT(p_at, MouseButtonMask::NONE, Key::NONE);
	SEND_GUI_MOUSE_BUTTON_EVENT(p_at, MouseButton::LEFT, MouseButtonMask::LEFT, Key::NONE);
	SEND_GUI_MOUSE_BUTTON_RELEASED_EVENT(p_at, MouseButton::LEFT, MouseButtonMask::NONE, Key::NONE);
}

inline void click(const Control *p_control) {
	click(p_control->get_global_rect().get_center());
}

} // namespace TestClicks
