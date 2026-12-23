/**************************************************************************/
/*  game_view_playback_bar.h                                              */

#pragma once

#include "editor/run/game_view_debugger.h"
#include "scene/ui/box_container.h"

class Button;
class MenuButton;

// Suspend, step and speed of the running game.
class GameViewPlaybackBar final : public HBoxContainer {
	ORBLIT_CLASS(GameViewPlaybackBar, HBoxContainer);

	Ref<GameViewDebugger> debugger;
	Callable changed;
	Button *suspend_button = nullptr;
	Button *next_frame_button = nullptr;
	MenuButton *speed_button = nullptr;
	int speed_index;

	void _build_step_buttons();
	void _build_speed_button();
	void _suspend_toggled(bool in_pressed);
	void _speed_picked(int in_index);
	void _show_speed_icons();
	void _show_speed_text();
	void _fit_speed_button();

protected:
	void _notification(int in_what);

public:
	void show_sessions(bool in_empty, bool in_feature_enabled);
	void set_suspend_disabled(bool in_disabled);
	void release_suspend();
	void reset_speed();

	// The callback runs when the suspend button changes, before the game is told.
	GameViewPlaybackBar(const Ref<GameViewDebugger> &in_debugger, const Callable &in_changed);
};
