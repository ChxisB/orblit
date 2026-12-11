/**************************************************************************/
/*  launcher_art.h                                                        */

#pragma once

#include "scene/resources/texture.h"
#include "scene/ui/control.h"

// The picture down the left of the launcher: a night render of the Bistro scene made in the
// engine, under a dark wash that keeps the words on top readable. The picture fills the panel
// and is cropped to fit, so it never stretches.
class LauncherArt final : public Control {
	ORBLIT_CLASS(LauncherArt, Control);

	Ref<Texture2D> picture;

protected:
	void _notification(int in_what);

public:
	// The picture is decoded from the bytes built into the editor, so it needs no file on disk.
	static Ref<Image> load_picture();

	LauncherArt();
};
