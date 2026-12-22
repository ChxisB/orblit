/**************************************************************************/
/*  skeleton_gizmo_math.h                                                 */

#pragma once

#include "core/containers/vector.h"
#include "core/math/transform_spatial.h"
#include "core/math/vector2.h"

// The math of the skeleton gizmo that needs no editor around it: the lines drawn for the bones,
// the choice of the joint under the pointer, the local pose of a moved joint, and the layout of the
// physical bones and of the profile handles.
namespace SkeletonGizmoMath {

// The color a gizmo line has. The editor maps a slot to a color of its settings and theme.
enum ColorSlot {
	COLOR_BONE,
	COLOR_SELECTED,
	COLOR_AXIS_X,
	COLOR_AXIS_Y,
	COLOR_AXIS_Z,
};

// The values of the bone shape setting.
enum BoneShape {
	SHAPE_WIRE = 0,
	SHAPE_OCTAHEDRON = 1,
};

// One end of a line. The bone is the one that moves the vertex.
struct Vertex {
	Vector3 position;
	int bone = 0;
	ColorSlot color = COLOR_BONE;
};

// A bone at rest: its transform in the skeleton and the bones below it.
struct BoneRest {
	Transform3D global_rest;
	Vector<int> children;
};

// The lines of the whole skeleton as pairs of vertices. The bones are walked from the roots down, level
// by level. A bone is drawn to each of its children with the axes of the bone at its start, and the
// axes of the last child at its end. A child with a negative index is skipped.
[[nodiscard]] Vector<Vertex> build_bone_lines(const Vector<BoneRest> &in_bones, const Vector<int> &in_roots, int in_selected, int in_shape, real_t in_axis_length);

// The joint nearest to the camera among those that are within `in_threshold` pixels of the pointer.
// `in_screen` is the position of each joint on the screen and `in_distance` its distance to the camera.
// The result is -1 when no joint is near.
[[nodiscard]] int find_closest_joint(const Vector<Vector2> &in_screen, const Vector<real_t> &in_distance, Vector2 in_point, real_t in_threshold);

// The pose of a bone, relative to its parent, after the bone was moved to `in_new_global`. A bone
// without a parent has an identity parent transform.
[[nodiscard]] Transform3D get_local_pose(const Transform3D &in_parent_global, const Vector3 &in_pose_origin, const Vector3 &in_global_origin, const Transform3D &in_new_global);

// The capsule that stands for a bone, and where its body and joint sit.
struct PhysicalBoneLayout {
	real_t half_height = 0.0;
	real_t radius = 0.0;
	Transform3D capsule;
	Transform3D body;
	Transform3D joint;
};

// The layout of the physical bone of a parent bone, from the rest origin of its child.
[[nodiscard]] PhysicalBoneLayout get_physical_bone_layout(const Vector3 &in_child_origin);

// The handle offsets of a skeleton profile, from the x and y of the joints. The joints are scaled to
// fit a square with a margin, with y turned up. The result is empty when the joints have no extent.
[[nodiscard]] Vector<Vector2> get_profile_handle_offsets(const Vector<Vector2> &in_positions);

} //namespace SkeletonGizmoMath
