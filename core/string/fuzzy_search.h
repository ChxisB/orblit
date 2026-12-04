/**************************************************************************/
/*  fuzzy_search.h                                                        */

#pragma once

#include "core/object/ref_counted.h"
#include "core/variant/variant.h"

class FuzzyTokenMatch;

struct FuzzySearchToken {
	int idx = -1;
	String string;

	bool try_exact_match(FuzzyTokenMatch &in_match, const String &in_target, int in_offset_arg) const;
	bool try_fuzzy_match(FuzzyTokenMatch &in_match, const String &in_target, int in_offset_arg, int in_miss_budget) const;
};

class FuzzyTokenMatch {
	friend struct FuzzySearchToken;
	friend class FuzzySearchMatch;
	friend class FuzzySearch;

	int matched_length = 0;
	int token_length = 0;
	int token_idx = -1;
	Vector2i interval = Vector2i(-1, -1); // x and y are both inclusive indices.

	void add_substring(int in_substring_start, int in_substring_length);
	bool intersects(const Vector2i &in_other_interval) const;
	bool is_case_insensitive(const String &in_original, const String &in_adjusted) const;
	int get_miss_count() const { return token_length - matched_length; }

public:
	int score = 0;
	Vector<Vector2i> substrings; // x is start index, y is length.
};

class FuzzySearchMatch : public RefCounted {
	ORBLIT_CLASS(FuzzySearchMatch, RefCounted)

	friend class FuzzySearch;

	String target;
	int score = 0;
	int original_index = -1;
	int dir_index = -1;
	Vector<FuzzyTokenMatch> token_matches;
	int miss_budget = 0;
	Vector2i match_interval = Vector2i(-1, -1);

	bool _can_add_token_match(const FuzzyTokenMatch &in_match) const;
	void _score_token_match(FuzzyTokenMatch &in_match, bool in_case_insensitive) const;
	void _add_token_match(const FuzzyTokenMatch &in_match);
	void _maybe_apply_token_order_score_bonus();

protected:
	static void register_members();

public:
	void set_target(const String &in_target) { target = in_target; }
	String get_target() const { return target; }

	void set_score(int in_score) { score = in_score; }
	int get_score() const { return score; }

	void set_original_index(int in_original_index) { original_index = in_original_index; }
	int get_original_index() const { return original_index; }

	void set_dir_index(int in_dir_index) { dir_index = in_dir_index; }
	int get_dir_index() const { return dir_index; }

	Vector<FuzzyTokenMatch> get_token_matches() { return token_matches; }

	TypedArray<Vector2i> get_matched_substrings() const;
};

class FuzzySearch : public RefCounted {
	ORBLIT_CLASS(FuzzySearch, RefCounted)

	int start_offset = 0;
	int max_results = 100;
	int max_misses = 2;
	bool exact_token_matches = false;
	bool case_sensitive = false;
	bool filter_low_scores = true;
	float filter_factor = 0.1f;
	float filter_cutoff = 30.0f;

	Vector<FuzzySearchToken> _get_tokens(const String &in_query) const;
	void _sort_and_filter(Vector<Ref<FuzzySearchMatch>> &in_results) const;
	bool _search_tokens(const Vector<FuzzySearchToken> &in_tokens, const String &in_target, Ref<FuzzySearchMatch> &out_result) const;
	TypedArray<FuzzySearchMatch> _search_all_bind(const String &in_query, const PackedStringArray &in_targets) const;

protected:
	static void register_members();

public:
	void set_start_offset(int in_offset_arg) {
		RETURN_IF(in_offset_arg < 0);
		start_offset = in_offset_arg;
	}
	int get_start_offset() const { return start_offset; }

	void set_max_results(int in_max_results) {
		RETURN_IF(in_max_results <= 0);
		max_results = in_max_results;
	}
	int get_max_results() const { return max_results; }

	void set_max_misses(int in_max_misses) {
		RETURN_IF(in_max_misses < 0);
		max_misses = in_max_misses;
	}
	int get_max_misses() const { return max_misses; }

	void set_use_exact_tokens(bool in_use_exact_tokens) { exact_token_matches = in_use_exact_tokens; }
	bool get_use_exact_tokens() const { return exact_token_matches; }

	void set_case_sensitive(bool in_case_sensitive);
	bool get_case_sensitive() const { return case_sensitive; }

	void set_filter_low_scores(bool in_filter_low_scores) { filter_low_scores = in_filter_low_scores; }
	bool get_filter_low_scores() const { return filter_low_scores; }

	void set_filter_factor(float in_filter_factor) {
		RETURN_IF_MSG(in_filter_factor < 0.0f || in_filter_factor > 1.0f, "filter_factor should be in the range [0, 1]");
		filter_factor = in_filter_factor;
	}
	float get_filter_factor() const { return filter_factor; }

	void set_filter_cutoff(float in_filter_cutoff) { filter_cutoff = in_filter_cutoff; }
	float get_filter_cutoff() const { return filter_cutoff; }

	Ref<FuzzySearchMatch> search(const String &in_query, const String &in_target) const;
	Vector<Ref<FuzzySearchMatch>> search_all(const String &in_query, const PackedStringArray &in_targets) const;
};
