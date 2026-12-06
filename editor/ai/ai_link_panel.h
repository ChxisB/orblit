/**************************************************************************/
/*  ai_link_panel.h                                                       */

#pragma once

#include "editor/ai/ai_client_config.h"
#include "editor/ai/ai_link_service.h"

#include "scene/ui/box_container.h"

class CheckButton;
class Button;
class Label;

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

	Label *_make_note(const String &in_text, const StringName &in_color) const;
	Control *_make_row(const String &in_name_arg, Button *in_action_arg) const;
	Control *_make_call_row(const AiLoggedCall &in_call) const;
	void _rebuild_clients();
	void _rebuild_calls();
	void _on_switch_toggled(bool in_on);
	void _change_client(int in_index);
	void _copy_command(int in_index);
	void _set_fault(const String &in_words);
	void _paint_notes();

protected:
	void _notification(int in_what);

public:
	AiLinkPanel(AiLinkService &in_link, AiClientConfig &in_clients);

	// Draws the state again. The client files can change outside the editor, so this is called when the panel opens.
	void refresh();
};
