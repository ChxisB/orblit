/**************************************************************************/
/*  test_voxelizer.cpp                                                    */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_voxelizer)

#ifndef SPATIAL_DISABLED

#include "scene/resources/material.h"
#include "scene/resources/placeholder_textures.h"
#include "scene/resources/spatial/primitive_meshes.h"
#include "scene/spatial/voxelizer.h"

namespace TestVoxelizer {

static const AABB CUBE(Vector3(-2, -2, -2), Vector3(4, 4, 4));

static Ref<Mesh> make_triangle(const Vector<Vector3> &in_corners, bool in_indexed) {
	Array arrays;
	arrays.resize(Mesh::ARRAY_MAX);
	arrays[Mesh::ARRAY_VERTEX] = in_corners;
	arrays[Mesh::ARRAY_NORMAL] = Vector<Vector3>{ Vector3(0, 0, 1), Vector3(0, 0, 1), Vector3(0, 0, 1) };
	if (in_indexed) {
		arrays[Mesh::ARRAY_INDEX] = Vector<int>{ 0, 1, 2 };
	}
	Ref<ArrayMesh> mesh;
	mesh.instantiate();
	mesh->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, arrays);
	return mesh;
}

static void plot(Voxelizer &r_baker, Ref<Mesh> in_mesh, const Transform3D &in_xform) {
	r_baker.plot_mesh(in_xform, in_mesh, Vector<Ref<Material>>(), Ref<Material>(), nullptr);
	r_baker.end_bake();
}

TEST_CASE("[Stage][Voxelizer] Solid cells are the ones at distance zero") {
	Ref<BoxMesh> box;
	box.instantiate();
	box->set_size(Vector3(2, 2, 2));
	Voxelizer baker;
	baker.begin_bake(4, CUBE, 1.0);
	plot(baker, box, Transform3D());

	Vector<uint8_t> field;
	CHECK(baker.get_sdf_3d_image(field, nullptr) == Voxelizer::BAKE_RESULT_OK);
	CHECK(field.size() == 16 * 16 * 16);
	CHECK(field.count(0) == baker.get_voxel_gi_level_cell_count()[4]);
}

TEST_CASE("[Stage][Voxelizer] A turned mesh bakes the same with or without an index") {
	const Vector<Vector3> corners = { Vector3(-1.5, -1, 0.2), Vector3(1.4, -0.7, 0.5), Vector3(0.1, 1.6, -0.4) };
	const Transform3D turned(Basis(Vector3(1, 0, 0), 0.9), Vector3());
	Voxelizer plain;
	plain.begin_bake(4, CUBE, 1.0);
	plot(plain, make_triangle(corners, false), turned);
	Voxelizer indexed;
	indexed.begin_bake(4, CUBE, 1.0);
	plot(indexed, make_triangle(corners, true), turned);

	CHECK(plain.get_voxel_gi_data_cells() == indexed.get_voxel_gi_data_cells());
}

TEST_CASE("[Stage][Voxelizer] A volume far thinner than it is wide still bakes") {
	const Vector<Vector3> corners = { Vector3(0, 0.5, 0), Vector3(500, 0.5, 0), Vector3(0, 0.5, 500) };
	Voxelizer baker;
	baker.begin_bake(6, AABB(Vector3(), Vector3(1000, 1, 1000)), 1.0);
	CHECK(baker.get_voxel_gi_octree_size() == Vector3i(64, 1, 64));
	plot(baker, make_triangle(corners, true), Transform3D());
	CHECK(baker.get_voxel_gi_cell_count() > 1);
}

static Vector<uint8_t> bake_box_cells(const Ref<Material> &in_material) {
	Ref<BoxMesh> box;
	box.instantiate();
	Ref<Mesh> mesh = box;
	Voxelizer baker;
	baker.begin_bake(4, CUBE, 1.0);
	baker.plot_mesh(Transform3D(), mesh, Vector<Ref<Material>>(), in_material, nullptr);
	baker.end_bake();
	return baker.get_voxel_gi_data_cells();
}

TEST_CASE("[Stage][Voxelizer] An albedo texture with no pixels bakes as the plain color") {
	Ref<StandardMaterial3D> plain;
	plain.instantiate();
	plain->set_albedo(Color(1, 0.5, 0.25));
	Ref<StandardMaterial3D> unreadable = plain->duplicate();
	Ref<PlaceholderTexture2D> placeholder;
	placeholder.instantiate();
	unreadable->set_texture(BaseMaterial3D::TEXTURE_ALBEDO, placeholder);

	CHECK(bake_box_cells(unreadable) == bake_box_cells(plain));
}

} // namespace TestVoxelizer

#endif // SPATIAL_DISABLED
