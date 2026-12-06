/**************************************************************************/
/*  ai_chat_wire.h                                                        */

#pragma once

#include "core/containers/vector.h"
#include "core/string/ustring.h"
#include "core/variant/array.h"
#include "core/variant/dictionary.h"
#include "core/variant/variant.h"

// A tool the model asked for. The args are the object the model sent.
struct AiChatCall {
	String id;
	String name;
	Dictionary args;
};

// What a tool answered, matched to its call by id. An error holds the tool's code and message as text. A picture holds
// its mime_type and its data as base64, and is empty when the tool drew none.
struct AiChatAnswer {
	String call_id;
	String name;
	String text;
	bool is_error = false;
	Dictionary image;
};

// What the model said and asked for in one reply. The echo is the reply as the service sent it. A service that must
// see its own thinking come back reads it again. A service with no such need leaves it empty.
struct AiChatTurn {
	String text;
	Vector<AiChatCall> calls;
	Variant echo;
};

struct AiChatMessage {
	enum Role {
		PERSON,
		MODEL,
		TOOLS,
	};

	Role role = PERSON;
	String text;
	AiChatTurn turn;
	Vector<AiChatAnswer> answers;

	static AiChatMessage from_person(const String &in_text);
	static AiChatMessage from_model(const AiChatTurn &in_turn);
	static AiChatMessage from_tools(const Vector<AiChatAnswer> &in_answers);
};

// The service, model and key one request goes with. The key is read for each request, so a key typed a moment ago is
// used at once. It is only ever a header and never part of a message or an address.
struct AiChatAsk {
	String service;
	String model;
	String key;
};

struct AiHttpRequest {
	String url;
	Vector<String> headers;
	String body;
};

// What came back from the network, or why nothing did.
struct AiHttpReply {
	enum Outcome {
		ANSWERED,
		UNREACHABLE,
		TIMED_OUT,
	};

	Outcome outcome = ANSWERED;
	int status = 0;
	String body;
};

// A turn, or the words that say why there is none. An engine has no exceptions, so a failure is a value.
struct AiChatReply {
	AiChatTurn turn;
	String fault;
};

// The three services' own request and reply shapes. It does no network work, so the same code runs against a canned
// answer in a test. A fault never holds the key.
class AiChatWire {
public:
	// The tools are an array of name, description and schema.
	static AiHttpRequest build_request(const AiChatAsk &in_ask, const Vector<AiChatMessage> &in_messages, const Array &in_tools);
	static AiChatReply read_reply(const AiChatAsk &in_ask, const AiHttpReply &in_reply);
	// What every service is told before the conversation starts.
	static String get_system_prompt();
};
