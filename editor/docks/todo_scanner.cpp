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

Vector<Delimiter> _parse_delimiters(const Vector<String> &in_delimiters) {
	Vector<Delimiter> parsed;
	for (const String &spec : in_delimiters) {
		const Vector<String> parts = spec.split(" ", false);
		if (!parts.is_empty()) {
			parsed.push_back({ parts[0], parts.size() > 1 ? parts[1] : String() });
		}
	}
	return parsed;
}

// The index of the delimiter that opens first at or after in_from, or -1.
int _first_opener(const String &in_line, const Vector<Delimiter> &in_delimiters, int in_from, int &out_pos_arg) {
	int best = -1;
	out_pos_arg = -1;
	for (int i = 0; i < in_delimiters.size(); i++) {
		const int pos = in_line.find(in_delimiters[i].start, in_from);
		if (pos >= 0 && (out_pos_arg < 0 || pos < out_pos_arg)) {
			best = i;
			out_pos_arg = pos;
		}
	}
	return best;
}

// The comment text a line holds. A block comment may start on an earlier line, so its closer
// travels in out_block_end from one line to the next.
Vector<String> _comments_of(const String &in_line, const Vector<Delimiter> &in_delimiters, String &out_block_end) {
	Vector<String> found;
	int at = 0;
	while (at < in_line.length()) {
		if (!out_block_end.is_empty()) {
			const int end = in_line.find(out_block_end, at);
			found.push_back(end < 0 ? in_line.substr(at) : in_line.substr(at, end - at));
			at = end < 0 ? in_line.length() : end + out_block_end.length();
			out_block_end = end < 0 ? out_block_end : String();
			continue;
		}
		int pos = -1;
		const int opener = _first_opener(in_line, in_delimiters, at, pos);
		if (opener < 0) {
			break;
		}
		const Delimiter &delimiter = in_delimiters[opener];
		at = pos + delimiter.start.length();
		if (delimiter.end.is_empty()) {
			found.push_back(in_line.substr(at));
			break;
		}
		out_block_end = delimiter.end;
	}
	return found;
}

// A comment counts only when it starts with the marker in capitals, so prose that mentions one is left alone.
bool _marker_of(const String &in_comment_arg, const Vector<String> &in_markers, String &out_marker, String &out_text) {
	const String body = in_comment_arg.lstrip(" \t/*");
	for (const String &marker : in_markers) {
		const int next = marker.length();
		if (!body.begins_with(marker) || (next < body.length() && is_ascii_identifier_char(body[next]))) {
			continue;
		}
		out_marker = marker;
		out_text = body.substr(next).lstrip(" \t:-").strip_edges();
		return true;
	}
	return false;
}

} // namespace

Vector<String> TodoScanner::get_markers() {
	return { "TODO", "FIXME", "BUG", "HACK", "XXX", "NOTE" };
}

Vector<TodoItem> TodoScanner::scan_text(const String &in_path, const String &in_text, const Vector<String> &in_delimiters) {
	const Vector<String> markers = get_markers();
	const Vector<Delimiter> delimiters = _parse_delimiters(in_delimiters);
	const Vector<String> lines = in_text.replace("\r\n", "\n").split("\n");
	Vector<TodoItem> items;
	String block_end;
	for (int i = 0; i < lines.size(); i++) {
		for (const String &comment : _comments_of(lines[i], delimiters, block_end)) {
			TodoItem item;
			if (_marker_of(comment, markers, item.marker, item.text)) {
				item.path = in_path;
				item.line = i + 1;
				items.push_back(item);
			}
		}
	}
	return items;
}
