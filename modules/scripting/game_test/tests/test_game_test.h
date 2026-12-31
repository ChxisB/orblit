/**************************************************************************/
/*  test_game_test.h                                                      */

#pragma once

#include "../game_test_report.h"
#include "../game_test_runner.h"
#include "../test_case.h"

#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/resource_saver.h"
#include "core/object/class_registry.h"
#include "scene/stage/entity.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "tests/test_macros.h"
#include "tests/test_utils.h"

namespace TestGameTest {

// What the fixtures record or leave behind, so a doctest can look at it after a run.
Vector<int64_t> draws;
Vector<Object *> leaked;

class FixtureCase : public TestCase {
	ORBLIT_CLASS(FixtureCase, TestCase);

public:
	void test_passes() { assert_equal(2, 1 + 1); }
	void test_fails() { assert_true(false, "boom"); }
	void not_a_test() { fail("never called"); }
	void TestPascalName() { fail("never called"); }
	void Testing() { fail("never called"); }

	void test_steps() {
		const int64_t before = get_stage()->get_frame();
		step(3);
		assert_equal(before + 3, get_stage()->get_frame());
	}

	void test_draws() { draws.push_back(get_random()->randi()); }

	void test_adds_to_the_root() { get_stage()->get_root()->add_child(heap_new(Entity)); }

	void test_frees_its_object() { heap_delete(heap_new(Object)); }

	void test_leaks_an_object() { leaked.push_back(heap_new(Object)); }

	static void register_members() {
		ClassRegistry::bind_method(D_METHOD("test_passes"), &FixtureCase::test_passes);
		ClassRegistry::bind_method(D_METHOD("test_fails"), &FixtureCase::test_fails);
		ClassRegistry::bind_method(D_METHOD("not_a_test"), &FixtureCase::not_a_test);
		ClassRegistry::bind_method(D_METHOD("TestPascalName"), &FixtureCase::TestPascalName);
		ClassRegistry::bind_method(D_METHOD("Testing"), &FixtureCase::Testing);
		ClassRegistry::bind_method(D_METHOD("test_steps"), &FixtureCase::test_steps);
		ClassRegistry::bind_method(D_METHOD("test_draws"), &FixtureCase::test_draws);
		ClassRegistry::bind_method(D_METHOD("test_adds_to_the_root"), &FixtureCase::test_adds_to_the_root);
		ClassRegistry::bind_method(D_METHOD("test_frees_its_object"), &FixtureCase::test_frees_its_object);
		ClassRegistry::bind_method(D_METHOD("test_leaks_an_object"), &FixtureCase::test_leaks_an_object);
	}
};

Vector<GameTestResult> run_fixture(const String &in_filter, uint64_t in_seed = 1) {
	ORBLIT_REGISTER_CLASS(FixtureCase);
	Ref<FixtureCase> fixture;
	fixture.instantiate();
	GameTestOptions options;
	options.filter = in_filter;
	options.seed = in_seed;
	GameTestRunner runner(Stage::get_singleton(), options);
	runner.add_case("Fixture", fixture);
	return runner.run();
}

TEST_CASE("[GameTest] Assertions record a failure and the test goes on") {
	Ref<TestCase> test_case;
	test_case.instantiate();

	test_case->assert_true(true);
	test_case->assert_equal(1, 1);
	test_case->assert_almost_equal(0.1 + 0.2, 0.3);
	test_case->assert_not_equal(1, 2);
	CHECK(test_case->get_failures().is_empty());

	test_case->assert_false(true, "flag");
	test_case->assert_equal(1, 1.0);
	test_case->assert_equal("a", "b");
	test_case->assert_not_equal(3, 3);
	test_case->assert_almost_equal(1.0, 1.5, 0.1, "close");
	test_case->fail("by hand");

	const Vector<String> failures = test_case->get_failures();
	REQUIRE(failures.size() == 6);
	CHECK(failures[0] == "flag (expected false)");
	CHECK_MESSAGE(failures[1] == "expected 1, got 1.0", "A value of another type is not equal.");
	CHECK(failures[2] == "expected a, got b");
	CHECK(failures[3] == "expected anything but 3");
	CHECK(failures[4] == "close (expected 1.0 within 0.1, got 1.5)");
	CHECK(failures[5] == "by hand");

	test_case->clear_failures();
	CHECK(test_case->get_failures().is_empty());
}

TEST_CASE("[GameTest][Stage] The runner runs the test methods in name order") {
	const Vector<GameTestResult> results = run_fixture("test_p");
	REQUIRE(results.size() == 1);
	CHECK(results[0].case_name == "Fixture");
	CHECK(results[0].test_name == "test_passes");
	CHECK(results[0].passed());

	const Vector<GameTestResult> all = run_fixture("");
	REQUIRE_MESSAGE(all.size() == 7, "Only a method that starts with test_ is a test.");
	CHECK(all[0].test_name == "test_adds_to_the_root");
	CHECK(all[6].test_name == "test_steps");
	for (Object *object : leaked) {
		heap_delete(object);
	}
	leaked.clear();
}

TEST_CASE("[GameTest][Stage] A failed test reports its failures and is not run twice") {
	const Vector<GameTestResult> results = run_fixture("test_fails");
	REQUIRE(results.size() == 1);
	CHECK_FALSE(results[0].passed());
	REQUIRE(results[0].failures.size() == 1);
	CHECK(results[0].failures[0] == "boom (expected true)");
}

TEST_CASE("[GameTest][Stage] A test steps the stage at a fixed delta") {
	const Vector<GameTestResult> results = run_fixture("test_steps");
	REQUIRE(results.size() == 1);
	CHECK(results[0].passed());
}

TEST_CASE("[GameTest][Stage] The seed fixes the random source of each test") {
	draws.clear();
	run_fixture("test_draws", 7);
	REQUIRE(draws.size() == 2);
	CHECK_MESSAGE(draws[0] == draws[1], "The run and the leak check run draw the same values.");
	const int64_t first_draw = draws[0];

	draws.clear();
	run_fixture("test_draws", 7);
	run_fixture("test_draws", 8);
	REQUIRE(draws.size() == 4);
	CHECK_MESSAGE(draws[0] == first_draw, "The same seed replays the run.");
	CHECK(draws[2] == draws[3]);
	CHECK(draws[0] != draws[2]);
}

TEST_CASE("[GameTest][Stage] The runner frees the entities a test adds to the root") {
	const int children = Stage::get_singleton()->get_root()->get_child_count();
	const Vector<GameTestResult> results = run_fixture("test_adds_to_the_root");
	REQUIRE(results.size() == 1);
	CHECK(results[0].passed());
	CHECK(Stage::get_singleton()->get_root()->get_child_count() == children);
}

TEST_CASE("[GameTest][Stage] The leak guard passes a test that frees what it makes") {
	const Vector<GameTestResult> results = run_fixture("test_frees_its_object");
	REQUIRE(results.size() == 1);
	CHECK(results[0].passed());
}

TEST_CASE("[GameTest][Stage] The leak guard fails a test that leaks an object") {
	leaked.clear();
	const Vector<GameTestResult> results = run_fixture("test_leaks_an_object");
	REQUIRE(results.size() == 1);
	CHECK_FALSE(results[0].passed());
	REQUIRE(results[0].failures.size() == 1);
	CHECK(results[0].failures[0] == "Objects outlived the test: Object x1");
	for (Object *object : leaked) {
		heap_delete(object);
	}
	leaked.clear();
}

TEST_CASE("[GameTest][Stage] The runner finds the registered test cases") {
	ORBLIT_REGISTER_CLASS(FixtureCase);
	GameTestOptions options;
	options.filter = "FixtureCase.test_passes";
	GameTestRunner runner(Stage::get_singleton(), options);
	runner.discover();
	const Vector<GameTestResult> results = runner.run();
	REQUIRE(results.size() == 1);
	CHECK(results[0].case_name == "FixtureCase");
}

// Writes a graph script that extends TestCase, with one test that calls a method of TestCase, or waits when it is empty.
void write_graph_test(const String &in_path, const String &in_method, const Dictionary &in_parameters) {
	Ref<Resource> script = Ref<Resource>(Object::cast_to<Resource>(ClassRegistry::instantiate("GraphScript")));
	script->call("set_base_type", "TestCase");
	script->call("add_function", "test_it");
	script->call("add_step", "test_it", 1, "entry");
	script->call("add_step", "test_it", 2, in_method.is_empty() ? "wait" : "call_method");
	if (!in_method.is_empty()) {
		script->call("set_step_parameter", "test_it", 2, "class", "\"TestCase\"");
		script->call("set_step_parameter", "test_it", 2, "method", "\"" + in_method + "\"");
	}
	for (const Variant &key : in_parameters.keys()) {
		script->call("set_step_parameter", "test_it", 2, key, in_parameters[key]);
	}
	script->call("connect_steps", "test_it", 1, 0, 2, 0);
	CHECK(ResourceSaver::save(script, in_path) == OK);
}

Dictionary make_parameter(const String &in_name_arg, const String &in_text) {
	Dictionary parameters;
	parameters[in_name_arg] = in_text;
	return parameters;
}

TEST_CASE("[GameTest][Stage] A graph script that extends TestCase is found by its path and run") {
	if (!ClassRegistry::can_instantiate("GraphScript")) {
		return;
	}
	const String folder = TestUtils::get_temp_path("game_test_scripts");
	DirAccess::make_dir_recursive_absolute(folder.path_join("deep"));
	DirAccess::make_dir_recursive_absolute(folder.path_join("skipped"));
	FileAccess::open(folder.path_join("skipped/.oignore"), FileAccess::WRITE)->store_string("");
	write_graph_test(folder.path_join("good.ograph"), "assert_true", make_parameter("argument_0", "true"));
	write_graph_test(folder.path_join("deep/bad.ograph"), "assert_true", make_parameter("argument_0", "false"));
	write_graph_test(folder.path_join("deep/broken.ograph"), "no_such_method", Dictionary());
	write_graph_test(folder.path_join("deep/waits.ograph"), "", make_parameter("seconds", "1.0"));
	write_graph_test(folder.path_join("skipped/hidden.ograph"), "assert_true", make_parameter("argument_0", "true"));

	GameTestRunner runner(Stage::get_singleton(), GameTestOptions());
	runner.discover_scripts(folder);
	MUTE_ERROR_PRINTING;
	const Vector<GameTestResult> results = runner.run();
	UNMUTE_ERROR_PRINTING;

	HashMap<String, GameTestResult> by_file;
	for (const GameTestResult &result : results) {
		CHECK(result.test_name == "test_it");
		by_file.insert(result.case_name.get_file(), result);
	}
	REQUIRE(by_file.size() == 4);
	CHECK(by_file["good.ograph"].case_name == folder.path_join("good.ograph"));
	CHECK(String(", ").join(by_file["good.ograph"].failures) == "");
	CHECK(by_file["bad.ograph"].failures[0] == "expected true");
	// A script that stops at an error, or that has not ended, has proved nothing.
	CHECK_FALSE(by_file["broken.ograph"].passed());
	REQUIRE_FALSE(by_file["waits.ograph"].passed());
	CHECK(by_file["waits.ograph"].failures[0].contains("waits"));
}

TEST_CASE("[GameTest][Stage] The reports name the seed, the failures and the counts") {
	const Vector<GameTestResult> results = run_fixture("test_p");
	Vector<GameTestResult> mixed = results;
	mixed.push_back({ "Fixture", "test_fails", Vector<String>{ "a<b" } });

	const String text = GameTestReport::to_text(mixed, 42);
	CHECK(text.begins_with("Seed: 42\n"));
	CHECK(text.contains("PASS Fixture.test_passes\n"));
	CHECK(text.contains("FAIL Fixture.test_fails\n    a<b\n"));
	CHECK(text.ends_with("1 passed, 1 failed\n"));
	CHECK(GameTestReport::count_failed(mixed) == 1);

	const String junit = GameTestReport::to_junit(mixed);
	CHECK(junit.contains("<testsuites tests=\"2\" failures=\"1\">"));
	CHECK(junit.contains("<testsuite name=\"Fixture\" tests=\"2\" failures=\"1\">"));
	CHECK(junit.contains("<testcase classname=\"Fixture\" name=\"test_passes\"/>"));
	CHECK(junit.contains("<failure message=\"a&lt;b\">a&lt;b</failure>"));
}

} //namespace TestGameTest
