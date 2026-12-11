/**************************************************************************/
/*  format_test.h                                                         */
/**************************************************************************/

#pragma once

// Makes one texture in every format a device always has, then waits for the browser to report.
// Call format_test_start once the device is ready, then format_test_step every frame.
void format_test_start();
// True while the test still runs.
[[nodiscard]] bool format_test_step();
[[nodiscard]] int format_test_failures();
