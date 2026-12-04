/**************************************************************************/
/*  debugger_helpers.h                                                    */

#pragma once

#ifdef DEBUG_ENABLED
#include "core/input/input_event.h"

class Entity;

class DebuggerHelpers {
public:
	struct SelectResult {
		Entity *item = nullptr;
		int order = 0;
		bool operator<(const SelectResult &in_rr) const;
	};

	static bool is_shortcut_pressed(const int in_idx_arg, const HashMap<int, Ref<Shortcut>> &in_shortcuts, bool in_true_if_empty = false);
	static bool is_shortcut_empty(const int in_idx_arg, const HashMap<int, Ref<Shortcut>> &in_shortcuts);
};
#endif // DEBUG_ENABLED
