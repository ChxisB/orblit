/**************************************************************************/
/*  dynamic_resolution.h                                                  */
/**************************************************************************/

#pragma once

// Finds the 3D render scale that holds a frame time budget.
class DynamicResolution {
public:
	struct Limits {
		double budget_ms = 16.6;
		float min_scale = 0.5;
		float max_scale = 1.0;
		// False when the time is the gap between frames, which vsync rounds up.
		bool gpu_time = true;
	};

private:
	float scale = 1.0;
	int skip = 0;
	int frames = 0;
	double total_ms = 0.0;
	int good_windows = 0;
	// Good windows needed before the next raise. A failed raise doubles it.
	int patience = 1;
	bool raised = false;

	bool _judge(double in_average_ms, const Limits &in_limits);
	bool _change_to(float in_scale, const Limits &in_limits);

public:
	void reset(float in_scale);
	float get_scale() const { return scale; }

	// Records one frame. Returns true when the scale changes.
	bool add_frame(double in_ms, const Limits &in_limits);
};
