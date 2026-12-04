/**************************************************************************/
/*  debugger_helpers.cpp                                                  */

#ifdef DEBUG_ENABLED
#include "debugger_helpers.h"

#include "core/input/input.h"
#include "core/input/shortcut.h"
#include "scene/stage/entity.h"

bool DebuggerHelpers::is_shortcut_pressed(const int in_idx_arg, const HashMap<int, Ref<Shortcut>> &in_shortcuts, bool in_true_if_empty) {
	RETURN_VALUE_IF(!in_shortcuts.has(in_idx_arg), in_true_if_empty);
	if (is_shortcut_empty(in_idx_arg, in_shortcuts)) {
		return in_true_if_empty;
	}

	Ref<Shortcut> shortcut = in_shortcuts[in_idx_arg];
	for (Ref<InputEventKey> k : shortcut->get_events()) {
		if (k.is_valid() && (Input::get_singleton()->is_key_pressed(k->get_keycode()) || Input::get_singleton()->is_physical_key_pressed(k->get_physical_keycode()))) {
			return true;
		}
	}

	return false;
}

bool DebuggerHelpers::SelectResult::operator<(const SelectResult &in_rr) const {
	if (order != in_rr.order) {
		return in_rr.order < order;
	}

	if (item && in_rr.item) {
		return item->is_greater_than(in_rr.item);
	}

	if (item || in_rr.item) {
		return item != nullptr;
	}

	return false;
}

bool DebuggerHelpers::is_shortcut_empty(const int in_idx_arg, const HashMap<int, Ref<Shortcut>> &in_shortcuts) {
	RETURN_VALUE_IF(!in_shortcuts.has(in_idx_arg), true);
	Ref<Shortcut> shortcut = in_shortcuts[in_idx_arg];
	return shortcut.is_null() || shortcut->get_events().is_empty();
}

#endif // DEBUG_ENABLED
