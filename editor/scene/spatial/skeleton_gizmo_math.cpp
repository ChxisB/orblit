/**************************************************************************/
/*  skeleton_gizmo_math.cpp                                               */

#include "skeleton_gizmo_math.h"

namespace SkeletonGizmoMath {

namespace {

// Collects the vertices of one skeleton. Every `line` call adds the two ends of one line.
class LineBuilder {
	Vector<Vertex> vertices;

public:
	void line(const Vector3 &in_from, int in_from_bone, const Vector3 &in_to, int in_to_bone, ColorSlot in_color) {
		vertices.push_back({ in_from, in_from_bone, in_color });
		vertices.push_back({ in_to, in_to_bone, in_color });
	}

	Vector<Vertex> take() { return vertices; }
};

// A bone drawn as one line from its start to the start of its child.
void add_wire(LineBuilder &io_lines, const Vector3 &in_from, int in_bone, const Vector3 &in_to, int in_child, ColorSlot in_color) {
	io_lines.line(in_from, in_bone, in_to, in_child, in_color);
}

// A bone drawn as an octahedron: six points around the first fifth of the bone, joined to both ends
// and to each other. `in_basis` is the rest basis of the bone, which picks the directions of the points.
void add_octahedron(LineBuilder &io_lines, const Vector3 &in_from, int in_bone, const Vector3 &in_to, int in_child, const Basis &in_basis, ColorSlot in_color) {
	const Vector3 direction = (in_to - in_from).normalized();
	const real_t length = in_from.distance_to(in_to);

	Vector3 first;
	Vector3 points[6];
	int point_index = 0;
	for (int j = 0; j < 3; j++) {
		// The first axis comes from the bone basis. The others turn around the first one.
		Vector3 axis;
		if (first == Vector3()) {
			axis = direction.cross(direction.cross(in_basis[j])).normalized();
			first = axis;
		} else {
			axis = direction.cross(first).normalized();
		}

		for (int side = 0; side < 2; side++) {
			if (side == 1) {
				axis = -axis;
			}
			const Vector3 point = in_from + direction * length * 0.2 + axis * length * 0.1;

			io_lines.line(in_from, in_bone, point, in_bone, in_color);
			io_lines.line(point, in_bone, in_to, in_child, in_color);
			points[point_index++] = point;
		}
	}

	// The ring that joins the six points. Two points swap places so the ring runs around the bone.
	SWAP(points[1], points[2]);
	for (int j = 0; j < 6; j++) {
		io_lines.line(points[j], in_bone, points[(j + 1) % 6], in_bone, in_color);
	}
}

// The three axes of a bone, as lines from `in_origin` along the inverse of its rest basis.
// An axis is as long as the bone segment times the axis length setting.
void add_axes(LineBuilder &io_lines, const Vector3 &in_origin, int in_bone, const Basis &in_rest_basis, real_t in_segment, real_t in_axis_length) {
	const Basis inverse = in_rest_basis.inverse();
	for (int j = 0; j < 3; j++) {
		io_lines.line(in_origin, in_bone, in_origin + inverse[j].normalized() * in_segment * in_axis_length, in_bone, ColorSlot(COLOR_AXIS_X + j));
	}
}

} //namespace

Vector<Vertex> build_bone_lines(const Vector<BoneRest> &in_bones, const Vector<int> &in_roots, int in_selected, int in_shape, real_t in_axis_length) {
	LineBuilder lines;

	Vector<int> queue = in_roots;
	for (int next = 0; next < queue.size(); next++) {
		const int bone = queue[next];
		const BoneRest &current = in_bones[bone];
		const ColorSlot color = bone == in_selected ? COLOR_SELECTED : COLOR_BONE;

		for (int i = 0; i < current.children.size(); i++) {
			const int child = current.children[i];
			if (child < 0) {
				continue; // A broken link, which the skeleton should not have.
			}

			const Vector3 start = current.global_rest.origin;
			const Vector3 end = in_bones[child].global_rest.origin;
			const real_t length = start.distance_to(end);

			if (in_shape == SHAPE_WIRE) {
				add_wire(lines, start, bone, end, child, color);
			} else if (in_shape == SHAPE_OCTAHEDRON) {
				add_octahedron(lines, start, bone, end, child, current.global_rest.basis, color);
			}

			add_axes(lines, start, bone, current.global_rest.basis, length, in_axis_length);
			// The last child of a bone also gets the axes of its own end.
			if (i == current.children.size() - 1) {
				add_axes(lines, end, child, in_bones[child].global_rest.basis, length, in_axis_length);
			}
			queue.push_back(child);
		}
	}
	return lines.take();
}

int find_closest_joint(const Vector<Vector2> &in_screen, const Vector<real_t> &in_distance, Vector2 in_point, real_t in_threshold) {
	int closest = -1;
	real_t closest_distance = 1e10;
	for (int i = 0; i < in_screen.size(); i++) {
		if (in_point.distance_to(in_screen[i]) < in_threshold && in_distance[i] < closest_distance) {
			closest_distance = in_distance[i];
			closest = i;
		}
	}
	return closest;
}

Transform3D get_local_pose(const Transform3D &in_parent_global, const Vector3 &in_pose_origin, const Vector3 &in_global_origin, const Transform3D &in_new_global) {
	const Basis to_local = in_parent_global.get_basis().inverse();

	Transform3D pose;
	pose.basis = to_local * in_new_global.get_basis();
	// The move of the joint, seen from the parent, is added to the local origin.
	pose.origin = in_pose_origin + to_local.xform(in_new_global.origin - in_global_origin);
	return pose;
}

PhysicalBoneLayout get_physical_bone_layout(const Vector3 &in_child_origin) {
	PhysicalBoneLayout layout;
	layout.half_height = in_child_origin.length() * 0.5;
	layout.radius = layout.half_height * 0.2;

	// The capsule lies along the z axis of the body.
	layout.capsule.basis.rows[0] = Vector3(1, 0, 0);
	layout.capsule.basis.rows[1] = Vector3(0, 0, 1);
	layout.capsule.basis.rows[2] = Vector3(0, -1, 0);

	// The up vector must not run along the bone.
	Vector3 up = Vector3(0, 1, 0);
	if (up.cross(in_child_origin).is_zero_approx()) {
		up = Vector3(0, 0, 1);
	}
	layout.body.basis = Basis::looking_at(in_child_origin, up);
	layout.body.origin = layout.body.basis.xform(Vector3(0, 0, -layout.half_height));

	layout.joint.origin = Vector3(0, 0, layout.half_height);
	return layout;
}

Vector<Vector2> get_profile_handle_offsets(const Vector<Vector2> &in_positions) {
	Vector<Vector2> offsets;
	if (in_positions.is_empty()) {
		return offsets;
	}

	Vector2 lowest = in_positions[0];
	Vector2 highest = in_positions[0];
	for (const Vector2 &position : in_positions) {
		lowest = lowest.min(position);
		highest = highest.max(position);
	}

	const Vector2 extent = highest - lowest;
	const Vector2 center = (highest + lowest) * 0.5;
	const real_t scale = MAX(extent.x, extent.y);
	if (scale <= 0) {
		return offsets;
	}

	for (const Vector2 &position : in_positions) {
		const Vector2 fitted = (position - center) / scale * 0.9;
		offsets.push_back(Vector2(0.5 + fitted.x, 0.5 - fitted.y));
	}
	return offsets;
}

} //namespace SkeletonGizmoMath
