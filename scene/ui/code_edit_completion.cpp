/**************************************************************************/
/*  code_edit_completion.cpp                                              */

#include "scene/ui/code_edit.h"
#include "systems/display/accessibility_system.h"

namespace {
// Runs of matched characters inside an option's display text, as (start, length).
using MatchSegments = Vector<Pair<int, int>>;

// Display texts of this length or more try fewer positions per typed character.
constexpr int LONG_TARGET_LENGTH = 50;

char32_t last_char_of(const String &in_text) {
	return in_text[in_text.length() - 1];
}

// Grows each partial arrangement by the next typed character. A long target only tries the first
// occurrence of that character, and does not start a new segment when the last one can grow.
Vector<MatchSegments> extend_match_arrangements(const Vector<MatchSegments> &in_partial, const String &in_target, char32_t in_next, int in_typed_index) {
	const bool is_long = in_target.length() >= LONG_TARGET_LENGTH;
	Vector<int> starts;
	if (is_long) {
		starts.push_back(in_target.find_char(in_next));
	} else {
		for (int i = in_typed_index; i < in_target.length(); i++) {
			if (in_target[i] == in_next) {
				starts.push_back(i);
			}
		}
	}

	Vector<MatchSegments> extended;
	for (const MatchSegments &partial : in_partial) {
		const Pair<int, int> &last = partial[partial.size() - 1];
		const int next_free = last.first + last.second;
		if (in_target[next_free] == in_next) {
			MatchSegments grown = partial;
			grown.write[grown.size() - 1].second++;
			extended.push_back(grown);
			if (is_long) {
				continue;
			}
		}
		for (const int start : starts) {
			if (start > next_free) {
				MatchSegments split = partial;
				split.push_back(Pair<int, int>(start, 1));
				extended.push_back(split);
			}
		}
	}
	return extended;
}

// Lists the ways the typed characters appear in order inside the target. Both strings are lowercase.
Vector<MatchSegments> list_match_arrangements(const String &in_target, const String &in_typed) {
	Vector<MatchSegments> arrangements;
	for (int i = 0; i < in_target.length(); i++) {
		if (in_target[i] == in_typed[0]) {
			MatchSegments single;
			single.push_back(Pair<int, int>(i, 1));
			arrangements.push_back(single);
		}
	}
	for (int typed_index = 1; typed_index < in_typed.length() && !arrangements.is_empty(); typed_index++) {
		arrangements = extend_match_arrangements(arrangements, in_target, in_typed[typed_index], typed_index);
	}
	return arrangements;
}

// Counts matched characters whose case differs from what was typed.
int count_case_differences(const String &in_display, const MatchSegments &in_matches, const String &in_typed) {
	int differences = 0;
	int typed_index = 0;
	for (const Pair<int, int> &segment : in_matches) {
		for (int i = 0; i < segment.second; i++, typed_index++) {
			if (in_display[segment.first + i] != in_typed[typed_index]) {
				differences++;
			}
		}
	}
	return differences;
}

// Walks back from the caret to where the word being typed starts.
int find_word_start(const String &in_line, int in_caret) {
	int start = in_caret;
	while (start > 0 && in_line[start - 1] > 32 && (in_line[start - 1] == '/' || !is_symbol(in_line[start - 1]))) {
		start--;
	}
	return start;
}

// True when the text before a run of spaces ends in a word, as in "func |".
bool is_word_before_spaces(const String &in_line, int in_caret) {
	int last = in_caret - 1;
	while (last > 0 && in_line[last] == ' ') {
		last--;
	}
	return !is_symbol(in_line[last]);
}
} // namespace

TypedArray<int> CodeEdit::CodeCompletionOption::get_option_characteristics(const String &in_base) {
	// The ranking key, compared lexicographically with lower values first: segment count, whether the
	// first segment starts the text, case differences, location, then where the first segment starts.
	// With nothing typed the key is the location alone.
	if (!matches_dirty) {
		return characteristics;
	}
	characteristics.clear();
	matches_dirty = false;
	if (in_base.is_empty()) {
		characteristics.push_back(location);
		return characteristics;
	}
	characteristics.push_back(matches.size());
	characteristics.push_back(matches[0].first == 0 ? 0 : 1);
	characteristics.push_back(count_case_differences(display, matches, in_base));
	characteristics.push_back(location);
	characteristics.push_back(matches[0].first);
	return characteristics;
}

void CodeEdit::CodeCompletionOption::clear_characteristics() {
	characteristics = TypedArray<int>();
}

TypedArray<int> CodeEdit::CodeCompletionOption::get_option_cached_characteristics() const {
	if (matches_dirty) {
		PRINT_WARNING("Characteristics are not up to date.");
	}
	return characteristics;
}

bool CodeEdit::CodeCompletionOption::match_typed_text(const String &in_typed, const String &in_typed_lower) {
	const Vector<MatchSegments> arrangements = list_match_arrangements(display.to_lower(), in_typed_lower);
	if (arrangements.is_empty()) {
		return false;
	}
	matches = arrangements[0];
	matches_dirty = true;
	get_option_characteristics(in_typed);

	// A copy shares its ranking array with this option, so it needs its own before it is ranked.
	CodeCompletionOption challenger = *this;
	challenger.clear_characteristics();
	CodeCompletionOptionCompare ranks_before;
	for (int i = 1; i < arrangements.size(); i++) {
		challenger.matches = arrangements[i];
		challenger.matches_dirty = true;
		challenger.get_option_characteristics(in_typed);
		if (ranks_before(challenger, *this)) {
			*this = challenger;
			challenger.clear_characteristics();
		}
	}
	return true;
}

void CodeEdit::CodeCompletionOption::fit_to_string(bool in_single_quote) {
	if (in_single_quote && display.is_quoted()) {
		display = display.unquote().quote("'");
	}
	// With one character before the opening quote, the display text supplies that character
	// and it stays outside the quotes.
	String prefix;
	if (insert_text.substr(1).is_quoted()) {
		prefix = display.left(1);
		display = display.substr(1);
		insert_text = insert_text.substr(1);
	}
	const String quote = in_single_quote ? "'" : "\"";
	display = prefix + display.unquote().quote(quote);
	insert_text = prefix + insert_text.unquote().quote(quote);
}

Dictionary CodeEdit::CodeCompletionOption::to_dictionary() const {
	Dictionary out;
	out["kind"] = kind;
	out["display_text"] = display;
	out["insert_text"] = insert_text;
	out["font_color"] = font_color;
	out["icon"] = icon;
	out["location"] = location;
	out["default_value"] = default_value;
	return out;
}

CodeEdit::CodeCompletionOption CodeEdit::CodeCompletionOption::from_dictionary(const Variant &in_dictionary) {
	CodeCompletionOption option;
	option.kind = (CodeCompletionKind)(int)in_dictionary.get("kind");
	option.display = in_dictionary.get("display_text");
	option.insert_text = in_dictionary.get("insert_text");
	option.font_color = in_dictionary.get("font_color");
	option.icon = in_dictionary.get("icon");
	option.location = in_dictionary.get("location");
	option.default_value = in_dictionary.get("default_value");
	return option;
}

// Returns true if l should come before r.
bool CodeEdit::CodeCompletionOptionCompare::operator()(const CodeCompletionOption &in_left, const CodeCompletionOption &in_right) const {
	const TypedArray<int> left_key = in_left.get_option_cached_characteristics();
	const TypedArray<int> right_key = in_right.get_option_cached_characteristics();
	if (left_key != right_key) {
		return left_key < right_key;
	}

	// Equal keys mean equal segment counts. An earlier segment wins, then a longer one.
	for (int i = 0; i < in_left.matches.size(); i++) {
		if (in_left.matches[i].first != in_right.matches[i].first) {
			return in_left.matches[i].first < in_right.matches[i].first;
		}
		if (in_left.matches[i].second != in_right.matches[i].second) {
			return in_left.matches[i].second > in_right.matches[i].second;
		}
	}
	return in_left.display.naturalnocasecmp_to(in_right.display) < 0;
}

TypedArray<Dictionary> CodeEdit::get_code_completion_options() const {
	TypedArray<Dictionary> options;
	if (!code_completion_active) {
		return options;
	}
	for (const CodeCompletionOption &option : code_completion_options) {
		options.push_back(option.to_dictionary());
	}
	return options;
}

Dictionary CodeEdit::get_code_completion_option(int in_index) const {
	if (!code_completion_active) {
		return Dictionary();
	}
	RETURN_VALUE_IF_BAD_INDEX(in_index, code_completion_options.size(), Dictionary());
	return code_completion_options[in_index].to_dictionary();
}

real_t CodeEdit::_get_option_width(const CodeCompletionOption &in_option) const {
	if (theme_cache.font.is_null()) {
		return 0;
	}
	// Options with a color value draw a swatch as wide as a line is tall.
	const real_t swatch = in_option.default_value.get_type() == Variant::COLOR ? get_line_height() : 0;
	return _measure_text(in_option.display) + swatch;
}

bool CodeEdit::_has_completion_prefix_before(const String &in_line, int in_column) const {
	if (in_column > 0 && code_completion_prefixes.has(in_line[in_column - 1])) {
		return true;
	}
	// One space is allowed between the prefix and the caret.
	return in_column > 1 && in_line[in_column - 1] == ' ' && code_completion_prefixes.has(in_line[in_column - 2]);
}

bool CodeEdit::_is_completion_blocked(const String &in_line) const {
	const int caret = get_caret_column();
	if (caret == 0) {
		return false;
	}
	// A call that just opened ends completion unless the user forced it.
	if (in_line[caret - 1] == '(' && !code_completion_forced) {
		return true;
	}
	// Right after a closing quote there is nothing left to complete.
	return is_in_string(get_caret_line(), caret) == -1 && is_in_string(get_caret_line(), caret - 1) != -1;
}

int CodeEdit::_find_string_opening_column(int in_delimiter) const {
	if (in_delimiter == -1) {
		return -1;
	}
	const Point2 opening = get_delimiter_start_position(get_caret_line(), get_caret_column());
	return opening.y == get_caret_line() ? int(opening.x) : -1;
}

bool CodeEdit::_read_completion_query(const String &in_line, CompletionQuery &out_query) const {
	if (_is_completion_blocked(in_line)) {
		return false;
	}
	const int caret = get_caret_column();
	out_query.string_delimiter = is_in_string(get_caret_line(), caret);
	const int opening_column = _find_string_opening_column(out_query.string_delimiter);
	out_query.single_quote = opening_column > 0 && delimiters[out_query.string_delimiter].start_key == "'";

	int word_start = caret;
	if (opening_column != -1) {
		// The typed text starts at the opening quote.
		const int key_length = delimiters[out_query.string_delimiter].start_key.length();
		out_query.typed = in_line.substr(opening_column - key_length, caret - opening_column + key_length);
	} else if (caret > 0 && in_line[caret - 1] == ' ') {
		out_query.follows_word = is_word_before_spaces(in_line, caret);
	} else {
		word_start = find_word_start(in_line, caret);
		out_query.typed = in_line.substr(word_start, caret - word_start);
	}
	return out_query.follows_word || !out_query.typed.is_empty() || _has_completion_prefix_before(in_line, word_start);
}

Vector<CodeEdit::CodeCompletionOption> CodeEdit::_match_option_sources(const CompletionQuery &in_query) {
	Vector<CodeCompletionOption> matched;
	const String typed_lower = in_query.typed.to_lower();
	// Quoting and match data are written back to the sources.
	for (CodeCompletionOption &option : code_completion_option_sources) {
		option.matches.clear();
		option.matches_dirty = true;
		if (in_query.string_delimiter != -1) {
			option.fit_to_string(in_query.single_quote);
		}
		if (option.display.is_empty()) {
			continue;
		}
		if (in_query.typed.is_empty()) {
			option.get_option_characteristics(in_query.typed);
		} else if (!option.match_typed_text(in_query.typed, typed_lower)) {
			continue;
		}
		matched.push_back(option);
	}
	return matched;
}

bool CodeEdit::_should_reset_selected_option_for_new_options(const Vector<CodeCompletionOption> &in_new_options) const {
	if (code_completion_current_selected >= in_new_options.size()) {
		return true;
	}
	// Both lists are sorted, so the selection only survives when every row up to it is unchanged.
	const int checked_rows = MIN(code_completion_current_selected + 1, MIN(code_completion_options.size(), in_new_options.size()));
	for (int i = 0; i < checked_rows; i++) {
		if (code_completion_options[i].display != in_new_options[i].display) {
			return true;
		}
	}
	return false;
}

void CodeEdit::_publish_completion_options(const Vector<CodeCompletionOption> &in_options, const String &in_line) {
	if (_should_reset_selected_option_for_new_options(in_options)) {
		code_completion_current_selected = 0;
		code_completion_pan_offset = 0.0f;
	}
	for (const RID &item : code_completion_ac_items) {
		if (item.is_valid()) {
			AccessibilitySystem::get_singleton()->free_element(item);
		}
	}
	code_completion_options = in_options;
	code_completion_ac_items.clear();
	code_completion_ac_items.resize_initialized(in_options.size());

	int widest = 0;
	for (const CodeCompletionOption &option : in_options) {
		widest = MAX(widest, _get_option_width(option));
	}
	code_completion_caret_column = get_caret_column();
	code_completion_line = in_line;
	code_completion_longest_line = MIN(widest, theme_cache.code_completion_max_width * theme_cache.font_size);
	code_completion_force_item_center = -1;
	code_completion_active = true;
	queue_accessibility_update();
	queue_redraw();
}

void CodeEdit::_filter_through_script(const String &in_line) {
	code_completion_base = "";
	TypedArray<Dictionary> offered;
	for (const CodeCompletionOption &source : code_completion_option_sources) {
		offered.push_back(source.to_dictionary());
	}
	TypedArray<Dictionary> kept;
	ORBLIT_VIRTUAL_CALL(_filter_code_completion_candidates, offered, kept);
	if (kept.is_empty()) {
		cancel_code_completion();
		return;
	}
	Vector<CodeCompletionOption> options;
	for (int i = 0; i < kept.size(); i++) {
		options.push_back(CodeCompletionOption::from_dictionary(kept[i]));
	}
	_publish_completion_options(options, in_line);
}

void CodeEdit::_filter_code_completion_candidates_impl() {
	const String line = get_line(get_caret_line());
	RETURN_IF_BAD_INDEX_MSG(get_caret_column(), line.length() + 1, "Caret column exceeds line length.");

	if (ORBLIT_VIRTUAL_IS_OVERRIDDEN(_filter_code_completion_candidates)) {
		_filter_through_script(line);
		return;
	}

	CompletionQuery query;
	if (!_read_completion_query(line, query)) {
		cancel_code_completion();
		return;
	}
	code_completion_base = query.typed;
	if (query.typed.is_numeric()) {
		cancel_code_completion();
		return;
	}

	Vector<CodeCompletionOption> matched = _match_option_sources(query);
	const bool is_exact_match = matched.size() == 1 && query.typed == matched[0].display;
	if (matched.is_empty() || is_exact_match) {
		cancel_code_completion();
		return;
	}
	matched.sort_custom<CodeCompletionOptionCompare>();
	_publish_completion_options(matched, line);
}

void CodeEdit::confirm_code_completion(bool in_replace_arg) {
	if (!is_editable() || !code_completion_active) {
		return;
	}

	if (ORBLIT_VIRTUAL_CALL(_confirm_code_completion, in_replace_arg)) {
		return;
	}

	// A copy, because editing the text can ask for new options while the carets are still being handled.
	const CodeCompletionOption chosen = code_completion_options[code_completion_current_selected];
	// Only the first caret can start the next completion, so a prefix such as '.' opens the list again.
	const char32_t first_caret_last_char = multicaret_edit_ignore_caret(0) ? 0 : last_char_of(chosen.insert_text);

	_complete_at_carets(chosen, in_replace_arg);

	cancel_code_completion();
	if (code_completion_prefixes.has(first_caret_last_char)) {
		request_code_completion();
	}
}

void CodeEdit::_complete_at_carets(const CodeCompletionOption &in_chosen, bool in_replace) {
	EditScope scope(this);
	for (int i = 0; i < get_caret_count(); i++) {
		if (multicaret_edit_ignore_caret(i)) {
			continue;
		}

		if (in_replace) {
			_replace_with_completion(i, in_chosen.insert_text);
		} else {
			_merge_completion_into_text(i, in_chosen.insert_text);
		}
		_settle_brackets_after_completion(i, in_chosen);
	}
}

Point2i CodeEdit::_get_completion_replace_end(int in_line, int in_column) const {
	if (is_in_string(in_line, in_column) != -1) {
		const Point2 string_end = get_delimiter_end_position(in_line, in_column);
		if (string_end.x != -1) {
			return Point2i(int(string_end.x) - 1, int(string_end.y));
		}
	}

	// Outside a string the replaced part runs to the end of the word.
	const String line_text = get_line(in_line);
	int column = in_column;
	while (column < line_text.length() && !is_symbol(line_text[column])) {
		column++;
	}
	return Point2i(column, in_line);
}

void CodeEdit::_replace_with_completion(int in_caret, const String &in_insert_text) {
	const int line = get_caret_line(in_caret);
	const int column = get_caret_column(in_caret);
	const Point2i end = _get_completion_replace_end(line, column);
	remove_text(line, column - code_completion_base.length(), end.y, end.x);
	insert_text_at_caret(in_insert_text, in_caret);
}

void CodeEdit::_merge_completion_into_text(int in_caret, const String &in_insert_text) {
	const int line = get_caret_line(in_caret);
	const int caret_column = get_caret_column(in_caret);
	const String line_text = get_line(line);
	const int base_length = code_completion_base.length();

	// Characters after the caret that already continue the option stay where they are.
	int matched = base_length;
	int end_column = caret_column;
	while (matched < in_insert_text.length() && end_column < line_text.length() && line_text[end_column] == in_insert_text[matched]) {
		matched++;
		end_column++;
	}

	remove_text(line, caret_column - base_length, line, caret_column);
	insert_text_at_caret(in_insert_text.substr(0, base_length), in_caret);
	set_caret_column(end_column, false, in_caret);
	insert_text_at_caret(in_insert_text.substr(matched), in_caret);
}

bool CodeEdit::_is_option_end_after_caret(int in_caret, const CodeCompletionOption &in_option) const {
	const char32_t next_char = get_line(get_caret_line(in_caret))[get_caret_column(in_caret)];
	const char32_t last_inserted = last_char_of(in_option.insert_text);
	const char32_t last_displayed = last_char_of(in_option.display);
	return next_char == last_inserted || next_char == last_displayed;
}

void CodeEdit::_settle_brackets_after_completion(int in_caret, const CodeCompletionOption &in_option) {
	const int line = get_caret_line(in_caret);
	const int column = get_caret_column(in_caret);
	const bool repeats_option_end = _is_option_end_after_caret(in_caret, in_option);

	// An open key ends at the caret, or a close key starts there.
	const int open_pair = column > 0 ? _get_auto_brace_pair_open_at_pos(line, column) : -1;
	const int close_pair = column < get_line(line).length() ? _get_auto_brace_pair_close_at_pos(line, column) : -1;
	if (open_pair == -1 && close_pair == -1) {
		_collapse_pair_around_caret(in_caret);
		return;
	}

	if (has_string_delimiter(String::chr(last_char_of(in_option.insert_text)))) {
		// Strings do not nest like brackets, so a second closing quote is never added.
		if (close_pair != -1 && repeats_option_end) {
			remove_text(line, column, line, column + 1);
		}
	} else if (open_pair != -1) {
		_resolve_open_bracket(in_caret, open_pair, close_pair, repeats_option_end);
	}
}

void CodeEdit::_resolve_open_bracket(int in_caret, int in_open_pair, int in_close_pair, bool in_repeats_option_end) {
	if (in_open_pair != in_close_pair && in_repeats_option_end) {
		const int line = get_caret_line(in_caret);
		const int column = get_caret_column(in_caret);
		remove_text(line, column, line, column + 1);
		return;
	}

	if (auto_brace_completion_enabled) {
		const String close_key = auto_brace_completion_pairs[in_open_pair].close_key;
		insert_text_at_caret(close_key, in_caret);
		set_caret_column(get_caret_column(in_caret) - close_key.length(), in_caret == 0, in_caret);
	}
}

void CodeEdit::_collapse_pair_around_caret(int in_caret) {
	const int line = get_caret_line(in_caret);
	const int column = get_caret_column(in_caret);
	if (column <= 0 || column >= get_line(line).length()) {
		return;
	}

	// The key before the caret closes the pair whose open key follows the caret.
	const int pair = _get_auto_brace_pair_open_at_pos(line, column + 1);
	if (pair == -1 || pair != _get_auto_brace_pair_close_at_pos(line, column - 1)) {
		return;
	}

	remove_text(line, column - 2, line, column);
	const int moved_column = get_caret_column(in_caret);
	const int step = _get_auto_brace_pair_close_at_pos(line, moved_column + 1) != pair ? 1 : 2;
	set_caret_column(moved_column + step, in_caret == 0, in_caret);
}
