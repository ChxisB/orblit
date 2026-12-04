/**************************************************************************/
/*  path_spatial_rules.cpp                                                */

#include "path_spatial_rules.h"

#include "core/math/geometry_planar.h"

namespace path_spatial_rules {

Vector3 mirrored_handle(const Vector3 &p_handle, bool p_same_length, float p_own_length) {
	return p_same_length ? -p_handle : -p_handle.normalized() * p_own_length;
}

bool leans_toward(const Vector3 &p_drag, const Vector3 &p_first, const Vector3 &p_second) {
	return Math::abs(p_drag.angle_to(p_first)) < Math::abs(p_drag.angle_to(p_second));
}

EdgeHit nearest_edge(const Vector<Vector3> &p_tessellated, const Vector<Vector3> &p_points, const Vector<Vector2> &p_screen, const Vector2 &p_mouse, float p_reach) {
	const int count = p_tessellated.size();
	EdgeHit hit;
	float best = p_reach;
	int start = 0;
	for (int segment = 0; segment < p_points.size() - 1 && start < count; segment++) {
		int at = start;
		// The tessellation holds every curve point, which ends the segment.
		for (; at < count && p_tessellated[at] != p_points[segment + 1]; at++) {
			if (at + 1 == count || p_tessellated[at] == p_tessellated[at + 1]) {
				continue;
			}
			const float distance = Geometry2D::get_closest_point_to_segment(p_mouse, p_screen[at], p_screen[at + 1]).distance_to(p_mouse);
			if (distance < best) {
				best = distance;
				hit = { segment, at };
			}
		}
		start = at == start ? start + 1 : at;
	}
	return hit;
}

Vector<Vector3> direction_marks(const Vector<Transform3D> &p_frames) {
	Vector<Vector3> marks;
	marks.resize((p_frames.size() + 3) / 4 * 4);
	Vector3 *out = marks.ptrw();
	for (int i = 0; i < p_frames.size(); i += 4) {
		const Vector3 at = p_frames[i].origin;
		const Vector3 side = p_frames[i].basis.get_column(0);
		const Vector3 up = p_frames[i].basis.get_column(1);
		const Vector3 forward = p_frames[i].basis.get_column(2);
		*out++ = at;
		*out++ = at + (side + forward - up * 0.3) * 0.06;
		*out++ = at;
		*out++ = at + (-side + forward - up * 0.3) * 0.06;
	}
	return marks;
}

Vector<Vector3> tilt_disk(const Vector3 &p_center, const Basis &p_posture, float p_radius) {
	const Vector3 side = p_posture.get_column(0);
	const Vector3 up = p_posture.get_column(1);
	constexpr int sides = 36;

	Vector<Vector3> disk;
	disk.resize(sides + 2);
	Vector3 *out = disk.ptrw();
	// The line starts at the center, which draws a spoke to the rim.
	*out++ = p_center;
	for (int i = 0; i <= sides; i++) {
		const float angle = Math::TAU * i / sides;
		const Vector3 edge = std::sin(angle) * side + std::cos(angle) * up;
		*out++ = p_center + edge * p_radius;
	}
	return disk;
}

} // namespace path_spatial_rules
