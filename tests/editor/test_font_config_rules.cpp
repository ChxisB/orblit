/**************************************************************************/
/*  test_font_config_rules.cpp                                            */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_font_config_rules);

#ifdef TOOLS_ENABLED

#include "editor/scene/ui/font_config_rules.h"

namespace TestFontConfigRules {

using namespace FontConfigRules;

TEST_CASE("[Editor][FontConfigRules] OpenType features are grouped by name") {
	CHECK(feature_group("stylistic_set_01") == GROUP_STYLISTIC_SET);
	CHECK(feature_group("character_variant_01") == GROUP_CHARACTER_VARIANT);
	CHECK(feature_group("small_capitals") == GROUP_CAPITALS);
	CHECK(feature_group("standard_ligatures") == GROUP_LIGATURES);
	CHECK(feature_group("stylistic_alternates") == GROUP_ALTERNATES);
	CHECK(feature_group("expert_kanji_forms") == GROUP_EAST_ASIAN_LANGUAGE);
	CHECK(feature_group("jis78_forms") == GROUP_EAST_ASIAN_LANGUAGE);
	CHECK(feature_group("traditional_forms") == GROUP_EAST_ASIAN_LANGUAGE);
	CHECK(feature_group("half_widths") == GROUP_EAST_ASIAN_WIDTHS);
	CHECK(feature_group("tabular_figures") == GROUP_NUMERAL_ALIGNMENT);
	CHECK(feature_group("custom_abcd") == GROUP_CUSTOM);
	CHECK(feature_group("kerning") == GROUP_NONE);
	CHECK(feature_group("tabular_figures_extra") == GROUP_NONE);
}

TEST_CASE("[Editor][FontConfigRules] The page bar stays inside the entries") {
	const Page empty = page_of(0, 3, 20);
	CHECK(empty.index == 0);
	CHECK(empty.last == 0);
	CHECK(empty.rows == 0);

	const Page full = page_of(40, 0, 20);
	CHECK(full.last == 1);
	CHECK(full.rows == 20);

	const Page past_the_end = page_of(41, 7, 20);
	CHECK(past_the_end.index == 2);
	CHECK(past_the_end.last == 2);
	CHECK(past_the_end.rows == 1);
}

TEST_CASE("[Editor][FontConfigRules] Row names and axis titles") {
	CHECK(is_row_property("keys/en"));
	CHECK_FALSE(is_row_property("values/en"));
	CHECK(row_key("keys/en") == "en");

	CHECK(axis_label("optical_size", true) == " Optical Size");
	CHECK(axis_label("optical_size", false) == "OpticalSize");
}

} // namespace TestFontConfigRules

#endif // TOOLS_ENABLED
