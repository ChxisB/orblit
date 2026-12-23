/**************************************************************************/
/*  find_in_files_rules.h                                                 */

#pragma once

#include "core/containers/hash_set.h"
#include "core/object/editor_language.h"
#include "core/string/ustring.h"

// What Find in Files decides about text, apart from the dock that shows it.
namespace find_in_files_rules {

struct Query {
	String pattern;
	bool match_case = false;
	bool whole_words = false;
};

// Columns of one match, the end excluded.
struct Match {
	int begin = 0;
	int end = 0;
};

// A match as a result row shows it: the line number, then the line without
// its indent. The column is where the match starts inside that text.
struct ResultRow {
	String text;
	int column = 0;
};

// Finds the first match that starts at or after the column.
[[nodiscard]] bool find_match(const String &p_line, const Query &p_query, int p_from, Match &r_match);

// Replaces the match found earlier, unless the line has changed under it.
bool replace_match(String &r_line, const Query &p_query, const Match &p_match, const String &p_new_text);

[[nodiscard]] ResultRow make_result_row(const String &p_line, int p_line_number, int p_begin);

// The row text with the replacement written behind the text it takes over from.
[[nodiscard]] String preview_row(const ResultRow &p_row, const Match &p_match, const String &p_new_text);

// Splits a comma separated filter into patterns that match whole res:// paths.
[[nodiscard]] HashSet<String> parse_wildcards(const String &p_filter);

[[nodiscard]] bool matches_any(const HashSet<String> &p_wildcards, const String &p_path, bool p_case_sensitive);

// Source code with the mark that tells a language which name to look up.
[[nodiscard]] String mark_for_lookup(Vector<String> p_lines, int p_line_index, int p_column);

[[nodiscard]] bool names_same_symbol(const EditorLanguage::LookupResult &p_a, const EditorLanguage::LookupResult &p_b);

} // namespace find_in_files_rules
