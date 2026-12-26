/**************************************************************************/
/*  test_editor_log.cpp                                                   */
/**************************************************************************/

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_editor_log)

#ifdef TOOLS_ENABLED

#include "core/object/callable_mp.h"
#include "editor/log_digest.h"
#include "editor/log_problems_view.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "scene/ui/button.h"
#include "tests/click_helpers.h"

namespace TestEditorLog {

LogEntry entry(const String &in_text, LogSeverity in_severity = LogSeverity::PLAIN, bool in_from_game = false) {
	LogEntry line;
	line.text = in_text;
	line.severity = in_severity;
	line.from_game = in_from_game;
	return line;
}

TEST_CASE("[Editor] A place is read out of error text") {
	const LogProblem script = read_problem("[url]res://door[lb]1].gd:12[/url] - Index [lb]3] is out of range.", false);
	CHECK(script.path == "res://door[1].gd");
	CHECK(script.line == 12);
	CHECK(script.title == "Index [3] is out of range.");
	CHECK(problem_place(script) == "door[1].gd, line 12");
	CHECK(problem_function(script.path).is_empty());

	const LogProblem graph = read_problem("[url]res://things/door.ograph#open:3[/url] - No sound to play.", true);
	CHECK(graph.path == "res://things/door.ograph#open");
	CHECK(graph.line == 3);
	CHECK(graph.warning);
	CHECK(problem_function(graph.path) == "open");
	CHECK(problem_place(graph) == "door.ograph, at step 3");
	CHECK(problem_file(graph.path) == "res://things/door.ograph");
	CHECK(problem_file(script.path) == script.path);

	// The engine's own source is not a place in the project.
	const LogProblem engine = read_problem("[url]core/io/file.cpp:40[/url] - Could not open.", false);
	CHECK(engine.path.is_empty());
	CHECK(engine.title == "Could not open.");

	CHECK(read_problem("A message alone.", false).title == "A message alone.");
}

TEST_CASE("[Editor] Equal problems show once with a count") {
	LogDigest digest;
	digest.add(entry("[url]res://a.gd:1[/url] - Broken.", LogSeverity::ERROR));
	digest.add(entry("[url]res://a.gd:1[/url] - Broken.", LogSeverity::ERROR));
	digest.add(entry("[url]res://a.gd:2[/url] - Broken.", LogSeverity::ERROR));

	REQUIRE(digest.problems.size() == 2);
	CHECK(digest.problems[0].count == 2);
	CHECK(digest.problems[1].count == 1);
}

TEST_CASE("[Editor] The lines after the first of a problem are its detail") {
	LogDigest digest;
	digest.add(entry("Shader did not compile.", LogSeverity::ERROR));
	LogEntry rest = entry("at line 4", LogSeverity::ERROR);
	rest.continuation = true;
	digest.add(rest);

	CHECK(digest.problems.size() == 1);
}

TEST_CASE("[Editor] Only the first different problems get a card") {
	LogDigest digest;
	for (int i = 0; i <= LogDigest::MAX_PROBLEMS; i++) {
		digest.add(entry(vformat("Broken %d.", i), LogSeverity::ERROR));
	}

	CHECK(digest.problems.size() == LogDigest::MAX_PROBLEMS);
	CHECK(digest.unlisted == 1);
}

TEST_CASE("[Editor] What the game printed is told from what the engine did") {
	LogDigest digest;
	digest.add(entry("Orblit Engine"));
	digest.add(entry("Game started", LogSeverity::PLAIN, true));
	digest.add(entry("Game started", LogSeverity::PLAIN, true));

	CHECK(digest.engine_lines == 1);
	REQUIRE(digest.said.size() == 1);
	CHECK(digest.said[0].count == 2);

	for (int i = 0; i < LogDigest::MAX_SAID + 5; i++) {
		digest.add(entry(itos(i), LogSeverity::PLAIN, true));
	}
	CHECK(digest.said.size() == LogDigest::MAX_SAID);
	CHECK(digest.said[digest.said.size() - 1].text == itos(LogDigest::MAX_SAID + 4));
}

static void press_nothing(const String &in_path, int in_line) {}

TEST_CASE("[Stage][Editor] A problem keeps its card while it happens again") {
	LogProblemsView *view = heap_new(LogProblemsView(static_callable(&press_nothing)));
	Stage::get_singleton()->get_root()->add_child(view);
	LogDigest digest;
	digest.add(entry("[url]res://a.gd:1[/url] - Broken.", LogSeverity::ERROR));
	view->show_digest(digest, false);
	Button *open = TestClicks::find_button(view, "Open the Line");
	REQUIRE(open != nullptr);
	CHECK_FALSE(view->get_engine_line()->is_visible());

	digest.add(entry("[url]res://a.gd:1[/url] - Broken.", LogSeverity::ERROR));
	digest.add(entry("Loaded."));
	view->show_digest(digest, false);

	CHECK(TestClicks::find_button(view, "Open the Line") == open);
	CHECK(view->get_engine_line()->is_visible());
	CHECK(view->get_engine_line()->get_text().contains("1 more message"));

	heap_delete(view);
}

} // namespace TestEditorLog

#endif // TOOLS_ENABLED
