/**************************************************************************/
/*  game_view_floating_placement.h                                        */

#pragma once

#include "core/io/config_file.h"
#include "core/math/rect2i.h"

class Control;
class EmbeddedProcessBase;
class WindowWrapper;

// Where the floating Game window was last, kept in the editor layout.
class GameViewFloatingPlacement {
	Rect2i rect;
	int screen = -1;

public:
	void load(const Ref<ConfigFile> &in_layout);
	void save(const Ref<ConfigFile> &in_layout) const;
	// Remembers where the floating window is now. Does nothing while docked.
	void capture(const WindowWrapper *in_wrapper);
	// Floats the view so the game lands where the run settings ask.
	void restore(const Control *in_view, EmbeddedProcessBase *in_process, WindowWrapper *in_wrapper) const;
};
