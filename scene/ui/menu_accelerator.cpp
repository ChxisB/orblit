/**************************************************************************/
/*  menu_accelerator.cpp                                                  */

#include "scene/ui/menu_accelerator.h"

#include "core/input/input_event.h"
#include "core/input/input_map.h"

Key get_action_menu_accelerator(const String &in_action) {
	const List<Ref<InputEvent>> *events = InputMap::get_singleton()->action_get_events(in_action);
	if (!events || !events->front()) {
		return Key::NONE;
	}

	const Ref<InputEventKey> event = events->front()->get();
	if (event.is_null()) {
		return Key::NONE;
	}

	// The physical key wins when the event names one.
	if (event->get_physical_keycode() != Key::NONE) {
		return event->get_physical_keycode_with_modifiers();
	}
	return event->get_keycode_with_modifiers();
}
