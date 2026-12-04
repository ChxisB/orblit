/**************************************************************************/
/*  animation_timeline_math.h                                             */

#pragma once

#include "core/math/vector2.h"
#include "scene/resources/animation.h"

// Pure arithmetic behind the animation timeline: zoom, ruler ticks and fit.
// Nothing here reads the scene tree or the theme.
namespace AnimationTimelineMath {

// Pixels per second for a zoom slider value. The slider is flipped, so its maximum is the widest view.
float get_zoom_scale(double in_zoom_value, double in_zoom_max);

struct ZoomRange {
	double min = 0;
	double max = 1;
	double step = 0.01;
};

// Finds the slider value at which `in_content_seconds` still fits in `in_width_px`.
float get_fit_zoom_value(float in_content_seconds, int in_width_px, const ZoomRange &in_range);

// How a zoom change moves the visible window, in seconds.
struct ZoomView {
	double left = 0;
	double width_before = 0;
	double width_after = 0;
};

// The pivot is the time that stays put. It stays `offset` seconds from the left edge of the new view.
struct ZoomAnchor {
	double pivot = 0;
	double offset = 0;
};

// Wheel zoom keeps the time under the pointer fixed. `in_pointer_fraction` is 0 at the left edge, 1 at the right.
ZoomAnchor get_pointer_zoom_anchor(const ZoomView &in_view, double in_pointer_fraction);

// Slider zoom works around the play position, or around the center when it is off screen or centered.
ZoomAnchor get_playhead_zoom_anchor(const ZoomView &in_view, double in_playhead);

struct TimeBounds {
	float min = 0;
	float max = 0;
};

// The range the scrollbar has to cover: the animation length, widened by the first and last key
// of each track and by the markers.
TimeBounds get_content_bounds(const Animation &in_anim);

// Same as the content bounds, but only to find keys that lie outside 0 to length.
TimeBounds get_key_extent(const Animation &in_anim);

// The ruler counts in hundredths of a second so that step arithmetic stays in integers.
constexpr int RULER_UNITS_PER_SECOND = 100;

struct RulerLabelMetrics {
	float period_width = 0;
	float max_digit_width = 0;
	int widest_label = 0;
	int margin = 0;
};

// A ruler step of `step` hundredths prints `decimals` decimals; `decade` is the power of ten of the step.
struct RulerStep {
	int decade = 1;
	int step = 1;
	int decimals = 2;
};

// Picks the smallest 1, 2 or 5 step, in decades, whose ticks leave room for the widest label.
RulerStep get_ruler_step(float in_scale, const RulerLabelMetrics &in_metrics);

// The step of a "go to next or previous step" action. An animation without a step uses one second.
// A precise move, from the mouse wheel with Shift held, takes a quarter of the step.
float get_goto_step(float in_animation_step, bool in_precise);

// The play position one step on, snapped to the step grid and kept inside the animation.
float get_next_step_position(float in_position, float in_step, double in_length);
float get_previous_step_position(float in_position, float in_step);

// The step field shows seconds, or frames per second in FPS mode. A zero step has no frame rate and stays zero.
double get_step_field_value(double in_step, bool in_fps_mode);
// The animation step for a value typed in the step field. In FPS mode the rate is capped at 1000,
// so the rounding error of many small steps cannot build up.
double get_step_from_field(double in_field, bool in_fps_mode);

struct SnapUnit {
	double seconds = 0;
	// The whole frame rate that the unit was rounded to. Zero when no rounding happened.
	int nearest_fps = 0;
};
// The grid that keys and the playhead snap to. In seconds mode with FPS compatibility on, the unit is
// rounded to a whole frame rate, so that keys land on frames.
SnapUnit get_snap_unit(double in_field, bool in_fps_mode, bool in_fps_compat);

struct SnapOptions {
	// A quarter of the unit, for fine placement.
	bool precise = false;
	// The grid starts at `grid_offset` instead of zero.
	bool relative = false;
	double grid_offset = 0;
};
float get_snapped_time(float in_time, double in_unit, const SnapOptions &in_options);

} //namespace AnimationTimelineMath
