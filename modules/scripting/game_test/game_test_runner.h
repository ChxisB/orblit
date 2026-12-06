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

	Vector<String> run_once(Entry &p_entry, const String &p_test, uint64_t p_seed);
	GameTestResult run_test(Entry &p_entry, const String &p_test);
	void clear_root();

public:
	GameTestRunner(Stage *p_stage, const GameTestOptions &p_options);

	void add_case(const String &p_name, const Ref<TestCase> &p_case);
	void discover();
	Vector<GameTestResult> run();
};
