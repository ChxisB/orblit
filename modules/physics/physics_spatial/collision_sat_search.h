/**************************************************************************/
/*  collision_sat_search.h                                                */

#pragma once

#include "collision_solver_spatial.h"
#include "gjk_epa.h"
#include "shape_spatial.h"

#include "core/math/geometry_spatial.h"

// The separating axis test. Two convex shapes are apart when some axis keeps their shadows apart.
// The axis with the smallest overlap is the shortest way to push them out of each other.

// Collects the contacts of one shape pair and hands each to the caller.
struct SatContactSink {
	OrblitCollisionSolver3D::CallbackResult report = nullptr; // Null when the caller only asks whether they touch.
	void *userdata = nullptr;
	Vector3 *cached_axis = nullptr; // The last axis of this pair, kept by the caller to try first next time.
	Vector3 axis; // The axis of least overlap. It points from the second shape to the first.
	bool swapped = false; // The caller passed the shapes in the other order.
	bool touching = false;

	// Turns the normal to run from point A to point B and reports in the caller's order.
	_FORCE_INLINE_ void emit(const Vector3 &in_point_a, const Vector3 &in_point_b, Vector3 in_normal) {
		if (in_normal.dot(in_point_b - in_point_a) < 0) {
			in_normal = -in_normal;
		}
		if (swapped) {
			report(in_point_b, 0, in_point_a, 0, -in_normal, userdata);
		} else {
			report(in_point_a, 0, in_point_b, 0, in_normal, userdata);
		}
	}

	// Drops a point onto the plane of the other shape. Reports it when the point lies past the plane.
	_FORCE_INLINE_ void emit_onto(const Plane &in_plane, const Vector3 &in_point) {
		const real_t height = in_plane.distance_to(in_point);
		const Vector3 foot = in_point - in_plane.normal * height;
		if (axis.dot(in_point) >= axis.dot(foot)) {
			return;
		}
		emit(in_point, foot, in_plane.get_normal());
	}
};

// The two shapes of one test, in the order of the pair table.
struct SatPair {
	const OrblitShape3D *shape_a = nullptr;
	const OrblitShape3D *shape_b = nullptr;
	const Transform3D *xform_a = nullptr;
	const Transform3D *xform_b = nullptr;
	real_t margin_a = 0;
	real_t margin_b = 0;
	SatContactSink *sink = nullptr;

	_FORCE_INLINE_ bool has_margin() const { return margin_a != 0.0 || margin_b != 0.0; }
};

static constexpr int SAT_MAX_FEATURE_POINTS = 16;

// The part of a shape that reaches furthest one way, in world space: a point, an edge, a face or a circle.
struct SatFeature {
	Vector3 points[SAT_MAX_FEATURE_POINTS];
	int count = 0;
	OrblitShape3D::FeatureType type = OrblitShape3D::FEATURE_POINT;
};

void sat_report_contacts(const SatFeature &in_a, const SatFeature &in_b, SatContactSink &io_sink);
void sat_touch_face_face(const SatFeature &in_a, const SatFeature &in_b, SatContactSink &io_sink);
void sat_touch_edge_circle(const SatFeature &in_a, const SatFeature &in_b, SatContactSink &io_sink);
void sat_touch_face_circle(const SatFeature &in_a, const SatFeature &in_b, SatContactSink &io_sink);
void sat_touch_circle_circle(const SatFeature &in_a, const SatFeature &in_b, SatContactSink &io_sink);

// Whether the axis leaves a mesh triangle through an edge or corner that its neighbors leave nearly flat.
bool sat_is_seam_axis(const OrblitFaceShape3D &in_face, const Vector3 &in_local_axis);

// Where the segment between two points crosses the plane.
_FORCE_INLINE_ Vector3 sat_plane_crossing(const Plane &in_plane, const Vector3 &in_from, const Vector3 &in_to) {
	const Vector3 step = in_to - in_from;
	const real_t rate = in_plane.normal.dot(step);
	const real_t fraction = -(in_plane.normal.dot(in_from) - in_plane.d) / rate;
	return in_from + step * fraction;
}

// A mesh triangle in world space.
struct SatTriangle {
	Vector3 vertex[3];
	Vector3 normal;

	_FORCE_INLINE_ SatTriangle(const OrblitFaceShape3D &in_face, const Transform3D &in_xform) :
			vertex{ in_xform.xform(in_face.vertex[0]), in_xform.xform(in_face.vertex[1]), in_xform.xform(in_face.vertex[2]) },
			normal((vertex[0] - vertex[2]).cross(vertex[0] - vertex[1]).normalized()) {}

	// The axis or its opposite, whichever leaves by the front of the triangle.
	_FORCE_INLINE_ Vector3 facing(const Vector3 &in_axis) const { return in_axis.dot(normal) < 0.0 ? -in_axis : in_axis; }
};

struct SatSphere {
	Vector3 center;
	real_t radius = 0; // Already scaled.
};

// Physics shapes scale evenly, so one row of the basis gives the scale.
_FORCE_INLINE_ real_t sat_get_scale(const Transform3D &in_xform) {
	return in_xform.basis[0].length();
}

// From the middle of a capsule to the center of one end ball.
_FORCE_INLINE_ Vector3 sat_get_capsule_spine(const OrblitCapsuleShape3D &in_capsule, const Transform3D &in_xform) {
	return in_xform.basis.get_column(1) * (in_capsule.get_height() * 0.5 - in_capsule.get_radius());
}

// Reports a sphere against the point of a solid nearest to its center.
_FORCE_INLINE_ void sat_touch_sphere_point(const SatPair &in_pair, const SatSphere &in_sphere, const Vector3 &in_nearest) {
	SatContactSink &sink = *in_pair.sink;
	const Vector3 delta = in_nearest - in_sphere.center;
	const real_t length = delta.length();
	if (length > in_sphere.radius + in_pair.margin_a + in_pair.margin_b) {
		return;
	}
	sink.touching = true;
	if (!sink.report) {
		return;
	}
	// A center on the nearest point gives no direction, so push out from the middle of the solid.
	const Vector3 axis = length == 0 ? (in_pair.xform_b->origin - in_nearest).normalized() : delta / length;
	const Vector3 on_sphere = in_sphere.center + (in_sphere.radius + in_pair.margin_a) * axis;
	sink.emit(on_sphere, in_pair.has_margin() ? in_nearest - in_pair.margin_b * axis : in_nearest, axis);
}

// The eight corners of a box in world space. Bits 2, 1 and 0 of the index pick the side along x, y and z.
_FORCE_INLINE_ void sat_get_box_corners(const OrblitBoxShape3D &in_box, const Transform3D &in_xform, Vector3 (&out_corners)[8]) {
	for (int i = 0; i < 8; i++) {
		Vector3 extent = in_box.get_half_extents();
		extent.x *= (i & 4) ? 1 : -1;
		extent.y *= (i & 2) ? 1 : -1;
		extent.z *= (i & 1) ? 1 : -1;
		out_corners[i] = in_xform.origin;
		for (int axis = 0; axis < 3; axis++) {
			out_corners[i] += in_xform.basis.get_column(axis) * extent[axis];
		}
	}
}

// The corner of a box on the side that an offset from its center points to.
_FORCE_INLINE_ Vector3 sat_get_box_corner_toward(const OrblitBoxShape3D &in_box, const Transform3D &in_xform, const Vector3 &in_offset) {
	const Vector3 local = in_xform.basis.xform_inv(in_offset);
	const Vector3 half = in_box.get_half_extents();
	return in_xform.xform(Vector3(local.x < 0 ? -half.x : half.x, local.y < 0 ? -half.y : half.y, local.z < 0 ? -half.z : half.z));
}

// Tries axes on one pair and keeps the one with the least overlap. One axis without overlap ends the test.
template <typename ShapeA, typename ShapeB>
class SatAxisSearch {
	const SatPair pair;
	const bool thick;
	real_t best_depth = 1e15;
	Vector3 best_axis;

public:
	explicit SatAxisSearch(const SatPair &in_pair) :
			pair(in_pair), thick(in_pair.has_margin()) {}

	_FORCE_INLINE_ const ShapeA &shape_a() const { return *static_cast<const ShapeA *>(pair.shape_a); }
	_FORCE_INLINE_ const ShapeB &shape_b() const { return *static_cast<const ShapeB *>(pair.shape_b); }
	_FORCE_INLINE_ const Transform3D &xform_a() const { return *pair.xform_a; }
	_FORCE_INLINE_ const Transform3D &xform_b() const { return *pair.xform_b; }
	// Margins round the shapes, which needs more axes around corners and edges.
	_FORCE_INLINE_ bool has_margin() const { return thick; }

	// False when the axis keeps the shapes apart.
	_FORCE_INLINE_ bool try_axis(const Vector3 &in_axis) {
		const Vector3 axis = in_axis.is_zero_approx() ? Vector3(0.0, 1.0, 0.0) : in_axis;
		real_t low_a = 0.0;
		real_t high_a = 0.0;
		real_t low_b = 0.0;
		real_t high_b = 0.0;
		shape_a().project_range(axis, xform_a(), low_a, high_a);
		shape_b().project_range(axis, xform_b(), low_b, high_b);
		if (thick) {
			low_a -= pair.margin_a;
			high_a += pair.margin_a;
			low_b -= pair.margin_b;
			high_b += pair.margin_b;
		}

		// Widen B's shadow by half of A's and move it by A's middle. The two overlap if it still covers zero.
		low_b -= (high_a - low_a) * 0.5;
		high_b += (high_a - low_a) * 0.5;
		low_b -= (low_a + high_a) * 0.5;
		high_b -= (low_a + high_a) * 0.5;
		if (low_b > 0.0 || high_b < 0.0) {
			return false;
		}

		const real_t backward = Math::abs(low_b);
		if (high_b < backward) {
			_keep_if_shallower(high_b, axis);
		} else {
			_keep_if_shallower(backward, -axis);
		}
		return true;
	}

	_FORCE_INLINE_ bool try_cached_axis() {
		const Vector3 *cached = pair.sink->cached_axis;
		return !cached || *cached == Vector3() || try_axis(*cached);
	}

	bool try_basis_axes(const Basis &in_basis) {
		for (int i = 0; i < 3; i++) {
			if (!try_axis(in_basis.get_column(i).normalized())) {
				return false;
			}
		}
		return true;
	}

	// Each axis of a box against one straight line. Parallel ones give no axis.
	bool try_basis_crosses(const Basis &in_basis, const Vector3 &in_line) {
		for (int i = 0; i < 3; i++) {
			const Vector3 axis = in_basis.get_column(i).cross(in_line);
			if (Math::is_zero_approx(axis.length_squared())) {
				continue;
			}
			if (!try_axis(axis.normalized())) {
				return false;
			}
		}
		return true;
	}

	bool try_hull_faces(const Geometry3D::MeshData &in_mesh, const Transform3D &in_xform) {
		const Basis normal_basis = in_xform.basis.inverse().transposed();
		for (const Geometry3D::MeshData::Face &face : in_mesh.faces) {
			if (!try_axis(normal_basis.xform(face.plane.normal).normalized())) {
				return false;
			}
		}
		return true;
	}

	// Curved sides give no finite list of axes, so GJK and EPA propose the one of least overlap.
	bool try_solver_axis() {
		return gjk_epa_calculate_penetration(pair.shape_a, xform_a(), pair.shape_b, xform_b(), &_try_contact_axis, this, false, pair.margin_a, pair.margin_b);
	}

	// Call after every axis overlapped. Reports the contacts along the best one.
	_FORCE_INLINE_ void report() {
		SatContactSink &sink = *pair.sink;
		if (best_axis == Vector3()) {
			return;
		}
		if (sink.cached_axis) {
			*sink.cached_axis = best_axis;
		}
		if (sink.report) {
			_report_features(sink);
		}
		sink.touching = true;
	}

	// The same for a second shape that is a mesh triangle, which has a front and seams.
	_FORCE_INLINE_ void report_triangle(const SatTriangle &in_triangle) {
		const OrblitFaceShape3D &face = shape_b();
		// A one sided triangle ignores a body behind it, or turns the axis back to the front when asked to.
		if (!face.backface_collision && best_axis.dot(in_triangle.normal) < -0.0002) {
			if (!face.invert_backface_collision) {
				return;
			}
			best_axis = best_axis.bounce(in_triangle.normal);
		}
		// A seam of the mesh gets the face normal, as its neighbor would give it, so bodies do not catch on it.
		if (sat_is_seam_axis(face, xform_b().basis.xform_inv(best_axis).normalized())) {
			best_axis = _get_shallow_exit(in_triangle.normal, in_triangle.vertex[0]);
		}
		report();
	}

private:
	_FORCE_INLINE_ void _keep_if_shallower(real_t in_depth, const Vector3 &in_axis) {
		if (in_depth < best_depth) {
			best_depth = in_depth;
			best_axis = in_axis;
		}
	}

	// The way out of a plane that moves the first shape least. A flat contact leaves by the side the body is on.
	_FORCE_INLINE_ Vector3 _get_shallow_exit(const Vector3 &in_normal, const Vector3 &in_point_on_plane) const {
		real_t low = 0;
		real_t high = 0;
		shape_a().project_range(in_normal, xform_a(), low, high);
		const real_t plane = in_normal.dot(in_point_on_plane);
		return plane - low <= high - plane ? in_normal : -in_normal;
	}

	template <typename Shape>
	static _FORCE_INLINE_ void _fill_feature(const Shape &in_shape, const Transform3D &in_xform, const Vector3 &in_direction, SatFeature &out_feature) {
		in_shape.get_supports(in_xform.basis.xform_inv(in_direction).normalized(), SAT_MAX_FEATURE_POINTS, out_feature.points, out_feature.count, out_feature.type);
		for (int i = 0; i < out_feature.count; i++) {
			out_feature.points[i] = in_xform.xform(out_feature.points[i]);
		}
	}

	static _FORCE_INLINE_ void _move_feature(SatFeature &io_feature, const Vector3 &in_offset) {
		for (int i = 0; i < io_feature.count; i++) {
			io_feature.points[i] += in_offset;
		}
	}

	_FORCE_INLINE_ void _report_features(SatContactSink &io_sink) {
		SatFeature feature_a;
		SatFeature feature_b;
		_fill_feature(shape_a(), xform_a(), -best_axis, feature_a);
		_fill_feature(shape_b(), xform_b(), best_axis, feature_b);
		if (thick) {
			_move_feature(feature_a, -best_axis * pair.margin_a);
			_move_feature(feature_b, best_axis * pair.margin_b);
		}
		io_sink.axis = best_axis;
		sat_report_contacts(feature_a, feature_b, io_sink);
	}

	static void _try_contact_axis(const Vector3 &in_point_a, int, const Vector3 &in_point_b, int, const Vector3 &, void *in_search) {
		SatAxisSearch &search = *static_cast<SatAxisSearch *>(in_search);
		const Vector3 axis = in_point_b - in_point_a;
		const real_t depth = axis.length();
		// Only an axis clearly shallower than the best is worth projecting again.
		if (search.best_depth - depth > 0.001) {
			search.try_axis(axis / depth);
		}
	}
};
