/**************************************************************************/
/*  contour_edges.cpp                                                     */

#include "contour_edges.h"

#include "core/math/math_funcs.h"

using Join = ContourEdges::Join;
using Run = ContourEdges::Run;

bool ContourEdges::Range::contains(float in_angle_degrees) const {
	const float width = to_degrees - from_degrees;
	if (width >= 360.0f) {
		return true;
	}
	return Math::fposmod(in_angle_degrees - from_degrees, 360.0f) <= Math::fposmod(width, 360.0f);
}

namespace {

// The outline read as segments. Each segment has a unit direction and the
// index of the range its normal falls in, or -1 when it is not styled.
struct Scan {
	Vector<Vector2> directions;
	Vector<int> ranges;
	bool closed = false;
	float corner_degrees = 0.0f;
	// 1 when the outside is the left of travel, -1 when the outline runs the
	// other way round and the outside is the right.
	float orientation = 1.0f;

	int count() const { return directions.size(); }

	// The segment in_step_arg away, or -1 where an open outline ends.
	int step(int in_segment, int in_step_arg) const {
		const int target = in_segment + in_step_arg;
		if (closed) {
			return (target % count() + count()) % count();
		}
		return target < 0 || target >= count() ? -1 : target;
	}

	// Positive turns away from the outside, so it is an outer corner.
	float turn_degrees(int in_before, int in_after) const {
		const Vector2 a = directions[in_before];
		const Vector2 b = directions[in_after];
		return Math::rad_to_deg(Math::atan2(a.cross(b), a.dot(b))) * orientation;
	}

	bool is_sharp(int in_before, int in_after) const {
		return Math::abs(turn_degrees(in_before, in_after)) >= corner_degrees;
	}

	// True when a run cannot carry on from one segment into the next.
	bool breaks(int in_before, int in_after) const {
		return ranges[in_before] != ranges[in_after] || is_sharp(in_before, in_after);
	}

	// What the end of a run meets. Only a sharp turn between two styled
	// segments is a corner.
	Join join(int in_before, int in_after) const {
		if (in_before < 0 || in_after < 0 || ranges[in_before] < 0 || ranges[in_after] < 0 || !is_sharp(in_before, in_after)) {
			return ContourEdges::JOIN_CAP;
		}
		return turn_degrees(in_before, in_after) > 0.0f ? ContourEdges::JOIN_OUTER : ContourEdges::JOIN_INNER;
	}

	// The first segment that starts a run, or -1 when a closed outline has
	// none. An open outline always starts at 0.
	int first_boundary() const {
		if (!closed) {
			return 0;
		}
		for (int i = 0; i < count(); i++) {
			if (breaks(step(i, -1), i)) {
				return i;
			}
		}
		return -1;
	}
};

int range_of(const Vector<ContourEdges::Range> &in_ranges, const Vector2 &in_direction, float in_orientation) {
	const Vector2 normal = Vector2(in_direction.y, -in_direction.x) * in_orientation;
	const float angle = Math::rad_to_deg(Math::atan2(normal.x, -normal.y));
	for (int i = 0; i < in_ranges.size(); i++) {
		if (in_ranges[i].contains(angle)) {
			return i;
		}
	}
	return -1;
}

Scan read_outline(const PackedVector2Array &in_outline, const ContourEdges::Options &in_options) {
	Scan scan;
	scan.closed = in_options.closed;
	scan.corner_degrees = in_options.corner_degrees;

	const int vertex_count = ContourEdges::get_vertex_count(in_outline, scan.closed);
	const int segment_count = scan.closed ? vertex_count : vertex_count - 1;
	if (segment_count < 1) {
		return scan;
	}
	scan.orientation = ContourEdges::get_orientation(in_outline, scan.closed);
	for (int i = 0; i < segment_count; i++) {
		const Vector2 span = in_outline[(i + 1) % vertex_count] - in_outline[i];
		// shortcut: a segment with no length is not styled, so a repeated
		// vertex ends the run it sits in. Upgrade when a shape needs two
		// points at one place inside one edge.
		const bool has_length = span.length_squared() > CMP_EPSILON2;
		const Vector2 direction = has_length ? span.normalized() : Vector2();
		scan.directions.push_back(direction);
		scan.ranges.push_back(has_length ? range_of(in_options.ranges, direction, scan.orientation) : -1);
	}
	return scan;
}

// Sets the joins of a run, and the turn at each end that is a corner.
void finish_run(const Scan &in_scan, Run &out_run) {
	const int before = in_scan.step(out_run.first, -1);
	const int last = in_scan.step(out_run.first, out_run.count - 1);
	const int after = in_scan.step(last, 1);
	out_run.start = in_scan.join(before, out_run.first);
	out_run.end = in_scan.join(last, after);
	if (out_run.start != ContourEdges::JOIN_CAP) {
		out_run.start_turn_degrees = Math::abs(in_scan.turn_degrees(before, out_run.first));
	}
	if (out_run.end != ContourEdges::JOIN_CAP) {
		out_run.end_turn_degrees = Math::abs(in_scan.turn_degrees(last, after));
	}
}

} // namespace

int ContourEdges::get_vertex_count(const PackedVector2Array &in_outline, bool in_closed) {
	const int count = in_outline.size();
	return in_closed && count > 1 && in_outline[count - 1] == in_outline[0] ? count - 1 : count;
}

// A positive area is clockwise on a screen with y down.
float ContourEdges::get_orientation(const PackedVector2Array &in_outline, bool in_closed) {
	if (!in_closed) {
		return 1.0f;
	}
	const int count = get_vertex_count(in_outline, true);
	float area = 0.0f;
	for (int i = 0; i < count; i++) {
		const Vector2 a = in_outline[i];
		const Vector2 b = in_outline[(i + 1) % count];
		area += a.x * b.y - b.x * a.y;
	}
	return area >= 0.0f ? 1.0f : -1.0f;
}

Vector<Run> ContourEdges::find_runs(const PackedVector2Array &in_outline, const Options &in_options) {
	const Scan scan = read_outline(in_outline, in_options);
	const int total = scan.count();
	Vector<Run> runs;
	const int start = total > 0 ? scan.first_boundary() : -1;
	if (start < 0) {
		if (total > 0 && scan.ranges[0] >= 0) {
			Run loop;
			loop.range = scan.ranges[0];
			loop.count = total;
			loop.loop = true;
			runs.push_back(loop);
		}
		return runs;
	}

	for (int offset = 0; offset < total; offset++) {
		const int segment = (start + offset) % total;
		if (scan.ranges[segment] < 0) {
			continue;
		}
		if (offset > 0 && !scan.breaks(scan.step(segment, -1), segment)) {
			runs.write[runs.size() - 1].count++;
			continue;
		}
		Run run;
		run.range = scan.ranges[segment];
		run.first = segment;
		run.count = 1;
		runs.push_back(run);
	}
	for (Run &run : runs) {
		finish_run(scan, run);
	}
	return runs;
}
