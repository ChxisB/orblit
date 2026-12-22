/**************************************************************************/
/*  animation_bezier_rules.h                                              */

#pragma once

#include "core/containers/hash_set.h"
#include "core/math/rect2.h"
#include "core/math/vector2.h"
#include "core/math/vector2i.h"
#include "core/string/ustring.h"
#include "scene/resources/animation.h"

// The arithmetic behind the bezier track view: where a key is drawn, how a pending move or scale
// changes it, and how handles and the box around a selection react to the pointer. Nothing here
// reads the scene tree, the theme or the undo stack.
namespace AnimationBezierRules {

// Maps the time and value of a key to a pixel and back. The curve area starts `name_limit` pixels from
// the left and shows the timeline from `scroll` seconds on at `scale` pixels per second. Values are
// centered vertically around `v_scroll`, with `v_zoom` units per pixel.
struct CurveView {
	double scroll = 0;
	float scale = 1;
	int name_limit = 0;
	float height = 0;
	float v_scroll = 0;
	float v_zoom = 1;

	double get_x(double in_time) const;
	double get_time(float in_x) const;
	float get_y(float in_value) const;
	float get_value(float in_y) const;
};

// What a drag in progress does to the keys that are selected. A move shifts both axes. A scale grows
// each axis around a pivot and then shifts it by the offset of the grabbed side.
struct SelectionTransform {
	enum class Kind {
		NONE,
		MOVE,
		SCALE,
	};

	Kind kind = Kind::NONE;
	Vector2 move_offset;
	Vector2 scale_offset;
	Vector2 scale_pivot;
	Vector2 scale = Vector2(1, 1);

	static SelectionTransform moved(const Vector2 &in_offset);
	static SelectionTransform scaled(const Vector2 &in_offset, const Vector2 &in_pivot, const Vector2 &in_scale);

	real_t map_time(double in_time) const;
	real_t map_value(real_t in_value) const;
};

// A line cut to the columns from `in_left` to `in_right`.
struct Segment {
	Vector2 from;
	Vector2 to;
	bool visible = false;
};
Segment clip_segment(const Vector2 &in_from, const Vector2 &in_to, int in_left, int in_right);

// The height of one bezier segment at a time. The parameter that gives that time is narrowed down
// by bisection, because the curve is only known as a function of the parameter.
float get_segment_height(const Vector2 &in_start, const Vector2 &in_out_control, const Vector2 &in_in_control, const Vector2 &in_end, float in_time);

// The distance between two value guide lines in value units, and the step their labels are rounded to.
struct GuideSpacing {
	float scale = 0;
	float step = 0;
};
GuideSpacing get_guide_spacing(float in_min_left_scale, float in_v_zoom);

// The hue of a track row. Vector components get fixed hues, any other name is hashed.
float get_track_hue(const String &in_subpath);

enum class CursorKind {
	NONE,
	MOVE,
	FDIAG,
	BDIAG,
	HORIZONTAL,
	VERTICAL,
};
// The cursor while a box scale runs, or NONE when no side is grabbed.
CursorKind get_scaling_cursor(const Vector2i &in_sides);
// The cursor over the handle strip around the selection box. `in_rel_pos` is measured from the box corner.
CursorKind get_hover_cursor(const Vector2i &in_rel_pos, const Size2 &in_box_size);

// Which sides of the selection box a press grabs: -1 left or top, 1 right or bottom, 0 neither.
// A side only counts when the box has some extent along that axis.
Vector2i get_grabbed_sides(const Vector2i &in_rel_pos, const Size2 &in_box_size);

// Pulls the pointer toward the box on one axis, by at most `in_handle_length`, so the cursor sits inside
// the handle that is dragged. `in_side` is the grabbed side and `in_scale` the scale so far, because a
// negative scale turns the box inside out.
float pull_pointer_inside(float in_pointer, float in_box_start, float in_box_size, float in_scale, int in_side, int in_handle_length);

// The length from the edge that stays put to the pointer, measured along the grown direction.
float get_scaled_extent(float in_pointer, float in_box_start, float in_box_size, float in_scale, int in_side);

// The scale after the box has been stretched to `in_extent`. A scale never becomes exactly zero.
float get_next_scale(float in_scale, float in_extent, float in_box_size);

// How far dragged keys shift in time. The shift starts once the pointer clears the pivot by more than
// an epsilon, and from then on it follows the snapped time.
float get_time_shift(float in_pivot, float in_snapped_time, float in_delta, float in_current_shift);

// Keeps the axis the pointer moved most along and drops the other.
Point2 lock_to_dominant_axis(const Point2 &in_pos, const Point2 &in_origin);

// The handle on the other side of a key after one side moved. A balanced key keeps the length of the
// other handle and turns it against the moved one. A mirrored key copies the moved one. Any other mode
// leaves the other handle alone. `in_ratio` is the aspect of the view, pixels per second over units per pixel.
Vector2 get_counter_handle(const Vector2 &in_moved, const Vector2 &in_other, Animation::HandleMode in_mode, real_t in_ratio);

// Track indices after the track at `in_removed` is gone. That index drops out, later ones move up by one.
HashSet<int> get_indices_after_removal(const HashSet<int> &in_indices, int in_removed);

// How the view scrolls and zooms so that values from `in_min` to `in_max` fill most of the area.
// A flat range only scrolls.
struct VerticalFit {
	real_t scroll = 0;
	bool changes_zoom = false;
	real_t zoom = 1;
};
VerticalFit get_vertical_fit(real_t in_min, real_t in_max, float in_view_height);

// How the timeline scrolls and zooms so that a time range fills the area. `zoom_step` is taken away
// from the maximum of the zoom slider.
struct FocusRange {
	real_t start_time = 0;
	float zoom_step = 0;
};
FocusRange get_focus_range(real_t in_min_time, real_t in_max_time, float in_width);

// The smallest and largest time and value of a set of keys.
struct KeyExtents {
	real_t min_time = Math::INF;
	real_t max_time = -Math::INF;
	real_t min_value = Math::INF;
	real_t max_value = -Math::INF;

	void include_value(real_t in_value);
	void include(real_t in_time, real_t in_value);
};

} //namespace AnimationBezierRules
