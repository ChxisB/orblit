/**************************************************************************/
/*  test_editor_log.cpp                                                   */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_editor_log)

#ifdef TOOLS_ENABLED

#include "editor/editor_log.h"

namespace TestEditorLog {

TEST_CASE("[Editor][EditorLog] A copied line has the time, the severity and the repeat count") {
	CHECK(EditorLog::get_plain_line("14:02:03", EditorLog::MSG_TYPE_STD, "Level loaded", 1) == "14:02:03  Level loaded");
	CHECK(EditorLog::get_plain_line("14:02:11", EditorLog::MSG_TYPE_ERROR, "No Health", 12) == String(U"14:02:11  ERROR: No Health  ×12"));
	CHECK(EditorLog::get_plain_line("14:02:05", EditorLog::MSG_TYPE_WARNING, "No shape", 1) == "14:02:05  WARNING: No shape");
}

} // namespace TestEditorLog

#endif // TOOLS_ENABLED
