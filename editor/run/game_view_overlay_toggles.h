/**************************************************************************/
/*  game_view_overlay_toggles.h                                           */

#pragma once

#include "editor/run/game_view_debugger.h"
#include "scene/ui/box_container.h"

class Button;

// Hides the selection marks and mutes the running game.
class GameViewOverlayToggles final : public HBoxContainer {
	ORBLIT_CLASS(GameViewOverlayToggles, HBoxContainer);

	Ref<GameViewDebugger> debugger;
	Button *selection_button = nullptr;
	Button *audio_button = nullptr;
	bool hide_selection = false;
	bool muted = false;

	void _selection_pressed();
	void _audio_pressed();
	void _show_selection_state();
	void _show_audio_state();

public:
	void unmute();

	GameViewOverlayToggles(const Ref<GameViewDebugger> &in_debugger);
};
