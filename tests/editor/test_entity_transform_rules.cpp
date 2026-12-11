/**************************************************************************/
/*  test_entity_transform_rules.cpp                                       */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_entity_transform_rules)

#ifdef TOOLS_ENABLED

#include "editor/scene/spatial/entity_spatial_transform_rules.h"

namespace TestEntityTransformRules {

using namespace EntityTransformRules;

TransformRequest make_request(Kind in_kind) {
	TransformRequest request;
	request.kind = in_kind;
	request.original = Transform3D(Basis(), Vector3(1, 2, 3));
	request.original_local = request.original;
	return request;
}

TEST_CASE("[Editor] A request without a kind has no transform") {
	Transform3D transform;
	CHECK_FALSE(compute_transform(make_request(Kind::NONE), transform));
}

TEST_CASE("[Editor] A move adds the motion, in the world or in the node space") {
	TransformRequest request = make_request(Kind::TRANSLATE);
	request.motion = Vector3(1, 0, 0);

	Transform3D world;
	REQUIRE(compute_transform(request, world));
	CHECK(world.origin.is_equal_approx(Vector3(2, 2, 3)));

	request.original_local = Transform3D(Basis(Vector3(0, 1, 0), Math::PI / 2), Vector3(1, 2, 3));
	request.local = true;
	Transform3D local;
	REQUIRE(compute_transform(request, local));
	// The node is turned a quarter around Y, so its X axis points along -Z.
	CHECK(local.origin.is_equal_approx(Vector3(1, 2, 2)));
}

TEST_CASE("[Editor] A move snaps to the step only when snapping is on") {
	TransformRequest request = make_request(Kind::TRANSLATE);
	request.motion = Vector3(0.74, 0, 0);
	request.extra = 0.5;

	Transform3D free_move;
	compute_transform(request, free_move);
	CHECK(free_move.origin.x == doctest::Approx(1.74));

	request.snap = true;
	Transform3D snapped_move;
	compute_transform(request, snapped_move);
	// The motion is snapped, and not the final position.
	CHECK(snapped_move.origin.x == doctest::Approx(1.5));
}

TEST_CASE("[Editor] A scale in the world keeps the center in place") {
	TransformRequest request = make_request(Kind::SCALE);
	request.original = Transform3D(Basis(), Vector3(2, 0, 0));
	request.center = Vector3(0, 0, 0);
	request.motion = Vector3(1, 1, 1);

	Transform3D scaled;
	REQUIRE(compute_transform(request, scaled));
	CHECK(scaled.origin.is_equal_approx(Vector3(4, 0, 0)));
	CHECK(scaled.basis.get_scale().is_equal_approx(Vector3(2, 2, 2)));
}

TEST_CASE("[Editor] A local scale leaves the origin of the node alone") {
	TransformRequest request = make_request(Kind::SCALE);
	request.local = true;
	request.motion = Vector3(1, 0, 0);

	Transform3D scaled;
	REQUIRE(compute_transform(request, scaled));
	CHECK(scaled.origin.is_equal_approx(Vector3(1, 2, 3)));
	CHECK(scaled.basis.get_scale().is_equal_approx(Vector3(2, 1, 1)));
}

TEST_CASE("[Editor] A rotation in the world turns the origin about the center") {
	TransformRequest request = make_request(Kind::ROTATE);
	request.original = Transform3D(Basis(), Vector3(1, 0, 0));
	request.original_local = request.original;
	request.motion = Vector3(0, 0, 1);
	request.extra = Math::PI / 2;
	request.center = Vector3(0, 0, 0);

	Transform3D rotated;
	REQUIRE(compute_transform(request, rotated));
	CHECK(rotated.origin.is_equal_approx(Vector3(0, 1, 0)));
}

TEST_CASE("[Editor] A local rotation keeps the origin and turns the basis") {
	TransformRequest request = make_request(Kind::ROTATE);
	request.local = true;
	request.motion = Vector3(0, 1, 0);
	request.extra = Math::PI;

	Transform3D rotated;
	REQUIRE(compute_transform(request, rotated));
	CHECK(rotated.origin.is_equal_approx(Vector3(1, 2, 3)));
	CHECK(rotated.basis.xform(Vector3(1, 0, 0)).is_equal_approx(Vector3(-1, 0, 0)));
}

DragContext make_context() {
	DragContext context;
	context.center = Vector3(0, 0, 0);
	context.camera_normal = Vector3(0, 0, -1);
	return context;
}

TEST_CASE("[Editor] A drag along an axis is projected onto the axis") {
	const DragContext context = make_context();
	const DragSurface surface = get_drag_surface(Handle::X_AXIS, Kind::TRANSLATE, context);
	CHECK(surface.axis_mask.is_equal_approx(Vector3(1, 0, 0)));
	CHECK_FALSE(surface.is_plane_drag);

	const Vector3 motion = get_translate_motion(surface, Handle::X_AXIS, Vector3(0, 0, 0), Vector3(3, 4, 0));
	CHECK(motion.is_equal_approx(Vector3(3, 0, 0)));
}

TEST_CASE("[Editor] A drag in a plane and in the view moves freely") {
	const DragContext context = make_context();

	const DragSurface plane_surface = get_drag_surface(Handle::XY, Kind::TRANSLATE, context);
	CHECK(plane_surface.is_plane_drag);
	CHECK(plane_surface.plane.normal.is_equal_approx(Vector3(0, 0, 1)));
	CHECK(get_translate_motion(plane_surface, Handle::XY, Vector3(), Vector3(3, 4, 0)).is_equal_approx(Vector3(3, 4, 0)));

	const DragSurface view_surface = get_drag_surface(Handle::VIEW, Kind::TRANSLATE, context);
	CHECK(view_surface.plane.normal.is_equal_approx(Vector3(0, 0, -1)));
	CHECK(get_translate_motion(view_surface, Handle::VIEW, Vector3(), Vector3(1, 2, 0)).is_equal_approx(Vector3(1, 2, 0)));
}

TEST_CASE("[Editor] A scale in a plane keeps the sum of its two axes") {
	const DragContext context = make_context();
	const DragSurface surface = get_drag_surface(Handle::YZ, Kind::SCALE, context);
	CHECK(surface.axis_mask.is_equal_approx(Vector3(0, 1, 1)));
	CHECK(get_drag_surface(Handle::YZ, Kind::TRANSLATE, context).axis_mask.is_equal_approx(Vector3()));
}

TEST_CASE("[Editor] A scale drag is a share of the distance of the click") {
	const DragContext context = make_context();
	const DragSurface surface = get_drag_surface(Handle::X_AXIS, Kind::SCALE, context);

	Vector3 motion;
	REQUIRE(get_scale_motion(surface, Handle::X_AXIS, false, context, Vector3(2, 0, 0), Vector3(3, 1, 0), motion));
	CHECK(motion.is_equal_approx(Vector3(0.5, 0, 0)));

	const DragSurface view_surface = get_drag_surface(Handle::VIEW, Kind::SCALE, context);
	REQUIRE(get_scale_motion(view_surface, Handle::VIEW, false, context, Vector3(2, 0, 0), Vector3(3, 0, 0), motion));
	CHECK(motion.is_equal_approx(Vector3(0.5, 0.5, 0.5)));

	CHECK_FALSE(get_scale_motion(view_surface, Handle::VIEW, false, context, Vector3(0, 0, 0), Vector3(3, 0, 0), motion));
}

TEST_CASE("[Editor] A perspective rotation plane faces the center from the camera") {
	const DragContext context = make_context();
	CHECK(get_rotation_plane(context, Vector3(0, 0, 10), true).normal.is_equal_approx(Vector3(0, 0, -1)));
	CHECK(get_rotation_plane(context, Vector3(10, 0, 0), true).normal.is_equal_approx(Vector3(-1, 0, 0)));
	CHECK(get_rotation_plane(context, Vector3(10, 0, 0), false).normal.is_equal_approx(Vector3(0, 0, -1)));
	// A camera at the center has no direction, so the camera normal stands in.
	CHECK(get_rotation_plane(context, Vector3(0, 0, 0), true).normal.is_equal_approx(Vector3(0, 0, -1)));
}

TEST_CASE("[Editor] The rotation axes follow the handle") {
	const DragContext context = make_context();

	const RotationAxes view = get_rotation_axes(Handle::VIEW, Vector3(0, 0, 1), context);
	CHECK(view.local_axis.is_equal_approx(Vector3(0, 0, 1)));
	CHECK(view.global_axis.is_equal_approx(Vector3(0, 0, -1)));

	const RotationAxes y_axis = get_rotation_axes(Handle::Y_AXIS, Vector3(), context);
	CHECK(y_axis.local_axis.is_equal_approx(Vector3(0, 1, 0)));
	CHECK(y_axis.global_axis.is_equal_approx(Vector3(0, 1, 0)));

	const RotationAxes plane = get_rotation_axes(Handle::XY, Vector3(), context);
	CHECK(plane.local_axis.is_equal_approx(Vector3()));
}

TEST_CASE("[Editor] An angle is snapped in degrees") {
	CHECK(snap_angle(Math::deg_to_rad(52.0), 15.0) == doctest::Approx(Math::deg_to_rad(45.0)));
	CHECK(snap_angle(Math::deg_to_rad(53.0), 15.0) == doctest::Approx(Math::deg_to_rad(60.0)));
}

TEST_CASE("[Editor] A typed value uses the axes of the handle") {
	const Vector3 view_axis(0, 0, 1);
	CHECK(get_numeric_axes(Handle::VIEW, Kind::TRANSLATE, view_axis) == Vector3(1, 0, 0));
	CHECK(get_numeric_axes(Handle::VIEW, Kind::SCALE, view_axis) == Vector3(1, 1, 1));
	CHECK(get_numeric_axes(Handle::VIEW, Kind::ROTATE, view_axis) == view_axis);
	CHECK(get_numeric_axes(Handle::Z_AXIS, Kind::SCALE, view_axis) == Vector3(0, 0, 1));
	CHECK(get_numeric_axes(Handle::XY, Kind::TRANSLATE, view_axis) == Vector3(1, 1, 0));
	CHECK(get_numeric_axes(Handle::XZ, Kind::TRANSLATE, view_axis) == Vector3(1, 0, 1));
	CHECK(get_numeric_axes(Handle::YZ, Kind::TRANSLATE, view_axis) == Vector3(0, 1, 1));
}

} //namespace TestEntityTransformRules

#endif // TOOLS_ENABLED
