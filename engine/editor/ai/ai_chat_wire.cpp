/**************************************************************************/
/*  ai_chat_wire.cpp                                                      */

#include "ai_chat_wire.h"

#include "engine/editor/ai/ai_chat_settings.h"

#include "core/io/json.h"

namespace {

// A script or a long scene can run to several thousand tokens in one reply.
constexpr int MAX_TOKENS = 8192;
constexpr int SHOWN_ERROR = 240;
const char *CLAUDE_ENDPOINT = "https://api.anthropic.com/v1/messages";
const char *CLAUDE_VERSION = "2023-06-01";
const char *GEMINI_HOST = "https://generativelanguage.googleapis.com";
const char *OPENAI_ENDPOINT = "https://api.openai.com/v1/chat/completions";

// A parse that fails is a value here and never an engine error, because a service may answer a fault in HTML.
Variant _parse(const String &p_body) {
	Ref<JSON> json;
	json.instantiate();
	return json->parse(p_body) == OK ? json->get_data() : Variant();
}

Dictionary _as_dictionary(const Variant &p_value) {
	return p_value.get_type() == Variant::DICTIONARY ? Dictionary(p_value) : Dictionary();
}

Array _as_array(const Variant &p_value) {
	return p_value.get_type() == Variant::ARRAY ? Array(p_value) : Array();
}

String _as_text(const Variant &p_value) {
	return p_value.get_type() == Variant::STRING ? String(p_value) : String();
}

Vector<String> _json_headers(const String &p_key_header) {
	Vector<String> headers;
	headers.push_back("Content-Type: application/json");
	headers.push_back(p_key_header);
	return headers;
}

Dictionary _object(const String &p_key, const Variant &p_value) {
	Dictionary object;
	object[p_key] = p_value;
	return object;
}

Dictionary _text_block(const String &p_text) {
	Dictionary block;
	block["type"] = "text";
	block["text"] = p_text;
	return block;
}

// The words a service puts at error.message. The key is taken out in case the words quote it.
String _get_detail(const AiChatAsk &p_ask, const String &p_body) {
	String text = _as_text(_as_dictionary(_as_dictionary(_parse(p_body)).get("error", Variant())).get("message", Variant()));
	if (!p_ask.key.is_empty()) {
		text = text.replace(p_ask.key, "(key)");
	}
	return text.length() > SHOWN_ERROR ? text.left(SHOWN_ERROR) + "..." : text;
}

// The words for a request that did not come back with an answer, or an empty string for one that did.
String _get_failure(const AiService &p_service, const AiChatAsk &p_ask, const AiHttpReply &p_reply) {
	if (p_reply.outcome == AiHttpReply::UNREACHABLE) {
		return vformat("Could not reach %s. Check the connection.", p_service.name);
	}
	if (p_reply.outcome == AiHttpReply::TIMED_OUT) {
		return vformat("%s took too long to answer. Try again.", p_service.name);
	}
	const int status = p_reply.status;
	if (status >= 200 && status < 300) {
		return String();
	}
	// A service may quote part of the key it refused, so its own words are left out.
	if (status == 401 || status == 403) {
		return vformat("%s refused the key. Check it in the chat settings.", p_service.name);
	}
	if (status == 429) {
		return vformat("%s is limiting this key. %s", p_service.name, _get_detail(p_ask, p_reply.body)).strip_edges();
	}
	if (status >= 500) {
		return vformat("%s had a problem (%d). Try again in a moment.", p_service.name, status);
	}
	return vformat("%s refused the request (%d). %s", p_service.name, status, _get_detail(p_ask, p_reply.body)).strip_edges();
}

Array _declare(const Array &p_tools, const String &p_schema_key) {
	Array declared;
	for (const Variant &entry : p_tools) {
		const Dictionary tool = entry;
		Dictionary wire;
		wire["name"] = tool["name"];
		wire["description"] = tool["description"];
		wire[p_schema_key] = tool["schema"];
		declared.push_back(wire);
	}
	return declared;
}

// Claude's own blocks when there are some. A turn built in code has only its text and calls.
Array _claude_blocks(const AiChatTurn &p_turn) {
	if (p_turn.echo.get_type() == Variant::ARRAY) {
		return p_turn.echo;
	}
	Array blocks;
	if (!p_turn.text.is_empty()) {
		blocks.push_back(_text_block(p_turn.text));
	}
	for (const AiChatCall &call : p_turn.calls) {
		Dictionary block;
		block["type"] = "tool_use";
		block["id"] = call.id;
		block["name"] = call.name;
		block["input"] = call.args;
		blocks.push_back(block);
	}
	return blocks;
}

Array _claude_results(const Vector<AiChatAnswer> &p_answers) {
	Array blocks;
	for (const AiChatAnswer &answer : p_answers) {
		Array content;
		content.push_back(_text_block(answer.text));
		if (!answer.image.is_empty()) {
			Dictionary source;
			source["type"] = "base64";
			source["media_type"] = answer.image["mime_type"];
			source["data"] = answer.image["data"];
			Dictionary image;
			image["type"] = "image";
			image["source"] = source;
			content.push_back(image);
		}
		Dictionary block;
		block["type"] = "tool_result";
		block["tool_use_id"] = answer.call_id;
		block["content"] = content;
		block["is_error"] = answer.is_error;
		blocks.push_back(block);
	}
	return blocks;
}

Dictionary _claude_message(const AiChatMessage &p_message) {
	Dictionary wire;
	wire["role"] = p_message.role == AiChatMessage::MODEL ? "assistant" : "user";
	switch (p_message.role) {
		case AiChatMessage::PERSON:
			wire["content"] = p_message.text;
			break;
		case AiChatMessage::MODEL:
			wire["content"] = _claude_blocks(p_message.turn);
			break;
		case AiChatMessage::TOOLS:
			wire["content"] = _claude_results(p_message.answers);
			break;
	}
	return wire;
}

AiHttpRequest _build_claude(const AiChatAsk &p_ask, const Vector<AiChatMessage> &p_messages, const Array &p_tools) {
	Array messages;
	for (const AiChatMessage &message : p_messages) {
		messages.push_back(_claude_message(message));
	}
	Dictionary body;
	body["model"] = p_ask.model;
	body["max_tokens"] = MAX_TOKENS;
	body["system"] = AiChatWire::get_system_prompt();
	body["tools"] = _declare(p_tools, "input_schema");
	body["messages"] = messages;
	AiHttpRequest request;
	request.url = CLAUDE_ENDPOINT;
	request.headers = _json_headers("x-api-key: " + p_ask.key);
	request.headers.push_back(String("anthropic-version: ") + CLAUDE_VERSION);
	request.body = JSON::stringify(body);
	return request;
}

void _read_claude(const Dictionary &p_reply, AiChatReply &r_out) {
	const Array blocks = _as_array(p_reply.get("content", Variant()));
	for (const Variant &entry : blocks) {
		const Dictionary block = _as_dictionary(entry);
		const String type = _as_text(block.get("type", Variant()));
		if (type == "text") {
			r_out.turn.text += _as_text(block.get("text", Variant()));
		} else if (type == "tool_use") {
			r_out.turn.calls.push_back({ _as_text(block.get("id", Variant())), _as_text(block.get("name", Variant())), _as_dictionary(block.get("input", Variant())) });
		}
	}
	// A reply cut off at the limit can end inside a call, and that call would run with half its arguments.
	if (_as_text(p_reply.get("stop_reason", Variant())) == "max_tokens" && !r_out.turn.calls.is_empty()) {
		r_out.fault = "The reply was cut off before it finished. Ask for a smaller change.";
	}
	r_out.turn.echo = blocks;
}

Dictionary _gemini_content(const String &p_role, const Array &p_parts) {
	Dictionary content;
	content["role"] = p_role;
	content["parts"] = p_parts;
	return content;
}

// The service's own parts when there are some. A turn built in code has only its text and calls.
Array _gemini_parts(const AiChatTurn &p_turn) {
	if (p_turn.echo.get_type() == Variant::ARRAY) {
		return p_turn.echo;
	}
	Array parts;
	if (!p_turn.text.is_empty()) {
		parts.push_back(_object("text", p_turn.text));
	}
	for (const AiChatCall &call : p_turn.calls) {
		Dictionary function_call;
		function_call["name"] = call.name;
		function_call["args"] = call.args;
		parts.push_back(_object("functionCall", function_call));
	}
	return parts;
}

// An answer is matched to its call by name and by order, because a call has no id.
Array _gemini_answers(const Vector<AiChatAnswer> &p_answers) {
	Array parts;
	for (const AiChatAnswer &answer : p_answers) {
		Dictionary response;
		response["name"] = answer.name;
		response["response"] = _object(answer.is_error ? "error" : "result", answer.text);
		parts.push_back(_object("functionResponse", response));
	}
	// A response holds text only, so each picture follows as a part of its own.
	for (const AiChatAnswer &answer : p_answers) {
		if (!answer.image.is_empty()) {
			Dictionary data;
			data["mimeType"] = answer.image["mime_type"];
			data["data"] = answer.image["data"];
			parts.push_back(_object("inlineData", data));
		}
	}
	return parts;
}

Dictionary _gemini_message(const AiChatMessage &p_message) {
	switch (p_message.role) {
		case AiChatMessage::PERSON: {
			Array parts;
			parts.push_back(_object("text", p_message.text));
			return _gemini_content("user", parts);
		}
		case AiChatMessage::MODEL:
			return _gemini_content("model", _gemini_parts(p_message.turn));
		case AiChatMessage::TOOLS:
			break;
	}
	return _gemini_content("user", _gemini_answers(p_message.answers));
}

AiHttpRequest _build_gemini(const AiChatAsk &p_ask, const Vector<AiChatMessage> &p_messages, const Array &p_tools) {
	Array contents;
	for (const AiChatMessage &message : p_messages) {
		contents.push_back(_gemini_message(message));
	}
	Array system_parts;
	system_parts.push_back(_object("text", AiChatWire::get_system_prompt()));
	Dictionary declarations;
	declarations["functionDeclarations"] = _declare(p_tools, "parametersJsonSchema");
	Array tools;
	tools.push_back(declarations);
	Dictionary body;
	body["systemInstruction"] = _object("parts", system_parts);
	body["contents"] = contents;
	body["tools"] = tools;
	AiHttpRequest request;
	// The key is a header and never part of the address, so no log of an address can hold it.
	request.url = vformat("%s/v1beta/models/%s:generateContent", GEMINI_HOST, p_ask.model.uri_encode());
	request.headers = _json_headers("x-goog-api-key: " + p_ask.key);
	request.body = JSON::stringify(body);
	return request;
}

void _read_gemini(const Dictionary &p_reply, AiChatReply &r_out) {
	const Dictionary feedback = _as_dictionary(p_reply.get("promptFeedback", Variant()));
	if (feedback.has("blockReason")) {
		r_out.fault = vformat("Gemini refused the request (%s).", String(feedback["blockReason"]));
		return;
	}
	const Array candidates = _as_array(p_reply.get("candidates", Variant()));
	const Dictionary content = candidates.is_empty() ? Dictionary() : _as_dictionary(_as_dictionary(candidates[0]).get("content", Variant()));
	const Array parts = _as_array(content.get("parts", Variant()));
	int call_index = 0;
	for (const Variant &entry : parts) {
		const Dictionary part = _as_dictionary(entry);
		// A thought is the model's own working and is not shown or run.
		if (bool(part.get("thought", false))) {
			continue;
		}
		const Dictionary call = _as_dictionary(part.get("functionCall", Variant()));
		if (part.has("functionCall")) {
			r_out.turn.calls.push_back({ vformat("call_%d", call_index++), _as_text(call.get("name", Variant())), _as_dictionary(call.get("args", Variant())) });
		}
		r_out.turn.text += _as_text(part.get("text", Variant()));
	}
	r_out.turn.echo = parts;
}

Dictionary _openai_assistant(const AiChatTurn &p_turn) {
	Dictionary wire;
	wire["role"] = "assistant";
	wire["content"] = p_turn.text.is_empty() ? Variant() : Variant(p_turn.text);
	if (p_turn.calls.is_empty()) {
		return wire;
	}
	Array calls;
	for (const AiChatCall &call : p_turn.calls) {
		Dictionary function;
		function["name"] = call.name;
		function["arguments"] = JSON::stringify(call.args);
		Dictionary wire_call;
		wire_call["id"] = call.id;
		wire_call["type"] = "function";
		wire_call["function"] = function;
		calls.push_back(wire_call);
	}
	wire["tool_calls"] = calls;
	return wire;
}

Dictionary _openai_message(const String &p_role, const String &p_text) {
	Dictionary wire;
	wire["role"] = p_role;
	wire["content"] = p_text;
	return wire;
}

// A tool message holds text only, so the pictures follow in one message of the person's, after every answer.
void _add_openai_pictures(const Vector<AiChatAnswer> &p_answers, Array &r_messages) {
	String names;
	Array pictures;
	for (const AiChatAnswer &answer : p_answers) {
		if (answer.image.is_empty()) {
			continue;
		}
		names += (names.is_empty() ? "" : ", ") + answer.name;
		Dictionary address;
		address["url"] = vformat("data:%s;base64,%s", String(answer.image["mime_type"]), String(answer.image["data"]));
		Dictionary part = _object("type", "image_url");
		part["image_url"] = address;
		pictures.push_back(part);
	}
	if (pictures.is_empty()) {
		return;
	}
	Array parts;
	parts.push_back(_text_block("The picture from " + names + "."));
	parts.append_array(pictures);
	Dictionary wire;
	wire["role"] = "user";
	wire["content"] = parts;
	r_messages.push_back(wire);
}

void _add_openai_message(const AiChatMessage &p_message, Array &r_messages) {
	switch (p_message.role) {
		case AiChatMessage::PERSON:
			r_messages.push_back(_openai_message("user", p_message.text));
			break;
		case AiChatMessage::MODEL:
			r_messages.push_back(_openai_assistant(p_message.turn));
			break;
		case AiChatMessage::TOOLS:
			for (const AiChatAnswer &answer : p_message.answers) {
				Dictionary wire = _openai_message("tool", answer.text);
				wire["tool_call_id"] = answer.call_id;
				r_messages.push_back(wire);
			}
			_add_openai_pictures(p_message.answers, r_messages);
			break;
	}
}

Array _openai_declare(const Array &p_tools) {
	Array declared;
	for (const Variant &entry : _declare(p_tools, "parameters")) {
		Dictionary wire;
		wire["type"] = "function";
		wire["function"] = entry;
		declared.push_back(wire);
	}
	return declared;
}

AiHttpRequest _build_openai(const AiChatAsk &p_ask, const Vector<AiChatMessage> &p_messages, const Array &p_tools) {
	Array messages;
	messages.push_back(_openai_message("system", AiChatWire::get_system_prompt()));
	for (const AiChatMessage &message : p_messages) {
		_add_openai_message(message, messages);
	}
	Dictionary body;
	body["model"] = p_ask.model;
	body["messages"] = messages;
	body["tools"] = _openai_declare(p_tools);
	AiHttpRequest request;
	request.url = OPENAI_ENDPOINT;
	request.headers = _json_headers("Authorization: Bearer " + p_ask.key);
	request.body = JSON::stringify(body);
	return request;
}

void _read_openai(const Dictionary &p_reply, AiChatReply &r_out) {
	const Array choices = _as_array(p_reply.get("choices", Variant()));
	if (choices.is_empty()) {
		r_out.fault = "OpenAI sent no answer.";
		return;
	}
	const Dictionary message = _as_dictionary(_as_dictionary(choices[0]).get("message", Variant()));
	r_out.turn.text = _as_text(message.get("content", Variant()));
	for (const Variant &entry : _as_array(message.get("tool_calls", Variant()))) {
		const Dictionary call = _as_dictionary(entry);
		const Dictionary function = _as_dictionary(call.get("function", Variant()));
		// The arguments arrive as text. A reply cut short is not JSON, and the tool then reports what is missing.
		r_out.turn.calls.push_back({ _as_text(call.get("id", Variant())), _as_text(function.get("name", Variant())), _as_dictionary(_parse(_as_text(function.get("arguments", Variant())))) });
	}
}

} // namespace

AiChatMessage AiChatMessage::from_person(const String &p_text) {
	AiChatMessage message;
	message.role = PERSON;
	message.text = p_text;
	return message;
}

AiChatMessage AiChatMessage::from_model(const AiChatTurn &p_turn) {
	AiChatMessage message;
	message.role = MODEL;
	message.text = p_turn.text;
	message.turn = p_turn;
	return message;
}

AiChatMessage AiChatMessage::from_tools(const Vector<AiChatAnswer> &p_answers) {
	AiChatMessage message;
	message.role = TOOLS;
	message.answers = p_answers;
	return message;
}

String AiChatWire::get_system_prompt() {
	return "You work inside the Orblit editor, for the person who has it open. You build 2D and 3D scenes and graph scripts by calling the editor's tools. "
		   "Call the guide tool first. It says what to read before you build. "
		   "Keep each answer short and say what you changed. "
		   "Save with scene_save only when the person asks. "
		   "Answer in words when no tool is needed.";
}

AiHttpRequest AiChatWire::build_request(const AiChatAsk &p_ask, const Vector<AiChatMessage> &p_messages, const Array &p_tools) {
	const String id = AiServices::find(p_ask.service).id;
	if (id == "gemini") {
		return _build_gemini(p_ask, p_messages, p_tools);
	}
	if (id == "openai") {
		return _build_openai(p_ask, p_messages, p_tools);
	}
	return _build_claude(p_ask, p_messages, p_tools);
}

AiChatReply AiChatWire::read_reply(const AiChatAsk &p_ask, const AiHttpReply &p_reply) {
	AiChatReply out;
	const AiService service = AiServices::find(p_ask.service);
	out.fault = _get_failure(service, p_ask, p_reply);
	if (!out.fault.is_empty()) {
		return out;
	}
	const Variant parsed = _parse(p_reply.body);
	if (parsed.get_type() != Variant::DICTIONARY) {
		out.fault = vformat("%s sent an answer that is not JSON.", service.name);
		return out;
	}
	const Dictionary reply = parsed;
	if (service.id == "gemini") {
		_read_gemini(reply, out);
	} else if (service.id == "openai") {
		_read_openai(reply, out);
	} else {
		_read_claude(reply, out);
	}
	return out;
}
