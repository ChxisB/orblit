/**************************************************************************/
/*  test_control_layout_rules.cpp                                         */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_control_layout_rules);

#ifdef TOOLS_ENABLED

#include "editor/scene/ui/control_layout_rules.h"

namespace TestControlLayoutRules {

TEST_CASE("[Editor][ControlLayoutRules] Size flags and their menu presets agree") {
	using namespace ControlLayoutRules;
	for (int preset = SIZE_FLAGS_PRESET_FILL; preset < SIZE_FLAGS_PRESET_CUSTOM; preset++) {
		CHECK(get_size_flags_preset(get_preset_size_flags(preset)) == preset);
	}
	CHECK(get_size_flags_preset(Control::SIZE_SHRINK_END | Control::SIZE_EXPAND | Control::SIZE_MAXIMIZE) == SIZE_FLAGS_PRESET_SHRINK_END);
	CHECK(get_size_flags_preset(Control::SIZE_FILL | Control::SIZE_SHRINK_CENTER) == SIZE_FLAGS_PRESET_CUSTOM);
}

TEST_CASE("[Editor][ControlLayoutRules] The value a selection shares") {
	CHECK(ControlLayoutRules::get_common_value({}) == -1);
	CHECK(ControlLayoutRules::get_common_value({ 4, 4 }) == 4);
	CHECK(ControlLayoutRules::get_common_value({ 4, 8 }) == -1);
	CHECK(ControlLayoutRules::get_common_value({ -1, 5 }) == 5);
	CHECK(ControlLayoutRules::get_common_value({ 5, -1 }) == -1);
}

TEST_CASE("[Editor][ControlLayoutRules] A container narrows the allowed flags") {
	Vector<Control::SizeFlags> flags = { Control::SIZE_SHRINK_BEGIN, Control::SIZE_FILL, Control::SIZE_EXPAND };
	ControlLayoutRules::keep_allowed_flags(flags, { Control::SIZE_EXPAND, Control::SIZE_SHRINK_BEGIN });
	REQUIRE(flags.size() == 2);
	CHECK(flags[0] == Control::SIZE_SHRINK_BEGIN);
	CHECK(flags[1] == Control::SIZE_EXPAND);
}

} // namespace TestControlLayoutRules

#endif // TOOLS_ENABLED
