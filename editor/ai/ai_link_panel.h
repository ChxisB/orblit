/**************************************************************************/
/*  ai_link_panel.h                                                       */

#pragma once

#include "editor/ai/ai_client_config.h"
#include "editor/ai/ai_link_service.h"
#include "editor/ai/ai_status_dot.h"
#include "scene/ui/box_container.h"

class CheckButton;
class Button;
class Label;
class Timer;

// The AI link as the person sees it: a switch, the buttons that connect an assistant program, and the last calls the
// assistant made. The log keeps tool names and nothing a person typed, so nothing private shows here.
class AiLinkPanel : public VBoxContainer {
	ORBLIT_CLASS(AiLinkPanel, VBoxContainer);

	AiLinkService &link;
	AiClientConfig &clients;

	CheckButton *on_switch = nullptr;
	Label *state = nullptr;
	Label *fault = nullptr;
	Label *footnote = nullptr;
	VBoxContainer *clients_box = nullptr;
	VBoxContainer *calls_box = nullptr;
	Timer *settle = nullptr;
	// Whether a call came in lately, so the dot can show the assistant at work.
	bool calling = false;
	std::function<void()> on_changed;

	Label *_make_note(const String &in_text, const StringName &in_color) const;
	Control *_make_row(const String &in_name_arg, Button *in_action_arg) const;
	Control *_make_call_row(const AiLoggedCall &in_call) const;
	void _rebuild_clients();
	void _rebuild_calls();
	void _on_switch_toggled(bool in_on);
	void _on_call_added();
	void _on_settled();
	void _draw_state();
	void _change_client(int in_index);
	void _copy_command(int in_index);
	void _set_fault(const String &in_words);
	void _paint_notes();

protected:
	void _notification(int in_what);

public:
	AiLinkPanel(AiLinkService &in_link, AiClientConfig &in_clients);

	// The words for a state, shown beside the switch and as the dot's tooltip.
	static String get_state_words(AiLinkState in_state_arg);

	// Called after the state may have changed: the switch, a call, or the end of a call's glow.
	void set_on_changed(const std::function<void()> &in_on_changed) { on_changed = in_on_changed; }
	AiLinkState get_state() const;

	// Draws the state again. The client files can change outside the editor, so this is called when the panel opens.
	void refresh();
};
