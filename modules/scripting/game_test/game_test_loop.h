/**************************************************************************/
/*  game_test_loop.h                                                      */

#pragma once

#include "scene/stage/stage.h"

// A main loop that runs every test case and quits. Start it with
// `--main-loop GameTestLoop`. It reads `--filter=`, `--seed=` and `--report=`
// from the user arguments after `--`, and exits with 1 when a test failed.
// The first frame runs the tests, after the autoloads are in the root. A test
// that steps the stage reaches the plain stage step, not the test run again.
class GameTestLoop final : public Stage {
	ORBLIT_CLASS(GameTestLoop, Stage);

	bool started = false;

	void run_tests();

public:
	virtual bool process(double in_time) override;
};
