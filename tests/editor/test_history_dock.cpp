/**************************************************************************/
/*  test_history_dock.cpp                                                 */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_history_dock)

#ifdef TOOLS_ENABLED

#include "editor/docks/history_dock.h"

namespace TestHistoryDock {

TEST_CASE("[Editor][HistoryDock] How long ago reads as words") {
	CHECK(HistoryDock::get_time_text(0) == "just now");
	CHECK(HistoryDock::get_time_text(59) == "just now");
	CHECK(HistoryDock::get_time_text(125) == "2 min ago");
	CHECK(HistoryDock::get_time_text(3 * 3600 + 5) == "3 h ago");
	CHECK(HistoryDock::get_time_text(86400) == "1 day ago");
	CHECK(HistoryDock::get_time_text(3 * 86400) == "3 days ago");
}

TEST_CASE("[Editor][HistoryDock] The icon follows the first word of the action") {
	CHECK(HistoryDock::get_action_icon("Create Entity") == StringName("Add"));
	CHECK(HistoryDock::get_action_icon("Delete Entity \"Player\"") == StringName("Remove"));
	CHECK(HistoryDock::get_action_icon("Move CanvasItem \"Coin\"") == StringName("ToolMove"));
	CHECK(HistoryDock::get_action_icon("Rotate") == StringName("ToolRotate"));
	CHECK(HistoryDock::get_action_icon("Scale Entity3D") == StringName("ToolScale"));
	CHECK(HistoryDock::get_action_icon("Set position") == StringName("Edit"));
	CHECK(HistoryDock::get_action_icon("") == StringName("Edit"));
}

} // namespace TestHistoryDock

#endif // TOOLS_ENABLED
