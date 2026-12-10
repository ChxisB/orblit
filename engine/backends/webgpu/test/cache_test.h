/**************************************************************************/
/*  cache_test.h                                                          */

#pragma once

// Runs the key cache and ring checks that need no frame to finish. Returns the failure count.
[[nodiscard]] int cache_test_run();
