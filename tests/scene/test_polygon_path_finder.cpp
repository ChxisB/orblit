/**************************************************************************/
/*  test_polygon_path_finder.cpp                                          */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_polygon_path_finder)

#include "scene/resources/planar/polygon_path_finder.h"

namespace TestPolygonPathFinder {

// A U shape. Its two arms only see each other around the bottom of the notch.
static Ref<PolygonPathFinder> make_u_shape() {
	const Vector<Vector2> points = { Vector2(0, 0), Vector2(10, 0), Vector2(10, 20), Vector2(20, 20), Vector2(20, 0), Vector2(30, 0), Vector2(30, 30), Vector2(0, 30) };
	Vector<int> links;
	for (int i = 0; i < points.size(); i++) {
		links.push_back(i);
		links.push_back((i + 1) % points.size());
	}
	Ref<PolygonPathFinder> finder;
	finder.instantiate();
	finder->setup(points, links);
	return finder;
}

static const Vector2 LEFT_ARM(5, 5);
static const Vector2 RIGHT_ARM(25, 5);

TEST_CASE("[PolygonPathFinder] A path bends around the notch") {
	const Vector<Vector2> path = make_u_shape()->find_path(LEFT_ARM, RIGHT_ARM);

	CHECK(path == Vector<Vector2>({ LEFT_ARM, Vector2(10, 20), Vector2(20, 20), RIGHT_ARM }));
}

TEST_CASE("[PolygonPathFinder] A saved finder loads with its points") {
	Ref<PolygonPathFinder> saved = make_u_shape();
	saved->set_point_penalty(2, 1.5);

	Ref<PolygonPathFinder> loaded;
	loaded.instantiate();
	loaded->set("data", saved->get("data"));

	CHECK(loaded->get_bounds() == saved->get_bounds());
	CHECK(loaded->get_point_penalty(2) == 1.5);
	CHECK(loaded->is_point_inside(LEFT_ARM));
	CHECK_FALSE(loaded->is_point_inside(Vector2(15, 5)));
	CHECK(loaded->find_path(LEFT_ARM, RIGHT_ARM) == saved->find_path(LEFT_ARM, RIGHT_ARM));
}

TEST_CASE("[PolygonPathFinder] Saved indices out of range are refused") {
	Dictionary data = make_u_shape()->get("data");
	data["segments"] = Vector<int>({ 0, 99 });
	Ref<PolygonPathFinder> loaded;
	loaded.instantiate();

	MUTE_ERROR_PRINTING;
	loaded->set("data", data);
	UNMUTE_ERROR_PRINTING;

	CHECK(loaded->get_intersections(Vector2(-5, 5), Vector2(35, 5)).is_empty());
}

TEST_CASE("[PolygonPathFinder] Points with an endless penalty do not break the search") {
	Ref<PolygonPathFinder> finder = make_u_shape();
	for (int i = 0; i < 8; i++) {
		finder->set_point_penalty(i, INFINITY);
	}

	const Vector<Vector2> path = finder->find_path(LEFT_ARM, RIGHT_ARM);

	CHECK(path.size() == 4);
}

} //namespace TestPolygonPathFinder
