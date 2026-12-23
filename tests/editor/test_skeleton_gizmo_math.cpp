/**************************************************************************/
/*  test_skeleton_gizmo_math.cpp                                          */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_skeleton_gizmo_math)

#ifdef TOOLS_ENABLED

#include "editor/scene/spatial/skeleton_gizmo_math.h"

namespace TestSkeletonGizmoMath {

using namespace SkeletonGizmoMath;

static BoneRest make_bone(const Vector3 &in_origin, std::initializer_list<int> in_children) {
	BoneRest bone;
	bone.global_rest.origin = in_origin;
	for (const int child : in_children) {
		bone.children.push_back(child);
	}
	return bone;
}

// A root at the origin with one child one unit up.
static Vector<BoneRest> make_two_bones() {
	Vector<BoneRest> bones;
	bones.push_back(make_bone(Vector3(0, 0, 0), { 1 }));
	bones.push_back(make_bone(Vector3(0, 1, 0), {}));
	return bones;
}

static Vector<int> roots_of(std::initializer_list<int> in_roots) {
	Vector<int> roots;
	for (const int root : in_roots) {
		roots.push_back(root);
	}
	return roots;
}

TEST_CASE("[Editor][SkeletonGizmoMath] A wire bone has one line, the root axes and the end axes") {
	const Vector<Vertex> vertices = build_bone_lines(make_two_bones(), roots_of({ 0 }), -1, SHAPE_WIRE, 0.1);
	// One line, three axes at the start and three at the end, two vertices each.
	REQUIRE(vertices.size() == 14);
	CHECK(vertices[0].position == Vector3(0, 0, 0));
	CHECK(vertices[0].bone == 0);
	CHECK(vertices[0].color == COLOR_BONE);
	CHECK(vertices[1].position == Vector3(0, 1, 0));
	CHECK(vertices[1].bone == 1);
	CHECK(vertices[1].color == COLOR_BONE);
}

TEST_CASE("[Editor][SkeletonGizmoMath] The axes are as long as the bone times the axis length") {
	const Vector<Vertex> vertices = build_bone_lines(make_two_bones(), roots_of({ 0 }), -1, SHAPE_WIRE, 0.5);
	// The first axis of the root runs along x for half of the bone length.
	CHECK(vertices[2].color == COLOR_AXIS_X);
	CHECK(vertices[2].position == Vector3(0, 0, 0));
	CHECK(vertices[3].position.is_equal_approx(Vector3(0.5, 0, 0)));
	CHECK(vertices[4].color == COLOR_AXIS_Y);
	CHECK(vertices[5].position.is_equal_approx(Vector3(0, 0.5, 0)));
	CHECK(vertices[6].color == COLOR_AXIS_Z);
	// The axes at the end belong to the child.
	CHECK(vertices[8].bone == 1);
	CHECK(vertices[8].position == Vector3(0, 1, 0));
}

TEST_CASE("[Editor][SkeletonGizmoMath] The selected bone has its own color") {
	const Vector<Vertex> vertices = build_bone_lines(make_two_bones(), roots_of({ 0 }), 0, SHAPE_WIRE, 0.1);
	CHECK(vertices[0].color == COLOR_SELECTED);
	CHECK(vertices[1].color == COLOR_SELECTED);
	// The axes keep their own colors.
	CHECK(vertices[2].color == COLOR_AXIS_X);
}

TEST_CASE("[Editor][SkeletonGizmoMath] An octahedron bone has twelve more lines than a wire") {
	const Vector<Vertex> wire = build_bone_lines(make_two_bones(), roots_of({ 0 }), -1, SHAPE_WIRE, 0.1);
	const Vector<Vertex> octahedron = build_bone_lines(make_two_bones(), roots_of({ 0 }), -1, SHAPE_OCTAHEDRON, 0.1);
	// Six points, each joined to both ends (two lines), and a ring of six lines: 18 lines instead of 1.
	CHECK(octahedron.size() == wire.size() + 2 * 17);

	// Every vertex of the shape belongs to the first or the second bone.
	for (int i = 0; i < octahedron.size(); i++) {
		CHECK((octahedron[i].bone == 0 || octahedron[i].bone == 1));
	}
}

TEST_CASE("[Editor][SkeletonGizmoMath] Bones are walked from the roots down and a bad child is skipped") {
	Vector<BoneRest> bones;
	bones.push_back(make_bone(Vector3(0, 0, 0), { -1, 1 }));
	bones.push_back(make_bone(Vector3(0, 1, 0), { 2 }));
	bones.push_back(make_bone(Vector3(0, 2, 0), {}));

	const Vector<Vertex> vertices = build_bone_lines(bones, roots_of({ 0 }), -1, SHAPE_WIRE, 0.1);
	// Bone 0 draws one line to bone 1 and the axes at both ends. Bone 1 draws a line to bone 2 and the same axes.
	REQUIRE(vertices.size() == 28);
	CHECK(vertices[0].bone == 0);
	CHECK(vertices[1].bone == 1);
	CHECK(vertices[14].bone == 1);
	CHECK(vertices[15].bone == 2);
}

TEST_CASE("[Editor][SkeletonGizmoMath] Without roots there are no lines") {
	CHECK(build_bone_lines(Vector<BoneRest>(), Vector<int>(), -1, SHAPE_WIRE, 0.1).is_empty());
}

TEST_CASE("[Editor][SkeletonGizmoMath] The joint nearest to the camera wins among those near the pointer") {
	Vector<Vector2> screen;
	screen.push_back(Vector2(100, 100));
	screen.push_back(Vector2(104, 100));
	screen.push_back(Vector2(300, 300));
	Vector<real_t> distance;
	distance.push_back(5.0);
	distance.push_back(3.0);
	distance.push_back(1.0);

	CHECK(find_closest_joint(screen, distance, Vector2(102, 100), 8) == 1);
	CHECK(find_closest_joint(screen, distance, Vector2(100, 100), 2) == 0);
	CHECK(find_closest_joint(screen, distance, Vector2(500, 500), 8) == -1);
	CHECK(find_closest_joint(Vector<Vector2>(), Vector<real_t>(), Vector2(), 8) == -1);
}

TEST_CASE("[Editor][SkeletonGizmoMath] A moved joint gets a pose relative to its parent") {
	Transform3D parent;
	parent.basis = Basis::from_euler(Vector3(0, Math::PI / 2, 0));
	parent.origin = Vector3(10, 0, 0);

	Transform3D moved;
	moved.origin = Vector3(10, 0, 4);
	// The joint was at the parent origin, so it moved four units along the global z.
	const Transform3D pose = get_local_pose(parent, Vector3(1, 0, 0), Vector3(10, 0, 0), moved);
	// In the space of the parent, global z is local x after the turn.
	CHECK(pose.origin.is_equal_approx(Vector3(1, 0, 0) + parent.basis.inverse().xform(Vector3(0, 0, 4))));
	CHECK(pose.basis.is_equal_approx(parent.basis.inverse() * moved.basis));
}

TEST_CASE("[Editor][SkeletonGizmoMath] A bone without a parent keeps the global rotation") {
	Transform3D moved;
	moved.basis = Basis::from_euler(Vector3(0.3, 0.2, 0.1));
	moved.origin = Vector3(1, 2, 3);
	const Transform3D pose = get_local_pose(Transform3D(), Vector3(), Vector3(), moved);
	CHECK(pose.basis.is_equal_approx(moved.basis));
	CHECK(pose.origin.is_equal_approx(Vector3(1, 2, 3)));
}

TEST_CASE("[Editor][SkeletonGizmoMath] The physical bone is a capsule along the bone") {
	const PhysicalBoneLayout layout = get_physical_bone_layout(Vector3(0, 2, 0));
	CHECK(layout.half_height == doctest::Approx(1.0));
	CHECK(layout.radius == doctest::Approx(0.2));
	CHECK(layout.joint.origin.is_equal_approx(Vector3(0, 0, 1)));
	// The body looks along the bone, so its local -z points to the child.
	CHECK(layout.body.basis.xform(Vector3(0, 0, -1)).is_equal_approx(Vector3(0, 1, 0)));
	CHECK(layout.body.origin.is_equal_approx(layout.body.basis.xform(Vector3(0, 0, -1))));
	CHECK(layout.capsule.basis.xform(Vector3(0, 1, 0)).is_equal_approx(Vector3(0, 0, -1)));
}

TEST_CASE("[Editor][SkeletonGizmoMath] A bone along the up vector gets another up vector") {
	// Straight up is collinear with y, so the look at would be undefined with y as the up vector.
	const PhysicalBoneLayout layout = get_physical_bone_layout(Vector3(0, 3, 0));
	CHECK(layout.body.basis.is_orthogonal());
	CHECK(layout.body.basis.xform(Vector3(0, 0, -1)).is_equal_approx(Vector3(0, 1, 0)));
}

TEST_CASE("[Editor][SkeletonGizmoMath] Profile handles are scaled into the unit square") {
	Vector<Vector2> positions;
	positions.push_back(Vector2(0, 0));
	positions.push_back(Vector2(2, 0));
	positions.push_back(Vector2(2, 4));

	const Vector<Vector2> offsets = get_profile_handle_offsets(positions);
	REQUIRE(offsets.size() == 3);
	// The bounds are 2 by 4, so the scale is 4 and the center is (1, 2).
	CHECK(offsets[0].is_equal_approx(Vector2(0.5 + (-1.0 / 4 * 0.9), 0.5 - (-2.0 / 4 * 0.9))));
	CHECK(offsets[2].is_equal_approx(Vector2(0.5 + (1.0 / 4 * 0.9), 0.5 - (2.0 / 4 * 0.9))));
}

TEST_CASE("[Editor][SkeletonGizmoMath] Joints without an extent have no handles") {
	Vector<Vector2> positions;
	positions.push_back(Vector2(3, 3));
	positions.push_back(Vector2(3, 3));
	CHECK(get_profile_handle_offsets(positions).is_empty());
	CHECK(get_profile_handle_offsets(Vector<Vector2>()).is_empty());
}

} //namespace TestSkeletonGizmoMath

#endif // TOOLS_ENABLED
