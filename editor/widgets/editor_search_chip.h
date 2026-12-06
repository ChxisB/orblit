/**************************************************************************/
/*  editor_search_chip.h                                                  */

#pragma once

#include "core/input/shortcut.h"
#include "scene/ui/button.h"

class Label;

// The header button that opens the command palette. It reads as a field with the
// word Search at the left and the key that opens the palette at the right.
class EditorSearchChip : public Button {
	ORBLIT_CLASS(EditorSearchChip, Button);

	Ref<Shortcut> shortcut;
	Label *key = nullptr;

	void _fit();
	void _update_key();

protected:
	void _notification(int in_what);

public:
	String get_key_text() const;

	EditorSearchChip(const Ref<Shortcut> &in_shortcut);
};
