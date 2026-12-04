/**************************************************************************/
/*  test_input_map.cpp                                                    */
/**************************************************************************/

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_input_map)

#include "core/input/input_map.h"

namespace TestInputMap {

TEST_CASE("[Stage][InputMap] The built-in actions are written the way a project file holds an action") {
	InputMap *map = InputMap::get_singleton();
	REQUIRE(map != nullptr);

	const String text = map->get_builtin_actions_text();

	CHECK(text.contains("ui_accept={\n\"deadzone\": 0.5,\n\"events\": [Object(InputEventKey,"));
	CHECK(text.contains("ui_select={"));
}

TEST_CASE("[Stage][InputMap] Each built-in action is written once, in name order, with no platform suffix") {
	InputMap *map = InputMap::get_singleton();
	REQUIRE(map != nullptr);

	const String text = map->get_builtin_actions_text();

	CHECK(text.count("={\n\"deadzone\"") == map->get_builtins_with_feature_overrides_applied().size());
	CHECK(text.find("ui_accept={") < text.find("ui_cancel={"));
	CHECK(text.find("ui_cancel={") < text.find("ui_down={"));
	CHECK_FALSE(text.contains(".macos={"));
	CHECK_FALSE(text.contains(".windows={"));
}

} // namespace TestInputMap
