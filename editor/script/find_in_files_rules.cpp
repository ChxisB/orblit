/**************************************************************************/
/*  find_in_files_rules.cpp                                               */

#include "find_in_files_rules.h"

#include "core/string/char_utils.h"
#include "core/variant/variant.h"

namespace find_in_files_rules {

static bool stands_alone(const String &p_line, int p_begin, int p_end) {
	const bool open_before = p_begin == 0 || is_symbol(p_line[p_begin - 1]);
	const bool open_after = p_end >= p_line.length() || is_symbol(p_line[p_end]);
	return open_before && open_after;
}

bool find_match(const String &p_line, const Query &p_query, int p_from, Match &r_match) {
	// A rejected word is skipped whole, so a match cannot start inside it.
	for (int from = p_from;; from = r_match.end) {
		const int begin = p_query.match_case ? p_line.find(p_query.pattern, from) : p_line.findn(p_query.pattern, from);
		if (begin < 0) {
			return false;
		}
		r_match = { begin, begin + p_query.pattern.length() };
		if (!p_query.whole_words || stands_alone(p_line, r_match.begin, r_match.end)) {
			return true;
		}
	}
}

bool replace_match(String &r_line, const Query &p_query, const Match &p_match, const String &p_new_text) {
	Match now;
	// A later match is not the one the row showed. Writing over the old
	// columns then would destroy unrelated text.
	if (!find_match(r_line, p_query, p_match.begin, now) || now.begin != p_match.begin || now.end != p_match.end) {
		return false;
	}
	r_line = r_line.left(p_match.begin) + p_new_text + r_line.substr(p_match.end);
	return true;
}

ResultRow make_result_row(const String &p_line, int p_line_number, int p_begin) {
	const String prefix = vformat("%3s: ", p_line_number);
	const String unindented = p_line.strip_edges(true, false);
	// size() counts the terminator, which an emptied string no longer has.
	const int indent = p_line.size() - unindented.size();
	return { prefix + unindented, p_begin - indent + prefix.length() };
}

String preview_row(const ResultRow &p_row, const Match &p_match, const String &p_new_text) {
	const int length = p_match.end - p_match.begin;
	const String head = p_row.text.substr(0, p_row.column);
	const String found = p_row.text.substr(p_row.column, length);
	return head + found + p_new_text + p_row.text.substr(p_row.column + length);
}

static String to_path_wildcard(const String &p_expression) {
	String wildcard = p_expression.replace_char('\\', '/');
	if (wildcard.begins_with("./")) {
		wildcard = "res://" + wildcard.substr(2);
	} else if (wildcard.begins_with(".")) {
		// A bare extension.
		wildcard = "*" + wildcard;
	}
	// Anything else names a file or folder at any depth.
	if (!wildcard.begins_with("*")) {
		wildcard = "*/" + wildcard.trim_prefix("/");
	}
	if (!wildcard.ends_with("*")) {
		wildcard = wildcard.trim_suffix("/") + "/*";
	}
	return wildcard;
}

HashSet<String> parse_wildcards(const String &p_filter) {
	HashSet<String> wildcards;
	for (const String &expression : p_filter.split(",", false)) {
		wildcards.insert(to_path_wildcard(expression));
	}
	return wildcards;
}

bool matches_any(const HashSet<String> &p_wildcards, const String &p_path, bool p_case_sensitive) {
	// The slashes let a pattern for a folder name match its ends too.
	const String bounded = "/" + p_path.replace_char('\\', '/') + "/";
	for (const String &wildcard : p_wildcards) {
		if (p_case_sensitive ? bounded.match(wildcard) : bounded.matchn(wildcard)) {
			return true;
		}
	}
	return false;
}

String mark_for_lookup(Vector<String> p_lines, int p_line_index, int p_column) {
	p_lines.write[p_line_index] = p_lines[p_line_index].insert(p_column, String::chr(0xFFFF));
	return String("\n").join(p_lines);
}

bool names_same_symbol(const EditorLanguage::LookupResult &p_a, const EditorLanguage::LookupResult &p_b) {
	const bool same_member = p_a.type == p_b.type && p_a.class_name == p_b.class_name && p_a.class_member == p_b.class_member;
	const bool same_value = p_a.doc_type == p_b.doc_type && p_a.enumeration == p_b.enumeration && p_a.is_bitfield == p_b.is_bitfield && p_a.value == p_b.value;
	return same_member && same_value && p_a.script_path == p_b.script_path && p_a.location == p_b.location;
}

} // namespace find_in_files_rules
