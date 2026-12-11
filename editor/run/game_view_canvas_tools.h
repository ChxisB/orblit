/**************************************************************************/
/*  game_view_canvas_tools.h                                              */

#pragma once

#include "editor/run/game_view_debugger.h"
#include "scene/ui/box_container.h"

class Button;

// The select, move and pan tools for 2D things in the running game.
class GameViewCanvasTools final : public HBoxContainer {
	ORBLIT_CLASS(GameViewCanvasTools, HBoxContainer);

	// Not every tool has a button, so the gaps stay null.
	Button *tool_buttons[CanvasItemManipulator::TOOL_MAX] = {};
	Button *local_space_button = nullptr;

	void _build_tools(const Ref<GameViewDebugger> &in_debugger, const Entity *in_shortcut_context);
	void _build_local_space(const Ref<GameViewDebugger> &in_debugger, const Entity *in_shortcut_context);
	void _translate_tooltips();

protected:
	void _notification(int in_what);

public:
	// A native build cannot move things, only select and pan.
	void set_native(bool in_native);
	void set_pivot_available(bool in_available);

	GameViewCanvasTools(const Ref<GameViewDebugger> &in_debugger, const Entity *in_shortcut_context);
};
