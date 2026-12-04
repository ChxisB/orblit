/**************************************************************************/
/*  test_input_map.cpp                                                    */
/**************************************************************************/

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_input_map)

#include "core/input/input_map.h"
#include "core/os/os.h"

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

TEST_CASE("[Stage][InputMap] The built-in actions keep their order and their platform variants") {
	InputMap *map = InputMap::get_singleton();
	REQUIRE(map != nullptr);

	const HashMap<String, List<Ref<InputEvent>>> &builtins = map->get_builtins();
	CHECK(builtins.size() == 94);
	CHECK(builtins.begin()->key == "ui_accept");
	CHECK(builtins["ui_accept"].size() == 3);
	CHECK(builtins["ui_left"].size() == 3);
	CHECK(builtins["ui_accessibility_drag_and_drop"].is_empty());
	CHECK(builtins["ui_text_caret_line_start.macos"].size() == 3);
	CHECK(builtins.has("ui_toggle_fullscreen.macos"));
}

TEST_CASE("[Stage][InputMap] A platform variant replaces the plain binding only on that platform") {
	InputMap *map = InputMap::get_singleton();
	REQUIRE(map != nullptr);

	const HashMap<String, List<Ref<InputEvent>>> &applied = map->get_builtins_with_feature_overrides_applied();
	CHECK(applied.has("ui_cut"));
	CHECK_FALSE(applied.has("ui_cut.macos"));
	// Both variants of this action have a different number of events, so the count shows which one was kept.
	const int expected_events = OS::get_singleton()->has_feature("macos") ? 2 : 1;
	CHECK(applied["ui_filedialog_focus_path"].size() == expected_events);
}

} // namespace TestInputMap
