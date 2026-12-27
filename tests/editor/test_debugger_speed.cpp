/**************************************************************************/
/*  test_debugger_speed.cpp                                               */
/**************************************************************************/

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_debugger_speed)

#ifdef TOOLS_ENABLED

#include "editor/debugger/editor_debugger_speed.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "scene/ui/label.h"
#include "scene/ui/progress_bar.h"
#include "tests/click_helpers.h"

namespace TestDebuggerSpeed {

static bool shows(const Entity *in_page, const String &in_text) {
	return TestClicks::find_where<Label>(in_page, [&in_text](const Label *in_label) { return in_label->get_text() == in_text && in_label->is_visible_in_stage(); }) != nullptr;
}

TEST_CASE("[Editor][Debugger] A frame rate has a verdict") {
	CHECK(speed_verdict(144) == SpeedVerdict::SMOOTH);
	CHECK(speed_verdict(55) == SpeedVerdict::SMOOTH);
	CHECK(speed_verdict(54) == SpeedVerdict::COULD_BE_SMOOTHER);
	CHECK(speed_verdict(30) == SpeedVerdict::COULD_BE_SMOOTHER);
	CHECK(speed_verdict(29) == SpeedVerdict::SLOW);
	CHECK(speed_verdict(0) == SpeedVerdict::SLOW);
}

TEST_CASE("[Stage][Editor][Debugger] The Speed page shows a frame of the game's monitors") {
	EditorDebuggerSpeed *page = heap_new(EditorDebuggerSpeed);
	Stage::get_singleton()->get_root()->add_child(page);
	CHECK(shows(page, "Play your game to see how fast it runs"));

	// Frames a second, then process, physics and navigation time in seconds.
	page->show_frame({ 60.0f, 0.0125f, 0.002f, 0.0005f });
	CHECK(shows(page, "60"));
	CHECK(shows(page, "Smooth"));
	CHECK(shows(page, "12.5 ms"));
	CHECK(shows(page, "2.0 ms"));
	CHECK(shows(page, "0.5 ms"));

	// A full bar is one smooth frame, until something takes longer than that.
	const ProgressBar *first = TestClicks::find_first<ProgressBar>(page);
	REQUIRE(first != nullptr);
	CHECK(first->get_max() == doctest::Approx(16.7));
	CHECK(first->get_value() == doctest::Approx(12.5));
	page->show_frame({ 20.0f, 0.040f, 0.002f, 0.0005f });
	CHECK(shows(page, "Slow"));
	CHECK(first->get_max() == doctest::Approx(40.0));

	// A frame cut short changes nothing.
	page->show_frame({ 60.0f });
	CHECK(shows(page, "20"));

	page->reset();
	CHECK(shows(page, "Play your game to see how fast it runs"));
	CHECK_FALSE(shows(page, "20"));

	heap_delete(page);
}

} // namespace TestDebuggerSpeed

#endif // TOOLS_ENABLED
