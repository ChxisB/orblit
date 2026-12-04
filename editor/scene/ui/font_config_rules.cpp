/**************************************************************************/
/*  font_config_rules.cpp                                                 */

#include "editor/scene/ui/font_config_rules.h"

#include "core/math/math_funcs.h"

namespace FontConfigRules {

namespace {

enum NameMatch {
	MATCH_START,
	MATCH_END,
	MATCH_WHOLE,
};

struct FeatureRule {
	NameMatch match;
	const char *text;
	FeatureGroup group;
};

// The first rule that fits a name wins.
const FeatureRule FEATURE_RULES[] = {
	{ MATCH_START, "stylistic_set_", GROUP_STYLISTIC_SET },
	{ MATCH_START, "character_variant_", GROUP_CHARACTER_VARIANT },
	{ MATCH_END, "_capitals", GROUP_CAPITALS },
	{ MATCH_END, "_ligatures", GROUP_LIGATURES },
	{ MATCH_END, "_alternates", GROUP_ALTERNATES },
	{ MATCH_END, "_kanji_forms", GROUP_EAST_ASIAN_LANGUAGE },
	{ MATCH_START, "jis", GROUP_EAST_ASIAN_LANGUAGE },
	{ MATCH_WHOLE, "simplified_forms", GROUP_EAST_ASIAN_LANGUAGE },
	{ MATCH_WHOLE, "traditional_name_forms", GROUP_EAST_ASIAN_LANGUAGE },
	{ MATCH_WHOLE, "traditional_forms", GROUP_EAST_ASIAN_LANGUAGE },
	{ MATCH_END, "_widths", GROUP_EAST_ASIAN_WIDTHS },
	{ MATCH_WHOLE, "tabular_figures", GROUP_NUMERAL_ALIGNMENT },
	{ MATCH_WHOLE, "proportional_figures", GROUP_NUMERAL_ALIGNMENT },
	{ MATCH_START, "custom_", GROUP_CUSTOM },
};

bool fits(const FeatureRule &in_rule, const String &in_name) {
	switch (in_rule.match) {
		case MATCH_START:
			return in_name.begins_with(in_rule.text);
		case MATCH_END:
			return in_name.ends_with(in_rule.text);
		default:
			return in_name == in_rule.text;
	}
}

} // namespace

FeatureGroup feature_group(const String &in_feature_name) {
	for (const FeatureRule &rule : FEATURE_RULES) {
		if (fits(rule, in_feature_name)) {
			return rule.group;
		}
	}
	return GROUP_NONE;
}

Page page_of(int in_count, int in_requested_page, int in_page_length) {
	Page page;
	page.last = MAX(0, in_count - 1) / in_page_length;
	page.index = MIN(in_requested_page, page.last);
	page.rows = MIN(in_count - page.index * in_page_length, in_page_length);
	return page;
}

bool is_row_property(const String &in_property) {
	return in_property.begins_with("keys");
}

String row_key(const String &in_property) {
	return in_property.get_slicec('/', 1);
}

String axis_label(const String &in_axis_name, bool in_spaced) {
	String label;
	for (String word : in_axis_name.replace_char('_', ' ').strip_edges().split(" ", false)) {
		word[0] = String::char_uppercase(word[0]);
		if (in_spaced) {
			label += " ";
		}
		label += word;
	}
	return label;
}

} // namespace FontConfigRules
