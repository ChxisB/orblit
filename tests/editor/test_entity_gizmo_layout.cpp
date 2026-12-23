/**************************************************************************/
/*  test_entity_gizmo_layout.cpp                                          */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_entity_gizmo_layout)

#ifdef TOOLS_ENABLED

#include "editor/scene/spatial/entity_spatial_gizmo_layout.h"

namespace TestEntityGizmoLayout {

using namespace EntityGizmoLayout;
using EntityTransformRules::Handle;

GizmoInput make_input(Tool in_tool) {
	GizmoInput input;
	input.tool = in_tool;
	input.gizmo_visible = true;
	input.transform_gizmo_visible = true;
	return input;
}

TEST_CASE("[Editor] The gizmo scale follows the pixel span of the world") {
	CHECK(get_gizmo_scale(80.0, 40.0, 1.0, 400.0) == doctest::Approx(2.0));
	CHECK(get_gizmo_scale(80.0, -40.0, 1.0, 400.0) == doctest::Approx(2.0));
	CHECK(get_gizmo_scale(80.0, 40.0, 1.0, 1000.0) == doctest::Approx(2.0));
}

TEST_CASE("[Editor] A short viewport shrinks the gizmo and a screen with a larger scale grows it") {
	CHECK(get_gizmo_scale(80.0, 40.0, 1.0, 200.0) == doctest::Approx(1.0));
	CHECK(get_gizmo_scale(80.0, 40.0, 2.0, 800.0) == doctest::Approx(4.0));
}

TEST_CASE("[Editor] The transform tool shows the move gizmo and the rotation rings") {
	const GizmoParts parts = get_gizmo_parts(make_input(Tool::TRANSFORM));
	CHECK(parts.move);
	CHECK_FALSE(parts.scale);
	CHECK(parts.rings[0]);
	CHECK(parts.rings[1]);
	CHECK(parts.rings[2]);
	CHECK(parts.view_ring);
	CHECK(parts.trackball);
	CHECK_FALSE(parts.axes[0]);
}

TEST_CASE("[Editor] Each tool shows its own parts") {
	const GizmoParts scale = get_gizmo_parts(make_input(Tool::SCALE));
	CHECK(scale.scale);
	CHECK_FALSE(scale.move);
	CHECK_FALSE(scale.rings[0]);
	CHECK_FALSE(scale.trackball);

	const GizmoParts rotate = get_gizmo_parts(make_input(Tool::ROTATE));
	CHECK(rotate.rings[1]);
	CHECK_FALSE(rotate.move);

	const GizmoParts other = get_gizmo_parts(make_input(Tool::OTHER));
	CHECK_FALSE(other.move);
	CHECK_FALSE(other.scale);
	CHECK_FALSE(other.rings[0]);
}

TEST_CASE("[Editor] Nothing shows while the gizmo is hidden or during an instant edit") {
	GizmoInput input = make_input(Tool::TRANSFORM);
	input.transform_gizmo_visible = false;
	CHECK_FALSE(get_gizmo_parts(input).move);

	input = make_input(Tool::TRANSFORM);
	input.instant = true;
	CHECK_FALSE(get_gizmo_parts(input).move);

	input = make_input(Tool::TRANSFORM);
	input.collision_reposition = true;
	CHECK_FALSE(get_gizmo_parts(input).trackball);
}

TEST_CASE("[Editor] The arc hides the gizmo unless the settings keep it, and then it takes the place of one ring") {
	GizmoInput input = make_input(Tool::TRANSFORM);
	input.arc_visible = true;
	input.rotating = true;
	input.plane = Handle::Y_AXIS;
	const GizmoParts hidden = get_gizmo_parts(input);
	CHECK_FALSE(hidden.move);
	CHECK_FALSE(hidden.rings[1]);

	input.keep_gizmo_with_arc = true;
	const GizmoParts kept = get_gizmo_parts(input);
	CHECK(kept.move);
	CHECK(kept.rings[0]);
	CHECK_FALSE(kept.rings[1]);
	CHECK(kept.rings[2]);
	CHECK(kept.view_ring);
	CHECK(kept.shrink_view_ring);

	input.plane = Handle::VIEW;
	const GizmoParts view = get_gizmo_parts(input);
	CHECK_FALSE(view.view_ring);
	CHECK_FALSE(view.shrink_view_ring);
	CHECK(view.rings[1]);
}

TEST_CASE("[Editor] A trackball rotation hides the gizmo and the sphere") {
	GizmoInput input = make_input(Tool::ROTATE);
	input.rotating = true;
	input.trackball = true;
	input.transforming = true;
	const GizmoParts parts = get_gizmo_parts(input);
	CHECK_FALSE(parts.rings[0]);
	CHECK_FALSE(parts.trackball);
	CHECK_FALSE(parts.axes[0]);
}

TEST_CASE("[Editor] An edit shows the lines of the axes it is limited to") {
	GizmoInput input = make_input(Tool::MOVE);
	input.transforming = true;

	input.plane = Handle::X_AXIS;
	GizmoParts parts = get_gizmo_parts(input);
	CHECK(parts.axes[0]);
	CHECK_FALSE(parts.axes[1]);
	CHECK_FALSE(parts.axes[2]);

	input.plane = Handle::YZ;
	parts = get_gizmo_parts(input);
	CHECK_FALSE(parts.axes[0]);
	CHECK(parts.axes[1]);
	CHECK(parts.axes[2]);

	input.plane = Handle::XZ;
	parts = get_gizmo_parts(input);
	CHECK(parts.axes[0]);
	CHECK_FALSE(parts.axes[1]);
	CHECK(parts.axes[2]);

	input.plane = Handle::VIEW;
	parts = get_gizmo_parts(input);
	CHECK_FALSE(parts.axes[0]);
}

} //namespace TestEntityGizmoLayout

#endif // TOOLS_ENABLED
