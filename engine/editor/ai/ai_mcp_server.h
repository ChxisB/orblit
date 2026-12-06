/**************************************************************************/
/*  ai_mcp_server.h                                                       */

#pragma once

#include "engine/editor/ai/ai_catalogue.h"

#include "core/variant/variant.h"

#include <functional>

// Serves the catalog as Model Context Protocol tools over JSON-RPC, one message to a line or to an HTTP body. It
// is written by hand, because the four calls a client needs are smaller than a package. It does no input or
// output of its own, so the link and a test both feed it text.
class AiMcpServer {
	// A request that fails: the JSON-RPC code and the words. A code of 0 means it worked.
	struct Outcome {
		Variant result;
		int code = 0;
		String message;
	};

	AiCatalogue &catalog;
	String version;
	std::function<void(const String &p_tool, bool p_ok)> on_call;

	Outcome _initialize(const Variant &p_params) const;
	Outcome _list() const;
	Outcome _call(const Variant &p_params);
	Outcome _dispatch(const String &p_method, const Variant &p_params);

public:
	AiMcpServer(AiCatalogue &p_catalogue, const String &p_version);

	// Called after each tool call with the tool's name and whether it worked.
	void set_on_call(const std::function<void(const String &p_tool, bool p_ok)> &p_on_call) { on_call = p_on_call; }

	// An error answer for the message with this id. The relay writes one too when it cannot reach the editor.
	static String build_error(const Variant &p_id, int p_code, const String &p_message);

	// The answer to one message, or an empty string for a notification, which gets none. A message it cannot read
	// gets an error answer and the next one is read as usual.
	String handle(const String &p_message);
};
