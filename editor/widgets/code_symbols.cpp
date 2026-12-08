/**************************************************************************/
/*  code_symbols.cpp                                                      */

#include "code_symbols.h"

#include "core/math/math_funcs.h"
#include "core/string/char_utils.h"

namespace {

bool _is_name_char(char32_t p_char) {
	return is_ascii_identifier_char(p_char) || p_char == ':' || p_char == '~';
}

// The name, with any "::" parts, that ends p_text once trailing spaces are dropped.
String _trailing_name(const String &p_text) {
	int end = p_text.length();
	while (end > 0 && is_whitespace(p_text[end - 1])) {
		end--;
	}
	int start = end;
	while (start > 0 && _is_name_char(p_text[start - 1])) {
		start--;
	}
	return p_text.substr(start, end - start);
}

String _function_name(const String &p_header) {
	static const Vector<String> not_functions = { "if", "for", "while", "switch", "catch", "return", "sizeof" };
	const int open = p_header.find_char('(');
	if (open < 0 || p_header.rfind_char(')') < open) {
		return String();
	}
	const String name = _trailing_name(p_header.substr(0, open));
	return not_functions.has(name) ? String() : name;
}

// The index of the first whole-word match, or -1.
int _find_word(const String &p_text, const String &p_word) {
	for (int at = p_text.find(p_word); at >= 0; at = p_text.find(p_word, at + 1)) {
		const int after = at + p_word.length();
		const bool starts = at == 0 || !is_ascii_identifier_char(p_text[at - 1]);
		const bool ends = after >= p_text.length() || !is_ascii_identifier_char(p_text[after]);
		if (starts && ends) {
			return at;
		}
	}
	return -1;
}

// Drops every <...> group so template arguments are not read as names.
String _strip_angles(const String &p_text) {
	String out;
	int depth = 0;
	for (int i = 0; i < p_text.length(); i++) {
		const char32_t c = p_text[i];
		if (c == '<') {
			depth++;
		} else if (c == '>' && depth > 0) {
			depth--;
		} else if (depth == 0) {
			out += c;
		}
	}
	return out;
}

// Cuts the text at the single colon that starts a base list.
String _before_base_list(const String &p_text) {
	for (int i = 0; i < p_text.length(); i++) {
		const bool lone = (i == 0 || p_text[i - 1] != ':') && (i + 1 >= p_text.length() || p_text[i + 1] != ':');
		if (p_text[i] == ':' && lone) {
			return p_text.substr(0, i);
		}
	}
	return p_text;
}

String _type_name(const String &p_header) {
	static const char *keywords[] = { "class", "struct", "namespace", "union", "enum" };
	int keyword_end = -1;
	for (const char *keyword : keywords) {
		const int at = _find_word(p_header, keyword);
		const int end = at + String(keyword).length();
		if (at >= 0 && (keyword_end < 0 || end < keyword_end)) {
			keyword_end = end;
		}
	}
	if (keyword_end < 0) {
		return String();
	}
	String rest = _before_base_list(p_header.substr(keyword_end)).strip_edges();
	if (rest.ends_with(" final")) {
		rest = rest.substr(0, rest.length() - 6);
	}
	return _trailing_name(rest);
}

String _name_of(const String &p_header) {
	const String header = _strip_angles(p_header.replace("\n", " ").replace("\t", " ").replace("\r", " "));
	return header.find_char('(') >= 0 ? _function_name(header) : _type_name(header);
}

// Reads the text once and keeps a stack of the open braces.
class SymbolScanner {
	const String &text;
	const int length;
	int pos = 0;
	int line = 0;
	bool line_start = true;
	// The code since the last brace or semicolon. A block takes its name from it.
	String header;
	int header_line = 0;
	// One entry per open brace: its symbol index, or -1 when the block has no name.
	Vector<int> open;
	Vector<CodeSymbol> symbols;

	char32_t _at(int p_pos) const { return p_pos < length ? text[p_pos] : 0; }

	void _push_header(char32_t p_char) {
		if (header.is_empty() && is_whitespace(p_char)) {
			return;
		}
		if (header.is_empty()) {
			header_line = line;
		}
		header += p_char;
	}

	void _skip_line_comment() {
		while (pos < length && text[pos] != '\n') {
			pos++;
		}
		_push_header(' ');
	}

	void _skip_block_comment() {
		const int end = text.find("*/", pos + 2);
		const int stop = end < 0 ? length : end + 2;
		line += text.count("\n", pos, stop);
		pos = stop;
		_push_header(' ');
	}

	// A literal ends at its closing quote or at the end of the line.
	void _skip_literal(char32_t p_quote) {
		pos++;
		while (pos < length && text[pos] != p_quote && text[pos] != '\n') {
			pos += text[pos] == '\\' ? 2 : 1;
		}
		if (pos < length && text[pos] == p_quote) {
			pos++;
		}
		_push_header(' ');
	}

	// A directive runs to the end of its line, or past a trailing backslash.
	void _skip_directive() {
		while (pos < length && text[pos] != '\n') {
			if (text[pos] == '\\' && _at(pos + 1) == '\n') {
				line++;
				pos++;
			}
			pos++;
		}
	}

	bool _skip_non_code(char32_t p_char) {
		const char32_t next = _at(pos + 1);
		if (p_char == '/' && next == '/') {
			_skip_line_comment();
		} else if (p_char == '/' && next == '*') {
			_skip_block_comment();
		} else if (p_char == '"' || p_char == '\'') {
			_skip_literal(p_char);
		} else if (p_char == '#' && line_start) {
			_skip_directive();
		} else {
			return false;
		}
		return true;
	}

	int _get_enclosing() const {
		for (int i = open.size() - 1; i >= 0; i--) {
			if (open[i] >= 0) {
				return open[i];
			}
		}
		return -1;
	}

	void _open_block() {
		const String name = _name_of(header);
		int index = -1;
		if (!name.is_empty()) {
			CodeSymbol symbol;
			symbol.name = name;
			symbol.line = header_line + header.substr(0, MAX(0, header.find(name))).count("\n");
			symbol.end_line = line;
			symbol.parent = _get_enclosing();
			index = symbols.size();
			symbols.push_back(symbol);
		}
		open.push_back(index);
		header = String();
	}

	void _close_block() {
		if (!open.is_empty()) {
			const int index = open[open.size() - 1];
			if (index >= 0) {
				symbols.write[index].end_line = line;
			}
			open.remove_at(open.size() - 1);
		}
		header = String();
	}

	void _read_code(char32_t p_char) {
		if (p_char == '\n') {
			line++;
			line_start = true;
		} else if (!is_whitespace(p_char)) {
			line_start = false;
		}
		if (p_char == '{') {
			_open_block();
		} else if (p_char == '}') {
			_close_block();
		} else if (p_char == ';') {
			header = String();
		} else {
			_push_header(p_char);
		}
		pos++;
	}

public:
	Vector<CodeSymbol> run() {
		while (pos < length) {
			if (!_skip_non_code(text[pos])) {
				_read_code(text[pos]);
			}
		}
		for (const int index : open) {
			if (index >= 0) {
				symbols.write[index].end_line = line;
			}
		}
		return symbols;
	}

	explicit SymbolScanner(const String &p_text) :
			text(p_text), length(p_text.length()) {}
};

} // namespace

Vector<CodeSymbol> CodeSymbols::scan(const String &p_text) {
	return SymbolScanner(p_text).run();
}

Vector<int> CodeSymbols::get_chain(const Vector<CodeSymbol> &p_symbols, int p_line) {
	int innermost = -1;
	for (int i = 0; i < p_symbols.size() && p_symbols[i].line <= p_line; i++) {
		if (p_line <= p_symbols[i].end_line) {
			innermost = i;
		}
	}
	Vector<int> chain;
	for (int i = innermost; i >= 0; i = p_symbols[i].parent) {
		chain.insert(0, i);
	}
	return chain;
}
