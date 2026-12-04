/**************************************************************************/
/*  test_triangle_mesh.cpp                                                */
/**************************************************************************/

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_triangle_mesh)

#ifndef SPATIAL_DISABLED

#include "core/math/triangle_mesh.h"
#include "scene/resources/spatial/primitive_meshes.h"

namespace TestTriangleMesh {

struct Hit {
	bool found = false;
	Vector3 point;
	Vector3 normal;
	int32_t surface_index = -1;
	int32_t face_index = -1;
};

Hit cast_segment(const TriangleMesh &in_mesh, const Vector3 &in_begin, const Vector3 &in_end) {
	Hit hit;
	hit.found = in_mesh.intersect_segment(in_begin, in_end, hit.point, hit.normal, &hit.surface_index, &hit.face_index);
	return hit;
}

Hit cast_ray(const TriangleMesh &in_mesh, const Vector3 &in_begin, const Vector3 &in_direction) {
	Hit hit;
	hit.found = in_mesh.intersect_ray(in_begin, in_direction, hit.point, hit.normal, &hit.surface_index, &hit.face_index);
	return hit;
}

// A default box mesh is one unit wide, so its top side lies at y = 0.5.
Ref<TriangleMesh> make_box_triangle_mesh() {
	Ref<BoxMesh> box;
	box.instantiate();
	const Vector<Face3> faces = box->get_faces();

	Ref<TriangleMesh> mesh;
	mesh.instantiate();
	REQUIRE(mesh->create_from_faces(Variant(faces)));
	return mesh;
}

// Face 8 lies on the top side of the box mesh. A mesh built from faces has one surface, numbered 0.
void expect_hit_on_top(const Hit &in_hit) {
	CHECK(in_hit.found);
	CHECK(in_hit.point.is_equal_approx(Vector3(0, 0.5, 0)));
	CHECK(in_hit.normal.is_equal_approx(Vector3(0, 1, 0)));
	CHECK(in_hit.surface_index == 0);
	CHECK(in_hit.face_index == 8);
}

TEST_CASE("[Stage][TriangleMesh] A segment through the top of a box hits the top side") {
	const Ref<TriangleMesh> mesh = make_box_triangle_mesh();
	expect_hit_on_top(cast_segment(**mesh, Vector3(0, 2, 0), Vector3(0, -2, 0)));
}

TEST_CASE("[Stage][TriangleMesh] A ray pointing down at a box hits the top side") {
	const Ref<TriangleMesh> mesh = make_box_triangle_mesh();
	expect_hit_on_top(cast_ray(**mesh, Vector3(0, 2, 0), Vector3(0, -1, 0)));
}

TEST_CASE("[Stage][TriangleMesh] A segment that stops short and a ray that points away both miss") {
	const Ref<TriangleMesh> mesh = make_box_triangle_mesh();
	CHECK_FALSE(cast_segment(**mesh, Vector3(0, 2, 0), Vector3(0, 1, 0)).found);
	CHECK_FALSE(cast_ray(**mesh, Vector3(0, 2, 0), Vector3(0, 1, 0)).found);
}

} // namespace TestTriangleMesh

#endif // SPATIAL_DISABLED
