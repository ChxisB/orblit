/**************************************************************************/
/*  dynamic_resolution.cpp                                                */
/**************************************************************************/

#include "dynamic_resolution.h"

#include "core/math/math_funcs.h"

namespace {

// A new size takes a few frames to show in the timings.
constexpr int SETTLE_FRAMES = 10;
constexpr int WINDOW_FRAMES = 20;
constexpr float STEP = 0.05f;
constexpr int MAX_PATIENCE = 64;
// Frame gaps cannot show spare time, so only a long good run proves it.
constexpr int GAP_WINDOWS = 8;
// Longer than this is a pause or a load, not a slow frame.
constexpr double PAUSE_MS = 250.0;

} // namespace

void DynamicResolution::reset(float in_scale) {
	*this = DynamicResolution();
	scale = in_scale;
}

// shortcut: a gap between frames includes CPU time, so a CPU bound game drops to
// the minimum scale. Time the GPU on backends that cannot, when one needs it.
bool DynamicResolution::add_frame(double in_ms, const Limits &in_limits) {
	if (in_ms > PAUSE_MS) {
		return false;
	}
	if (skip > 0) {
		skip--;
		return false;
	}
	total_ms += in_ms;
	if (++frames < WINDOW_FRAMES) {
		return false;
	}
	const double average = total_ms / frames;
	frames = 0;
	total_ms = 0.0;
	return _judge(average, in_limits);
}

// A slow window shrinks the image at once. Growing waits for proof.
bool DynamicResolution::_judge(double in_average_ms, const Limits &in_limits) {
	if (in_average_ms > in_limits.budget_ms * (in_limits.gpu_time ? 1.0 : 1.05)) {
		patience = raised ? MIN(patience * 2, MAX_PATIENCE) : patience;
		good_windows = 0;
		// Pixel cost grows with the square of the scale. A failed raise only
		// steps back, because vsync makes a small miss look like a large one.
		const float fitted = float(scale * Math::sqrt(in_limits.budget_ms * 0.9 / in_average_ms));
		return _change_to(raised ? scale - STEP : MIN(fitted, scale - STEP), in_limits);
	}
	raised = false;
	if (in_average_ms > in_limits.budget_ms * (in_limits.gpu_time ? 0.75 : 1.05)) {
		good_windows = 0;
		return false;
	}
	if (++good_windows < patience * (in_limits.gpu_time ? 1 : GAP_WINDOWS)) {
		return false;
	}
	good_windows = 0;
	return _change_to(scale + STEP, in_limits);
}

bool DynamicResolution::_change_to(float in_scale, const Limits &in_limits) {
	const float next = CLAMP(float(Math::snapped(in_scale, STEP)), in_limits.min_scale, in_limits.max_scale);
	if (Math::is_equal_approx(next, scale)) {
		return false;
	}
	raised = next > scale;
	scale = next;
	skip = SETTLE_FRAMES;
	return true;
}
