/**************************************************************************/
/*  test_path_spatial_rules.cpp                                           */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_path_spatial_rules)

#ifdef TOOLS_ENABLED

#include "editor/scene/spatial/path_spatial_rules.h"

namespace TestPathSpatialRules {

TEST_CASE("[Editor][PathSpatialRules] A mirrored handle points the other way") {
	CHECK(path_spatial_rules::mirrored_handle(Vector3(30, 0, 0), true, 5) == Vector3(-30, 0, 0));
	CHECK(path_spatial_rules::mirrored_handle(Vector3(30, 0, 0), false, 5) == Vector3(-5, 0, 0));
}

TEST_CASE("[Editor][PathSpatialRules] A drag takes the side it leans toward") {
	CHECK(path_spatial_rules::leans_toward(Vector3(-1, 0.1, 0), Vector3(-9, 0, 0), Vector3(9, 0, 0)));
	CHECK_FALSE(path_spatial_rules::leans_toward(Vector3(1, 0.1, 0), Vector3(-9, 0, 0), Vector3(9, 0, 0)));
}

TEST_CASE("[Editor][PathSpatialRules] A click picks the nearest edge of its segment") {
	// Two segments of two edges each, seen straight on.
	const Vector<Vector3> tessellated{ Vector3(0, 0, 0), Vector3(50, 0, 0), Vector3(100, 0, 0), Vector3(150, 0, 0), Vector3(200, 0, 0) };
	const Vector<Vector3> points{ Vector3(0, 0, 0), Vector3(100, 0, 0), Vector3(200, 0, 0) };
	const Vector<Vector2> screen{ Vector2(0, 0), Vector2(50, 0), Vector2(100, 0), Vector2(150, 0), Vector2(200, 0) };

	path_spatial_rules::EdgeHit hit = path_spatial_rules::nearest_edge(tessellated, points, screen, Vector2(70, 4), 10);
	CHECK(hit.segment == 0);
	CHECK(hit.edge == 1);
	hit = path_spatial_rules::nearest_edge(tessellated, points, screen, Vector2(180, -4), 10);
	CHECK(hit.segment == 1);
	CHECK(hit.edge == 3);
	CHECK(path_spatial_rules::nearest_edge(tessellated, points, screen, Vector2(70, 20), 10).segment == -1);
}

TEST_CASE("[Editor][PathSpatialRules] Every fourth frame carries a direction mark") {
	Vector<Transform3D> frames;
	frames.resize(6);
	for (int i = 0; i < frames.size(); i++) {
		frames.write[i].origin = Vector3(i, 0, 0);
	}
	const Vector<Vector3> marks = path_spatial_rules::direction_marks(frames);
	REQUIRE(marks.size() == 8);
	CHECK(marks[0] == Vector3(0, 0, 0));
	CHECK(marks[4] == Vector3(4, 0, 0));
	CHECK(marks[5].is_equal_approx(Vector3(4.06, -0.018, 0.06)));
}

TEST_CASE("[Editor][PathSpatialRules] A tilt disk is a spoke and a closed rim") {
	const Vector<Vector3> disk = path_spatial_rules::tilt_disk(Vector3(1, 2, 3), Basis(), 2);
	REQUIRE(disk.size() == 38);
	CHECK(disk[0] == Vector3(1, 2, 3));
	CHECK(disk[1].is_equal_approx(Vector3(1, 4, 3)));
	CHECK(disk[37].is_equal_approx(disk[1]));
}

} // namespace TestPathSpatialRules

#endif // TOOLS_ENABLED
