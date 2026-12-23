/**************************************************************************/
/*  game_view_window_bar.h                                                */

#pragma once

#include "editor/run/game_view_debugger.h"
#include "editor/run/game_view_embed_rules.h"
#include "scene/ui/box_container.h"

class Button;
class Label;
class MenuButton;
class PopupMenu;

// Where the game window goes, how it is sized and what it reports back.
class GameViewWindowBar final : public HBoxContainer {
	ORBLIT_CLASS(GameViewWindowBar, HBoxContainer);

public:
	// Saved in the project metadata.
	enum SizeMode {
		SIZE_MODE_FIXED,
		SIZE_MODE_KEEP_ASPECT,
		SIZE_MODE_STRETCH,
	};

	struct Callbacks {
		// Takes the embed and floating flags of the button.
		Callable choice_picked;
		Callable size_mode_changed;
	};

private:
	enum Option {
		OPTION_SIZE_FIXED = 6,
		OPTION_SIZE_KEEP_ASPECT,
		OPTION_SIZE_STRETCH,
		OPTION_RANGE_SEPARATOR,
		OPTION_REQUEST_HDR,
		OPTION_HDR_NOTICE,
	};

	Ref<GameViewDebugger> debugger;
	Callbacks callbacks;
	Label *size_label = nullptr;
	Button *editor_button = nullptr;
	Button *floating_button = nullptr;
	Button *disabled_button = nullptr;
	MenuButton *options = nullptr;
	SizeMode size_mode = SIZE_MODE_FIXED;
	GameViewEmbed::WindowReport report;

	void _build_size_label();
	void _build_embed_buttons(Control *in_parent);
	void _build_options(Control *in_parent);
	void _option_picked(int in_option);
	void _show_size_mode();
	void _show_report();
	void _clear_report();
	void _add_range_options();
	void _remove_option(int in_option);
	void _add_notice(const String &in_text, const String &in_tooltip);
	void _offer_hdr_request(bool in_requested);
	void _explain_missing_hdr(bool in_display_supports_hdr);
	void _window_size_received(const Array &in_state);
	void _hdr_state_received(const Array &in_state);

public:
	void show_sessions(bool in_empty);
	void show_choice(const GameViewEmbed::Choice &in_choice, bool in_floating_available);
	void load_size_mode();
	[[nodiscard]] SizeMode get_size_mode() const { return size_mode; }

	GameViewWindowBar(const Ref<GameViewDebugger> &in_debugger, const Callbacks &in_callbacks);
};
