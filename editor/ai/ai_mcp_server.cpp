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
const int UNSUPPORTED_VERSION = -32022;

// The versions a client opens with initialize, newest first. One that asks for a version not listed gets the newest.
const char *HANDSHAKE_VERSIONS[] = { "2025-11-25", "2025-06-18", "2025-03-26", "2024-11-05" };
// The versions a client names in each request, newest first.
const char *STATELESS_VERSIONS[] = { "2026-07-28" };

const char *VERSION_KEY = "io.modelcontextprotocol/protocolVersion";
const char *CAPABILITIES_KEY = "io.modelcontextprotocol/clientCapabilities";
const char *SERVER_INFO_KEY = "io.modelcontextprotocol/serverInfo";

const char *INSTRUCTIONS = "Call the guide tool first. It lists what to read before you build a scene or a script.";

// The tools change only with the editor's version. A client that outlives an upgrade reads them again after this.
const int CACHE_MSEC = 300000;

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

Dictionary _get_capabilities() {
	Dictionary capabilities;
	capabilities["tools"] = Dictionary();
	return capabilities;
}

Array _get_stateless_versions() {
	Array versions;
	for (const char *known : STATELESS_VERSIONS) {
		versions.push_back(known);
	}
	return versions;
}

Dictionary _get_dictionary(const Variant &in_holder, const String &in_key_arg) {
	if (in_holder.get_type() != Variant::DICTIONARY) {
		return Dictionary();
	}
	const Variant value = Dictionary(in_holder).get(in_key_arg, Variant());
	return value.get_type() == Variant::DICTIONARY ? Dictionary(value) : Dictionary();
}

// server/discover exists only without a handshake, so it is one of these even when its version is missing.
bool _is_stateless(const String &in_method, const Variant &in_params) {
	return in_method == "server/discover" || _get_dictionary(in_params, "_meta").has(VERSION_KEY);
}

// Every editor of one version has the same tools, so the answer holds nothing private to one person.
void _add_cache_hints(Dictionary &out_result) {
	out_result["ttlMs"] = CACHE_MSEC;
	out_result["cacheScope"] = "public";
}

bool _is_id(const Variant &in_id_arg) {
	return in_id_arg.get_type() == Variant::STRING || in_id_arg.get_type() == Variant::INT || in_id_arg.get_type() == Variant::FLOAT;
}

} // namespace

AiMcpServer::AiMcpServer(AiCatalogue &in_catalogue, const String &in_version_arg) :
		catalog(in_catalogue), version(in_version_arg) {}

AiMcpServer::Outcome AiMcpServer::Outcome::fail(int in_code_arg, const String &in_message, const Variant &in_data) {
	Outcome outcome;
	outcome.code = in_code_arg;
	outcome.message = in_message;
	outcome.data = in_data;
	return outcome;
}

String AiMcpServer::build_error(const Variant &in_id_arg, int in_code_arg, const String &in_message, const Variant &in_data) {
	Dictionary error;
	error["code"] = in_code_arg;
	error["message"] = in_message;
	if (in_data.get_type() != Variant::NIL) {
		error["data"] = in_data;
	}
	Dictionary answer;
	answer["jsonrpc"] = "2.0";
	answer["id"] = _echo_id(in_id_arg);
	answer["error"] = error;
	return _stringify(answer);
}

Dictionary AiMcpServer::_get_server_info() const {
	Dictionary info;
	info["name"] = "orblit-editor";
	info["version"] = version;
	return info;
}

AiMcpServer::Outcome AiMcpServer::_initialize(const Variant &in_params) const {
	String chosen = HANDSHAKE_VERSIONS[0];
	if (in_params.get_type() == Variant::DICTIONARY) {
		const String asked = Dictionary(in_params).get("protocolVersion", String());
		for (const char *known : HANDSHAKE_VERSIONS) {
			if (asked == known) {
				chosen = asked;
			}
		}
	}
	Dictionary result;
	result["protocolVersion"] = chosen;
	result["capabilities"] = _get_capabilities();
	result["serverInfo"] = _get_server_info();
	result["instructions"] = INSTRUCTIONS;
	Outcome outcome;
	outcome.result = result;
	return outcome;
}

AiMcpServer::Outcome AiMcpServer::_discover() const {
	Dictionary result;
	result["supportedVersions"] = _get_stateless_versions();
	result["capabilities"] = _get_capabilities();
	result["instructions"] = INSTRUCTIONS;
	_add_cache_hints(result);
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
	if (in_params.get_type() != Variant::DICTIONARY || Dictionary(in_params).get("name", Variant()).get_type() != Variant::STRING) {
		return Outcome::fail(BAD_PARAMETERS, "tools/call needs the name of a tool.");
	}
	const Dictionary given = in_params;
	const Variant arguments = given.get("arguments", Dictionary());
	if (arguments.get_type() != Variant::DICTIONARY) {
		return Outcome::fail(BAD_PARAMETERS, "The arguments of a call must be an object.");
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
	Outcome outcome;
	outcome.result = result;
	return outcome;
}

AiMcpServer::Outcome AiMcpServer::_dispatch_handshake(const String &in_method, const Variant &in_params) {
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
	return Outcome::fail(NO_METHOD, vformat("There is no method %s.", in_method));
}

AiMcpServer::Outcome AiMcpServer::_dispatch_stateless(const String &in_method, const Dictionary &in_params) {
	if (in_method == "server/discover") {
		return _discover();
	}
	if (in_method == "tools/list") {
		Outcome outcome = _list();
		Dictionary result = outcome.result;
		_add_cache_hints(result);
		return outcome;
	}
	if (in_method == "tools/call") {
		const Variant name = in_params.get("name", Variant());
		// Without a handshake an unknown name is a fault in the request, not an answer from a tool.
		if (name.get_type() == Variant::STRING && !catalog.has_tool(name)) {
			return Outcome::fail(BAD_PARAMETERS, vformat("There is no tool named %s. The tool list has the names.", name));
		}
		return _call(in_params);
	}
	return Outcome::fail(NO_METHOD, vformat("There is no method %s in this version of the protocol.", in_method));
}

AiMcpServer::Outcome AiMcpServer::_serve_stateless(const String &in_method, const Variant &in_params) {
	const Dictionary meta = _get_dictionary(in_params, "_meta");
	const Variant asked = meta.get(VERSION_KEY, Variant());
	if (asked.get_type() != Variant::STRING) {
		return Outcome::fail(BAD_PARAMETERS, vformat("The _meta of a request needs %s as text.", VERSION_KEY));
	}
	const Array known = _get_stateless_versions();
	if (!known.has(asked)) {
		Dictionary data;
		data["supported"] = known;
		data["requested"] = asked;
		return Outcome::fail(UNSUPPORTED_VERSION, vformat("The server does not support version %s of the protocol.", asked), data);
	}
	if (meta.get(CAPABILITIES_KEY, Variant()).get_type() != Variant::DICTIONARY) {
		return Outcome::fail(BAD_PARAMETERS, vformat("The _meta of a request needs %s as an object.", CAPABILITIES_KEY));
	}
	Outcome outcome = _dispatch_stateless(in_method, in_params);
	if (outcome.code == 0) {
		Dictionary about;
		about[SERVER_INFO_KEY] = _get_server_info();
		Dictionary result = outcome.result;
		result["resultType"] = "complete";
		result["_meta"] = about;
	}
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
	const String method = request["method"];
	const Variant params = request.get("params", Variant());
	const Outcome outcome = _is_stateless(method, params) ? _serve_stateless(method, params) : _dispatch_handshake(method, params);
	if (!has_id) {
		return String();
	}
	if (outcome.code != 0) {
		return build_error(request["id"], outcome.code, outcome.message, outcome.data);
	}
	return _make_reply(request["id"], outcome.result);
}
