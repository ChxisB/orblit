/**************************************************************************/
/*  game_test_report.h                                                    */

#pragma once

#include "game_test_runner.h"

namespace GameTestReport {

int count_failed(const Vector<GameTestResult> &in_results);

// One line per test, the failures under it, and the seed that replays the run.
String to_text(const Vector<GameTestResult> &in_results, uint64_t in_seed);

// JUnit XML, which most CI systems read.
String to_junit(const Vector<GameTestResult> &in_results);

} //namespace GameTestReport
