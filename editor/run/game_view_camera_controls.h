/**************************************************************************/
/*  game_view_camera_controls.h                                           */

#pragma once

#include "editor/run/game_view_debugger.h"
#include "editor/widgets/editor_toolbar_group.h"

class Button;
class MenuButton;

// Takes over the camera of the running game.
class GameViewCameraControls final : public EditorToolbarGroup {
	ORBLIT_CLASS(GameViewCameraControls, EditorToolbarGroup);

	// The mode values are saved in the project metadata.
	enum Option {
		OPTION_RESET_2D,
		OPTION_RESET_3D,
		OPTION_MODE_INGAME,
		OPTION_MODE_EDITORS,
	};

	Ref<GameViewDebugger> debugger;
	Callable changed;
	Button *override_button = nullptr;
	MenuButton *options = nullptr;

	void _override_toggled(bool in_pressed);
	void _option_picked(int in_option);
	void _set_manipulate_mode(int in_option);

public:
	void show_sessions(bool in_empty);
	void release_override();
	// Applies the mode the project was left in. Call it once the callback can run.
	void restore_mode();

	GameViewCameraControls(const Ref<GameViewDebugger> &in_debugger, const Callable &in_changed);
};
