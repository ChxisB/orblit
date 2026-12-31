/**************************************************************************/
/*  ai_mcp_server.h                                                       */

#pragma once

#include "core/variant/variant.h"
#include "editor/ai/ai_catalogue.h"

#include <functional>

// Serves the catalog as Model Context Protocol tools over JSON-RPC, one message to a line or to an HTTP body. It
// is written by hand, because the few calls a client needs are smaller than a package. It does no input or
// output of its own, so the link and a test both feed it text.
//
// It speaks two forms of the protocol and keeps no state between messages. A client of 2025-11-25 or earlier opens
// with initialize. A client of 2026-07-28 opens with nothing and names its version in the _meta of every request.
class AiMcpServer {
	// A request that fails: the JSON-RPC code, the words and any details. A code of 0 means it worked.
	struct Outcome {
		Variant result;
		int code = 0;
		String message;
		Variant data;

		static Outcome fail(int in_code_arg, const String &in_message, const Variant &in_data = Variant());
	};

	AiCatalogue &catalog;
	String version;
	std::function<void(const String &in_tool, bool in_ok_arg)> on_call;

	Dictionary _get_server_info() const;
	Outcome _initialize(const Variant &in_params) const;
	Outcome _discover() const;
	Outcome _list() const;
	Outcome _call(const Variant &in_params);
	Outcome _dispatch_handshake(const String &in_method, const Variant &in_params);
	Outcome _dispatch_stateless(const String &in_method, const Dictionary &in_params);
	Outcome _serve_stateless(const String &in_method, const Variant &in_params);

public:
	AiMcpServer(AiCatalogue &in_catalogue, const String &in_version_arg);

	// Called after each tool call with the tool's name and whether it worked.
	void set_on_call(const std::function<void(const String &in_tool, bool in_ok_arg)> &in_on_call) { on_call = in_on_call; }

	// An error answer for the message with this id. The relay writes one too when it cannot reach the editor.
	// Details that are null are left out.
	static String build_error(const Variant &in_id_arg, int in_code_arg, const String &in_message, const Variant &in_data = Variant());

	// The answer to one message, or an empty string for a notification, which gets none. A message it cannot read
	// gets an error answer and the next one is read as usual.
	String handle(const String &in_message);
};
