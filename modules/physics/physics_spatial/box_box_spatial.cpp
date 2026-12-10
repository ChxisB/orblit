/**************************************************************************/
/*  box_box_spatial.cpp                                                      */

#include "box_box_spatial.h"

// Named, not anonymous: the unity build joins this file with the rest of the module, and an anonymous Pair
// would clash with the core template.
namespace OrblitBoxBox3DParts {

using Box = OrblitBoxBox3D::Box;
using Manifold = OrblitBoxBox3D::Manifold;

// Edge pairs closer to parallel than this give no axis of their own. Their cross product is mostly rounding error,
// and the face axes part such boxes anyway.
constexpr real_t PARALLEL_SQ = 1e-4;
// Added to each cosine's size, so rounding never parts boxes whose axes are nearly parallel.
constexpr real_t COSINE_EPSILON = 1e-6;
// A face of B must beat the best face of A by this much to become the reference. Without it a resting stack swaps
// faces from step to step, its points move and it loses its warm start.
constexpr real_t FACE_TOLERANCE = 0.0005;
// An edge pair must beat the reference face by this much before it gives the contact.
constexpr real_t EDGE_TOLERANCE = 0.005;
constexpr real_t NO_AXIS = -real_t(Math::INF);

constexpr uint8_t FIRST_FACE_B = 3;
constexpr uint8_t FIRST_EDGE = 6;

enum Kind {
	KIND_FACE_A,
	KIND_FACE_B,
	KIND_EDGE,
	KIND_COUNT,
};

Kind kind_of(uint8_t p_axis) {
	if (p_axis < FIRST_FACE_B) {
		return KIND_FACE_A;
	}
	return p_axis < FIRST_EDGE ? KIND_FACE_B : KIND_EDGE;
}

// A convex polygon in the frame of a reference face. Each point holds two coordinates across the face and its
// height above it.
struct Polygon {
	Vector3 points[Manifold::MAX_POINTS];
	int count = 0;

	// The part where p_sign * point[p_coord] <= p_limit. A cut point takes the height of the edge it cuts. Each cut
	// adds at most one point to a convex polygon, so four cuts of a quad fit in eight.
	Polygon clipped(int p_coord, real_t p_sign, real_t p_limit) const {
		Polygon out;
		for (int i = 0; i < count; i++) {
			const Vector3 &a = points[i];
			const Vector3 &b = points[(i + 1) % count];
			const real_t over_a = p_sign * a[p_coord] - p_limit;
			const real_t over_b = p_sign * b[p_coord] - p_limit;
			if (over_a <= 0.0) {
				out.points[out.count++] = a;
			}
			if (over_a * over_b < 0.0) {
				out.points[out.count++] = a + (b - a) * (over_a / (over_a - over_b));
			}
		}
		return out;
	}
};

// A face of the reference box: its center, the two directions across it and its outward normal.
struct Face {
	Vector3 center;
	Vector3 across_u;
	Vector3 across_v;
	Vector3 normal;

	Vector3 direction_to_face(const Vector3 &p_direction) const {
		return Vector3(p_direction.dot(across_u), p_direction.dot(across_v), p_direction.dot(normal));
	}

	Vector3 point_from_face(const Vector3 &p_point) const {
		return center + across_u * p_point.x + across_v * p_point.y + normal * p_point.z;
	}
};

// The face of p_box that most nearly faces the reference face, in that face's frame.
Polygon incident_polygon(const Box &p_box, const Face &p_face) {
	int facing = 0;
	real_t best = -1.0;
	for (int k = 0; k < 3; k++) {
		const real_t cosine = Math::abs(p_box.axes[k].dot(p_face.normal));
		if (cosine > best) {
			best = cosine;
			facing = k;
		}
	}
	const Vector3 outward = p_box.axes[facing].dot(p_face.normal) > 0.0 ? -p_box.axes[facing] : p_box.axes[facing];
	const Vector3 center = p_face.direction_to_face(p_box.center + outward * p_box.half_extents[facing] - p_face.center);
	const int k_u = (facing + 1) % 3;
	const int k_v = (facing + 2) % 3;
	const Vector3 u = p_face.direction_to_face(p_box.axes[k_u] * p_box.half_extents[k_u]);
	const Vector3 v = p_face.direction_to_face(p_box.axes[k_v] * p_box.half_extents[k_v]);

	Polygon polygon;
	polygon.count = 4;
	polygon.points[0] = center + u + v;
	polygon.points[1] = center - u + v;
	polygon.points[2] = center - u - v;
	polygon.points[3] = center + u - v;
	return polygon;
}

// The center of the edge of p_box along axis p_along that reaches furthest in p_direction.
Vector3 support_edge_centre(const Box &p_box, int p_along, const Vector3 &p_direction) {
	Vector3 center = p_box.center;
	for (int k = 0; k < 3; k++) {
		if (k != p_along) {
			const Vector3 reach = p_box.axes[k] * p_box.half_extents[k];
			center += p_box.axes[k].dot(p_direction) < 0.0 ? -reach : reach;
		}
	}
	return center;
}

// Per kind of axis, the one where the boxes overlap least. parting is the first axis that parts the boxes by more
// than the margin, or AXIS_COUNT when none does.
struct Axes {
	real_t separation[KIND_COUNT] = { NO_AXIS, NO_AXIS, NO_AXIS };
	uint8_t axis[KIND_COUNT] = { 0, FIRST_FACE_B, FIRST_EDGE };
	uint8_t parting = OrblitBoxBox3D::AXIS_COUNT;
};

// B seen from A: the cosines between their axes and B's center along A's axes.
struct Pair {
	const Box &A;
	const Box &B;
	real_t margin = 0.0;
	real_t cosine[3][3];
	real_t abs_cosine[3][3];
	real_t offset[3];

	Pair(const Box &p_A, const Box &p_B, real_t p_margin) :
			A(p_A), B(p_B), margin(p_margin) {
		const Vector3 between = B.center - A.center;
		for (int i = 0; i < 3; i++) {
			offset[i] = between.dot(A.axes[i]);
			for (int j = 0; j < 3; j++) {
				cosine[i][j] = A.axes[i].dot(B.axes[j]);
				abs_cosine[i][j] = Math::abs(cosine[i][j]) + COSINE_EPSILON;
			}
		}
	}

	real_t face_A_separation(int i) const {
		const real_t radius_B = B.half_extents.x * abs_cosine[i][0] + B.half_extents.y * abs_cosine[i][1] + B.half_extents.z * abs_cosine[i][2];
		return Math::abs(offset[i]) - A.half_extents[i] - radius_B;
	}

	real_t face_B_separation(int j) const {
		const real_t distance = offset[0] * cosine[0][j] + offset[1] * cosine[1][j] + offset[2] * cosine[2][j];
		const real_t radius_A = A.half_extents.x * abs_cosine[0][j] + A.half_extents.y * abs_cosine[1][j] + A.half_extents.z * abs_cosine[2][j];
		return Math::abs(distance) - radius_A - B.half_extents[j];
	}

	// Along the cross product of A's axis i and B's axis j, written in A's frame.
	real_t edge_separation(int i, int j) const {
		const real_t length_sq = 1.0 - cosine[i][j] * cosine[i][j];
		if (length_sq < PARALLEL_SQ) {
			return NO_AXIS;
		}
		const int i1 = (i + 1) % 3;
		const int i2 = (i + 2) % 3;
		const int j1 = (j + 1) % 3;
		const int j2 = (j + 2) % 3;
		const real_t distance = Math::abs(offset[i2] * cosine[i1][j] - offset[i1] * cosine[i2][j]);
		const real_t radius_A = A.half_extents[i1] * abs_cosine[i2][j] + A.half_extents[i2] * abs_cosine[i1][j];
		const real_t radius_B = B.half_extents[j1] * abs_cosine[i][j2] + B.half_extents[j2] * abs_cosine[i][j1];
		return (distance - radius_A - radius_B) / Math::sqrt(length_sq);
	}

	// How far apart the boxes lie along an axis. Negative means they overlap by that much.
	real_t separation(uint8_t p_axis) const {
		switch (kind_of(p_axis)) {
			case KIND_FACE_A:
				return face_A_separation(p_axis);
			case KIND_FACE_B:
				return face_B_separation(p_axis - FIRST_FACE_B);
			default:
				return edge_separation((p_axis - FIRST_EDGE) / 3, (p_axis - FIRST_EDGE) % 3);
		}
	}

	Axes find_axes() const {
		Axes axes;
		for (uint8_t axis = 0; axis < OrblitBoxBox3D::AXIS_COUNT; axis++) {
			const real_t separation_here = separation(axis);
			if (separation_here > margin) {
				axes.parting = axis;
				return axes;
			}
			const Kind kind = kind_of(axis);
			if (separation_here > axes.separation[kind]) {
				axes.separation[kind] = separation_here;
				axes.axis[kind] = axis;
			}
		}
		return axes;
	}

	// Clips the incident face against the sides of the reference face. Each point under the margin is a contact.
	void build_face(uint8_t p_axis, Manifold &r_manifold) const {
		const bool on_B = p_axis >= FIRST_FACE_B;
		const Box &reference = on_B ? B : A;
		const Box &incident = on_B ? A : B;
		const int k = on_B ? p_axis - FIRST_FACE_B : p_axis;
		const int k_u = (k + 1) % 3;
		const int k_v = (k + 2) % 3;
		const Vector3 &axis = reference.axes[k];
		const Vector3 normal = axis.dot(incident.center - reference.center) < 0.0 ? -axis : axis;
		const Face face = { reference.center + normal * reference.half_extents[k], reference.axes[k_u], reference.axes[k_v], normal };

		const real_t half_u = reference.half_extents[k_u];
		const real_t half_v = reference.half_extents[k_v];
		const Polygon polygon = incident_polygon(incident, face).clipped(0, 1.0, half_u).clipped(0, -1.0, half_u).clipped(1, 1.0, half_v).clipped(1, -1.0, half_v);

		r_manifold.normal = on_B ? -normal : normal;
		for (int i = 0; i < polygon.count; i++) {
			const Vector3 &point = polygon.points[i];
			if (point.z >= margin) {
				continue;
			}
			const Vector3 on_incident = face.point_from_face(point);
			const Vector3 on_reference = on_incident - normal * point.z;
			r_manifold.on_A[r_manifold.count] = on_B ? on_incident : on_reference;
			r_manifold.on_B[r_manifold.count] = on_B ? on_reference : on_incident;
			r_manifold.depth[r_manifold.count] = -point.z;
			r_manifold.count++;
		}
	}

	// One point between the closest points of the two edges.
	void build_edge(uint8_t p_axis, Manifold &r_manifold) const {
		const int i = (p_axis - FIRST_EDGE) / 3;
		const int j = (p_axis - FIRST_EDGE) % 3;
		const Vector3 &along_A = A.axes[i];
		const Vector3 &along_B = B.axes[j];
		Vector3 normal = along_A.cross(along_B).normalized();
		if (normal.dot(B.center - A.center) < 0.0) {
			normal = -normal;
		}
		const Vector3 edge_A = support_edge_centre(A, i, normal);
		const Vector3 edge_B = support_edge_centre(B, j, -normal);

		const Vector3 gap = edge_A - edge_B;
		const real_t c = cosine[i][j];
		const real_t gap_A = along_A.dot(gap);
		const real_t gap_B = along_B.dot(gap);
		const real_t s = CLAMP((c * gap_B - gap_A) / (1.0 - c * c), -A.half_extents[i], A.half_extents[i]);
		const real_t u = CLAMP(gap_B + s * c, -B.half_extents[j], B.half_extents[j]);
		const Vector3 on_A = edge_A + along_A * s;
		const Vector3 on_B = edge_B + along_B * u;
		const real_t separation_here = (on_B - on_A).dot(normal);
		if (separation_here >= margin) {
			return;
		}
		r_manifold.normal = normal;
		r_manifold.on_A[0] = on_A;
		r_manifold.on_B[0] = on_B;
		r_manifold.depth[0] = -separation_here;
		r_manifold.count = 1;
	}

	// A face gives a patch of points that holds a box up, so an edge pair wins only by a clear margin.
	void build(const Axes &p_axes, Manifold &r_manifold) const {
		const bool face_B = p_axes.separation[KIND_FACE_B] > p_axes.separation[KIND_FACE_A] + FACE_TOLERANCE;
		const real_t face = face_B ? p_axes.separation[KIND_FACE_B] : p_axes.separation[KIND_FACE_A];
		const real_t edge = p_axes.separation[KIND_EDGE];
		if (edge > face + EDGE_TOLERANCE) {
			build_edge(p_axes.axis[KIND_EDGE], r_manifold);
			return;
		}
		build_face(face_B ? p_axes.axis[KIND_FACE_B] : p_axes.axis[KIND_FACE_A], r_manifold);
		// Clipping can leave nothing in the margin when the boxes only graze. The edge pair may still touch.
		if (r_manifold.count == 0 && edge > face) {
			build_edge(p_axes.axis[KIND_EDGE], r_manifold);
		}
	}
};

} // namespace OrblitBoxBox3DParts

OrblitBoxBox3D::Box::Box(const Transform3D &p_transform, const Vector3 &p_half_extents) :
		center(p_transform.origin) {
	for (int k = 0; k < 3; k++) {
		const Vector3 column = p_transform.basis.get_column(k);
		const real_t length = column.length();
		// A flattened axis stays zero, and is_orthogonal turns it down.
		axes[k] = length > CMP_EPSILON ? column / length : Vector3();
		half_extents[k] = p_half_extents[k] * length;
	}
}

bool OrblitBoxBox3D::Box::is_orthogonal() const {
	constexpr real_t TOLERANCE = 1e-4;
	const Vector3 zero;
	if (axes[0] == zero || axes[1] == zero || axes[2] == zero) {
		return false;
	}
	return Math::abs(axes[0].dot(axes[1])) < TOLERANCE && Math::abs(axes[0].dot(axes[2])) < TOLERANCE && Math::abs(axes[1].dot(axes[2])) < TOLERANCE;
}

void OrblitBoxBox3D::collide(const Box &p_A, const Box &p_B, real_t p_margin, uint8_t &r_separating_axis, Manifold &r_manifold) {
	r_manifold.count = 0;
	r_manifold.touching = false;
	const OrblitBoxBox3DParts::Pair pair(p_A, p_B, p_margin);
	if (pair.separation(r_separating_axis) > p_margin) {
		return;
	}
	const OrblitBoxBox3DParts::Axes axes = pair.find_axes();
	if (axes.parting < AXIS_COUNT) {
		r_separating_axis = axes.parting;
		return;
	}

	r_manifold.touching = true;
	pair.build(axes, r_manifold);
}
