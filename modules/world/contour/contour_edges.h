/**************************************************************************/
/*  contour_edges.h                                                       */

#pragma once

#include "core/containers/vector.h"
#include "core/variant/variant.h"

// Splits a tessellated outline into runs of edge. A run is a stretch where
// the outward normal stays in one angle range and no sharp corner sits
// inside it. It reads the outline and builds nothing.
//
// Angles are in degrees. A normal that points up is 0, right is 90, left is
// -90 and down is 180. The outward side is the left of travel on a screen
// with y down.
class ContourEdges {
public:
	// Both ends are inside. The range may wrap past 180, so a ceiling is 135
	// to -135. A range of 360 degrees or more holds every angle.
	struct Range {
		float from_degrees = 0.0f;
		float to_degrees = 0.0f;

		bool contains(float in_angle_degrees) const;
	};

	// How one end of a run meets what is beside it. A cap is where a taper
	// piece goes. At a corner both runs report the same join, and the run
	// that ends there draws the piece.
	enum Join {
		JOIN_CAP,
		JOIN_OUTER,
		JOIN_INNER,
	};

	struct Options {
		// In order of priority. The first range that holds a normal wins.
		Vector<Range> ranges;
		// A turn of this many degrees or more is a sharp corner.
		float corner_degrees = 40.0f;
		// A closed outline ends on its first vertex, as
		// ContourPoints::get_outline returns it.
		bool closed = false;
	};

	// The segments first, first + 1 and so on for count segments. A closed
	// outline wraps past the last segment. Segment i joins vertex i to the
	// next one.
	struct Run {
		int range = 0;
		int first = 0;
		int count = 0;
		// The run is a whole closed outline. Its joins mean nothing.
		bool loop = false;
		Join start = JOIN_CAP;
		Join end = JOIN_CAP;
		// The size of the turn at a corner end, in degrees. Zero for a cap.
		float start_turn_degrees = 0.0f;
		float end_turn_degrees = 0.0f;
	};

	// The vertices of a closed outline without the one that repeats the
	// first. An open outline keeps all of its vertices.
	static int get_vertex_count(const PackedVector2Array &in_outline, bool in_closed);

	// 1 when the outside is the left of travel. -1 when a closed outline runs
	// the other way round, so the outside is the right.
	static float get_orientation(const PackedVector2Array &in_outline, bool in_closed);

	// Runs in outline order. A segment that matches no range, or has no
	// length, is in no run. The outline must not repeat a vertex in a row.
	static Vector<Run> find_runs(const PackedVector2Array &in_outline, const Options &in_options);
};
