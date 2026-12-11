/**************************************************************************/
/*  test_entity_grid_math.cpp                                             */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_entity_grid_math)

#ifdef TOOLS_ENABLED

#include "editor/scene/spatial/entity_spatial_grid_math.h"

namespace TestEntityGridMath {

using namespace EntityGridMath;

static Settings make_settings() {
	Settings settings;
	settings.line_count = 3;
	settings.primary_steps = 10;
	settings.division_bias = 0;
	settings.division_min = 0;
	settings.division_max = 2;
	settings.primary_color = Color(1, 0, 0, 1);
	settings.secondary_color = Color(0, 0, 1, 0.5);
	return settings;
}

static CameraView make_view(const Vector3 &in_position) {
	CameraView view;
	view.position = in_position;
	return view;
}

TEST_CASE("[Editor] A division range in tens is kept, and any other step count rescales it") {
	const DivisionRange same = rescale_division_range(-1, 2, 10);
	CHECK(same.min_level == -1);
	CHECK(same.max_level == 2);

	// Base 100 halves the levels, and the cut goes towards zero.
	const DivisionRange wide = rescale_division_range(-3, 5, 100);
	CHECK(wide.min_level == -1);
	CHECK(wide.max_level == 2);
}

TEST_CASE("[Editor] A plane grid has two end points for each line and one line per side and axis") {
	const PlaneGrid grid = build_plane_grid(0, make_settings(), make_view(Vector3(0, 0, 10)));
	// Seven lines for each of the two directions, two end points each.
	CHECK(grid.points.size() == 28);
	CHECK(grid.colors.size() == 28);
	CHECK(grid.normals.size() == 28);
	for (int i = 0; i < grid.normals.size(); i++) {
		CHECK(grid.normals[i] == Vector3(0, 0, 1));
	}
}

TEST_CASE("[Editor] Lines on the origin axes are left out when the origin is drawn") {
	Settings settings = make_settings();
	settings.skip_origin_lines = true;
	// The camera is at the origin, so the center lines of both directions are at zero.
	const PlaneGrid grid = build_plane_grid(0, settings, make_view(Vector3(0, 0, 10)));
	CHECK(grid.points.size() == 24);
}

TEST_CASE("[Editor] A line of the grid spans the whole grid and lies at one position on its axis") {
	Settings settings = make_settings();
	const PlaneGrid grid = build_plane_grid(0, settings, make_view(Vector3(0, 0, 10)));
	// The first line runs along Y at the lowest X position.
	CHECK(grid.points[0].x == grid.points[1].x);
	CHECK(grid.points[0].x < 0);
	CHECK(grid.points[0].y == -grid.points[1].y);
	CHECK(grid.points[0].z == 0);
}

TEST_CASE("[Editor] A primary line has the primary color and the others fade with the detail level") {
	const PlaneGrid grid = build_plane_grid(0, make_settings(), make_view(Vector3(0, 0, 10)));
	// A distance of 10 with steps of 10 is exactly one level, so nothing blends into the next level.
	// The line at index 3 is the center line. It is a multiple of the primary steps.
	CHECK(grid.colors[12].is_equal_approx(Color(1, 0, 0, 1)));
	CHECK(grid.colors[0].is_equal_approx(Color(0, 0, 1, 0.5)));
}

TEST_CASE("[Editor] The fade distance follows the line count and the detail level") {
	Settings settings = make_settings();
	settings.line_count = 50;
	const PlaneGrid near_grid = build_plane_grid(0, settings, make_view(Vector3(0, 0, 10)));
	const PlaneGrid far_grid = build_plane_grid(0, settings, make_view(Vector3(0, 0, 1000)));
	// The cells grow by 10 for each level, and the highest level here is 2.
	CHECK(near_grid.fade_distance == doctest::Approx(40.0));
	CHECK(far_grid.fade_distance == doctest::Approx(4000.0));
}

TEST_CASE("[Editor] An orthogonal camera is moved onto the plane along its view direction") {
	CameraView view = make_view(Vector3(2, 3, 50));
	view.orthogonal = true;
	view.ortho_size = 20;
	view.direction = Vector3(0, 0, -1);

	const PlaneGrid grid = build_plane_grid(0, make_settings(), view);
	CHECK(grid.camera_position.is_equal_approx(Vector3(2, 3, 0)));
}

} // namespace TestEntityGridMath

#endif // TOOLS_ENABLED
