/**************************************************************************/
/*  ai_chat_dock.h                                                        */

#pragma once

#include "engine/editor/ai/ai_chat_session.h"
#include "engine/editor/ai/ai_chat_settings.h"

#include "scene/ui/margin_container.h"

class AiLinkPanel;
class AiStatusDot;
class Button;
class LineEdit;
class OptionButton;
class HTTPRequest;
class ScrollContainer;
class TextEdit;
class VBoxContainer;
class HBoxContainer;
class Label;
class InputEvent;
class VScrollBar;

// The chat with an AI service, which builds and edits the open scene through the same tools the tool server offers.
// The dock owns the network and the conversation. The keys and the choice belong to the editor. The link panel is
// made by the editor and shown on the settings page.
class AiChatDock : public MarginContainer {
	ORBLIT_CLASS(AiChatDock, MarginContainer);

	struct KeyRow {
		String service;
		LineEdit *edit = nullptr;
	};

	AiKeys &keys;
	AiChoice &choice;
	AiChatSession session;
	HTTPRequest *http = nullptr;
	std::function<void(const AiHttpReply &)> on_done;

	Button *new_button = nullptr;
	AiStatusDot *status_dot = nullptr;
	Button *settings_button = nullptr;
	VBoxContainer *chat_page = nullptr;
	Label *empty_hint = nullptr;
	ScrollContainer *scroll = nullptr;
	VBoxContainer *lines_box = nullptr;
	HBoxContainer *confirm_row = nullptr;
	Label *confirm_label = nullptr;
	TextEdit *input = nullptr;
	Button *send_button = nullptr;
	Button *stop_button = nullptr;

	ScrollContainer *settings_scroll = nullptr;
	VBoxContainer *settings_page = nullptr;
	AiLinkPanel *link_panel = nullptr;
	OptionButton *service_picker = nullptr;
	LineEdit *model_edit = nullptr;
	Vector<KeyRow> key_rows;
	Label *settings_fault = nullptr;
	Label *settings_note = nullptr;

	// The number of session lines already drawn.
	int shown = 0;
	// Whether the view keeps to the end as lines arrive. Scrolling up lets go of it.
	bool follow = true;

	AiChatPorts _make_ports();
	AiChatAsk _get_ask(String &r_fault) const;
	void _send_request(const AiHttpRequest &p_request, const std::function<void(const AiHttpReply &)> &p_done);
	void _finish_request(const AiHttpReply &p_reply);
	void _on_request_completed(int p_result, int p_code, const PackedStringArray &p_headers, const PackedByteArray &p_body);

	Control *_make_line(const AiChatLine &p_line) const;
	Control *_make_person_line(const String &p_text) const;
	Control *_make_assistant_line(const String &p_text) const;
	Control *_make_tool_line(const AiChatLine &p_line) const;
	Label *_make_note(const String &p_text, const StringName &p_color) const;
	void _paint_notes();
	void _on_session_changed();
	void _update_dot();
	void _on_scroll_range_changed();
	void _on_scroll_value_changed(double p_value);
	void _on_input(const Ref<InputEvent> &p_event);
	void _send();
	void _new_chat();
	void _answer(bool p_allow);
	void _stop();
	void _toggle_settings(bool p_open);

	void _build_header(VBoxContainer *p_column);
	void _build_chat_page(VBoxContainer *p_column);
	void _build_confirm_row();
	void _build_settings_page(VBoxContainer *p_column);
	void _add_key_row(const AiService &p_service);
	void _refresh_settings();
	void _on_service_selected(int p_index);
	void _save_model();
	void _save_key(const String &p_service);
	void _show_key(bool p_show, const String &p_service);
	void _clear_key(const String &p_service);
	void _set_settings_fault(Error p_error);

protected:
	void _notification(int p_what);

public:
	AiChatDock(AiCatalogue &p_catalogue, AiKeys &p_keys, AiChoice &p_choice, AiLinkPanel *p_link_panel);
};
