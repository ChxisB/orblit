/**************************************************************************/
/*  test_primitive_update.cpp                                             */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_primitive_update)

#ifndef SPATIAL_DISABLED

#include "scene/resources/spatial/primitive_meshes.h"

namespace TestPrimitiveUpdate {

// A mesh whose generator the test controls: three vertices, one triangle
// plus whatever extra indices the test asks for, and no uv2 of its own.
class FanMesh : public PrimitiveMesh {
	ORBLIT_CLASS(FanMesh, PrimitiveMesh);

	Vector<Vector3> points;
	Vector<int> index_values;

protected:
	void _create_mesh_array(Array &in_arrays) const override {
		if (points.is_empty()) {
			return;
		}
		Vector<Vector3> normals;
		Vector<Vector2> uvs;
		for (int i = 0; i < points.size(); i++) {
			normals.push_back(Vector3(0, 0, 1));
			uvs.push_back(Vector2(i == 1 ? 1.0 : 0.0, i == 2 ? 1.0 : 0.0));
		}
		in_arrays[RenderingSystemEnums::ARRAY_VERTEX] = points;
		in_arrays[RenderingSystemEnums::ARRAY_NORMAL] = normals;
		in_arrays[RenderingSystemEnums::ARRAY_TEX_UV] = uvs;
		in_arrays[RenderingSystemEnums::ARRAY_INDEX] = index_values;
	}

public:
	FanMesh(const Vector<Vector3> &in_points, const Vector<int> &in_indices) :
			points(in_points), index_values(in_indices) {}
};

Ref<FanMesh> make_fan(const Vector<int> &in_indices) {
	Vector<Vector3> points;
	points.push_back(Vector3(-1, 2, 3));
	points.push_back(Vector3(4, -5, 0.5));
	points.push_back(Vector3(0, 1, -6));
	return heap_new(FanMesh(points, in_indices));
}

Vector<int> make_indices(std::initializer_list<int> in_values) {
	Vector<int> indices;
	for (const int value : in_values) {
		indices.push_back(value);
	}
	return indices;
}

TEST_CASE("[Stage][Primitive] The bounds enclose every vertex of the generator") {
	Ref<FanMesh> mesh = make_fan(make_indices({ 0, 1, 2 }));
	const AABB bounds = mesh->get_aabb();
	CHECK(bounds.position == Vector3(-1, -5, -6));
	CHECK(bounds.size == Vector3(5, 7, 9));
}

TEST_CASE("[Stage][Primitive] A generator with no vertices makes no surface") {
	Ref<FanMesh> mesh = heap_new(FanMesh(Vector<Vector3>(), Vector<int>()));
	MUTE_ERROR_PRINTING;
	CHECK(mesh->surface_get_array_len(0) == 0);
	CHECK(mesh->surface_get_array_index_len(0) == 0);
	UNMUTE_ERROR_PRINTING;
}

TEST_CASE("[Stage][Primitive] Flipping faces reverses normals and swaps two vertices per triangle") {
	Ref<FanMesh> mesh = make_fan(make_indices({ 0, 1, 2, 2, 1, 0 }));
	mesh->set_flip_faces(true);

	const Array arrays = mesh->get_mesh_arrays();
	const Vector<int> indices = arrays[RenderingSystemEnums::ARRAY_INDEX];
	REQUIRE(indices.size() == 6);
	CHECK(indices[0] == 1);
	CHECK(indices[1] == 0);
	CHECK(indices[2] == 2);
	CHECK(indices[3] == 1);
	CHECK(indices[4] == 2);
	CHECK(indices[5] == 0);

	const Vector<Vector3> normals = arrays[RenderingSystemEnums::ARRAY_NORMAL];
	REQUIRE(normals.size() == 3);
	for (const Vector3 &normal : normals) {
		CHECK(normal == Vector3(0, 0, -1));
	}
}

TEST_CASE("[Stage][Primitive] Flipping faces leaves a trailing partial triangle alone") {
	Ref<FanMesh> mesh = make_fan(make_indices({ 0, 1, 2, 2 }));
	mesh->set_flip_faces(true);

	const Array arrays = mesh->get_mesh_arrays();
	const Vector<int> indices = arrays[RenderingSystemEnums::ARRAY_INDEX];
	REQUIRE(indices.size() == 4);
	CHECK(indices[0] == 1);
	CHECK(indices[1] == 0);
	CHECK(indices[2] == 2);
	CHECK(indices[3] == 2);
}

TEST_CASE("[Stage][Primitive] Flipping a built in shape keeps its vertices and only turns the faces") {
	Ref<BoxMesh> plain = heap_new(BoxMesh);
	Ref<BoxMesh> flipped = heap_new(BoxMesh);
	flipped->set_flip_faces(true);

	const Array before = plain->get_mesh_arrays();
	const Array after = flipped->get_mesh_arrays();
	const Vector<Vector3> vertices_before = before[RenderingSystemEnums::ARRAY_VERTEX];
	const Vector<Vector3> vertices_after = after[RenderingSystemEnums::ARRAY_VERTEX];
	const Vector<Vector3> normals_before = before[RenderingSystemEnums::ARRAY_NORMAL];
	const Vector<Vector3> normals_after = after[RenderingSystemEnums::ARRAY_NORMAL];
	const Vector<int> indices_before = before[RenderingSystemEnums::ARRAY_INDEX];
	const Vector<int> indices_after = after[RenderingSystemEnums::ARRAY_INDEX];

	REQUIRE(vertices_before == vertices_after);
	REQUIRE(normals_before.size() == normals_after.size());
	// The renderer stores normals in a packed form, so equality is only approximate.
	for (int i = 0; i < normals_before.size(); i++) {
		CHECK((normals_after[i] + normals_before[i]).length() < 0.001f);
	}
	REQUIRE(indices_before.size() == indices_after.size());
	REQUIRE(indices_before.size() % 3 == 0);
	for (int i = 0; i < indices_before.size(); i += 3) {
		CHECK(indices_after[i] == indices_before[i + 1]);
		CHECK(indices_after[i + 1] == indices_before[i]);
		CHECK(indices_after[i + 2] == indices_before[i + 2]);
	}
}

TEST_CASE("[Stage][Primitive] A generator without a uv2 gets the uv pulled in from the edges") {
	Ref<FanMesh> mesh = make_fan(make_indices({ 0, 1, 2 }));

	SUBCASE("uv2 is off") {
		const Array arrays = mesh->get_mesh_arrays();
		const Vector<Vector2> uv2s = arrays[RenderingSystemEnums::ARRAY_TEX_UV2];
		CHECK(uv2s.is_empty());
	}

	SUBCASE("uv2 is on") {
		// No size hint is known, so the padding is measured against a 1024 texel sheet.
		// With a padding of 2 the scale is 1 - 2/1024, which a float holds exactly.
		mesh->set_add_uv2(true);
		const Array arrays = mesh->get_mesh_arrays();
		const Vector<Vector2> uv2s = arrays[RenderingSystemEnums::ARRAY_TEX_UV2];
		REQUIRE(uv2s.size() == 3);
		CHECK(uv2s[0] == Vector2(0, 0));
		CHECK(uv2s[1] == Vector2(0.998046875, 0));
		CHECK(uv2s[2] == Vector2(0, 0.998046875));
	}
}

TEST_CASE("[Stage][Primitive] A built in shape keeps the uv2 it generated") {
	Ref<PlaneMesh> plane = heap_new(PlaneMesh);
	plane->set_add_uv2(true);

	const Array arrays = plane->get_mesh_arrays();
	const Vector<Vector3> vertices = arrays[RenderingSystemEnums::ARRAY_VERTEX];
	const Vector<Vector2> uv = arrays[RenderingSystemEnums::ARRAY_TEX_UV];
	const Vector<Vector2> uv2 = arrays[RenderingSystemEnums::ARRAY_TEX_UV2];
	REQUIRE(uv2.size() == vertices.size());
	CHECK(uv2 != uv);
}

TEST_CASE("[Stage][Primitive] The lightmap size hint is empty until uv2 is switched on") {
	Ref<BoxMesh> box = heap_new(BoxMesh);
	box->set_size(Vector3(2.5, 1.55, 3.4));
	CHECK(box->get_lightmap_size_hint() == Size2i(0, 0));
}

// The sizes below are chosen so every texel count ends in .5 or so, far from a
// whole number, which keeps the expected values independent of float rounding.
TEST_CASE("[Stage][Primitive] The lightmap size hint counts whole texels of the unwrapped shape") {
	SUBCASE("Plane") {
		Ref<PlaneMesh> mesh = heap_new(PlaneMesh);
		mesh->set_add_uv2(true);
		mesh->set_size(Size2(2.5, 3.3));
		CHECK(mesh->get_lightmap_size_hint() == Size2i(14, 18));
	}

	SUBCASE("Box") {
		Ref<BoxMesh> mesh = heap_new(BoxMesh);
		mesh->set_add_uv2(true);
		mesh->set_size(Vector3(2.5, 1.55, 3.4));
		CHECK(mesh->get_lightmap_size_hint() == Size2i(33, 38));
	}

	SUBCASE("Prism") {
		Ref<PrismMesh> mesh = heap_new(PrismMesh);
		mesh->set_add_uv2(true);
		mesh->set_size(Vector3(2.5, 1.55, 3.4));
		CHECK(mesh->get_lightmap_size_hint() == Size2i(33, 38));
	}

	SUBCASE("Capsule") {
		Ref<CapsuleMesh> mesh = heap_new(CapsuleMesh);
		mesh->set_add_uv2(true);
		mesh->set_radius(0.5);
		mesh->set_height(2.0);
		CHECK(mesh->get_lightmap_size_hint() == Size2i(17, 14));
	}

	SUBCASE("Cylinder") {
		Ref<CylinderMesh> mesh = heap_new(CylinderMesh);
		mesh->set_add_uv2(true);
		mesh->set_top_radius(0.5);
		mesh->set_bottom_radius(1.0);
		mesh->set_height(2.1);
		CHECK(mesh->get_lightmap_size_hint() == Size2i(33, 24));
	}

	SUBCASE("Cylinder whose caps are wider than the side") {
		Ref<CylinderMesh> mesh = heap_new(CylinderMesh);
		mesh->set_uv2_padding(20.0);
		mesh->set_add_uv2(true);
		mesh->set_top_radius(1.0);
		mesh->set_bottom_radius(1.05);
		mesh->set_height(1.0);
		CHECK(mesh->get_lightmap_size_hint() == Size2i(60, 55));
	}

	SUBCASE("Sphere") {
		Ref<SphereMesh> mesh = heap_new(SphereMesh);
		mesh->set_add_uv2(true);
		mesh->set_radius(1.25);
		mesh->set_height(2.5);
		CHECK(mesh->get_lightmap_size_hint() == Size2i(41, 21));
	}

	SUBCASE("Hemisphere") {
		Ref<SphereMesh> mesh = heap_new(SphereMesh);
		mesh->set_add_uv2(true);
		mesh->set_radius(1.25);
		mesh->set_height(2.5);
		mesh->set_is_hemisphere(true);
		CHECK(mesh->get_lightmap_size_hint() == Size2i(41, 41));
	}

	SUBCASE("Torus, whichever radius is given first") {
		Ref<TorusMesh> mesh = heap_new(TorusMesh);
		mesh->set_add_uv2(true);
		mesh->set_inner_radius(0.5);
		mesh->set_outer_radius(1.25);
		CHECK(mesh->get_lightmap_size_hint() == Size2i(41, 13));

		mesh->set_inner_radius(1.5);
		mesh->set_outer_radius(0.25);
		CHECK(mesh->get_lightmap_size_hint() == Size2i(49, 21));
	}
}

TEST_CASE("[Stage][Primitive] The lightmap size hint is never smaller than one texel") {
	Ref<BoxMesh> box = heap_new(BoxMesh);
	box->set_uv2_padding(0.0);
	box->set_add_uv2(true);
	box->set_size(Vector3(0, 0, 0));
	CHECK(box->get_lightmap_size_hint() == Size2i(1, 1));

	Ref<PlaneMesh> plane = heap_new(PlaneMesh);
	plane->set_uv2_padding(0.0);
	plane->set_add_uv2(true);
	plane->set_size(Size2(0, 0));
	CHECK(plane->get_lightmap_size_hint() == Size2i(1, 1));
}

} // namespace TestPrimitiveUpdate

#endif // SPATIAL_DISABLED
