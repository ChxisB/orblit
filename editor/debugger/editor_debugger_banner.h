/**************************************************************************/
/*  editor_debugger_banner.h                                              */

#pragma once

#include "scene/ui/panel_container.h"

class HFlowContainer;
class Label;
class TextureRect;

// Says in plain words whether the game is running, paused or stopped, why and
// where. The controls added to it sit beside those words.
class EditorDebuggerBanner : public PanelContainer {
	ORBLIT_CLASS(EditorDebuggerBanner, PanelContainer);

	enum State {
		STATE_NOT_RUNNING,
		STATE_RUNNING,
		STATE_PAUSED,
	};

	HFlowContainer *row = nullptr;
	TextureRect *icon = nullptr;
	Label *title = nullptr;
	Label *place = nullptr;

	State state = STATE_NOT_RUNNING;
	bool is_error = false;

	void _show(State in_state, const String &in_title, const String &in_place);
	void _update_look();

protected:
	void _notification(int in_what);

public:
	// A graph script's source ends in "#function" and its line is a step number.
	static String get_spot_text(const String &in_source, int in_line);
	static String get_place_text(const String &in_source, const String &in_function, int in_line);

	void add_control(Control *in_control);
	void show_not_running();
	void show_running();
	void show_paused(const String &in_error, const String &in_place);
	String get_title() const;
	String get_place() const;

	EditorDebuggerBanner();
};
