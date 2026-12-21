/**************************************************************************/
/*  test_entity_gizmo_picking.cpp                                         */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_entity_gizmo_picking)

#ifdef TOOLS_ENABLED

#include "editor/scene/spatial/entity_spatial_editor_constants.h"
#include "editor/scene/spatial/entity_spatial_gizmo_picking.h"

namespace TestEntityGizmoPicking {

using namespace EntityGizmoPicking;

GizmoFrame make_frame() {
	GizmoFrame frame;
	frame.scale = 1;
	return frame;
}

// A ray from the camera at +Z, looking toward -Z, that passes through the given point of the XY plane.
PickRay ray_through(real_t in_x, real_t in_y) {
	PickRay ray;
	ray.origin = Vector3(in_x, in_y, 10);
	ray.direction = Vector3(0, 0, -1);
	return ray;
}

ArrowLayout make_arrow_layout() {
	ArrowLayout layout;
	layout.offset = Entity3DEditorConstants::GIZMO_ARROW_OFFSET;
	layout.size = Entity3DEditorConstants::GIZMO_ARROW_SIZE;
	return layout;
}

TEST_CASE("[Editor] A ray through the X arrow picks only that arrow") {
	const real_t arrow_x = Entity3DEditorConstants::GIZMO_ARROW_OFFSET + Entity3DEditorConstants::GIZMO_ARROW_SIZE * 0.5;
	Vector<GrabCandidate> candidates;
	collect_arrow_candidates(make_frame(), ray_through(arrow_x, 0), make_arrow_layout(), candidates);

	REQUIRE(candidates.size() == 1);
	CHECK(candidates[0].axis == 0);
	CHECK_FALSE(candidates[0].is_plane);
	CHECK(candidates[0].center.x == doctest::Approx(arrow_x));
}

TEST_CASE("[Editor] A ray far from every arrow picks none") {
	Vector<GrabCandidate> candidates;
	collect_arrow_candidates(make_frame(), ray_through(50, 50), make_arrow_layout(), candidates);
	CHECK(candidates.is_empty());
}

TEST_CASE("[Editor] The size of the gizmo scales the arrow handles") {
	GizmoFrame frame = make_frame();
	frame.scale = 2;
	const real_t arrow_x = 2 * (Entity3DEditorConstants::GIZMO_ARROW_OFFSET + Entity3DEditorConstants::GIZMO_ARROW_SIZE * 0.5);

	Vector<GrabCandidate> candidates;
	collect_arrow_candidates(frame, ray_through(arrow_x, 0), make_arrow_layout(), candidates);
	REQUIRE(candidates.size() == 1);
	CHECK(candidates[0].radius == doctest::Approx(2 * Entity3DEditorConstants::GIZMO_ARROW_SIZE * 0.5 * 1.5));
}

TEST_CASE("[Editor] A plane handle is picked in its square, and it flips toward the camera") {
	const real_t plane_center = Entity3DEditorConstants::GIZMO_PLANE_DST + Entity3DEditorConstants::GIZMO_PLANE_SIZE * 0.5;
	PickRay ray;
	ray.origin = Vector3(plane_center, plane_center, 10);
	ray.direction = Vector3(0, 0, -1);

	// A camera on the +Z side sees the XY plane handle between +X and +Y.
	Vector<GrabCandidate> candidates;
	collect_plane_candidates(make_frame(), ray, Vector3(0, 0, 10), false, candidates);
	bool found_xy = false;
	for (const GrabCandidate &candidate : candidates) {
		found_xy = found_xy || (candidate.axis == 2 && candidate.is_plane);
	}
	CHECK(found_xy);

	// With the camera on the other side, the handle moves to the negative axes.
	Vector<GrabCandidate> mirrored;
	collect_plane_candidates(make_frame(), ray, Vector3(0, 0, -10), false, mirrored);
	for (const GrabCandidate &candidate : mirrored) {
		CHECK_FALSE((candidate.axis == 2 && candidate.is_plane && candidate.center.x > 0 && candidate.center.y > 0 && candidate.center.z > 0));
	}
}

TEST_CASE("[Editor] A ray that misses the gizmo picks no rotation handle") {
	RotationOptions options;
	options.camera_normal = Vector3(0, 0, -1);
	options.view_ring_scale = 1.25;
	CHECK(pick_rotation_handle(make_frame(), ray_through(20, 20), options).kind == RotationPick::Kind::NONE);
}

TEST_CASE("[Editor] A ray along the view axis inside the gizmo picks the trackball when it is on") {
	RotationOptions options;
	options.camera_normal = Vector3(0, 0, -1);
	options.view_ring_scale = 1.25;

	// The point is away from the axis planes, so that no axis ring claims it.
	CHECK(pick_rotation_handle(make_frame(), ray_through(0.5, 0.5), options).kind == RotationPick::Kind::NONE);

	options.trackball_enabled = true;
	CHECK(pick_rotation_handle(make_frame(), ray_through(0.5, 0.5), options).kind == RotationPick::Kind::TRACKBALL);
}

TEST_CASE("[Editor] A ray through the very center is on the rings of the axis planes") {
	RotationOptions options;
	options.camera_normal = Vector3(0, 0, -1);
	options.view_ring_scale = 1.25;
	options.trackball_enabled = true;

	const RotationPick pick = pick_rotation_handle(make_frame(), ray_through(0, 0), options);
	CHECK(pick.kind == RotationPick::Kind::AXIS);
	// X and Y tie at zero. Only the axis that points at the camera is ruled out.
	CHECK(pick.axis != 2);
}

TEST_CASE("[Editor] A ray along the view axis on the view ring picks the view ring") {
	RotationOptions options;
	options.camera_normal = Vector3(0, 0, -1);
	options.view_ring_scale = 1.25;
	options.trackball_enabled = true;

	CHECK(pick_rotation_handle(make_frame(), ray_through(1.25, 0), options).kind == RotationPick::Kind::VIEW_RING);
}

TEST_CASE("[Editor] A ray on the ring of an axis picks the axis") {
	RotationOptions options;
	options.camera_normal = Vector3(0, 0, -1);
	options.view_ring_scale = 1.25;
	options.trackball_enabled = true;

	// The ring around the Z axis is the circle of radius 1.1 in the XY plane, and this ray comes at it from above.
	PickRay ray;
	ray.origin = Vector3(1.1, 0, 10);
	ray.direction = Vector3(0, 0, -1);
	const RotationPick pick = pick_rotation_handle(make_frame(), ray, options);
	CHECK(pick.kind == RotationPick::Kind::AXIS);
	CHECK(pick.axis == 2);
}

} //namespace TestEntityGizmoPicking

#endif // TOOLS_ENABLED
