/**************************************************************************/
/*  ai_link_panel.h                                                       */

#pragma once

#include "engine/editor/ai/ai_client_config.h"
#include "engine/editor/ai/ai_link_service.h"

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

	Label *_make_note(const String &p_text, const StringName &p_color) const;
	Control *_make_row(const String &p_name, Button *p_action) const;
	Control *_make_call_row(const AiLoggedCall &p_call) const;
	void _rebuild_clients();
	void _rebuild_calls();
	void _on_switch_toggled(bool p_on);
	void _change_client(int p_index);
	void _copy_command(int p_index);
	void _set_fault(const String &p_words);
	void _paint_notes();

protected:
	void _notification(int p_what);

public:
	AiLinkPanel(AiLinkService &p_link, AiClientConfig &p_clients);

	// Draws the state again. The client files can change outside the editor, so this is called when the panel opens.
	void refresh();
};
