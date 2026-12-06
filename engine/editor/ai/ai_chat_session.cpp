/**************************************************************************/
/*  ai_chat_session.cpp                                                   */

#include "ai_chat_session.h"

#include "engine/editor/ai/ai_chat_settings.h"

namespace {

// The arguments that say what a call touches, in the order the question names them.
const char *QUESTION_KEYS[] = { "action", "path", "scene", "name" };

// The calls that make a file or change a setting. A scene edit has undo and a read changes nothing, so neither asks.
bool _needs_answer(const AiChatCall &p_call) {
	if (p_call.name == "graph_create" || p_call.name == "scene_create") {
		return true;
	}
	if (p_call.name != "project_settings") {
		return false;
	}
	const String action = String(p_call.args.get("action", String()));
	return action == "set" || action == "reset";
}

String _get_question(const AiChatCall &p_call) {
	String text = p_call.name;
	for (const char *key : QUESTION_KEYS) {
		const String value = String(p_call.args.get(key, String()));
		if (!value.is_empty()) {
			text += " " + value;
		}
	}
	return text;
}

} // namespace

void AiChatSession::_add_line(AiChatLine::Kind p_kind, const String &p_text, bool p_ok) {
	AiChatLine line;
	line.kind = p_kind;
	line.text = p_text;
	line.ok = p_ok;
	lines.push_back(line);
}

void AiChatSession::_changed() const {
	if (ports.on_changed) {
		ports.on_changed();
	}
}

Array AiChatSession::_get_tool_declarations() const {
	Array declared;
	for (const String &name : catalog.get_tool_names()) {
		const AiTool *tool = catalog.get_tool(name);
		Dictionary entry;
		entry["name"] = tool->name;
		entry["description"] = tool->description;
		entry["schema"] = tool->get_schema();
		declared.push_back(entry);
	}
	return declared;
}

bool AiChatSession::send(const String &p_text) {
	const String text = p_text.strip_edges();
	if (state != IDLE || text.is_empty()) {
		return false;
	}
	String fault;
	const AiChatAsk ask = ports.get_ask(fault);
	if (!fault.is_empty()) {
		_add_line(AiChatLine::FAULT, fault);
		_changed();
		return false;
	}
	// A service has not seen what another said, and its tool calls would not match, so the history starts again.
	if (!last_service.is_empty() && last_service != ask.service) {
		messages.clear();
		_add_line(AiChatLine::NOTICE, vformat("New conversation with %s. It has not seen the messages above.", AiServices::find(ask.service).name));
	}
	last_service = ask.service;
	steps = 0;
	messages.push_back(AiChatMessage::from_person(text));
	_add_line(AiChatLine::PERSON, text);
	_request();
	return true;
}

void AiChatSession::_request() {
	String fault;
	asked = ports.get_ask(fault);
	if (!fault.is_empty()) {
		_add_line(AiChatLine::FAULT, fault);
		state = IDLE;
		_changed();
		return;
	}
	state = WAITING_REPLY;
	const int mine = ++serial;
	_changed();
	const AiHttpRequest request = AiChatWire::build_request(asked, messages, _get_tool_declarations());
	ports.send(request, [this, mine](const AiHttpReply &p_reply) {
		if (mine == serial) {
			_on_reply(p_reply);
		}
	});
}

void AiChatSession::_on_reply(const AiHttpReply &p_reply) {
	const AiChatReply reply = AiChatWire::read_reply(asked, p_reply);
	if (!reply.fault.is_empty()) {
		_add_line(AiChatLine::FAULT, reply.fault);
		state = IDLE;
		_changed();
		return;
	}
	_take_turn(reply.turn);
}

void AiChatSession::_take_turn(const AiChatTurn &p_turn) {
	if (p_turn.text.is_empty() && p_turn.calls.is_empty()) {
		// An empty message is refused by a service, so it stays out of the history.
		_add_line(AiChatLine::NOTICE, vformat("%s sent no words.", AiServices::find(asked.service).name));
		state = IDLE;
		_changed();
		return;
	}
	messages.push_back(AiChatMessage::from_model(p_turn));
	if (!p_turn.text.is_empty()) {
		_add_line(AiChatLine::ASSISTANT, p_turn.text);
	}
	if (p_turn.calls.is_empty()) {
		state = IDLE;
		_changed();
		return;
	}
	pending = p_turn.calls;
	next_call = 0;
	answers.clear();
	_run_calls();
}

void AiChatSession::_run_calls() {
	while (next_call < pending.size()) {
		const AiChatCall call = pending[next_call];
		if (_needs_answer(call)) {
			question = _get_question(call);
			state = ASKING;
			_changed();
			return;
		}
		_answer_call(call, catalog.call(call.name, call.args));
	}
	_finish_calls();
}

void AiChatSession::_answer_call(const AiChatCall &p_call, const AiResult &p_result) {
	AiChatAnswer answer;
	answer.call_id = p_call.id;
	answer.name = p_call.name;
	answer.text = p_result.get_text();
	answer.is_error = p_result.is_error();
	answer.image = p_result.get_picture();
	answers.push_back(answer);
	_add_line(AiChatLine::TOOL, p_result.is_error() ? p_call.name + ": " + p_result.get_message() : p_call.name, !p_result.is_error());
	next_call++;
}

void AiChatSession::_finish_calls() {
	messages.push_back(AiChatMessage::from_tools(answers));
	pending.clear();
	answers.clear();
	if (++steps >= STEP_LIMIT) {
		_add_line(AiChatLine::NOTICE, vformat("Stopped after %d steps. Say continue to go on.", STEP_LIMIT));
		state = IDLE;
		_changed();
		return;
	}
	_request();
}

void AiChatSession::answer(bool p_allow) {
	if (state != ASKING) {
		return;
	}
	const AiChatCall call = pending[next_call];
	state = WAITING_REPLY;
	if (p_allow) {
		_answer_call(call, catalog.call(call.name, call.args));
	} else {
		_answer_call(call, AiResult::fail("refused", "The person declined this change."));
	}
	_run_calls();
}

void AiChatSession::stop() {
	if (state == IDLE) {
		return;
	}
	serial++;
	if (ports.cancel) {
		ports.cancel();
	}
	if (state == ASKING) {
		while (next_call < pending.size()) {
			_answer_call(pending[next_call], AiResult::fail("stopped", "The person stopped the chat before this ran."));
		}
		messages.push_back(AiChatMessage::from_tools(answers));
		pending.clear();
		answers.clear();
	}
	state = IDLE;
	_add_line(AiChatLine::NOTICE, "Stopped.");
	_changed();
}

void AiChatSession::clear() {
	if (state != IDLE) {
		return;
	}
	messages.clear();
	lines.clear();
	last_service = String();
	_changed();
}
