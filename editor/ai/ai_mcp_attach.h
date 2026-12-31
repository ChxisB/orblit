/**************************************************************************/
/*  ai_mcp_attach.h                                                       */

#pragma once

#include "core/containers/list.h"
#include "core/string/ustring.h"
#include "editor/ai/ai_link_record.h"

#include <functional>

// Lets an assistant that starts a program on standard input and output work in an editor that is already open. It
// forwards each line to the editor's live link and writes the answer back. The editor may open after this program
// starts, so the link's record is read again for every line.
class AiMcpAttach {
public:
	// What the link answered. A reply that was not reached has no status.
	struct Reply {
		bool reached = false;
		int status = 0;
		String body;
	};

	using Post = std::function<Reply(int in_port_arg, const String &in_token, const String &in_message)>;
	using ReadLine = std::function<bool(String &out_line_arg)>;
	using WriteLine = std::function<void(const String &in_line)>;

	// The JSON-RPC code of an error that says the editor could not be reached. It is outside -32020 to -32099, which the
	// protocol keeps for its own errors, so a client that probes with server/discover goes on to initialize.
	static constexpr int UNAVAILABLE = -32000;

	// The line to write back for one line read, or an empty string when there is none to write. A notification has
	// no id and gets no answer, even a failure.
	static String answer(const AiLinkRecord &in_link, const Post &in_post, const String &in_line);

	// Answers each line until the input ends.
	static void run(const String &in_record_file, const Post &in_post, const ReadLine &in_read, const WriteLine &in_write);

	// One POST to the link over a plain socket on the loopback. It waits for the answer for as long as the tool needs.
	static Reply post_http(int in_port_arg, const String &in_token, const String &in_message);

	// The whole of a start with --mcp: it reads the project from the arguments and serves standard input and output.
	// The result is the exit code.
	static int run_from_arguments(const List<String> &in_arguments);
};
