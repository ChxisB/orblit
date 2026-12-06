/**************************************************************************/
/*  ai_mcp_server.h                                                       */

#pragma once

#include "core/variant/variant.h"
#include "editor/ai/ai_catalogue.h"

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
	std::function<void(const String &in_tool, bool in_ok_arg)> on_call;

	Outcome _initialize(const Variant &in_params) const;
	Outcome _list() const;
	Outcome _call(const Variant &in_params);
	Outcome _dispatch(const String &in_method, const Variant &in_params);

public:
	AiMcpServer(AiCatalogue &in_catalogue, const String &in_version_arg);

	// Called after each tool call with the tool's name and whether it worked.
	void set_on_call(const std::function<void(const String &in_tool, bool in_ok_arg)> &in_on_call) { on_call = in_on_call; }

	// An error answer for the message with this id. The relay writes one too when it cannot reach the editor.
	static String build_error(const Variant &in_id_arg, int in_code_arg, const String &in_message);

	// The answer to one message, or an empty string for a notification, which gets none. A message it cannot read
	// gets an error answer and the next one is read as usual.
	String handle(const String &in_message);
};
