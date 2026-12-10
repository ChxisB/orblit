/**************************************************************************/
/*  collision_sat_contacts.cpp                                            */

#include "collision_sat_search.h"

// The contact points between two flat features. The features with circles are with the cylinder.

using SatContactFunction = void (*)(const SatFeature &, const SatFeature &, SatContactSink &);

static constexpr int MAX_CLIPPED_POINTS = 32;

static void _touch_point_point(const SatFeature &in_a, const SatFeature &in_b, SatContactSink &io_sink) {
	io_sink.emit(in_a.points[0], in_b.points[0], io_sink.axis);
}

static void _touch_point_edge(const SatFeature &in_a, const SatFeature &in_b, SatContactSink &io_sink) {
	const Vector3 on_edge = Geometry3D::get_closest_point_to_segment_uncapped(in_a.points[0], in_b.points[0], in_b.points[1]);
	io_sink.emit(in_a.points[0], on_edge, io_sink.axis);
}

// A face and a circle both give three points of their plane first.
static void _touch_point_plane(const SatFeature &in_a, const SatFeature &in_b, SatContactSink &io_sink) {
	const Plane plane(in_b.points[0], in_b.points[1], in_b.points[2]);
	io_sink.emit(in_a.points[0], plane.project(in_a.points[0]), plane.get_normal());
}

// Parallel edges touch along a stretch. Its ends are the middle two of the four ends along the line.
static void _touch_parallel_edges(const SatFeature &in_a, const SatFeature &in_b, SatContactSink &io_sink) {
	const Vector3 line = (in_a.points[1] - in_a.points[0]).normalized();
	const Vector3 base_a = in_a.points[0] - line * line.dot(in_a.points[0]);
	const Vector3 base_b = in_b.points[0] - line * line.dot(in_b.points[0]);

	real_t along[4] = { line.dot(in_a.points[0]), line.dot(in_a.points[1]), line.dot(in_b.points[0]), line.dot(in_b.points[1]) };
	SortArray<real_t> sorter;
	sorter.sort(along, 4);

	for (int i = 1; i <= 2; i++) {
		io_sink.emit(base_a + line * along[i], base_b + line * along[i], io_sink.axis);
	}
}

static void _touch_edge_edge(const SatFeature &in_a, const SatFeature &in_b, SatContactSink &io_sink) {
	const Vector3 edge_a = in_a.points[1] - in_a.points[0];
	const Vector3 edge_b = in_b.points[1] - in_b.points[0];
	const Vector3 across = edge_a.cross(edge_b).cross(edge_b);
	if (Math::is_zero_approx(edge_a.dot(across))) {
		_touch_parallel_edges(in_a, in_b, io_sink);
		return;
	}

	const real_t fraction = (across.dot(in_b.points[0]) - in_a.points[0].dot(across)) / edge_a.dot(across);
	const Vector3 on_a = in_a.points[0] + edge_a * CLAMP(fraction, (real_t)0.0, (real_t)1.0);
	const Vector3 on_b = Geometry3D::get_closest_point_to_segment_uncapped(on_a, in_b.points[0], in_b.points[1]);

	// The normal is square to both edges unless they are close to parallel.
	Vector3 normal = edge_a.cross(edge_b);
	const real_t length = normal.length();
	if (length > 1e-3) {
		normal /= length;
	} else {
		normal = io_sink.axis;
	}
	io_sink.emit(on_a, on_b, normal);
}

// Keeps the part of a polygon behind a plane. Returns the new point count, or -1 when it does not fit.
static int _clip_polygon(const Plane &in_clip, const Vector3 *in_points, int in_count, Vector3 *out_points) {
	int count = 0;
	// An edge is not a closed polygon, so its second side adds no crossing.
	const bool is_edge = in_count == 2;
	for (int i = 0; i < in_count; i++) {
		const Vector3 &from = in_points[i];
		const Vector3 &to = in_points[(i + 1) % in_count];
		const real_t from_height = in_clip.distance_to(from);
		const real_t to_height = in_clip.distance_to(to);

		if (from_height <= 0) {
			RETURN_VALUE_IF(count >= MAX_CLIPPED_POINTS, -1);
			out_points[count++] = from;
		}
		if (from_height * to_height < 0 && !(is_edge && i)) {
			RETURN_VALUE_IF(count >= MAX_CLIPPED_POINTS, -1);
			out_points[count++] = sat_plane_crossing(in_clip, from, to);
		}
	}
	return count;
}

// Clips feature A by the sides of face B, then drops what is left onto the plane of B.
void sat_touch_face_face(const SatFeature &in_a, const SatFeature &in_b, SatContactSink &io_sink) {
	Vector3 first[MAX_CLIPPED_POINTS];
	Vector3 second[MAX_CLIPPED_POINTS];
	Vector3 *source = first;
	Vector3 *target = second;
	int count = in_a.count;
	for (int i = 0; i < count; i++) {
		source[i] = in_a.points[i];
	}

	const Plane plane_b(in_b.points[0], in_b.points[1], in_b.points[2]);
	for (int i = 0; i < in_b.count; i++) {
		const Vector3 &from = in_b.points[i];
		const Vector3 &to = in_b.points[(i + 1) % in_b.count];
		const Plane side((from - to).cross(plane_b.normal).normalized(), from);
		count = _clip_polygon(side, source, count, target);
		if (count < 0) {
			return;
		}
		SWAP(source, target);
	}

	for (int i = 0; i < count; i++) {
		io_sink.emit_onto(plane_b, source[i]);
	}
}

#ifdef DEBUG_ENABLED
// A point has one vertex, an edge two, a circle three and a face at least three.
static bool _has_expected_points(const SatFeature &in_feature) {
	static constexpr int FEWEST[4] = { 1, 2, 3, 3 };
	static constexpr int MOST[4] = { 1, 2, SAT_MAX_FEATURE_POINTS, 3 };
	return in_feature.count >= FEWEST[in_feature.type] && in_feature.count <= MOST[in_feature.type];
}
#endif

void sat_report_contacts(const SatFeature &in_a, const SatFeature &in_b, SatContactSink &io_sink) {
#ifdef DEBUG_ENABLED
	RETURN_IF(!_has_expected_points(in_a));
	RETURN_IF(!_has_expected_points(in_b));
#endif

	// Rows and columns are point, edge, face and circle. The second feature is never the simpler one.
	static const SatContactFunction by_types[4][4] = {
		{ _touch_point_point, _touch_point_edge, _touch_point_plane, _touch_point_plane },
		{ nullptr, _touch_edge_edge, sat_touch_face_face, sat_touch_edge_circle },
		{ nullptr, nullptr, sat_touch_face_face, sat_touch_face_circle },
		{ nullptr, nullptr, nullptr, sat_touch_circle_circle },
	};

	if (in_a.type > in_b.type) {
		io_sink.swapped = !io_sink.swapped;
		io_sink.axis = -io_sink.axis;
		by_types[in_b.type][in_a.type](in_b, in_a, io_sink);
	} else {
		by_types[in_a.type][in_b.type](in_a, in_b, io_sink);
	}
}
