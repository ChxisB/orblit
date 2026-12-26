/**************************************************************************/
/*  ai_mcp_server.cpp                                                     */

#include "ai_mcp_server.h"

#include "core/io/json.h"
#include "core/math/math_funcs.h"

namespace {

const int PARSE_ERROR = -32700;
const int INVALID_REQUEST = -32600;
const int NO_METHOD = -32601;
const int BAD_PARAMETERS = -32602;

// Newest first. A client that asks for one the server does not know gets the newest.
const char *PROTOCOL_VERSIONS[] = { "2025-06-18", "2025-03-26", "2024-11-05" };

String _stringify(const Dictionary &in_message) {
	return JSON::stringify(in_message, "", false);
}

// A number in a message parses as a float, and an id of 1 must go back as 1.
Variant _echo_id(const Variant &in_id_arg) {
	if (in_id_arg.get_type() == Variant::FLOAT && Math::floor(double(in_id_arg)) == double(in_id_arg) && Math::abs(double(in_id_arg)) < 9e15) {
		return int64_t(double(in_id_arg));
	}
	return in_id_arg;
}

String _make_reply(const Variant &in_id_arg, const Variant &in_result) {
	Dictionary answer;
	answer["jsonrpc"] = "2.0";
	answer["id"] = _echo_id(in_id_arg);
	answer["result"] = in_result;
	return _stringify(answer);
}

bool _is_id(const Variant &in_id_arg) {
	return in_id_arg.get_type() == Variant::STRING || in_id_arg.get_type() == Variant::INT || in_id_arg.get_type() == Variant::FLOAT;
}

} // namespace

AiMcpServer::AiMcpServer(AiCatalogue &in_catalogue, const String &in_version_arg) :
		catalog(in_catalogue), version(in_version_arg) {}

String AiMcpServer::build_error(const Variant &in_id_arg, int in_code_arg, const String &in_message) {
	Dictionary error;
	error["code"] = in_code_arg;
	error["message"] = in_message;
	Dictionary answer;
	answer["jsonrpc"] = "2.0";
	answer["id"] = _echo_id(in_id_arg);
	answer["error"] = error;
	return _stringify(answer);
}

AiMcpServer::Outcome AiMcpServer::_initialize(const Variant &in_params) const {
	String chosen = PROTOCOL_VERSIONS[0];
	if (in_params.get_type() == Variant::DICTIONARY) {
		const String asked = Dictionary(in_params).get("protocolVersion", String());
		for (const char *known : PROTOCOL_VERSIONS) {
			if (asked == known) {
				chosen = asked;
			}
		}
	}
	Dictionary capabilities;
	capabilities["tools"] = Dictionary();
	Dictionary info;
	info["name"] = "orblit-editor";
	info["version"] = version;
	Dictionary result;
	result["protocolVersion"] = chosen;
	result["capabilities"] = capabilities;
	result["serverInfo"] = info;
	result["instructions"] = "Call the guide tool first. It lists what to read before you build a scene or a script.";
	Outcome outcome;
	outcome.result = result;
	return outcome;
}

AiMcpServer::Outcome AiMcpServer::_list() const {
	Array tools;
	for (const String &name : catalog.get_tool_names()) {
		const AiTool *tool = catalog.get_tool(name);
		Dictionary entry;
		entry["name"] = tool->name;
		entry["description"] = tool->description;
		entry["inputSchema"] = tool->get_schema();
		// A client uses these to decide what to ask the person about.
		Dictionary annotations;
		annotations["readOnlyHint"] = tool->kind == AiKind::READ;
		annotations["destructiveHint"] = tool->kind == AiKind::WRITES_FILE || tool->kind == AiKind::RUN;
		entry["annotations"] = annotations;
		tools.push_back(entry);
	}
	Dictionary result;
	result["tools"] = tools;
	Outcome outcome;
	outcome.result = result;
	return outcome;
}

AiMcpServer::Outcome AiMcpServer::_call(const Variant &in_params) {
	Outcome outcome;
	if (in_params.get_type() != Variant::DICTIONARY || Dictionary(in_params).get("name", Variant()).get_type() != Variant::STRING) {
		outcome.code = BAD_PARAMETERS;
		outcome.message = "tools/call needs the name of a tool.";
		return outcome;
	}
	const Dictionary given = in_params;
	const Variant arguments = given.get("arguments", Dictionary());
	if (arguments.get_type() != Variant::DICTIONARY) {
		outcome.code = BAD_PARAMETERS;
		outcome.message = "The arguments of a call must be an object.";
		return outcome;
	}
	const AiResult answer = catalog.call(given["name"], arguments);
	if (on_call) {
		on_call(given["name"], !answer.is_error());
	}
	Dictionary text;
	text["type"] = "text";
	text["text"] = answer.get_text();
	Array content;
	content.push_back(text);
	const Dictionary picture = answer.get_picture();
	if (!picture.is_empty()) {
		Dictionary image;
		image["type"] = "image";
		image["data"] = picture.get("data", String());
		image["mimeType"] = picture.get("mime_type", String());
		content.push_back(image);
	}
	Dictionary result;
	result["content"] = content;
	result["isError"] = answer.is_error();
	outcome.result = result;
	return outcome;
}

AiMcpServer::Outcome AiMcpServer::_dispatch(const String &in_method, const Variant &in_params) {
	if (in_method == "initialize") {
		return _initialize(in_params);
	}
	if (in_method == "ping") {
		Outcome outcome;
		outcome.result = Dictionary();
		return outcome;
	}
	if (in_method == "tools/list") {
		return _list();
	}
	if (in_method == "tools/call") {
		return _call(in_params);
	}
	Outcome outcome;
	outcome.code = NO_METHOD;
	outcome.message = vformat("There is no method %s.", in_method);
	return outcome;
}

String AiMcpServer::handle(const String &in_message) {
	Ref<JSON> json;
	json.instantiate();
	if (json->parse(in_message) != OK) {
		return build_error(Variant(), PARSE_ERROR, "The line is not JSON.");
	}
	const Variant data = json->get_data();
	if (data.get_type() != Variant::DICTIONARY || Dictionary(data).get("method", Variant()).get_type() != Variant::STRING) {
		return build_error(Variant(), INVALID_REQUEST, "A request is a JSON object with a method.");
	}
	const Dictionary request = data;
	const bool has_id = request.has("id");
	// A null id would read as a notification, so the tool would run and nothing would answer.
	if (has_id && !_is_id(request["id"])) {
		return build_error(Variant(), INVALID_REQUEST, "An id is a number or text.");
	}
	const Outcome outcome = _dispatch(request["method"], request.get("params", Variant()));
	if (!has_id) {
		return String();
	}
	if (outcome.code != 0) {
		return build_error(request["id"], outcome.code, outcome.message);
	}
	return _make_reply(request["id"], outcome.result);
}
