/**************************************************************************/
/*  test_graph_step_search.cpp                                            */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_graph_step_search)

#ifdef TOOLS_ENABLED

#include "editor/script/graph_step_search.h"

namespace TestGraphStepSearch {

static Dictionary make_port(const String &in_name_arg) {
	return Dictionary{ { "name", in_name_arg } };
}

static Dictionary make_step(int in_id_arg, const String &in_kind, float in_x_arg, float in_y_arg) {
	Dictionary step;
	step["id"] = in_id_arg;
	step["kind"] = in_kind;
	step["x"] = in_x_arg;
	step["y"] = in_y_arg;
	step["inputs"] = Array();
	step["outputs"] = Array();
	step["parameters"] = Dictionary();
	return step;
}

// Step 2 is first in reading order, then 3 below it, then 1 to the right.
static Array make_steps() {
	Dictionary print = make_step(1, "print", 200, 0);
	Dictionary branch = make_step(2, "branch", 0, 0);
	Dictionary print_below = make_step(3, "print", 0, 100);
	branch["inputs"] = Array{ make_port("Condition") };
	branch["outputs"] = Array{ make_port("Yes"), make_port("No") };
	print["parameters"] = Dictionary{ { "text", "Hello there" } };
	return Array{ print, branch, print_below };
}

static Vector<int> ids(std::initializer_list<int> in_ids) {
	Vector<int> list;
	for (const int id : in_ids) {
		list.push_back(id);
	}
	return list;
}

TEST_CASE("[Editor][GraphScript] A step is titled with its kind in words") {
	CHECK(GraphStepSearch::get_title(make_step(1, "on_start", 0, 0)) == "On Start");
	CHECK(GraphStepSearch::get_title(make_step(1, "print", 0, 0)) == "Print");
}

TEST_CASE("[Editor][GraphScript] A find lists the steps that show the text in reading order") {
	const Array steps = make_steps();

	SUBCASE("a title matches whatever the case, and the left column comes first") {
		CHECK(GraphStepSearch::find(steps, "PRINT") == ids({ 3, 1 }));
	}

	SUBCASE("a pin name matches") {
		CHECK(GraphStepSearch::find(steps, "condition") == ids({ 2 }));
		CHECK(GraphStepSearch::find(steps, "no") == ids({ 2 }));
	}

	SUBCASE("a parameter value matches") {
		CHECK(GraphStepSearch::find(steps, "hello") == ids({ 1 }));
	}

	SUBCASE("a number matches the step with that number only") {
		CHECK(GraphStepSearch::find(steps, "3") == ids({ 3 }));
	}

	SUBCASE("empty text and text that is nowhere find nothing") {
		CHECK(GraphStepSearch::find(steps, "").is_empty());
		CHECK(GraphStepSearch::find(steps, "   ").is_empty());
		CHECK(GraphStepSearch::find(steps, "zebra").is_empty());
	}
}

TEST_CASE("[Editor][GraphScript] Marked steps are listed in reading order and a lost mark is skipped") {
	const Array steps = make_steps();
	HashSet<int> marked;
	marked.insert(1);
	marked.insert(3);
	marked.insert(99);

	CHECK(GraphStepSearch::find_marked(steps, marked) == ids({ 3, 1 }));
	CHECK(GraphStepSearch::find_marked(steps, HashSet<int>()).is_empty());
}

TEST_CASE("[Editor][GraphScript] The next step wraps round and starts from an end when there is no current one") {
	const Vector<int> list = ids({ 4, 7, 9 });

	CHECK(GraphStepSearch::get_next(list, 4, true) == 7);
	CHECK(GraphStepSearch::get_next(list, 9, true) == 4);
	CHECK(GraphStepSearch::get_next(list, 7, false) == 4);
	CHECK(GraphStepSearch::get_next(list, 4, false) == 9);
	CHECK(GraphStepSearch::get_next(list, -1, true) == 4);
	CHECK(GraphStepSearch::get_next(list, -1, false) == 9);
	CHECK(GraphStepSearch::get_next(list, 5, true) == 4);
	CHECK(GraphStepSearch::get_next(Vector<int>(), 4, true) == -1);
}

} // namespace TestGraphStepSearch

#endif // TOOLS_ENABLED
