/**************************************************************************/
/*  launcher_art.h                                                        */

#pragma once

#include "scene/ui/control.h"

class SubViewport;

// The picture down the left of the launcher: Lantern Cove, drawn once by the engine itself, under
// a dark wash that keeps the words on top readable. Where nothing can be drawn, a flat dusk tone
// stands in, so the panel is never blank.
class LauncherArt final : public Control {
	ORBLIT_CLASS(LauncherArt, Control);

	SubViewport *viewport = nullptr;

	void _redraw_cove();

protected:
	void _notification(int in_what);

public:
	LauncherArt();
};
