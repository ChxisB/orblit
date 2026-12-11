/**************************************************************************/
/*  wgsl_bindings_test.h                                                  */
/**************************************************************************/

#pragma once

// Reads the declarations of a WGSL module, builds layouts from them and asks the browser to make a pipeline
// with those layouts. Call wgsl_bindings_test_start once the device is ready, then wgsl_bindings_test_step
// every frame.
void wgsl_bindings_test_start();
// True while the test still runs.
[[nodiscard]] bool wgsl_bindings_test_step();
[[nodiscard]] int wgsl_bindings_test_failures();
