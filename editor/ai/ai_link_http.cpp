/**************************************************************************/
/*  ai_link_http.cpp                                                      */

#include "ai_link_http.h"

#include "core/variant/variant.h"

namespace {

const char *_get_reason(int in_status) {
	switch (in_status) {
		case 200:
			return "OK";
		case 202:
			return "Accepted";
		case 401:
			return "Unauthorized";
		case 403:
			return "Forbidden";
		case 404:
			return "Not Found";
		case 405:
			return "Method Not Allowed";
		case 413:
			return "Payload Too Large";
		default:
			return "Error";
	}
}

bool _is_own_host(const String &in_host, int in_port_arg) {
	const String lower = in_host.to_lower();
	const String port = ":" + itos(in_port_arg);
	return lower == "localhost" + port || lower == "127.0.0.1" + port || lower == "[::1]" + port;
}

// The same time for any token of the same length, so a guess learns nothing from how fast the answer comes.
bool _is_same(const String &in_a_arg, const String &in_b_arg) {
	int difference = in_a_arg.length() ^ in_b_arg.length();
	const int shared = MIN(in_a_arg.length(), in_b_arg.length());
	for (int i = 0; i < shared; i++) {
		difference |= in_a_arg[i] ^ in_b_arg[i];
	}
	return difference == 0;
}

bool _has_token(const AiHttpHead &in_head, const String &in_token) {
	const String prefix = "Bearer ";
	const String header = in_head.get_header("authorization");
	return header.begins_with(prefix) && _is_same(header.substr(prefix.length()), in_token);
}

} // namespace

int AiHttpHead::find_end(const Vector<uint8_t> &in_bytes_arg) {
	const char *blank_line = "\r\n\r\n";
	const int last = in_bytes_arg.size() - END_LENGTH;
	for (int i = 0; i <= last; i++) {
		if (memcmp(in_bytes_arg.ptr() + i, blank_line, END_LENGTH) == 0) {
			return i;
		}
	}
	return -1;
}

AiHttpHead AiHttpHead::parse(const String &in_text) {
	AiHttpHead head;
	const Vector<String> lines = in_text.split("\n");
	if (lines.is_empty()) {
		return head;
	}
	const Vector<String> request_line = lines[0].strip_edges().split(" ");
	if (request_line.size() < 2) {
		return head;
	}
	head.method = request_line[0];
	head.path = request_line[1];
	for (int i = 1; i < lines.size(); i++) {
		const int colon = lines[i].find_char(':');
		if (colon > 0) {
			head.headers[lines[i].substr(0, colon).strip_edges().to_lower()] = lines[i].substr(colon + 1).strip_edges();
		}
	}
	return head;
}

String AiHttpHead::get_header(const String &in_name_arg) const {
	const String *value = headers.getptr(in_name_arg);
	return value ? *value : String();
}

int64_t AiHttpHead::get_content_length() const {
	const String text = get_header("content-length");
	return text.is_valid_int() ? text.to_int() : -1;
}

int AiLinkRules::get_refusal(const AiHttpHead &in_head, const String &in_token, int in_port_arg) {
	if (!_is_own_host(in_head.get_header("host"), in_port_arg)) {
		return 404;
	}
	if (in_head.headers.has("origin")) {
		return 403;
	}
	if (!_has_token(in_head, in_token)) {
		return 401;
	}
	if (in_head.method != "POST") {
		return 405;
	}
	const int64_t length = in_head.get_content_length();
	return length < 0 || length > MAX_BODY ? 413 : 200;
}

String AiLinkRules::build_response(int in_status, const String &in_body) {
	String response = vformat("HTTP/1.1 %d %s\r\n", in_status, _get_reason(in_status));
	if (!in_body.is_empty()) {
		response += "Content-Type: application/json; charset=utf-8\r\n";
	}
	response += vformat("Content-Length: %d\r\nConnection: close\r\n\r\n", in_body.utf8().length());
	return response + in_body;
}
