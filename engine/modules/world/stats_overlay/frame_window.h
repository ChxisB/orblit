/**************************************************************************/
/*  frame_window.h                                                        */

#pragma once

#include "core/typedefs.h"

// Collects the frame times of one reporting window.
class FrameWindow {
	double total = 0.0;
	double worst = 0.0;
	int frames = 0;

public:
	void add(double p_delta) {
		const double delta = MAX(p_delta, 0.0);
		total += delta;
		worst = MAX(worst, delta);
		frames++;
	}

	bool is_due(double p_interval) const { return frames > 0 && total >= p_interval; }
	double get_fps() const { return total > 0.0 ? frames / total : 0.0; }
	double get_average_ms() const { return frames > 0 ? total * 1000.0 / frames : 0.0; }
	double get_worst_ms() const { return worst * 1000.0; }
	void reset() { *this = FrameWindow(); }
};
