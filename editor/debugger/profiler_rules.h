/**************************************************************************/
/*  profiler_rules.h                                                      */

#pragma once

#include "editor/debugger/editor_profiler.h"
#include "editor/debugger/editor_visual_profiler.h"

// What the profiler tabs work out from their frames. Nothing here draws, so the
// tests check it directly.
namespace ProfilerRules {

using Area = EditorVisualProfiler::Metric::Area;

// One column per signature seen in any frame, then one row per frame, oldest
// first. The newest index says where the ring of frames ends.
[[nodiscard]] Vector<Vector<String>> script_csv(const Vector<EditorProfiler::Metric> &in_history, int in_newest);

// Gives every area a path that names the groups around it.
void set_area_paths(Vector<Area> &r_areas);

// Which of an area's two times a graph half shows, and how tall it is.
struct SpanStyle {
	float Area::*time = nullptr;
	float peak = 0;
	StringName selected;
};

// Adds one frame to a column of color sums, the last row being time zero. A
// span takes the color of the area it starts at, or white when it is selected.
void add_frame_spans(Vector<Color> &r_column, const Vector<Area> &in_areas, const SpanStyle &in_style);

// The path of the area whose span holds a time. Empty above the last span.
[[nodiscard]] StringName area_at(const Vector<Area> &in_areas, float Area::*in_time, float in_value);

} // namespace ProfilerRules
