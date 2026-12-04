/**************************************************************************/
/*  font_config_rules.h                                                   */

#pragma once

#include "core/string/ustring.h"

// The pure parts of the font editors in font_config_plugin.cpp.
namespace FontConfigRules {

// The submenu an OpenType feature is listed in. NONE is the top of the menu.
enum FeatureGroup {
	GROUP_STYLISTIC_SET,
	GROUP_CHARACTER_VARIANT,
	GROUP_CAPITALS,
	GROUP_LIGATURES,
	GROUP_ALTERNATES,
	GROUP_EAST_ASIAN_LANGUAGE,
	GROUP_EAST_ASIAN_WIDTHS,
	GROUP_NUMERAL_ALIGNMENT,
	GROUP_CUSTOM,
	GROUP_NONE,
};

// Where a page bar stands, and how many rows the page it shows has.
struct Page {
	int index = 0;
	int last = 0;
	int rows = 0;
};

[[nodiscard]] FeatureGroup feature_group(const String &in_feature_name);
[[nodiscard]] Page page_of(int in_count, int in_requested_page, int in_page_length);

// Each row of an editor is a property named "keys/" followed by the dictionary key.
[[nodiscard]] bool is_row_property(const String &in_property);
[[nodiscard]] String row_key(const String &in_property);

// The title of a variation axis. `in_spaced` is false on the first row, whose words run together.
[[nodiscard]] String axis_label(const String &in_axis_name, bool in_spaced);

} // namespace FontConfigRules
