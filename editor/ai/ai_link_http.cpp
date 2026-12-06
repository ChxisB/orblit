/**************************************************************************/
/*  ai_link_http.cpp                                                      */

#include "ai_link_http.h"

#include "core/variant/variant.h"

namespace {

const char *_get_reason(int p_status) {
	switch (p_status) {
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

bool _is_own_host(const String &p_host, int p_port) {
	const String lower = p_host.to_lower();
	const String port = ":" + itos(p_port);
	return lower == "localhost" + port || lower == "127.0.0.1" + port || lower == "[::1]" + port;
}

// The same time for any token of the same length, so a guess learns nothing from how fast the answer comes.
bool _is_same(const String &p_a, const String &p_b) {
	int difference = p_a.length() ^ p_b.length();
	const int shared = MIN(p_a.length(), p_b.length());
	for (int i = 0; i < shared; i++) {
		difference |= p_a[i] ^ p_b[i];
	}
	return difference == 0;
}

bool _has_token(const AiHttpHead &p_head, const String &p_token) {
	const String prefix = "Bearer ";
	const String header = p_head.get_header("authorization");
	return header.begins_with(prefix) && _is_same(header.substr(prefix.length()), p_token);
}

} // namespace

int AiHttpHead::find_end(const Vector<uint8_t> &p_bytes) {
	const char *blank_line = "\r\n\r\n";
	const int last = p_bytes.size() - END_LENGTH;
	for (int i = 0; i <= last; i++) {
		if (memcmp(p_bytes.ptr() + i, blank_line, END_LENGTH) == 0) {
			return i;
		}
	}
	return -1;
}

AiHttpHead AiHttpHead::parse(const String &p_text) {
	AiHttpHead head;
	const Vector<String> lines = p_text.split("\n");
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

String AiHttpHead::get_header(const String &p_name) const {
	const String *value = headers.getptr(p_name);
	return value ? *value : String();
}

int64_t AiHttpHead::get_content_length() const {
	const String text = get_header("content-length");
	return text.is_valid_int() ? text.to_int() : -1;
}

int AiLinkRules::get_refusal(const AiHttpHead &p_head, const String &p_token, int p_port) {
	if (!_is_own_host(p_head.get_header("host"), p_port)) {
		return 404;
	}
	if (p_head.headers.has("origin")) {
		return 403;
	}
	if (!_has_token(p_head, p_token)) {
		return 401;
	}
	if (p_head.method != "POST") {
		return 405;
	}
	const int64_t length = p_head.get_content_length();
	return length < 0 || length > MAX_BODY ? 413 : 200;
}

String AiLinkRules::build_response(int p_status, const String &p_body) {
	String response = vformat("HTTP/1.1 %d %s\r\n", p_status, _get_reason(p_status));
	if (!p_body.is_empty()) {
		response += "Content-Type: application/json; charset=utf-8\r\n";
	}
	response += vformat("Content-Length: %d\r\nConnection: close\r\n\r\n", p_body.utf8().length());
	return response + p_body;
}
