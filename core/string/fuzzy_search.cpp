/**************************************************************************/
/*  fuzzy_search.cpp                                                      */

#include "fuzzy_search.h"

#include "core/object/class_registry.h"
#include "core/variant/typed_array.h"

static const String boundary_chars = "/\\-_. ";

static bool _is_valid_interval(const Vector2i &in_interval) {
	// Empty intervals are represented as (-1, -1).
	return in_interval.x >= 0 && in_interval.y >= in_interval.x;
}

static Vector2i _extend_interval(const Vector2i &in_a_arg, const Vector2i &in_b_arg) {
	if (!_is_valid_interval(in_a_arg)) {
		return in_b_arg;
	}
	if (!_is_valid_interval(in_b_arg)) {
		return in_a_arg;
	}
	return Vector2i(MIN(in_a_arg.x, in_b_arg.x), MAX(in_a_arg.y, in_b_arg.y));
}

static bool _is_word_boundary(const String &in_str, int in_index) {
	if (in_index == -1 || in_index == in_str.length()) {
		return true;
	}
	return boundary_chars.find_char(in_str[in_index]) != -1;
}

bool FuzzySearchToken::try_exact_match(FuzzyTokenMatch &in_match, const String &in_target, int in_offset_arg) const {
	in_match.token_idx = idx;
	in_match.token_length = string.length();
	int match_idx = in_target.find(string, in_offset_arg);
	if (match_idx == -1) {
		return false;
	}
	in_match.add_substring(match_idx, string.length());
	return true;
}

bool FuzzySearchToken::try_fuzzy_match(FuzzyTokenMatch &in_match, const String &in_target, int in_offset_arg, int in_miss_budget) const {
	in_match.token_idx = idx;
	in_match.token_length = string.length();
	int run_start = -1;
	int run_len = 0;

	// Search for the subsequence string in in_target starting from in_offset_arg, recording each substring for
	// later scoring and display.
	for (int i = 0; i < string.length(); i++) {
		int new_offset = in_target.find_char(string[i], in_offset_arg);
		if (new_offset < 0) {
			in_miss_budget--;
			if (in_miss_budget < 0) {
				return false;
			}
		} else {
			if (run_start == -1 || in_offset_arg != new_offset) {
				if (run_start != -1) {
					in_match.add_substring(run_start, run_len);
				}
				run_start = new_offset;
				run_len = 1;
			} else {
				run_len += 1;
			}
			in_offset_arg = new_offset + 1;
		}
	}

	if (run_start != -1) {
		in_match.add_substring(run_start, run_len);
	}

	return true;
}

void FuzzyTokenMatch::add_substring(int in_substring_start, int in_substring_length) {
	substrings.append(Vector2i(in_substring_start, in_substring_length));
	matched_length += in_substring_length;
	Vector2i substring_interval = { in_substring_start, in_substring_start + in_substring_length - 1 };
	interval = _extend_interval(interval, substring_interval);
}

bool FuzzyTokenMatch::intersects(const Vector2i &in_other_interval) const {
	if (!_is_valid_interval(interval) || !_is_valid_interval(in_other_interval)) {
		return false;
	}
	return interval.y >= in_other_interval.x && interval.x <= in_other_interval.y;
}

bool FuzzySearchMatch::_can_add_token_match(const FuzzyTokenMatch &in_match) const {
	if (in_match.get_miss_count() > miss_budget) {
		return false;
	}

	if (in_match.intersects(match_interval)) {
		if (token_matches.size() == 1) {
			return false;
		}
		for (const FuzzyTokenMatch &existing_match : token_matches) {
			if (existing_match.intersects(in_match.interval)) {
				return false;
			}
		}
	}

	return true;
}

bool FuzzyTokenMatch::is_case_insensitive(const String &in_original, const String &in_adjusted) const {
	for (const Vector2i &substr : substrings) {
		const int end = substr.x + substr.y;
		for (int i = substr.x; i < end; i++) {
			if (in_original[i] != in_adjusted[i]) {
				return true;
			}
		}
	}
	return false;
}

void FuzzySearchMatch::_score_token_match(FuzzyTokenMatch &in_match, bool in_case_insensitive) const {
	// This can always be tweaked more. The intuition is that exact matches should almost always
	// be prioritized over broken up matches, and other criteria more or less act as tie breakers.

	in_match.score = -20 * in_match.get_miss_count() - (in_case_insensitive ? 3 : 0);

	for (const Vector2i &substring : in_match.substrings) {
		// Score longer substrings higher than short substrings
		int substring_score = substring.y * substring.y;
		// Score matches in the filename higher than those earlier in the path
		if (substring.x > dir_index) {
			substring_score *= 2;
		}
		// Score matches on a word boundary higher than matches within a word
		if (_is_word_boundary(target, substring.x - 1) || _is_word_boundary(target, substring.x + substring.y)) {
			substring_score += 4;
		}
		// Score matches on filename start higher than matches later in filename
		if (substring.x - 1 == dir_index) {
			substring_score += 4;
		}
		// Score exact query matches higher than non-compact subsequence matches
		if (substring.y == in_match.token_length) {
			substring_score += 100;
		}
		in_match.score += substring_score;
	}
}

void FuzzySearchMatch::_maybe_apply_token_order_score_bonus() {
	// This adds a small bonus to results which match tokens in the same order they appear in the query.
	if (token_matches.is_empty()) {
		return;
	}

	int *token_range_starts = (int *)alloca(sizeof(int) * token_matches.size());

	for (const FuzzyTokenMatch &match : token_matches) {
		token_range_starts[match.token_idx] = match.interval.x;
	}

	for (int i = 1; i < token_matches.size(); i++) {
		// Individual tokens can match without a range if the missed-character budget allows for it. If
		// the i'th token matches in this manner, skip ahead so we check neither (i-1, i) nor (i, i+1).
		// It's safe that this skips i=0 since any valid start will be > -1.
		if (token_range_starts[i] == -1) {
			i++;
			continue;
		}
		if (token_range_starts[i - 1] > token_range_starts[i]) {
			return;
		}
	}

	score += 1;
}

void FuzzySearchMatch::_add_token_match(const FuzzyTokenMatch &in_match) {
	score += in_match.score;
	match_interval = _extend_interval(match_interval, in_match.interval);
	miss_budget -= in_match.get_miss_count();
	token_matches.append(in_match);
}

void FuzzySearchMatch::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_target", "target"), &FuzzySearchMatch::set_target);
	ClassRegistry::bind_method(D_METHOD("get_target"), &FuzzySearchMatch::get_target);

	ClassRegistry::bind_method(D_METHOD("set_score", "score"), &FuzzySearchMatch::set_score);
	ClassRegistry::bind_method(D_METHOD("get_score"), &FuzzySearchMatch::get_score);

	ClassRegistry::bind_method(D_METHOD("set_original_index", "original_index"), &FuzzySearchMatch::set_original_index);
	ClassRegistry::bind_method(D_METHOD("get_original_index"), &FuzzySearchMatch::get_original_index);

	ClassRegistry::bind_method(D_METHOD("get_matched_substrings"), &FuzzySearchMatch::get_matched_substrings);

	ADD_PROPERTY(PropertyInfo(Variant::STRING, "target"), "set_target", "get_target");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "score"), "set_score", "get_score");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "original_index"), "set_original_index", "get_original_index");
}

TypedArray<Vector2i> FuzzySearchMatch::get_matched_substrings() const {
	TypedArray<Vector2i> substrings;
	for (const FuzzyTokenMatch &match : token_matches) {
		for (const Vector2i &substring : match.substrings) {
			substrings.append(substring);
		}
	}
	return substrings;
}

static void remove_low_scores(Vector<Ref<FuzzySearchMatch>> &in_results, float in_cull_score) {
	// Removes all results with score < in_cull_score in-place.
	int i = 0;
	int j = in_results.size() - 1;
	Ref<FuzzySearchMatch> *results = in_results.ptrw();

	while (true) {
		// Advances i to an element to remove and j to an element to keep.
		while (j >= i && results[j]->get_score() < in_cull_score) {
			j--;
		}
		while (i < j && results[i]->get_score() >= in_cull_score) {
			i++;
		}
		if (i >= j) {
			break;
		}
		results[i++] = results[j--];
	}

	in_results.resize(j + 1);
}

Vector<FuzzySearchToken> FuzzySearch::_get_tokens(const String &in_query) const {
	Vector<FuzzySearchToken> tokens;

	for (const String &string : in_query.split(" ", false)) {
		tokens.append({
				static_cast<int>(tokens.size()),
				case_sensitive ? string : string.to_lower(),
		});
	}

	struct TokenComparator {
		bool operator()(const FuzzySearchToken &in_left_arg, const FuzzySearchToken &in_right_arg) const {
			if (in_left_arg.string.length() == in_right_arg.string.length()) {
				return in_left_arg.idx < in_right_arg.idx;
			}
			return in_left_arg.string.length() > in_right_arg.string.length();
		}
	};

	// Prioritize matching longer tokens before shorter ones since match overlaps are not accepted.
	tokens.sort_custom<TokenComparator>();
	return tokens;
}

void FuzzySearch::_sort_and_filter(Vector<Ref<FuzzySearchMatch>> &in_results) const {
	if (in_results.is_empty()) {
		return;
	}

	if (filter_low_scores) {
		float avg_score = 0;
		float max_score = 0;

		for (const Ref<FuzzySearchMatch> &result : in_results) {
			avg_score += result->get_score();
			max_score = MAX(max_score, result->get_score());
		}

		avg_score /= in_results.size();
		float cull_score = MIN(filter_cutoff, Math::lerp(avg_score, max_score, filter_factor));
		remove_low_scores(in_results, cull_score);
	}

	struct FuzzySearchResultComparator {
		bool operator()(const Ref<FuzzySearchMatch> &in_lhs, const Ref<FuzzySearchMatch> &in_rhs) const {
			// Sort on (score, length, alphanumeric) to ensure consistent ordering.
			if (in_lhs->score == in_rhs->score) {
				if (in_lhs->target.length() == in_rhs->target.length()) {
					return in_lhs->target < in_rhs->target;
				}
				return in_lhs->target.length() < in_rhs->target.length();
			}
			return in_lhs->score > in_rhs->score;
		}
	};

	SortArray<Ref<FuzzySearchMatch>, FuzzySearchResultComparator> sorter;

	if (in_results.size() > max_results) {
		sorter.partial_sort(0, in_results.size(), max_results, in_results.ptrw());
		in_results.resize(max_results);
	} else {
		sorter.sort(in_results.ptrw(), in_results.size());
	}
}

void FuzzySearch::set_case_sensitive(bool in_case_sensitive) {
	case_sensitive = in_case_sensitive;
}

bool FuzzySearch::_search_tokens(const Vector<FuzzySearchToken> &in_tokens, const String &in_target, Ref<FuzzySearchMatch> &out_result) const {
	out_result->target = in_target;
	out_result->dir_index = in_target.rfind_char('/');
	out_result->miss_budget = max_misses;
	out_result->token_matches.reserve(in_tokens.size());

	String adjusted_target = case_sensitive ? in_target : in_target.to_lower();

	// For each token, eagerly generate subsequences starting from index 0 and keep the best scoring one
	// which does not conflict with prior token matches. This is not ensured to find the highest scoring
	// combination of matches, or necessarily the highest scoring single subsequence, as it only considers
	// eager subsequences for a given index, and likewise eagerly finds matches for each token in sequence.
	for (const FuzzySearchToken &token : in_tokens) {
		FuzzyTokenMatch best_match;
		int offset = start_offset;

		while (true) {
			FuzzyTokenMatch match;
			if (exact_token_matches) {
				if (!token.try_exact_match(match, adjusted_target, offset)) {
					break;
				}
			} else {
				if (!token.try_fuzzy_match(match, adjusted_target, offset, out_result->miss_budget)) {
					break;
				}
			}
			if (out_result->_can_add_token_match(match)) {
				out_result->_score_token_match(match, match.is_case_insensitive(in_target, adjusted_target));
				if (best_match.token_idx == -1 || best_match.score < match.score) {
					best_match = match;
				}
			}
			if (_is_valid_interval(match.interval)) {
				offset = match.interval.x + 1;
			} else {
				break;
			}
		}

		if (best_match.token_idx == -1) {
			return false;
		}

		out_result->_add_token_match(best_match);
	}

	if (out_result->match_interval.x == -1) {
		// Reject matches which rely entirely on misses.
		return false;
	}

	out_result->_maybe_apply_token_order_score_bonus();
	return true;
}

Ref<FuzzySearchMatch> FuzzySearch::search(const String &in_query, const String &in_target) const {
	Ref<FuzzySearchMatch> result;
	result.instantiate();
	if (_search_tokens(_get_tokens(in_query), in_target, result)) {
		return result;
	}
	return nullptr;
}

Vector<Ref<FuzzySearchMatch>> FuzzySearch::search_all(const String &in_query, const PackedStringArray &in_targets) const {
	Vector<Ref<FuzzySearchMatch>> results;
	const Vector<FuzzySearchToken> tokens = _get_tokens(in_query);

	for (int i = 0; i < in_targets.size(); i++) {
		Ref<FuzzySearchMatch> result;
		result.instantiate();
		result->original_index = i;
		if (_search_tokens(tokens, in_targets[i], result)) {
			results.append(result);
		}
	}

	_sort_and_filter(results);
	return results;
}

TypedArray<FuzzySearchMatch> FuzzySearch::_search_all_bind(const String &in_query, const PackedStringArray &in_targets) const {
	Vector<Ref<FuzzySearchMatch>> results = search_all(in_query, in_targets);
	TypedArray<FuzzySearchMatch> wrapped_results;
	wrapped_results.reserve(results.size());
	for (Ref<FuzzySearchMatch> &result : results) {
		wrapped_results.append(result);
	}

	return wrapped_results;
}

void FuzzySearch::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_start_offset", "start_offset"), &FuzzySearch::set_start_offset);
	ClassRegistry::bind_method(D_METHOD("get_start_offset"), &FuzzySearch::get_start_offset);

	ClassRegistry::bind_method(D_METHOD("set_max_results", "max_results"), &FuzzySearch::set_max_results);
	ClassRegistry::bind_method(D_METHOD("get_max_results"), &FuzzySearch::get_max_results);

	ClassRegistry::bind_method(D_METHOD("set_max_misses", "max_misses"), &FuzzySearch::set_max_misses);
	ClassRegistry::bind_method(D_METHOD("get_max_misses"), &FuzzySearch::get_max_misses);

	ClassRegistry::bind_method(D_METHOD("set_use_exact_tokens", "use_exact_tokens"), &FuzzySearch::set_use_exact_tokens);
	ClassRegistry::bind_method(D_METHOD("get_use_exact_tokens"), &FuzzySearch::get_use_exact_tokens);

	ClassRegistry::bind_method(D_METHOD("set_case_sensitive", "case_sensitive"), &FuzzySearch::set_case_sensitive);
	ClassRegistry::bind_method(D_METHOD("get_case_sensitive"), &FuzzySearch::get_case_sensitive);

	ClassRegistry::bind_method(D_METHOD("set_filter_low_scores", "filter_low_scores"), &FuzzySearch::set_filter_low_scores);
	ClassRegistry::bind_method(D_METHOD("get_filter_low_scores"), &FuzzySearch::get_filter_low_scores);

	ClassRegistry::bind_method(D_METHOD("set_filter_factor", "filter_factor"), &FuzzySearch::set_filter_factor);
	ClassRegistry::bind_method(D_METHOD("get_filter_factor"), &FuzzySearch::get_filter_factor);

	ClassRegistry::bind_method(D_METHOD("set_filter_cutoff", "filter_cutoff"), &FuzzySearch::set_filter_cutoff);
	ClassRegistry::bind_method(D_METHOD("get_filter_cutoff"), &FuzzySearch::get_filter_cutoff);

	ClassRegistry::bind_method(D_METHOD("search", "query", "target"), &FuzzySearch::search);
	ClassRegistry::bind_method(D_METHOD("search_all", "query", "targets"), &FuzzySearch::_search_all_bind);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "start_offset"), "set_start_offset", "get_start_offset");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "max_results"), "set_max_results", "get_max_results");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "max_misses"), "set_max_misses", "get_max_misses");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "use_exact_tokens"), "set_use_exact_tokens", "get_use_exact_tokens");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "case_sensitive"), "set_case_sensitive", "get_case_sensitive");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "filter_low_scores"), "set_filter_low_scores", "get_filter_low_scores");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "filter_factor"), "set_filter_factor", "get_filter_factor");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "filter_cutoff"), "set_filter_cutoff", "get_filter_cutoff");
}
