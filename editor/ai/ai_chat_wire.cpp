/**************************************************************************/
/*  ai_chat_wire.cpp                                                      */

#include "ai_chat_wire.h"

#include "core/io/json.h"
#include "editor/ai/ai_chat_settings.h"

namespace {

// A script or a long scene can run to several thousand tokens in one reply.
constexpr int MAX_TOKENS = 8192;
constexpr int SHOWN_ERROR = 240;
const char *CLAUDE_ENDPOINT = "https://api.anthropic.com/v1/messages";
const char *CLAUDE_VERSION = "2023-06-01";
const char *GEMINI_HOST = "https://generativelanguage.googleapis.com";
const char *OPENAI_ENDPOINT = "https://api.openai.com/v1/chat/completions";

// A parse that fails is a value here and never an engine error, because a service may answer a fault in HTML.
Variant _parse(const String &in_body) {
	Ref<JSON> json;
	json.instantiate();
	return json->parse(in_body) == OK ? json->get_data() : Variant();
}

Dictionary _as_dictionary(const Variant &in_value) {
	return in_value.get_type() == Variant::DICTIONARY ? Dictionary(in_value) : Dictionary();
}

Array _as_array(const Variant &in_value) {
	return in_value.get_type() == Variant::ARRAY ? Array(in_value) : Array();
}

String _as_text(const Variant &in_value) {
	return in_value.get_type() == Variant::STRING ? String(in_value) : String();
}

Vector<String> _json_headers(const String &in_key_header) {
	Vector<String> headers;
	headers.push_back("Content-Type: application/json");
	headers.push_back(in_key_header);
	return headers;
}

Dictionary _object(const String &in_key, const Variant &in_value) {
	Dictionary object;
	object[in_key] = in_value;
	return object;
}

Dictionary _text_block(const String &in_text) {
	Dictionary block;
	block["type"] = "text";
	block["text"] = in_text;
	return block;
}

// The words a service puts at error.message. The key is taken out in case the words quote it.
String _get_detail(const AiChatAsk &in_ask, const String &in_body) {
	String text = _as_text(_as_dictionary(_as_dictionary(_parse(in_body)).get("error", Variant())).get("message", Variant()));
	if (!in_ask.key.is_empty()) {
		text = text.replace(in_ask.key, "(key)");
	}
	return text.length() > SHOWN_ERROR ? text.left(SHOWN_ERROR) + "..." : text;
}

// The words for a request that did not come back with an answer, or an empty string for one that did.
String _get_failure(const AiService &in_service, const AiChatAsk &in_ask, const AiHttpReply &in_reply) {
	if (in_reply.outcome == AiHttpReply::UNREACHABLE) {
		return vformat("Could not reach %s. Check the connection.", in_service.name);
	}
	if (in_reply.outcome == AiHttpReply::TIMED_OUT) {
		return vformat("%s took too long to answer. Try again.", in_service.name);
	}
	const int status = in_reply.status;
	if (status >= 200 && status < 300) {
		return String();
	}
	// A service may quote part of the key it refused, so its own words are left out.
	if (status == 401 || status == 403) {
		return vformat("%s refused the key. Check it in the chat settings.", in_service.name);
	}
	if (status == 429) {
		return vformat("%s is limiting this key. %s", in_service.name, _get_detail(in_ask, in_reply.body)).strip_edges();
	}
	if (status >= 500) {
		return vformat("%s had a problem (%d). Try again in a moment.", in_service.name, status);
	}
	return vformat("%s refused the request (%d). %s", in_service.name, status, _get_detail(in_ask, in_reply.body)).strip_edges();
}

Array _declare(const Array &in_tools, const String &in_schema_key) {
	Array declared;
	for (const Variant &entry : in_tools) {
		const Dictionary tool = entry;
		Dictionary wire;
		wire["name"] = tool["name"];
		wire["description"] = tool["description"];
		wire[in_schema_key] = tool["schema"];
		declared.push_back(wire);
	}
	return declared;
}

// Claude's own blocks when there are some. A turn built in code has only its text and calls.
Array _claude_blocks(const AiChatTurn &in_turn) {
	if (in_turn.echo.get_type() == Variant::ARRAY) {
		return in_turn.echo;
	}
	Array blocks;
	if (!in_turn.text.is_empty()) {
		blocks.push_back(_text_block(in_turn.text));
	}
	for (const AiChatCall &call : in_turn.calls) {
		Dictionary block;
		block["type"] = "tool_use";
		block["id"] = call.id;
		block["name"] = call.name;
		block["input"] = call.args;
		blocks.push_back(block);
	}
	return blocks;
}

Array _claude_results(const Vector<AiChatAnswer> &in_answers) {
	Array blocks;
	for (const AiChatAnswer &answer : in_answers) {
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

Dictionary _claude_message(const AiChatMessage &in_message) {
	Dictionary wire;
	wire["role"] = in_message.role == AiChatMessage::MODEL ? "assistant" : "user";
	switch (in_message.role) {
		case AiChatMessage::PERSON:
			wire["content"] = in_message.text;
			break;
		case AiChatMessage::MODEL:
			wire["content"] = _claude_blocks(in_message.turn);
			break;
		case AiChatMessage::TOOLS:
			wire["content"] = _claude_results(in_message.answers);
			break;
	}
	return wire;
}

AiHttpRequest _build_claude(const AiChatAsk &in_ask, const Vector<AiChatMessage> &in_messages, const Array &in_tools) {
	Array messages;
	for (const AiChatMessage &message : in_messages) {
		messages.push_back(_claude_message(message));
	}
	Dictionary body;
	body["model"] = in_ask.model;
	body["max_tokens"] = MAX_TOKENS;
	body["system"] = AiChatWire::get_system_prompt();
	body["tools"] = _declare(in_tools, "input_schema");
	body["messages"] = messages;
	AiHttpRequest request;
	request.url = CLAUDE_ENDPOINT;
	request.headers = _json_headers("x-api-key: " + in_ask.key);
	request.headers.push_back(String("anthropic-version: ") + CLAUDE_VERSION);
	request.body = JSON::stringify(body);
	return request;
}

void _read_claude(const Dictionary &in_reply, AiChatReply &out_out) {
	const Array blocks = _as_array(in_reply.get("content", Variant()));
	for (const Variant &entry : blocks) {
		const Dictionary block = _as_dictionary(entry);
		const String type = _as_text(block.get("type", Variant()));
		if (type == "text") {
			out_out.turn.text += _as_text(block.get("text", Variant()));
		} else if (type == "tool_use") {
			out_out.turn.calls.push_back({ _as_text(block.get("id", Variant())), _as_text(block.get("name", Variant())), _as_dictionary(block.get("input", Variant())) });
		}
	}
	// A reply cut off at the limit can end inside a call, and that call would run with half its arguments.
	if (_as_text(in_reply.get("stop_reason", Variant())) == "max_tokens" && !out_out.turn.calls.is_empty()) {
		out_out.fault = "The reply was cut off before it finished. Ask for a smaller change.";
	}
	out_out.turn.echo = blocks;
}

Dictionary _gemini_content(const String &in_role, const Array &in_parts) {
	Dictionary content;
	content["role"] = in_role;
	content["parts"] = in_parts;
	return content;
}

// The service's own parts when there are some. A turn built in code has only its text and calls.
Array _gemini_parts(const AiChatTurn &in_turn) {
	if (in_turn.echo.get_type() == Variant::ARRAY) {
		return in_turn.echo;
	}
	Array parts;
	if (!in_turn.text.is_empty()) {
		parts.push_back(_object("text", in_turn.text));
	}
	for (const AiChatCall &call : in_turn.calls) {
		Dictionary function_call;
		function_call["name"] = call.name;
		function_call["args"] = call.args;
		parts.push_back(_object("functionCall", function_call));
	}
	return parts;
}

// An answer is matched to its call by name and by order, because a call has no id.
Array _gemini_answers(const Vector<AiChatAnswer> &in_answers) {
	Array parts;
	for (const AiChatAnswer &answer : in_answers) {
		Dictionary response;
		response["name"] = answer.name;
		response["response"] = _object(answer.is_error ? "error" : "result", answer.text);
		parts.push_back(_object("functionResponse", response));
	}
	// A response holds text only, so each picture follows as a part of its own.
	for (const AiChatAnswer &answer : in_answers) {
		if (!answer.image.is_empty()) {
			Dictionary data;
			data["mimeType"] = answer.image["mime_type"];
			data["data"] = answer.image["data"];
			parts.push_back(_object("inlineData", data));
		}
	}
	return parts;
}

Dictionary _gemini_message(const AiChatMessage &in_message) {
	switch (in_message.role) {
		case AiChatMessage::PERSON: {
			Array parts;
			parts.push_back(_object("text", in_message.text));
			return _gemini_content("user", parts);
		}
		case AiChatMessage::MODEL:
			return _gemini_content("model", _gemini_parts(in_message.turn));
		case AiChatMessage::TOOLS:
			break;
	}
	return _gemini_content("user", _gemini_answers(in_message.answers));
}

AiHttpRequest _build_gemini(const AiChatAsk &in_ask, const Vector<AiChatMessage> &in_messages, const Array &in_tools) {
	Array contents;
	for (const AiChatMessage &message : in_messages) {
		contents.push_back(_gemini_message(message));
	}
	Array system_parts;
	system_parts.push_back(_object("text", AiChatWire::get_system_prompt()));
	Dictionary declarations;
	declarations["functionDeclarations"] = _declare(in_tools, "parametersJsonSchema");
	Array tools;
	tools.push_back(declarations);
	Dictionary body;
	body["systemInstruction"] = _object("parts", system_parts);
	body["contents"] = contents;
	body["tools"] = tools;
	AiHttpRequest request;
	// The key is a header and never part of the address, so no log of an address can hold it.
	request.url = vformat("%s/v1beta/models/%s:generateContent", GEMINI_HOST, in_ask.model.uri_encode());
	request.headers = _json_headers("x-goog-api-key: " + in_ask.key);
	request.body = JSON::stringify(body);
	return request;
}

void _read_gemini(const Dictionary &in_reply, AiChatReply &out_out) {
	const Dictionary feedback = _as_dictionary(in_reply.get("promptFeedback", Variant()));
	if (feedback.has("blockReason")) {
		out_out.fault = vformat("Gemini refused the request (%s).", String(feedback["blockReason"]));
		return;
	}
	const Array candidates = _as_array(in_reply.get("candidates", Variant()));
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
			out_out.turn.calls.push_back({ vformat("call_%d", call_index++), _as_text(call.get("name", Variant())), _as_dictionary(call.get("args", Variant())) });
		}
		out_out.turn.text += _as_text(part.get("text", Variant()));
	}
	out_out.turn.echo = parts;
}

Dictionary _openai_assistant(const AiChatTurn &in_turn) {
	Dictionary wire;
	wire["role"] = "assistant";
	wire["content"] = in_turn.text.is_empty() ? Variant() : Variant(in_turn.text);
	if (in_turn.calls.is_empty()) {
		return wire;
	}
	Array calls;
	for (const AiChatCall &call : in_turn.calls) {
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

Dictionary _openai_message(const String &in_role, const String &in_text) {
	Dictionary wire;
	wire["role"] = in_role;
	wire["content"] = in_text;
	return wire;
}

// A tool message holds text only, so the pictures follow in one message of the person's, after every answer.
void _add_openai_pictures(const Vector<AiChatAnswer> &in_answers, Array &out_messages) {
	String names;
	Array pictures;
	for (const AiChatAnswer &answer : in_answers) {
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
	out_messages.push_back(wire);
}

void _add_openai_message(const AiChatMessage &in_message, Array &out_messages) {
	switch (in_message.role) {
		case AiChatMessage::PERSON:
			out_messages.push_back(_openai_message("user", in_message.text));
			break;
		case AiChatMessage::MODEL:
			out_messages.push_back(_openai_assistant(in_message.turn));
			break;
		case AiChatMessage::TOOLS:
			for (const AiChatAnswer &answer : in_message.answers) {
				Dictionary wire = _openai_message("tool", answer.text);
				wire["tool_call_id"] = answer.call_id;
				out_messages.push_back(wire);
			}
			_add_openai_pictures(in_message.answers, out_messages);
			break;
	}
}

Array _openai_declare(const Array &in_tools) {
	Array declared;
	for (const Variant &entry : _declare(in_tools, "parameters")) {
		Dictionary wire;
		wire["type"] = "function";
		wire["function"] = entry;
		declared.push_back(wire);
	}
	return declared;
}

AiHttpRequest _build_openai(const AiChatAsk &in_ask, const Vector<AiChatMessage> &in_messages, const Array &in_tools) {
	Array messages;
	messages.push_back(_openai_message("system", AiChatWire::get_system_prompt()));
	for (const AiChatMessage &message : in_messages) {
		_add_openai_message(message, messages);
	}
	Dictionary body;
	body["model"] = in_ask.model;
	body["messages"] = messages;
	body["tools"] = _openai_declare(in_tools);
	AiHttpRequest request;
	request.url = OPENAI_ENDPOINT;
	request.headers = _json_headers("Authorization: Bearer " + in_ask.key);
	request.body = JSON::stringify(body);
	return request;
}

void _read_openai(const Dictionary &in_reply, AiChatReply &out_out) {
	const Array choices = _as_array(in_reply.get("choices", Variant()));
	if (choices.is_empty()) {
		out_out.fault = "OpenAI sent no answer.";
		return;
	}
	const Dictionary message = _as_dictionary(_as_dictionary(choices[0]).get("message", Variant()));
	out_out.turn.text = _as_text(message.get("content", Variant()));
	for (const Variant &entry : _as_array(message.get("tool_calls", Variant()))) {
		const Dictionary call = _as_dictionary(entry);
		const Dictionary function = _as_dictionary(call.get("function", Variant()));
		// The arguments arrive as text. A reply cut short is not JSON, and the tool then reports what is missing.
		out_out.turn.calls.push_back({ _as_text(call.get("id", Variant())), _as_text(function.get("name", Variant())), _as_dictionary(_parse(_as_text(function.get("arguments", Variant())))) });
	}
}

} // namespace

AiChatMessage AiChatMessage::from_person(const String &in_text) {
	AiChatMessage message;
	message.role = PERSON;
	message.text = in_text;
	return message;
}

AiChatMessage AiChatMessage::from_model(const AiChatTurn &in_turn) {
	AiChatMessage message;
	message.role = MODEL;
	message.text = in_turn.text;
	message.turn = in_turn;
	return message;
}

AiChatMessage AiChatMessage::from_tools(const Vector<AiChatAnswer> &in_answers) {
	AiChatMessage message;
	message.role = TOOLS;
	message.answers = in_answers;
	return message;
}

String AiChatWire::get_system_prompt() {
	return "You work inside the Orblit editor, for the person who has it open. You build 2D and 3D scenes and graph scripts by calling the editor's tools. "
		   "Call the guide tool first. It says what to read before you build. "
		   "Keep each answer short and say what you changed. "
		   "Save with scene_save only when the person asks. "
		   "Answer in words when no tool is needed.";
}

AiHttpRequest AiChatWire::build_request(const AiChatAsk &in_ask, const Vector<AiChatMessage> &in_messages, const Array &in_tools) {
	const String id = AiServices::find(in_ask.service).id;
	if (id == "gemini") {
		return _build_gemini(in_ask, in_messages, in_tools);
	}
	if (id == "openai") {
		return _build_openai(in_ask, in_messages, in_tools);
	}
	return _build_claude(in_ask, in_messages, in_tools);
}

AiChatReply AiChatWire::read_reply(const AiChatAsk &in_ask, const AiHttpReply &in_reply) {
	AiChatReply out;
	const AiService service = AiServices::find(in_ask.service);
	out.fault = _get_failure(service, in_ask, in_reply);
	if (!out.fault.is_empty()) {
		return out;
	}
	const Variant parsed = _parse(in_reply.body);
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
