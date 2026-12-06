/**************************************************************************/
/*  ai_link_http.h                                                        */

#pragma once

#include "core/containers/hash_map.h"
#include "core/containers/vector.h"
#include "core/string/ustring.h"

// The first lines of an HTTP request: the method, the path and the headers. A header's name is lower case.
struct AiHttpHead {
	String method;
	String path;
	HashMap<String, String> headers;

	// The text up to the blank line. An empty method means the text did not read as a request.
	static AiHttpHead parse(const String &in_text);
	// Where the blank line that ends the head starts in the bytes received so far, or -1 when it has not come.
	static int find_end(const Vector<uint8_t> &in_bytes_arg);
	// The length of the blank line, which is where the body starts after the head.
	static constexpr int END_LENGTH = 4;

	String get_header(const String &in_name_arg) const;
	// The Content-Length header, or -1 when it is missing or is not a number.
	int64_t get_content_length() const;
};

// What the link decides before it reads a body, and the words it answers with.
class AiLinkRules {
public:
	static constexpr int64_t MAX_BODY = 16 * 1024 * 1024;

	// The HTTP status to refuse with, or 200 when the request may go on. The Host check comes first, so a web page
	// that points its own name at this computer gets nothing. A browser sets Origin on every cross-site request.
	static int get_refusal(const AiHttpHead &in_head, const String &in_token, int in_port_arg);

	// A whole response with no body when the body is empty.
	static String build_response(int in_status, const String &in_body);
};
