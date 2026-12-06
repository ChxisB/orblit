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

String _stringify(const Dictionary &p_message) {
	return JSON::stringify(p_message, "", false);
}

// A number in a message parses as a float, and an id of 1 must go back as 1.
Variant _echo_id(const Variant &p_id) {
	if (p_id.get_type() == Variant::FLOAT && Math::floor(double(p_id)) == double(p_id) && Math::abs(double(p_id)) < 9e15) {
		return int64_t(double(p_id));
	}
	return p_id;
}

String _make_reply(const Variant &p_id, const Variant &p_result) {
	Dictionary answer;
	answer["jsonrpc"] = "2.0";
	answer["id"] = _echo_id(p_id);
	answer["result"] = p_result;
	return _stringify(answer);
}

bool _is_id(const Variant &p_id) {
	return p_id.get_type() == Variant::STRING || p_id.get_type() == Variant::INT || p_id.get_type() == Variant::FLOAT;
}

} // namespace

AiMcpServer::AiMcpServer(AiCatalogue &p_catalogue, const String &p_version) :
		catalog(p_catalogue), version(p_version) {}

String AiMcpServer::build_error(const Variant &p_id, int p_code, const String &p_message) {
	Dictionary error;
	error["code"] = p_code;
	error["message"] = p_message;
	Dictionary answer;
	answer["jsonrpc"] = "2.0";
	answer["id"] = _echo_id(p_id);
	answer["error"] = error;
	return _stringify(answer);
}

AiMcpServer::Outcome AiMcpServer::_initialize(const Variant &p_params) const {
	String chosen = PROTOCOL_VERSIONS[0];
	if (p_params.get_type() == Variant::DICTIONARY) {
		const String asked = Dictionary(p_params).get("protocolVersion", String());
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
		tools.push_back(entry);
	}
	Dictionary result;
	result["tools"] = tools;
	Outcome outcome;
	outcome.result = result;
	return outcome;
}

AiMcpServer::Outcome AiMcpServer::_call(const Variant &p_params) {
	Outcome outcome;
	if (p_params.get_type() != Variant::DICTIONARY || Dictionary(p_params).get("name", Variant()).get_type() != Variant::STRING) {
		outcome.code = BAD_PARAMETERS;
		outcome.message = "tools/call needs the name of a tool.";
		return outcome;
	}
	const Dictionary given = p_params;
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

AiMcpServer::Outcome AiMcpServer::_dispatch(const String &p_method, const Variant &p_params) {
	if (p_method == "initialize") {
		return _initialize(p_params);
	}
	if (p_method == "ping") {
		Outcome outcome;
		outcome.result = Dictionary();
		return outcome;
	}
	if (p_method == "tools/list") {
		return _list();
	}
	if (p_method == "tools/call") {
		return _call(p_params);
	}
	Outcome outcome;
	outcome.code = NO_METHOD;
	outcome.message = vformat("There is no method %s.", p_method);
	return outcome;
}

String AiMcpServer::handle(const String &p_message) {
	Ref<JSON> json;
	json.instantiate();
	if (json->parse(p_message) != OK) {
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
