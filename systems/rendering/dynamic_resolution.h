/**************************************************************************/
/*  dynamic_resolution.h                                                  */
/**************************************************************************/

#pragma once

// Finds the 3D render scale that holds a frame time budget.
class DynamicResolution final {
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
	// Windows left in which a slow one counts against the last raise.
	int proving = 0;

	void _judge(double in_average_ms, const Limits &in_limits);
	void _change_to(float in_scale, const Limits &in_limits);

public:
	void reset(float in_scale);
	[[nodiscard]] float get_scale() const { return scale; }

	// Records one frame. The scale moves once a window of frames says so.
	void add_frame(double in_ms, const Limits &in_limits);
};
