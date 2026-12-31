/**************************************************************************/
/*  game_test_runner.h                                                    */

#pragma once

#include "test_case.h"

#include "core/containers/hash_set.h"

class Stage;

struct GameTestResult {
	String case_name;
	String test_name;
	Vector<String> failures;

	bool passed() const { return failures.is_empty(); }
};

struct GameTestOptions {
	// A test runs when its `Case.test_name` contains this text.
	String filter;
	// The base of every random source. The caller picks it so a run can be replayed.
	uint64_t seed = 0;
};

// Runs test cases one test at a time on a stage that the caller owns. The
// stage steps at a fixed delta and never reads the clock, so a run repeats
// exactly. A test runs once, and a test that passed runs a second time between
// two counts of the live objects. The first run warms the caches that the
// engine fills on first use, so only a real leak shows in the second count.
class GameTestRunner {
	struct Entry {
		String name;
		Ref<TestCase> test_case;
	};

	Stage *stage;
	GameTestOptions options;
	Vector<Entry> entries;
	HashSet<ObjectID> kept_children;

	Vector<String> run_once(Entry &in_entry, const String &in_test, uint64_t in_seed);
	GameTestResult run_test(Entry &in_entry, const String &in_test);
	void clear_root();

public:
	GameTestRunner(Stage *in_stage, const GameTestOptions &in_options);

	void add_case(const String &in_name_arg, const Ref<TestCase> &in_case);
	// Adds the test cases the engine has classes for.
	void discover();
	// Adds every script under a folder that extends TestCase and has no class name, under its path. A graph script has none.
	void discover_scripts(const String &in_folder);
	Vector<GameTestResult> run();
};
