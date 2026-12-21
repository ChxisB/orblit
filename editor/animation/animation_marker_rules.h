/**************************************************************************/
/*  animation_marker_rules.h                                              */

#pragma once

#include "core/containers/vector.h"
#include "core/math/rect2.h"
#include "core/string/ustring.h"
#include "scene/resources/animation.h"

// The arithmetic behind the marker row: where a marker sits, which one a click hits and how far a drag moves.
// Nothing here reads the scene tree or the theme.
namespace AnimationMarkerRules {

// How the timeline maps time to the row: seconds scrolled off the left, pixels per second, and the
// pixel where the track area starts.
struct MarkerView {
	double scroll = 0;
	float scale = 1;
	int name_limit = 0;
};

float get_marker_x(double in_time, const MarkerView &in_view);
float get_time_at_x(float in_x, const MarkerView &in_view);

enum class HitOrder {
	// The first marker wins a tie, as when selecting.
	FORWARD,
	// The marker drawn last wins a tie, as when hovering.
	REVERSE,
};

// The index of the marker that a pointer position hits, or -1. Each marker has a key box that is
// positioned at its time. When boxes overlap, the marker whose center is nearest to the pointer wins,
// unless `in_by_distance` is false, where the first hit in the given order wins.
int find_marker_at(const Vector<double> &in_times, const Rect2 &in_key_box, const MarkerView &in_view, const Point2 &in_pos, HitOrder in_order, bool in_by_distance);

// The markers with the smallest and the largest time. Fewer than two markers have no section.
struct SectionEnds {
	int first = -1;
	int last = -1;
};
SectionEnds get_section_ends(const Vector<double> &in_times);

// A drag moves the markers once the pointer has really left the pivot, or once a move already runs.
struct MoveStep {
	float offset = 0;
	bool effective = false;
};
MoveStep get_move_step(float in_pivot, float in_snapped_time, float in_delta, float in_current_offset);

// "new_marker", or "new_marker_2" and on when the name is taken.
String get_unused_marker_name(const Animation &in_animation);

} //namespace AnimationMarkerRules
