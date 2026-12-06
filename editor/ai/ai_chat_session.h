/**************************************************************************/
/*  ai_chat_session.h                                                     */

#pragma once

#include "editor/ai/ai_catalogue.h"
#include "editor/ai/ai_chat_wire.h"

// One line of the conversation as the person sees it.
struct AiChatLine {
	enum Kind {
		PERSON,
		ASSISTANT,
		TOOL,
		NOTICE,
		FAULT,
	};

	Kind kind = NOTICE;
	String text;
	// A tool line only: whether the tool worked.
	bool ok = true;
};

// What the session needs from outside. The editor wires the network and the settings, and a test wires fakes.
struct AiChatPorts {
	// The service, model and key for the next request. A fault says what is missing, and then the ask is not used.
	std::function<AiChatAsk(String &out_fault)> get_ask;
	// Sends a request and calls back once with the reply. The call must not come after the session is gone.
	std::function<void(const AiHttpRequest &in_request, const std::function<void(const AiHttpReply &)> &in_done)> send;
	std::function<void()> cancel;
	// Called after the lines or the question change.
	std::function<void()> on_changed;
};

// The conversation with one service: the person speaks, the model answers or calls tools, and the tool answers go
// back until the model has only words left. The three kinds of change that cannot be taken back at once ask the
// person first.
class AiChatSession {
public:
	static constexpr int STEP_LIMIT = 25;

private:
	enum State {
		IDLE,
		WAITING_REPLY,
		ASKING,
	};

	AiCatalogue &catalog;
	AiChatPorts ports;
	State state = IDLE;
	// Bumped by each request and by a stop, so a reply that comes late is dropped.
	int serial = 0;
	int steps = 0;
	// The ask of the request in flight. A reply is read with it, so the key is taken out of any fault.
	AiChatAsk asked;
	String last_service;

	Vector<AiChatMessage> messages;
	Vector<AiChatLine> lines;

	// The calls of the last reply, how many are answered and what they answered.
	Vector<AiChatCall> pending;
	int next_call = 0;
	Vector<AiChatAnswer> answers;
	String question;

	void _add_line(AiChatLine::Kind in_kind, const String &in_text, bool in_ok_arg = true);
	void _changed() const;
	Array _get_tool_declarations() const;
	void _request();
	void _on_reply(const AiHttpReply &in_reply);
	void _take_turn(const AiChatTurn &in_turn);
	void _run_calls();
	void _answer_call(const AiChatCall &in_call, const AiResult &in_result);
	void _finish_calls();

public:
	AiChatSession(AiCatalogue &in_catalogue, const AiChatPorts &in_ports) :
			catalog(in_catalogue), ports(in_ports) {}
	AiChatSession(const AiChatSession &) = delete;
	AiChatSession &operator=(const AiChatSession &) = delete;

	// Starts a turn. False when nothing was sent: the chat is busy, the text is empty or the service has no key.
	bool send(const String &in_text);
	// Ends the turn at once. Every call the model asked for still gets an answer, so the history stays valid.
	void stop();
	// Starts a new conversation. Ignored while a turn runs.
	void clear();
	// Answers the question the session is asking.
	void answer(bool in_allow);

	bool is_busy() const { return state != IDLE; }
	bool is_asking() const { return state == ASKING; }
	const String &get_question() const { return question; }
	const Vector<AiChatLine> &get_lines() const { return lines; }
};
