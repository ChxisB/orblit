/**************************************************************************/
/*  test_entity_gizmo_shapes.cpp                                          */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_entity_gizmo_shapes)

#ifdef TOOLS_ENABLED

#include "editor/scene/spatial/entity_spatial_editor_constants.h"
#include "editor/scene/spatial/entity_spatial_gizmo_shapes.h"

namespace TestEntityGizmoShapes {

using namespace EntityGizmoShapes;

static bool all_indices_in_range(const IndexedMesh &in_mesh) {
	for (int i = 0; i < in_mesh.indices.size(); i++) {
		if (in_mesh.indices[i] < 0 || in_mesh.indices[i] >= in_mesh.vertices.size()) {
			return false;
		}
	}
	return true;
}

TEST_CASE("[Editor] The move arrow is a turned profile of four quads on each of sixteen sides") {
	const Vector<Vector3> arrow = move_arrow();
	CHECK(arrow.size() == 16 * 4 * 6);
	CHECK(arrow.size() % 3 == 0);
}

TEST_CASE("[Editor] The move arrow lies along the negative Z axis and ends past the offset and size") {
	const Vector<Vector3> arrow = move_arrow();
	real_t lowest_z = 0;
	for (int i = 0; i < arrow.size(); i++) {
		lowest_z = MIN(lowest_z, arrow[i].z);
		CHECK(arrow[i].z <= 0);
	}
	CHECK(lowest_z == doctest::Approx(-(Entity3DEditorConstants::GIZMO_ARROW_OFFSET + Entity3DEditorConstants::GIZMO_ARROW_SIZE)));
}

TEST_CASE("[Editor] The scale arrow has four sides of five quads") {
	const Vector<Vector3> arrow = scale_arrow();
	CHECK(arrow.size() == 4 * 5 * 6);
	real_t lowest_z = 0;
	for (int i = 0; i < arrow.size(); i++) {
		lowest_z = MIN(lowest_z, arrow[i].z);
	}
	CHECK(lowest_z == doctest::Approx(-(Entity3DEditorConstants::GIZMO_SCALE_OFFSET + Entity3DEditorConstants::GIZMO_SCALE_SIZE)));
}

TEST_CASE("[Editor] The plane handle is one square that sits away from the center in the XY plane") {
	const Vector<Vector3> square = plane_handle();
	REQUIRE(square.size() == 6);
	// The two triangles share the first and the third corner.
	CHECK(square[0] == square[3]);
	CHECK(square[2] == square[4]);
	for (int i = 0; i < square.size(); i++) {
		CHECK(square[i].z == doctest::Approx(0.0).epsilon(1e-6));
		CHECK(square[i].length() >= Entity3DEditorConstants::GIZMO_PLANE_DST * 0.99);
	}
}

TEST_CASE("[Editor] The rotation ring has a tube of three points on each of its 128 segments") {
	const IndexedMesh ring = rotation_ring();
	CHECK(ring.vertices.size() == 128 * 3);
	CHECK(ring.normals.size() == ring.vertices.size());
	CHECK(ring.indices.size() == 128 * 3 * 6);
	CHECK(all_indices_in_range(ring));
	// The circle has the radius of the gizmo, and the tube points of a segment share one position.
	for (int i = 0; i < ring.vertices.size(); i++) {
		CHECK(ring.vertices[i].length() == doctest::Approx(Entity3DEditorConstants::GIZMO_CIRCLE_SIZE));
		CHECK(ring.normals[i].length() == doctest::Approx(1.0));
	}
	CHECK(ring.vertices[0] == ring.vertices[1]);
}

TEST_CASE("[Editor] The trackball sphere has unit normals and a grid of triangles over all its rings") {
	const IndexedMesh sphere = trackball_sphere();
	const int rings = Entity3DEditorConstants::TRACKBALL_SPHERE_RINGS;
	const int sectors = Entity3DEditorConstants::TRACKBALL_SPHERE_SECTORS;
	CHECK(sphere.vertices.size() == (rings + 1) * (sectors + 1));
	CHECK(sphere.indices.size() == rings * sectors * 6);
	CHECK(all_indices_in_range(sphere));
	for (int i = 0; i < sphere.vertices.size(); i++) {
		CHECK(sphere.vertices[i].length() == doctest::Approx(Entity3DEditorConstants::GIZMO_CIRCLE_SIZE));
		CHECK(sphere.normals[i].is_equal_approx(sphere.vertices[i].normalized()));
	}
}

} // namespace TestEntityGizmoShapes

#endif // TOOLS_ENABLED
