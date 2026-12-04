/**************************************************************************/
/*  test_convex_hull.cpp                                                  */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_convex_hull)

#include "core/math/convex_hull.h"

namespace TestConvexHull {

TEST_CASE("[ConvexHull] A cube keeps its eight corners and six faces") {
	Vector<Vector3> points;
	for (int i = 0; i < 8; i++) {
		points.push_back(Vector3(i & 1 ? 1 : -1, i & 2 ? 1 : -1, i & 4 ? 1 : -1));
	}
	// Neither a point inside nor one in the middle of a face is a corner.
	points.push_back(Vector3(0.25, -0.5, 0.125));
	points.push_back(Vector3(1, 0, 0));

	Geometry3D::MeshData mesh;
	REQUIRE(ConvexHullComputer::convex_hull(points, mesh) == OK);
	CHECK(mesh.vertices.size() == 8);
	CHECK(mesh.faces.size() == 6);
	CHECK(mesh.edges.size() == 12);
	for (const Geometry3D::MeshData::Edge &edge : mesh.edges) {
		CHECK(edge.face_a >= 0);
		CHECK(edge.face_b >= 0);
	}
	for (const Geometry3D::MeshData::Face &face : mesh.faces) {
		CHECK(face.indices.size() == 4);
		// Clockwise winding puts the inside of the cube behind every face.
		CHECK(face.plane.distance_to(Vector3()) == doctest::Approx(-1).epsilon(0.001));
	}
}

TEST_CASE("[ConvexHull] No points give no hull") {
	Geometry3D::MeshData mesh;
	CHECK(ConvexHullComputer::convex_hull(Vector<Vector3>(), mesh) == FAILED);
	CHECK(mesh.vertices.is_empty());
}

} // namespace TestConvexHull
