/**************************************************************************/
/*  launcher_start_page.h                                                 */

#pragma once

#include "scene/ui/center_container.h"

class Button;

// The page the launcher opens on. It names the first step and the three words a new user meets.
class LauncherStartPage final : public CenterContainer {
	ORBLIT_CLASS(LauncherStartPage, CenterContainer);

	Button *new_project_button = nullptr;
	Button *open_folder_button = nullptr;
	Vector<Button *> card_badges;

protected:
	void _notification(int in_what);

public:
	// The callers own what the two buttons do.
	LauncherStartPage(const Callable &in_on_new_project, const Callable &in_on_open_folder);
};
