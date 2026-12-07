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

// A placeholder starts at p_at, which holds an opening brace. The end is the index after the closing brace.
bool _read_placeholder(const String &p_body, int p_at, Placeholder &r_placeholder) {
	int i = p_at + 1;
	while (i < p_body.length() && is_ascii_identifier_char(p_body[i])) {
		i++;
	}
	if (i == p_at + 1 || i >= p_body.length()) {
		return false;
	}
	r_placeholder.name = p_body.substr(p_at + 1, i - p_at - 1);
	if (p_body[i] == '}') {
		r_placeholder.end = i + 1;
		return true;
	}
	const int close = p_body.find_char('}', i);
	if (p_body[i] != '=' || close < 0) {
		return false;
	}
	r_placeholder.default_value = p_body.substr(i + 1, close - i - 1);
	r_placeholder.end = close + 1;
	return true;
}

bool _is_escaped_brace(const String &p_body, int p_at) {
	return p_at + 1 < p_body.length() && p_body[p_at + 1] == '{';
}

// The names in the order they first appear, and the first default each name has.
void _scan_names(const String &p_body, Vector<String> &r_names, HashMap<String, String> &r_defaults) {
	int at = 0;
	while (at < p_body.length()) {
		Placeholder placeholder;
		if (p_body[at] != '{') {
			at++;
		} else if (_is_escaped_brace(p_body, at)) {
			at += 2;
		} else if (_read_placeholder(p_body, at, placeholder)) {
			at = placeholder.end;
			if (placeholder.name == SELECTION_NAME) {
				continue;
			}
			if (!r_names.has(placeholder.name)) {
				r_names.push_back(placeholder.name);
			}
			if (!placeholder.default_value.is_empty() && !r_defaults.has(placeholder.name)) {
				r_defaults[placeholder.name] = placeholder.default_value;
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

	void _add_placeholder(const Placeholder &p_placeholder) {
		const String &name = p_placeholder.name;
		if (name == SELECTION_NAME) {
			result.text += selection;
			return;
		}
		const bool is_filled = given.has(name);
		String shown = p_placeholder.default_value;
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

	Expander(const CodeSnippet &p_snippet, const CodeSnippetContext &p_context) :
			body(p_snippet.body), selection(p_context.selection), indent(p_context.indent), indent_unit(p_context.indent_unit) {
		Vector<String> names;
		_scan_names(body, names, defaults);
		for (int i = 0; i < names.size() && i < p_context.args.size(); i++) {
			given[names[i]] = p_context.args[i];
		}
	}
};

bool _read_body(const Variant &p_body, String &r_body) {
	if (p_body.get_type() == Variant::STRING) {
		r_body = p_body;
		return true;
	}
	if (p_body.get_type() != Variant::ARRAY) {
		return false;
	}
	Vector<String> lines;
	for (const Variant &line : Array(p_body)) {
		if (line.get_type() != Variant::STRING) {
			return false;
		}
		lines.push_back(line);
	}
	r_body = String("\n").join(lines);
	return true;
}

bool _read_entry(const String &p_name, const Variant &p_value, CodeSnippet &r_snippet) {
	if (!CodeSnippets::is_valid_name(p_name) || p_value.get_type() != Variant::DICTIONARY) {
		return false;
	}
	const Dictionary entry = p_value;
	if (!_read_body(entry.get("body", Variant()), r_snippet.body)) {
		return false;
	}
	r_snippet.name = p_name;
	r_snippet.group = entry.get("group", "");
	r_snippet.description = entry.get("description", "");
	return true;
}

bool _is_in_group(const CodeSnippet &p_snippet, const String &p_group) {
	return p_snippet.group.is_empty() || p_snippet.group == p_group;
}

bool _has_name(const Vector<CodeSnippet> &p_snippets, const String &p_name) {
	for (const CodeSnippet &snippet : p_snippets) {
		if (snippet.name == p_name) {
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

Vector<CodeSnippet> CodeSnippets::read_file(const String &p_text) {
	Vector<CodeSnippet> snippets;
	if (p_text.strip_edges().is_empty()) {
		return snippets;
	}
	const Variant parsed = JSON::parse_string(p_text);
	if (parsed.get_type() != Variant::DICTIONARY) {
		WARN_PRINT("The snippet file is not a JSON object, so its snippets are not offered.");
		return snippets;
	}
	const Dictionary file = parsed;
	for (const Variant &name : file.keys()) {
		CodeSnippet snippet;
		if (_read_entry(name, file[name], snippet)) {
			snippets.push_back(snippet);
		} else {
			WARN_PRINT(vformat("The snippet \"%s\" needs a one word name and a body, so it is skipped.", String(name)));
		}
	}
	return snippets;
}

Vector<CodeSnippet> CodeSnippets::get_for_group(const String &p_group, const String &p_file_text) {
	Vector<CodeSnippet> found;
	for (const CodeSnippet &snippet : read_file(p_file_text)) {
		if (_is_in_group(snippet, p_group)) {
			found.push_back(snippet);
		}
	}
	for (const CodeSnippet &snippet : get_built_in()) {
		if (_is_in_group(snippet, p_group) && !_has_name(found, snippet.name)) {
			found.push_back(snippet);
		}
	}
	return found;
}

bool CodeSnippets::is_valid_name(const String &p_name) {
	if (p_name.is_empty()) {
		return false;
	}
	for (int i = 0; i < p_name.length(); i++) {
		if (is_whitespace(p_name[i])) {
			return false;
		}
	}
	return true;
}

String CodeSnippets::add_to_file(const String &p_file_text, const CodeSnippet &p_snippet) {
	const Variant parsed = p_file_text.strip_edges().is_empty() ? Variant(Dictionary()) : JSON::parse_string(p_file_text);
	if (parsed.get_type() != Variant::DICTIONARY) {
		return String();
	}
	Dictionary file = parsed;
	Dictionary entry;
	if (!p_snippet.group.is_empty()) {
		entry["group"] = p_snippet.group;
	}
	if (!p_snippet.description.is_empty()) {
		entry["description"] = p_snippet.description;
	}
	Array lines;
	for (const String &line : p_snippet.body.split("\n")) {
		lines.push_back(line);
	}
	entry["body"] = lines;
	file[p_snippet.name] = entry;
	return JSON::stringify(file, "\t");
}

CodeSnippetResult CodeSnippets::expand(const CodeSnippet &p_snippet, const CodeSnippetContext &p_context) {
	return Expander(p_snippet, p_context).run();
}

String CodeSnippets::dedent(const String &p_text, const String &p_indent, const String &p_indent_unit) {
	Vector<String> lines = p_text.split("\n");
	for (String &line : lines) {
		if (line.begins_with(p_indent)) {
			line = line.substr(p_indent.length());
		}
		String tabs;
		while (!p_indent_unit.is_empty() && line.begins_with(p_indent_unit)) {
			line = line.substr(p_indent_unit.length());
			tabs += "\t";
		}
		line = tabs + line;
	}
	return String("\n").join(lines);
}

Point2i CodeSnippets::get_position(const String &p_text, int p_index) {
	Point2i position;
	for (int i = 0; i < p_index && i < p_text.length(); i++) {
		if (p_text[i] == '\n') {
			position.x = 0;
			position.y++;
		} else {
			position.x++;
		}
	}
	return position;
}
