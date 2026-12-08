/**************************************************************************/
/*  todo_scanner.cpp                                                      */

#include "todo_scanner.h"

#include "core/string/char_utils.h"

namespace {

// A line comment has no end. A block comment ends with its closer.
struct Delimiter {
	String start;
	String end;
};

Vector<Delimiter> _parse_delimiters(const Vector<String> &p_delimiters) {
	Vector<Delimiter> parsed;
	for (const String &spec : p_delimiters) {
		const Vector<String> parts = spec.split(" ", false);
		if (!parts.is_empty()) {
			parsed.push_back({ parts[0], parts.size() > 1 ? parts[1] : String() });
		}
	}
	return parsed;
}

// The index of the delimiter that opens first at or after p_from, or -1.
int _first_opener(const String &p_line, const Vector<Delimiter> &p_delimiters, int p_from, int &r_pos) {
	int best = -1;
	r_pos = -1;
	for (int i = 0; i < p_delimiters.size(); i++) {
		const int pos = p_line.find(p_delimiters[i].start, p_from);
		if (pos >= 0 && (r_pos < 0 || pos < r_pos)) {
			best = i;
			r_pos = pos;
		}
	}
	return best;
}

// The comment text a line holds. A block comment may start on an earlier line, so its closer
// travels in r_block_end from one line to the next.
Vector<String> _comments_of(const String &p_line, const Vector<Delimiter> &p_delimiters, String &r_block_end) {
	Vector<String> found;
	int at = 0;
	while (at < p_line.length()) {
		if (!r_block_end.is_empty()) {
			const int end = p_line.find(r_block_end, at);
			found.push_back(end < 0 ? p_line.substr(at) : p_line.substr(at, end - at));
			at = end < 0 ? p_line.length() : end + r_block_end.length();
			r_block_end = end < 0 ? r_block_end : String();
			continue;
		}
		int pos = -1;
		const int opener = _first_opener(p_line, p_delimiters, at, pos);
		if (opener < 0) {
			break;
		}
		const Delimiter &delimiter = p_delimiters[opener];
		at = pos + delimiter.start.length();
		if (delimiter.end.is_empty()) {
			found.push_back(p_line.substr(at));
			break;
		}
		r_block_end = delimiter.end;
	}
	return found;
}

// A comment counts only when it starts with the marker in capitals, so prose that mentions one is left alone.
bool _marker_of(const String &p_comment, const Vector<String> &p_markers, String &r_marker, String &r_text) {
	const String body = p_comment.lstrip(" \t/*");
	for (const String &marker : p_markers) {
		const int next = marker.length();
		if (!body.begins_with(marker) || (next < body.length() && is_ascii_identifier_char(body[next]))) {
			continue;
		}
		r_marker = marker;
		r_text = body.substr(next).lstrip(" \t:-").strip_edges();
		return true;
	}
	return false;
}

} // namespace

Vector<String> TodoScanner::get_markers() {
	return { "TODO", "FIXME", "BUG", "HACK", "XXX", "NOTE" };
}

Vector<TodoItem> TodoScanner::scan_text(const String &p_path, const String &p_text, const Vector<String> &p_delimiters) {
	const Vector<String> markers = get_markers();
	const Vector<Delimiter> delimiters = _parse_delimiters(p_delimiters);
	const Vector<String> lines = p_text.replace("\r\n", "\n").split("\n");
	Vector<TodoItem> items;
	String block_end;
	for (int i = 0; i < lines.size(); i++) {
		for (const String &comment : _comments_of(lines[i], delimiters, block_end)) {
			TodoItem item;
			if (_marker_of(comment, markers, item.marker, item.text)) {
				item.path = p_path;
				item.line = i + 1;
				items.push_back(item);
			}
		}
	}
	return items;
}
