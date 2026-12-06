/**************************************************************************/
/*  stats_sample.h                                                        */

#pragma once

#include "core/typedefs.h"

// One reading of the numbers the overlay can show. A section the overlay hides stays zero.
struct StatsSample {
	double fps = 0.0;
	double average_ms = 0.0;
	double worst_ms = 0.0;
	double process_ms = 0.0;
	double physics_ms = 0.0;
	int64_t draw_calls = 0;
	int64_t objects = 0;
	int64_t primitives = 0;
	uint64_t video_memory = 0;
	uint64_t static_memory = 0;
	uint64_t static_peak = 0;
	int64_t entities = 0;
	int64_t orphans = 0;
	int64_t bodies = 0;
	int64_t pairs = 0;
	int64_t islands = 0;
};
