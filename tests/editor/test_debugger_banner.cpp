/**************************************************************************/
/*  test_debugger_banner.cpp                                              */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_debugger_banner)

#ifdef TOOLS_ENABLED

#include "editor/debugger/editor_debugger_banner.h"

namespace TestDebuggerBanner {

TEST_CASE("[Editor][DebuggerBanner] The title says whether the game is running, paused or stopped") {
	EditorDebuggerBanner *banner = heap_new(EditorDebuggerBanner);

	banner->show_not_running();
	CHECK(banner->get_title() == "Not running");

	banner->show_running();
	CHECK(banner->get_title() == "Running");

	banner->show_paused("Breakpoint", "");
	CHECK(banner->get_title() == "Paused at a breakpoint");

	banner->show_paused("Step", "");
	CHECK(banner->get_title() == "Paused after a step");

	banner->show_paused("", "");
	CHECK(banner->get_title() == "Paused");
	CHECK(banner->get_place() == "Press Continue to carry on.");

	banner->show_paused("Health is empty", "Player");
	CHECK(banner->get_title() == "Paused: Health is empty");
	CHECK(banner->get_place() == "Player");

	heap_delete(banner);
}

TEST_CASE("[Editor][DebuggerBanner] The place line names the file, the function and the line or step") {
	CHECK(EditorDebuggerBanner::get_place_text("res://actors/player.cs", "take_damage", 12) == U"Player › Take Damage › line 12");
	CHECK(EditorDebuggerBanner::get_place_text("res://player.ograph#_ready", "_ready", 3) == U"Player › Ready › step 3");
	CHECK(EditorDebuggerBanner::get_spot_text("res://player.ograph#_ready", 3) == "player.ograph, step 3");
}

} // namespace TestDebuggerBanner

#endif // TOOLS_ENABLED
