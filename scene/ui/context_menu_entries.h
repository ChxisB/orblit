/**************************************************************************/
/*  context_menu_entries.h                                                */

#pragma once

#include "core/containers/span.h"
#include "scene/ui/popup_menu.h"

// The pieces both text editing controls build and refresh their context menus
// from. The menus offer the same kinds of entry, so they change together.

// One entry of a menu that is built from a list.
struct ContextMenuEntry {
	int id;
	String label;
};

inline void add_context_menu_entries(PopupMenu *in_menu, Span<ContextMenuEntry> in_entries) {
	for (const ContextMenuEntry &entry : in_entries) {
		in_menu->add_item(entry.label, entry.id);
	}
}

// A menu item that types a character the keyboard has no key for.
struct ControlCharacterEntry {
	int menu_item;
	char32_t code_point;
};

// Returns 0 for a menu item that does not insert a control character.
[[nodiscard]] inline char32_t find_control_character_entry(Span<ControlCharacterEntry> in_table, int in_menu_item) {
	for (const ControlCharacterEntry &entry : in_table) {
		if (entry.menu_item == in_menu_item) {
			return entry.code_point;
		}
	}
	return 0;
}

// A menu can lack an item, for example the emoji picker where the platform has
// none, so the two setters below skip a missing id.
inline void set_context_menu_item_disabled(PopupMenu *in_menu, int in_id, bool in_disabled) {
	const int index = in_menu->get_item_index(in_id);
	if (index >= 0) {
		in_menu->set_item_disabled(index, in_disabled);
	}
}

inline void set_context_menu_item_checked(PopupMenu *in_menu, int in_id, bool in_checked) {
	const int index = in_menu->get_item_index(in_id);
	if (index >= 0) {
		in_menu->set_item_checked(index, in_checked);
	}
}
