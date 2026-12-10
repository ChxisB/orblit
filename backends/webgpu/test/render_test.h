/**************************************************************************/
/*  render_test.h                                                         */

#pragma once

// The render path of the WebGPU binding, run from the page test one frame at a time.
// Call render_test_start once the device is ready, then render_test_step every frame.
void render_test_start();
// True while the test still runs.
[[nodiscard]] bool render_test_step();
[[nodiscard]] int render_test_failures();
