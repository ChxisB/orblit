/**************************************************************************/
/*  code_snippets.cpp                                                     */

#include "code_snippets.h"

#include "core/containers/hash_map.h"
#include "core/containers/hash_set.h"
#include "core/io/json.h"
#include "core/string/char_utils.h"
#include "core/variant/dictionary.h"

namespace {

struct BuiltIn {
	const char *name;
	const char *group;
	const char *description;
	const char *body;
};

const BuiltIn BUILT_IN[] = {
	{ "canvas", "shader", "Start a shader for a 2D item", "shader_type canvas_item;\n\nvoid fragment() {\n\t|CURSOR|\n}" },
	{ "spatial", "shader", "Start a shader for a 3D surface", "shader_type spatial;\n\nvoid fragment() {\n\t|CURSOR|\n}" },
	{ "uniform", "shader", "A uniform with a type, a name and a value", "uniform {type=float} {name=amount} = {value=0.0};" },
	{ "range", "shader", "A float uniform with a slider range", "uniform float {name=amount} : hint_range({min=0.0}, {max=1.0}) = {value=0.5};" },
	{ "texture", "shader", "A texture uniform", "uniform sampler2D {name=tex} : source_color;" },
	{ "color", "shader", "A color uniform", "uniform vec4 {name=tint} : source_color = vec4({r=1.0}, {g=1.0}, {b=1.0}, {a=1.0});" },
	{ "scroll", "shader", "Scroll the texture coordinates over time", "UV += vec2({x=0.1}, {y=0.0}) * TIME;" },
	{ "for", "shader", "A counted loop", "for (int {i=i} = 0; {i} < {count=4}; {i}++) {\n\t{selection}|CURSOR|\n}" },
	{ "if", "shader", "An if block", "if ({condition=true}) {\n\t{selection}|CURSOR|\n}" },
	{ "block", "", "Wrap the selection in braces", "{\n\t{selection}|CURSOR|\n}" },
};

constexpr const char *CURSOR_MARKER = "|CURSOR|";
constexpr const char *SELECTION_NAME = "selection";

struct Placeholder {
	String name;
	String default_value;
	int end = 0;
};

// A placeholder starts at in_at, which holds an opening brace. The end is the index after the closing brace.
bool _read_placeholder(const String &in_body, int in_at, Placeholder &out_placeholder) {
	int i = in_at + 1;
	while (i < in_body.length() && is_ascii_identifier_char(in_body[i])) {
		i++;
	}
	if (i == in_at + 1 || i >= in_body.length()) {
		return false;
	}
	out_placeholder.name = in_body.substr(in_at + 1, i - in_at - 1);
	if (in_body[i] == '}') {
		out_placeholder.end = i + 1;
		return true;
	}
	const int close = in_body.find_char('}', i);
	if (in_body[i] != '=' || close < 0) {
		return false;
	}
	out_placeholder.default_value = in_body.substr(i + 1, close - i - 1);
	out_placeholder.end = close + 1;
	return true;
}

bool _is_escaped_brace(const String &in_body, int in_at) {
	return in_at + 1 < in_body.length() && in_body[in_at + 1] == '{';
}

// The names in the order they first appear, and the first default each name has.
void _scan_names(const String &in_body, Vector<String> &out_names, HashMap<String, String> &out_defaults) {
	int at = 0;
	while (at < in_body.length()) {
		Placeholder placeholder;
		if (in_body[at] != '{') {
			at++;
		} else if (_is_escaped_brace(in_body, at)) {
			at += 2;
		} else if (_read_placeholder(in_body, at, placeholder)) {
			at = placeholder.end;
			if (placeholder.name == SELECTION_NAME) {
				continue;
			}
			if (!out_names.has(placeholder.name)) {
				out_names.push_back(placeholder.name);
			}
			if (!placeholder.default_value.is_empty() && !out_defaults.has(placeholder.name)) {
				out_defaults[placeholder.name] = placeholder.default_value;
			}
		} else {
			at++;
		}
	}
}

class Expander {
	const String &body;
	const String &selection;
	const String &indent;
	const String &indent_unit;
	HashMap<String, String> defaults;
	HashMap<String, String> given;
	HashSet<String> seen;
	CodeSnippetResult result;
	int cursor = -1;
	int at = 0;

	void _read_tabs() {
		while (at < body.length() && body[at] == '\t') {
			result.text += indent_unit;
			at++;
		}
	}

	void _read_brace() {
		Placeholder placeholder;
		if (_is_escaped_brace(body, at)) {
			result.text += '{';
			at += 2;
		} else if (!_read_placeholder(body, at, placeholder)) {
			result.text += '{';
			at++;
		} else {
			at = placeholder.end;
			_add_placeholder(placeholder);
		}
	}

	void _add_placeholder(const Placeholder &in_placeholder) {
		const String &name = in_placeholder.name;
		if (name == SELECTION_NAME) {
			result.text += selection;
			return;
		}
		const bool is_filled = given.has(name);
		String shown = in_placeholder.default_value;
		if (is_filled) {
			shown = given[name];
		} else if (shown.is_empty() && defaults.has(name)) {
			shown = defaults[name];
		}
		if (!is_filled && !seen.has(name)) {
			result.holes.push_back({ result.text.length(), shown.length() });
		}
		seen.insert(name);
		result.text += shown;
	}

public:
	CodeSnippetResult run() {
		_read_tabs();
		const String marker = CURSOR_MARKER;
		while (at < body.length()) {
			const char32_t c = body[at];
			if (c == '\n') {
				result.text += "\n" + indent;
				at++;
				_read_tabs();
			} else if (c == '|' && body.substr(at, marker.length()) == marker) {
				cursor = result.text.length();
				at += marker.length();
			} else if (c == '{') {
				_read_brace();
			} else {
				result.text += c;
				at++;
			}
		}
		result.end = cursor < 0 ? result.text.length() : cursor;
		return result;
	}

	Expander(const CodeSnippet &in_snippet, const CodeSnippetContext &in_context_arg) :
			body(in_snippet.body), selection(in_context_arg.selection), indent(in_context_arg.indent), indent_unit(in_context_arg.indent_unit) {
		Vector<String> names;
		_scan_names(body, names, defaults);
		for (int i = 0; i < names.size() && i < in_context_arg.args.size(); i++) {
			given[names[i]] = in_context_arg.args[i];
		}
	}
};

bool _read_body(const Variant &in_body, String &out_body) {
	if (in_body.get_type() == Variant::STRING) {
		out_body = in_body;
		return true;
	}
	if (in_body.get_type() != Variant::ARRAY) {
		return false;
	}
	Vector<String> lines;
	for (const Variant &line : Array(in_body)) {
		if (line.get_type() != Variant::STRING) {
			return false;
		}
		lines.push_back(line);
	}
	out_body = String("\n").join(lines);
	return true;
}

bool _read_entry(const String &in_name_arg, const Variant &in_value, CodeSnippet &out_snippet) {
	if (!CodeSnippets::is_valid_name(in_name_arg) || in_value.get_type() != Variant::DICTIONARY) {
		return false;
	}
	const Dictionary entry = in_value;
	if (!_read_body(entry.get("body", Variant()), out_snippet.body)) {
		return false;
	}
	out_snippet.name = in_name_arg;
	out_snippet.group = entry.get("group", "");
	out_snippet.description = entry.get("description", "");
	return true;
}

bool _is_in_group(const CodeSnippet &in_snippet, const String &in_group_arg) {
	return in_snippet.group.is_empty() || in_snippet.group == in_group_arg;
}

bool _has_name(const Vector<CodeSnippet> &in_snippets, const String &in_name_arg) {
	for (const CodeSnippet &snippet : in_snippets) {
		if (snippet.name == in_name_arg) {
			return true;
		}
	}
	return false;
}

} // namespace

Vector<CodeSnippet> CodeSnippets::get_built_in() {
	Vector<CodeSnippet> snippets;
	for (const BuiltIn &built_in : BUILT_IN) {
		snippets.push_back({ built_in.name, built_in.group, built_in.description, built_in.body });
	}
	return snippets;
}

Vector<CodeSnippet> CodeSnippets::read_file(const String &in_text) {
	Vector<CodeSnippet> snippets;
	if (in_text.strip_edges().is_empty()) {
		return snippets;
	}
	const Variant parsed = JSON::parse_string(in_text);
	if (parsed.get_type() != Variant::DICTIONARY) {
		PRINT_WARNING("The snippet file is not a JSON object, so its snippets are not offered.");
		return snippets;
	}
	const Dictionary file = parsed;
	for (const Variant &name : file.keys()) {
		CodeSnippet snippet;
		if (_read_entry(name, file[name], snippet)) {
			snippets.push_back(snippet);
		} else {
			PRINT_WARNING(vformat("The snippet \"%s\" needs a one word name and a body, so it is skipped.", String(name)));
		}
	}
	return snippets;
}

Vector<CodeSnippet> CodeSnippets::get_for_group(const String &in_group_arg, const String &in_file_text) {
	Vector<CodeSnippet> found;
	for (const CodeSnippet &snippet : read_file(in_file_text)) {
		if (_is_in_group(snippet, in_group_arg)) {
			found.push_back(snippet);
		}
	}
	for (const CodeSnippet &snippet : get_built_in()) {
		if (_is_in_group(snippet, in_group_arg) && !_has_name(found, snippet.name)) {
			found.push_back(snippet);
		}
	}
	return found;
}

bool CodeSnippets::is_valid_name(const String &in_name_arg) {
	if (in_name_arg.is_empty()) {
		return false;
	}
	for (int i = 0; i < in_name_arg.length(); i++) {
		if (is_whitespace(in_name_arg[i])) {
			return false;
		}
	}
	return true;
}

String CodeSnippets::add_to_file(const String &in_file_text, const CodeSnippet &in_snippet) {
	const Variant parsed = in_file_text.strip_edges().is_empty() ? Variant(Dictionary()) : JSON::parse_string(in_file_text);
	if (parsed.get_type() != Variant::DICTIONARY) {
		return String();
	}
	Dictionary file = parsed;
	Dictionary entry;
	if (!in_snippet.group.is_empty()) {
		entry["group"] = in_snippet.group;
	}
	if (!in_snippet.description.is_empty()) {
		entry["description"] = in_snippet.description;
	}
	Array lines;
	for (const String &line : in_snippet.body.split("\n")) {
		lines.push_back(line);
	}
	entry["body"] = lines;
	file[in_snippet.name] = entry;
	return JSON::stringify(file, "\t");
}

CodeSnippetResult CodeSnippets::expand(const CodeSnippet &in_snippet, const CodeSnippetContext &in_context_arg) {
	return Expander(in_snippet, in_context_arg).run();
}

String CodeSnippets::dedent(const String &in_text, const String &in_indent_arg, const String &in_indent_unit) {
	Vector<String> lines = in_text.split("\n");
	for (String &line : lines) {
		if (line.begins_with(in_indent_arg)) {
			line = line.substr(in_indent_arg.length());
		}
		String tabs;
		while (!in_indent_unit.is_empty() && line.begins_with(in_indent_unit)) {
			line = line.substr(in_indent_unit.length());
			tabs += "\t";
		}
		line = tabs + line;
	}
	return String("\n").join(lines);
}

Point2i CodeSnippets::get_position(const String &in_text, int in_index) {
	Point2i position;
	for (int i = 0; i < in_index && i < in_text.length(); i++) {
		if (in_text[i] == '\n') {
			position.x = 0;
			position.y++;
		} else {
			position.x++;
		}
	}
	return position;
}
