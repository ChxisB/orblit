/**************************************************************************/
/*  game_view_spatial_tools.h                                             */

#pragma once

#include "editor/run/game_view_debugger.h"
#include "editor/widgets/editor_toolbar_group.h"

class Button;
class MenuButton;

// The selection tools for 3D things in the running game.
class GameViewSpatialTools final : public EditorToolbarGroup {
	ORBLIT_CLASS(GameViewSpatialTools, EditorToolbarGroup);

	enum Option {
		OPTION_AVOID_LOCKED = 4,
		OPTION_PREFER_GROUP,
	};

	Ref<GameViewDebugger> debugger;
	Button *single_button = nullptr;
	MenuButton *options = nullptr;
	bool avoid_locked = false;
	bool prefer_group = false;

	void _build_tools(const Entity *in_shortcut_context);
	void _build_options();
	void _option_picked(int in_option);
	void _show_options();

protected:
	void _notification(int in_what);

public:
	GameViewSpatialTools(const Ref<GameViewDebugger> &in_debugger, const Entity *in_shortcut_context);
};
