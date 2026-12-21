/**************************************************************************/
/*  animation_track_overlays.h                                            */

#pragma once

#include "core/math/vector2.h"

class Animation;
class AnimationTrackEditor;
class Control;

// The shaded areas and marker lines that a track row and a group header
// draw over the time area in the same way.
namespace AnimationTrackOverlays {

// The visible window of the time area, in seconds and pixels.
struct TimeView {
	double length = 0;
	double scroll = 0;
	float scale = 1;
	// The time area runs from `limit` to `limit_end`.
	int limit = 0;
	int limit_end = 0;
};

// The first pixel past the end of the animation, never left of the time area.
int get_unavailable_start(const TimeView &in_view);

struct PixelSpan {
	bool visible = false;
	float begin = 0;
	float end = 0;
};

// Clips a section between two marker times to the time area.
PixelSpan get_section_span(double in_start, double in_end, const TimeView &in_view);

// Finds where a marker line is drawn. A marker outside the time area has no column.
bool find_marker_column(double in_time, const TimeView &in_view, float &out_x);

void draw_unavailable_area(Control &in_canvas, const TimeView &in_view);
void draw_section_preview(Control &in_canvas, const TimeView &in_view, const Animation &in_animation, AnimationTrackEditor &in_editor);
void draw_marker_lines(Control &in_canvas, const TimeView &in_view, const Animation &in_animation, AnimationTrackEditor &in_editor);

} //namespace AnimationTrackOverlays
