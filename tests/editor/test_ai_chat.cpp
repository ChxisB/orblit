/**************************************************************************/
/*  test_ai_chat.cpp                                                      */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_ai_chat)

#ifdef TOOLS_ENABLED

#include "core/io/json.h"
#include "editor/ai/ai_catalogue.h"
#include "editor/ai/ai_chat_session.h"
#include "editor/ai/ai_chat_settings.h"
#include "editor/ai/ai_chat_wire.h"
#include "tests/ai_memory_store.h"

namespace TestAiChat {

const char *KEY = "secret-key-123";

AiChatAsk _make_ask(const String &in_service) {
	AiChatAsk ask;
	ask.service = in_service;
	ask.model = AiServices::find(in_service).default_model;
	ask.key = KEY;
	return ask;
}

Array _make_tools() {
	Dictionary schema;
	schema["type"] = "object";
	Dictionary tool;
	tool["name"] = "echo";
	tool["description"] = "Says a word.";
	tool["schema"] = schema;
	Array tools;
	tools.push_back(tool);
	return tools;
}

Dictionary _parse(const String &in_json) {
	return JSON::parse_string(in_json);
}

AiHttpReply _make_reply(int in_status, const String &in_body) {
	AiHttpReply reply;
	reply.status = in_status;
	reply.body = in_body;
	return reply;
}

AiHttpReply _make_outcome(AiHttpReply::Outcome in_outcome) {
	AiHttpReply reply;
	reply.outcome = in_outcome;
	return reply;
}

String _claude_words(const String &in_text) {
	return String(R"json({"content":[{"type":"text","text":")json") + in_text + R"json("}],"stop_reason":"end_turn"})json";
}

String _claude_call(const String &in_tool, const String &in_input) {
	return String(R"json({"content":[{"type":"tool_use","id":"tu_1","name":")json") + in_tool + R"json(","input":)json" + in_input + R"json(}],"stop_reason":"tool_use"})json";
}

AiChatCall _make_call(const String &in_id_arg, const String &in_name_arg, const String &in_args) {
	AiChatCall call;
	call.id = in_id_arg;
	call.name = in_name_arg;
	call.args = _parse(in_args);
	return call;
}

AiChatMessage _make_model_message(const AiChatCall &in_call) {
	AiChatTurn turn;
	turn.text = "Adding.";
	turn.calls.push_back(in_call);
	return AiChatMessage::from_model(turn);
}

Vector<AiChatMessage> _make_conversation(bool in_error_arg) {
	AiChatAnswer answer;
	answer.call_id = "tu_1";
	answer.name = "echo";
	answer.text = "{\"word\":\"hi\"}";
	answer.is_error = in_error_arg;
	Vector<AiChatAnswer> answers;
	answers.push_back(answer);
	Vector<AiChatMessage> messages;
	messages.push_back(AiChatMessage::from_person("Make a lamp."));
	messages.push_back(_make_model_message(_make_call("tu_1", "echo", "{\"word\":\"hi\"}")));
	messages.push_back(AiChatMessage::from_tools(answers));
	return messages;
}

bool _has_header(const AiHttpRequest &in_request, const String &in_header) {
	return in_request.headers.has(in_header);
}

// What a tool answers when it drew something: a value of its own and the picture under image.
Dictionary _make_picture_value() {
	Dictionary image;
	image["mime_type"] = "image/png";
	image["data"] = "AAAA";
	Dictionary value;
	value["width"] = 16;
	value["image"] = image;
	return value;
}

Vector<AiChatMessage> _make_picture_conversation() {
	const AiResult drawn = AiResult::ok(_make_picture_value());
	AiChatAnswer answer;
	answer.call_id = "tu_1";
	answer.name = "render_scene";
	answer.text = drawn.get_text();
	answer.image = drawn.get_picture();
	Vector<AiChatAnswer> answers;
	answers.push_back(answer);
	Vector<AiChatMessage> messages;
	messages.push_back(AiChatMessage::from_person("Show me."));
	messages.push_back(_make_model_message(_make_call("tu_1", "render_scene", "{}")));
	messages.push_back(AiChatMessage::from_tools(answers));
	return messages;
}

TEST_CASE("[Editor][AiChat] A Claude request carries the key in a header, the tools and the history") {
	const AiHttpRequest request = AiChatWire::build_request(_make_ask("claude"), _make_conversation(true), _make_tools());
	CHECK(request.url == "https://api.anthropic.com/v1/messages");
	CHECK(_has_header(request, String("x-api-key: ") + KEY));
	CHECK(_has_header(request, "anthropic-version: 2023-06-01"));
	CHECK_FALSE(request.body.contains(KEY));

	const Dictionary body = _parse(request.body);
	CHECK(int(body["max_tokens"]) == 8192);
	CHECK(String(body["system"]).contains("Orblit"));
	const Array tools = body["tools"];
	REQUIRE(tools.size() == 1);
	CHECK(Dictionary(tools[0]).has("input_schema"));

	const Array messages = body["messages"];
	REQUIRE(messages.size() == 3);
	CHECK(String(Dictionary(messages[0])["content"]) == "Make a lamp.");
	CHECK(String(Dictionary(messages[1])["role"]) == "assistant");
	const Array results = Dictionary(messages[2])["content"];
	REQUIRE(results.size() == 1);
	CHECK(String(Dictionary(results[0])["type"]) == "tool_result");
	CHECK(String(Dictionary(results[0])["tool_use_id"]) == "tu_1");
	CHECK(bool(Dictionary(results[0])["is_error"]));
}

TEST_CASE("[Editor][AiChat] A Claude reply is sent back as the service wrote it") {
	AiChatReply reply = AiChatWire::read_reply(_make_ask("claude"), _make_reply(200, R"json({"content":[{"type":"thinking","thinking":"hm","signature":"s"},{"type":"tool_use","id":"tu_1","name":"echo","input":{"word":"hi"}}]})json"));
	REQUIRE(reply.fault.is_empty());
	REQUIRE(reply.turn.calls.size() == 1);
	CHECK(String(reply.turn.calls[0].args["word"]) == "hi");

	Vector<AiChatMessage> messages;
	messages.push_back(AiChatMessage::from_person("Go."));
	messages.push_back(AiChatMessage::from_model(reply.turn));
	const Dictionary body = _parse(AiChatWire::build_request(_make_ask("claude"), messages, _make_tools()).body);
	const Array sent = Dictionary(Array(body["messages"])[1])["content"];
	REQUIRE(sent.size() == 2);
	CHECK(String(Dictionary(sent[0])["type"]) == "thinking");
}

TEST_CASE("[Editor][AiChat] A Claude reply cut off at the limit is a fault only when it holds a call") {
	const String cut_call = R"json({"content":[{"type":"tool_use","id":"a","name":"echo","input":{}}],"stop_reason":"max_tokens"})json";
	CHECK(AiChatWire::read_reply(_make_ask("claude"), _make_reply(200, cut_call)).fault == "The reply was cut off before it finished. Ask for a smaller change.");
	const String cut_words = R"json({"content":[{"type":"text","text":"Long"}],"stop_reason":"max_tokens"})json";
	const AiChatReply words = AiChatWire::read_reply(_make_ask("claude"), _make_reply(200, cut_words));
	CHECK(words.fault.is_empty());
	CHECK(words.turn.text == "Long");
}

TEST_CASE("[Editor][AiChat] A Gemini request keeps the key out of the address") {
	const AiChatAsk ask = _make_ask("gemini");
	const AiHttpRequest request = AiChatWire::build_request(ask, _make_conversation(false), _make_tools());
	CHECK(request.url == "https://generativelanguage.googleapis.com/v1beta/models/gemini-2.5-pro:generateContent");
	CHECK_FALSE(request.url.contains(KEY));
	CHECK(_has_header(request, String("x-goog-api-key: ") + KEY));

	const Dictionary body = _parse(request.body);
	CHECK(Dictionary(body["systemInstruction"]).has("parts"));
	const Array declared = Dictionary(Array(body["tools"])[0])["functionDeclarations"];
	REQUIRE(declared.size() == 1);
	CHECK(Dictionary(declared[0]).has("parametersJsonSchema"));

	const Array contents = body["contents"];
	REQUIRE(contents.size() == 3);
	CHECK(String(Dictionary(contents[1])["role"]) == "model");
	const Dictionary answer = Dictionary(Array(Dictionary(contents[2])["parts"])[0])["functionResponse"];
	CHECK(String(answer["name"]) == "echo");
	CHECK(Dictionary(answer["response"]).has("result"));
}

TEST_CASE("[Editor][AiChat] A Gemini reply hides thoughts and numbers the calls") {
	const String body = R"json({"candidates":[{"content":{"parts":[{"text":"hm","thought":true},{"text":"Adding."},{"functionCall":{"name":"echo","args":{"word":"hi"}}},{"functionCall":{"name":"echo","args":{}}}]}}]})json";
	const AiChatReply reply = AiChatWire::read_reply(_make_ask("gemini"), _make_reply(200, body));
	REQUIRE(reply.fault.is_empty());
	CHECK(reply.turn.text == "Adding.");
	REQUIRE(reply.turn.calls.size() == 2);
	CHECK(reply.turn.calls[0].id == "call_0");
	CHECK(reply.turn.calls[1].id == "call_1");
	CHECK(Array(reply.turn.echo).size() == 4);

	const String blocked = R"json({"promptFeedback":{"blockReason":"SAFETY"}})json";
	CHECK(AiChatWire::read_reply(_make_ask("gemini"), _make_reply(200, blocked)).fault == "Gemini refused the request (SAFETY).");
}

TEST_CASE("[Editor][AiChat] An OpenAI request starts with the system message and ends each call with a tool message") {
	const AiHttpRequest request = AiChatWire::build_request(_make_ask("openai"), _make_conversation(false), _make_tools());
	CHECK(request.url == "https://api.openai.com/v1/chat/completions");
	CHECK(_has_header(request, String("Authorization: Bearer ") + KEY));

	const Dictionary body = _parse(request.body);
	const Array messages = body["messages"];
	REQUIRE(messages.size() == 4);
	CHECK(String(Dictionary(messages[0])["role"]) == "system");
	CHECK(String(Dictionary(messages[2])["role"]) == "assistant");
	const Dictionary call = Dictionary(Array(Dictionary(messages[2])["tool_calls"])[0])["function"];
	CHECK(String(_parse(call["arguments"])["word"]) == "hi");
	CHECK(String(Dictionary(messages[3])["role"]) == "tool");
	CHECK(String(Dictionary(messages[3])["tool_call_id"]) == "tu_1");

	const Dictionary declared = Dictionary(Array(body["tools"])[0]);
	CHECK(String(declared["type"]) == "function");
	CHECK(Dictionary(declared["function"]).has("parameters"));
}

TEST_CASE("[Editor][AiChat] An OpenAI reply reads the call arguments from text") {
	const String body = R"json({"choices":[{"message":{"content":null,"tool_calls":[{"id":"c1","type":"function","function":{"name":"echo","arguments":"{\"word\":\"hi\"}"}}]}}]})json";
	const AiChatReply reply = AiChatWire::read_reply(_make_ask("openai"), _make_reply(200, body));
	REQUIRE(reply.fault.is_empty());
	CHECK(reply.turn.text.is_empty());
	REQUIRE(reply.turn.calls.size() == 1);
	CHECK(reply.turn.calls[0].id == "c1");
	CHECK(String(reply.turn.calls[0].args["word"]) == "hi");
	CHECK(AiChatWire::read_reply(_make_ask("openai"), _make_reply(200, R"json({"choices":[]})json")).fault == "OpenAI sent no answer.");
}

TEST_CASE("[Editor][AiChat] A failed request says what to do and never holds the key") {
	const AiChatAsk ask = _make_ask("claude");
	CHECK(AiChatWire::read_reply(ask, _make_outcome(AiHttpReply::UNREACHABLE)).fault == "Could not reach Claude. Check the connection.");
	CHECK(AiChatWire::read_reply(ask, _make_outcome(AiHttpReply::TIMED_OUT)).fault == "Claude took too long to answer. Try again.");
	CHECK(AiChatWire::read_reply(ask, _make_reply(200, "<html>")).fault == "Claude sent an answer that is not JSON.");
	CHECK(AiChatWire::read_reply(ask, _make_reply(503, "")).fault == "Claude had a problem (503). Try again in a moment.");

	const String quoted = String(R"json({"error":{"message":"Bad key )json") + KEY + R"json(."}})json";
	const String refused = AiChatWire::read_reply(ask, _make_reply(401, quoted)).fault;
	CHECK(refused == "Claude refused the key. Check it in the chat settings.");
	CHECK(AiChatWire::read_reply(ask, _make_reply(403, quoted)).fault == refused);
	CHECK(AiChatWire::read_reply(ask, _make_reply(429, quoted)).fault == "Claude is limiting this key. Bad key (key).");
	CHECK(AiChatWire::read_reply(_make_ask("openai"), _make_reply(400, R"json({"error":{"message":"Bad model."}})json")).fault == "OpenAI refused the request (400). Bad model.");
}

TEST_CASE("[Editor][AiChat] A long service message is cut to 240 characters") {
	const String body = String(R"json({"error":{"message":")json") + String("x").repeat(300) + R"json("}})json";
	const String fault = AiChatWire::read_reply(_make_ask("claude"), _make_reply(400, body)).fault;
	CHECK(fault.ends_with("..."));
	CHECK(fault.length() == String("Claude refused the request (400). ").length() + 243);
}

TEST_CASE("[Editor][AiChat] A typed key beats a variable, and a variable is never stored") {
	AiMemoryStore memory;
	String variable = "from-variable";
	AiKeys keys(memory.get_store(), [&variable](const String &) { return variable; });
	const AiService claude = AiServices::find("claude");

	CHECK(keys.get_key(claude) == "from-variable");
	CHECK(keys.is_using_variable(claude));
	CHECK(keys.get_stored_key(claude).is_empty());

	REQUIRE(keys.set_key(claude, " typed-key\n") == OK);
	CHECK(keys.get_key(claude) == "typed-key");
	CHECK_FALSE(keys.is_using_variable(claude));

	REQUIRE(keys.set_key(claude, "") == OK);
	CHECK_FALSE(memory.has("key_claude"));
	CHECK(keys.get_key(claude) == "from-variable");
	variable = "";
	CHECK(keys.get_key(claude).is_empty());
	CHECK_FALSE(keys.is_using_variable(claude));
}

TEST_CASE("[Editor][AiChat] The choice falls back to the first service and its default model") {
	AiMemoryStore memory;
	AiChoice choice(memory.get_store());
	CHECK(choice.get_service().id == "claude");
	const AiService gemini = AiServices::find("gemini");
	CHECK(choice.get_model(gemini) == "gemini-2.5-pro");

	REQUIRE(choice.set_service(gemini) == OK);
	REQUIRE(choice.set_model(gemini, " gemini-x\n") == OK);
	CHECK(choice.get_service().id == "gemini");
	CHECK(choice.get_model(gemini) == "gemini-x");
	REQUIRE(choice.set_model(gemini, "") == OK);
	CHECK(choice.get_model(gemini) == "gemini-2.5-pro");
	CHECK(AiServices::find("nothing").id == "claude");
}

// A session over fake tools and a fake network. A test answers the request in flight by hand.
class Chat {
	AiUndo undo;
	AiCatalogue catalog;
	std::function<void(const AiHttpReply &)> done;

	AiChatPorts _make_ports() {
		AiChatPorts ports;
		ports.get_ask = [this](String &out_fault) {
			out_fault = ask_fault;
			return ask;
		};
		ports.send = [this](const AiHttpRequest &in_request, const std::function<void(const AiHttpReply &)> &in_done) {
			sent.push_back(in_request);
			done = in_done;
		};
		ports.cancel = [this]() { cancels++; };
		return ports;
	}

	void _add_tool(const String &in_name_arg, AiKind in_kind, const AiArg &in_arg) {
		AiTool tool;
		tool.name = in_name_arg;
		tool.description = "A test tool.";
		tool.args.push_back(in_arg.optional());
		tool.kind = in_kind;
		tool.run = [this, in_name_arg](const AiArgs &) {
			ran.push_back(in_name_arg);
			if (in_name_arg == "draw") {
				return AiResult::ok(_make_picture_value());
			}
			return in_name_arg == "broken" ? AiResult::fail("not_found", "Nothing is here.") : AiResult::ok();
		};
		catalog.add(tool);
	}

public:
	AiChatAsk ask = _make_ask("claude");
	String ask_fault;
	Vector<AiHttpRequest> sent;
	Vector<String> ran;
	int cancels = 0;
	AiChatSession session;

	Chat() :
			undo([](const AiStep &) {}),
			catalog(undo),
			session(catalog, _make_ports()) {
		_add_tool("echo", AiKind::READ, AiArg::text("word", "A word."));
		_add_tool("broken", AiKind::READ, AiArg::text("word", "A word."));
		_add_tool("draw", AiKind::READ, AiArg::text("word", "A word."));
		_add_tool("scene_create", AiKind::WRITES_FILE, AiArg::text("scene", "A scene."));
		_add_tool("project_settings", AiKind::READ, AiArg::text("action", "An action."));
	}

	// The network answers the request in flight. The callback is copied first, because the session may send again.
	void reply(const AiHttpReply &in_reply) {
		REQUIRE(bool(done));
		const std::function<void(const AiHttpReply &)> callback = done;
		done = nullptr;
		callback(in_reply);
	}

	void reply_json(const String &in_json) { reply(_make_reply(200, in_json)); }

	std::function<void(const AiHttpReply &)> get_pending() const { return done; }

	int count(AiChatLine::Kind in_kind) const {
		int total = 0;
		for (const AiChatLine &line : session.get_lines()) {
			total += line.kind == in_kind ? 1 : 0;
		}
		return total;
	}

	const AiChatLine &get_last() const { return session.get_lines()[session.get_lines().size() - 1]; }
};

TEST_CASE("[Editor][AiChat] A reply with words only ends the turn") {
	Chat chat;
	REQUIRE(chat.session.send("  Hello  "));
	CHECK(chat.session.is_busy());
	CHECK_FALSE(chat.session.send("Again"));
	CHECK(chat.sent.size() == 1);

	chat.reply_json(_claude_words("Hi there."));
	CHECK_FALSE(chat.session.is_busy());
	REQUIRE(chat.session.get_lines().size() == 2);
	CHECK(chat.session.get_lines()[0].kind == AiChatLine::PERSON);
	CHECK(chat.session.get_lines()[0].text == "Hello");
	CHECK(chat.get_last().kind == AiChatLine::ASSISTANT);
	CHECK(chat.get_last().text == "Hi there.");
	CHECK_FALSE(chat.session.send("   "));
}

TEST_CASE("[Editor][AiChat] A tool call runs and its answer goes back in the next request") {
	Chat chat;
	REQUIRE(chat.session.send("Say hi."));
	chat.reply_json(_claude_call("echo", "{\"word\":\"hi\"}"));
	REQUIRE(chat.ran.size() == 1);
	REQUIRE(chat.sent.size() == 2);
	CHECK(chat.sent[1].body.contains("tool_result"));
	CHECK(chat.count(AiChatLine::TOOL) == 1);
	CHECK(chat.get_last().ok);

	chat.reply_json(_claude_words("Said it."));
	CHECK_FALSE(chat.session.is_busy());
	CHECK(chat.get_last().text == "Said it.");
}

TEST_CASE("[Editor][AiChat] A tool that fails shows its words and the model sees the error") {
	Chat chat;
	REQUIRE(chat.session.send("Break."));
	chat.reply_json(_claude_call("broken", "{}"));
	CHECK_FALSE(chat.get_last().ok);
	CHECK(chat.get_last().text == "broken: Nothing is here.");
	REQUIRE(chat.sent.size() == 2);
	const Array messages = _parse(chat.sent[1].body)["messages"];
	const Array results = Dictionary(messages[messages.size() - 1])["content"];
	CHECK(bool(Dictionary(results[0])["is_error"]));
}

TEST_CASE("[Editor][AiChat] A call that makes a file waits for the person") {
	Chat chat;
	REQUIRE(chat.session.send("Make a scene."));
	chat.reply_json(_claude_call("scene_create", "{\"scene\":\"res://a.oscn\"}"));
	CHECK(chat.session.is_asking());
	CHECK(chat.session.get_question() == "scene_create res://a.oscn");
	CHECK(chat.ran.is_empty());
	CHECK(chat.sent.size() == 1);

	chat.session.answer(true);
	CHECK(chat.ran.size() == 1);
	CHECK_FALSE(chat.session.is_asking());
	CHECK(chat.sent.size() == 2);
}

TEST_CASE("[Editor][AiChat] A declined call answers refused and the chat goes on") {
	Chat chat;
	REQUIRE(chat.session.send("Make a scene."));
	chat.reply_json(_claude_call("scene_create", "{\"scene\":\"res://a.oscn\"}"));
	chat.session.answer(false);
	CHECK(chat.ran.is_empty());
	CHECK_FALSE(chat.get_last().ok);
	REQUIRE(chat.sent.size() == 2);
	CHECK(chat.sent[1].body.contains("The person declined this change."));
	chat.session.answer(true);
	CHECK(chat.sent.size() == 2);
}

TEST_CASE("[Editor][AiChat] Only a settings change asks, and a read of the settings does not") {
	Chat chat;
	REQUIRE(chat.session.send("Look."));
	chat.reply_json(_claude_call("project_settings", "{\"action\":\"get\"}"));
	CHECK_FALSE(chat.session.is_asking());
	CHECK(chat.ran.size() == 1);

	chat.reply_json(_claude_call("project_settings", "{\"action\":\"set\"}"));
	CHECK(chat.session.is_asking());
	CHECK(chat.session.get_question() == "project_settings set");
}

TEST_CASE("[Editor][AiChat] The chat stops after 25 steps") {
	Chat chat;
	REQUIRE(chat.session.send("Loop."));
	for (int i = 0; i < AiChatSession::STEP_LIMIT; i++) {
		REQUIRE(chat.session.is_busy());
		chat.reply_json(_claude_call("echo", "{}"));
	}
	CHECK_FALSE(chat.session.is_busy());
	CHECK(chat.sent.size() == AiChatSession::STEP_LIMIT);
	CHECK(chat.get_last().text == "Stopped after 25 steps. Say continue to go on.");
	CHECK(chat.session.send("continue"));
}

TEST_CASE("[Editor][AiChat] A stop while a reply is awaited drops that reply") {
	Chat chat;
	REQUIRE(chat.session.send("Wait."));
	const std::function<void(const AiHttpReply &)> late = chat.get_pending();
	chat.session.stop();
	CHECK(chat.cancels == 1);
	CHECK_FALSE(chat.session.is_busy());
	CHECK(chat.get_last().text == "Stopped.");

	const int lines = chat.session.get_lines().size();
	late(_make_reply(200, _claude_words("Too late.")));
	CHECK(chat.session.get_lines().size() == lines);
	CHECK_FALSE(chat.session.is_busy());
}

TEST_CASE("[Editor][AiChat] A stop while a question is open answers every call so the history stays valid") {
	Chat chat;
	REQUIRE(chat.session.send("Make."));
	chat.reply_json(_claude_call("scene_create", "{\"scene\":\"res://a.oscn\"}"));
	REQUIRE(chat.session.is_asking());
	chat.session.stop();
	CHECK_FALSE(chat.session.is_busy());
	CHECK(chat.ran.is_empty());
	CHECK(chat.count(AiChatLine::TOOL) == 1);

	REQUIRE(chat.session.send("Next."));
	REQUIRE(chat.sent.size() == 2);
	CHECK(chat.sent[1].body.contains("The person stopped the chat before this ran."));
}

TEST_CASE("[Editor][AiChat] Changing the service starts a new conversation") {
	Chat chat;
	REQUIRE(chat.session.send("One."));
	chat.reply_json(_claude_words("Two."));
	chat.ask = _make_ask("gemini");
	REQUIRE(chat.session.send("Three."));
	CHECK(chat.count(AiChatLine::NOTICE) == 1);
	CHECK(chat.session.get_lines()[2].text == "New conversation with Gemini. It has not seen the messages above.");
	CHECK(Array(_parse(chat.sent[1].body)["contents"]).size() == 1);
}

TEST_CASE("[Editor][AiChat] A network failure shows a fault and the next message still works") {
	Chat chat;
	REQUIRE(chat.session.send("Hello."));
	chat.reply(_make_outcome(AiHttpReply::UNREACHABLE));
	CHECK(chat.get_last().kind == AiChatLine::FAULT);
	CHECK(chat.get_last().text == "Could not reach Claude. Check the connection.");
	CHECK_FALSE(chat.session.is_busy());
	CHECK(chat.session.send("Again."));
}

TEST_CASE("[Editor][AiChat] An empty reply is a notice and stays out of the history") {
	Chat chat;
	REQUIRE(chat.session.send("Hello."));
	chat.reply_json(R"json({"content":[]})json");
	CHECK(chat.get_last().kind == AiChatLine::NOTICE);
	CHECK(chat.get_last().text == "Claude sent no words.");
	CHECK_FALSE(chat.session.is_busy());

	REQUIRE(chat.session.send("Again."));
	const Array messages = _parse(chat.sent[1].body)["messages"];
	REQUIRE(messages.size() == 2);
	CHECK(String(Dictionary(messages[0])["role"]) == "user");
	CHECK(String(Dictionary(messages[1])["role"]) == "user");
}

TEST_CASE("[Editor][AiChat] A service with no key gives a fault and sends nothing") {
	Chat chat;
	chat.ask_fault = "Claude has no key. Add one in the chat settings.";
	CHECK_FALSE(chat.session.send("Hello."));
	CHECK(chat.sent.is_empty());
	CHECK(chat.get_last().kind == AiChatLine::FAULT);
	CHECK_FALSE(chat.session.is_busy());
}

TEST_CASE("[Editor][AiChat] A new chat clears the lines, but not while a turn runs") {
	Chat chat;
	REQUIRE(chat.session.send("Hello."));
	chat.session.clear();
	CHECK_FALSE(chat.session.get_lines().is_empty());

	chat.reply_json(_claude_words("Hi."));
	chat.session.clear();
	CHECK(chat.session.get_lines().is_empty());
	REQUIRE(chat.session.send("Fresh."));
	CHECK(Array(_parse(chat.sent[1].body)["messages"]).size() == 1);
}

TEST_CASE("[Editor][AiChat] Claude gets a picture inside the tool result") {
	const Dictionary body = _parse(AiChatWire::build_request(_make_ask("claude"), _make_picture_conversation(), _make_tools()).body);
	const Array messages = body["messages"];
	const Array results = Dictionary(messages[messages.size() - 1])["content"];
	const Array content = Dictionary(results[0])["content"];
	REQUIRE(content.size() == 2);
	CHECK(String(Dictionary(content[0])["type"]) == "text");
	CHECK_FALSE(String(Dictionary(content[0])["text"]).contains("AAAA"));
	const Dictionary image = content[1];
	CHECK(String(image["type"]) == "image");
	const Dictionary source = image["source"];
	CHECK(String(source["type"]) == "base64");
	CHECK(String(source["media_type"]) == "image/png");
	CHECK(String(source["data"]) == "AAAA");
}

TEST_CASE("[Editor][AiChat] Gemini gets a picture as a part after the responses") {
	const Dictionary body = _parse(AiChatWire::build_request(_make_ask("gemini"), _make_picture_conversation(), _make_tools()).body);
	const Array contents = body["contents"];
	const Array parts = Dictionary(contents[contents.size() - 1])["parts"];
	REQUIRE(parts.size() == 2);
	CHECK(Dictionary(parts[0]).has("functionResponse"));
	const Dictionary data = Dictionary(parts[1])["inlineData"];
	CHECK(String(data["mimeType"]) == "image/png");
	CHECK(String(data["data"]) == "AAAA");
}

TEST_CASE("[Editor][AiChat] OpenAI gets a picture in a user message after the tool message") {
	const Dictionary body = _parse(AiChatWire::build_request(_make_ask("openai"), _make_picture_conversation(), _make_tools()).body);
	const Array messages = body["messages"];
	REQUIRE(messages.size() == 5);
	CHECK(String(Dictionary(messages[3])["role"]) == "tool");
	CHECK_FALSE(String(Dictionary(messages[3])["content"]).contains("AAAA"));
	const Dictionary last = messages[4];
	CHECK(String(last["role"]) == "user");
	const Array parts = last["content"];
	REQUIRE(parts.size() == 2);
	CHECK(String(Dictionary(parts[0])["text"]).contains("render_scene"));
	CHECK(String(Dictionary(Dictionary(parts[1])["image_url"])["url"]) == "data:image/png;base64,AAAA");
}

TEST_CASE("[Editor][AiChat] A tool's picture goes back in the next request and stays out of the text") {
	Chat chat;
	REQUIRE(chat.session.send("Draw it."));
	chat.reply_json(_claude_call("draw", "{}"));
	REQUIRE(chat.sent.size() == 2);
	const Array messages = _parse(chat.sent[1].body)["messages"];
	const Array results = Dictionary(messages[messages.size() - 1])["content"];
	const Array content = Dictionary(results[0])["content"];
	REQUIRE(content.size() == 2);
	CHECK(String(Dictionary(content[0])["text"]).contains("\"width\":16"));
	CHECK(String(Dictionary(Dictionary(content[1])["source"])["data"]) == "AAAA");
	CHECK_FALSE(chat.get_last().text.contains("AAAA"));
}

} // namespace TestAiChat

#endif // TOOLS_ENABLED
