/**************************************************************************/
/*  test_tree_mesh_spatial.cpp                                            */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_tree_mesh_spatial)

#ifndef SPATIAL_DISABLED

#include "scene/resources/material.h"
#include "scene/resources/mesh.h"
#include "scene/resources/spatial/tree_mesh_spatial.h"
#include "tests/signal_watcher.h"

namespace TestTreeMesh3D {

constexpr int TRUNK = 0;
constexpr int LEAVES = 1;

// A plain tree: no wobble, no droop and no leaves, so counts and sizes follow from the settings alone.
Ref<TreeMesh3D> bare_tree(int in_levels, int in_per_level) {
	Ref<TreeMesh3D> tree = heap_new(TreeMesh3D);
	tree->set_branch_levels(in_levels);
	tree->set_branches_per_level(in_per_level);
	tree->set_length_segments(2);
	tree->set_radial_segments(3);
	tree->set_wobble(0.0f);
	tree->set_droop(0.0f);
	tree->set_leaves_per_branch(0);
	return tree;
}

int vertex_count(const Ref<ArrayMesh> &in_mesh, int in_surface) {
	return PackedVector3Array(in_mesh->surface_get_arrays(in_surface)[Mesh::ARRAY_VERTEX]).size();
}

TEST_CASE("[TreeMesh3D] A default tree has a trunk surface and a leaf surface") {
	Ref<TreeMesh3D> tree = heap_new(TreeMesh3D);
	const Ref<ArrayMesh> mesh = tree->build_mesh();
	REQUIRE(mesh->get_surface_count() == 2);

	const Array trunk = mesh->surface_get_arrays(TRUNK);
	const PackedVector3Array vertices = trunk[Mesh::ARRAY_VERTEX];
	const PackedInt32Array indices = trunk[Mesh::ARRAY_INDEX];
	CHECK(vertices.size() > 0);
	CHECK(PackedVector3Array(trunk[Mesh::ARRAY_NORMAL]).size() == vertices.size());
	CHECK(PackedVector2Array(trunk[Mesh::ARRAY_TEX_UV]).size() == vertices.size());
	CHECK(indices.size() % 3 == 0);
	for (const int32_t index : indices) {
		REQUIRE(index >= 0);
		REQUIRE(index < vertices.size());
	}
}

TEST_CASE("[TreeMesh3D] The same seed builds the same tree and another seed a different one") {
	Ref<TreeMesh3D> tree = heap_new(TreeMesh3D);
	tree->set_seed(7);
	const Array first = tree->build_mesh()->surface_get_arrays(TRUNK);
	const Array again = tree->build_mesh()->surface_get_arrays(TRUNK);
	CHECK(PackedVector3Array(first[Mesh::ARRAY_VERTEX]) == PackedVector3Array(again[Mesh::ARRAY_VERTEX]));

	tree->set_seed(8);
	const Array other = tree->build_mesh()->surface_get_arrays(TRUNK);
	CHECK(PackedVector3Array(first[Mesh::ARRAY_VERTEX]) != PackedVector3Array(other[Mesh::ARRAY_VERTEX]));
}

TEST_CASE("[TreeMesh3D] Each branch is a tube of rings, one ring a point along it") {
	// 3 radial segments need 4 vertices a ring, since the seam repeats. 2 length segments make 3 rings.
	CHECK(vertex_count(bare_tree(0, 5)->build_mesh(), TRUNK) == 1 * 3 * 4);
	// A trunk and 3 branches on it.
	CHECK(vertex_count(bare_tree(1, 3)->build_mesh(), TRUNK) == 4 * 3 * 4);
	// A trunk, 2 branches and 4 on each of them.
	CHECK(vertex_count(bare_tree(2, 2)->build_mesh(), TRUNK) == 7 * 3 * 4);
}

TEST_CASE("[TreeMesh3D] The branch count is capped by lowering the levels") {
	// Four levels of twelve would be 22,621 branches. Three levels is 1,885, under the cap of 4,096.
	Ref<TreeMesh3D> tree = bare_tree(4, 12);
	tree->set_length_segments(1);
	CHECK(vertex_count(tree->build_mesh(), TRUNK) == 1885 * 2 * 4);
}

TEST_CASE("[TreeMesh3D] A bare trunk is as tall as its setting") {
	Ref<TreeMesh3D> tree = bare_tree(0, 1);
	tree->set_trunk_height(6.0f);
	const AABB box = tree->build_mesh()->get_aabb();
	CHECK(box.size.y == doctest::Approx(6.0f));
	CHECK(box.position.y == doctest::Approx(0.0f));
}

TEST_CASE("[TreeMesh3D] Leaves are quads on the last level, and can be switched off") {
	Ref<TreeMesh3D> tree = bare_tree(1, 3);
	tree->set_leaves_per_branch(5);
	// Only the 3 branches of the last level carry leaves. A quad has 4 vertices.
	Ref<ArrayMesh> mesh = tree->build_mesh();
	REQUIRE(mesh->get_surface_count() == 2);
	CHECK(vertex_count(mesh, LEAVES) == 3 * 5 * 4);
	CHECK(PackedInt32Array(mesh->surface_get_arrays(LEAVES)[Mesh::ARRAY_INDEX]).size() == 3 * 5 * 6);

	tree->set_leaves_enabled(false);
	CHECK(tree->build_mesh()->get_surface_count() == 1);
}

TEST_CASE("[TreeMesh3D] Materials go on the matching surfaces") {
	Ref<StandardMaterial3D> bark = heap_new(StandardMaterial3D);
	Ref<StandardMaterial3D> foliage = heap_new(StandardMaterial3D);
	Ref<TreeMesh3D> tree = heap_new(TreeMesh3D);
	tree->set_trunk_material(bark);
	tree->set_leaf_material(foliage);
	const Ref<ArrayMesh> mesh = tree->build_mesh();
	CHECK(mesh->surface_get_material(TRUNK) == Ref<Material>(bark));
	CHECK(mesh->surface_get_material(LEAVES) == Ref<Material>(foliage));
}

TEST_CASE("[TreeMesh3D] Triangles face out along their normals") {
	Ref<TreeMesh3D> tree = heap_new(TreeMesh3D);
	const Array trunk = tree->build_mesh()->surface_get_arrays(TRUNK);
	const PackedVector3Array vertices = trunk[Mesh::ARRAY_VERTEX];
	const PackedVector3Array normals = trunk[Mesh::ARRAY_NORMAL];
	const PackedInt32Array indices = trunk[Mesh::ARRAY_INDEX];
	for (int i = 0; i < indices.size(); i += 3) {
		const Plane face(vertices[indices[i]], vertices[indices[i + 1]], vertices[indices[i + 2]]);
		REQUIRE(face.normal.dot(normals[indices[i]]) > 0.0f);
	}
	for (const Vector3 &normal : normals) {
		REQUIRE(normal.length() == doctest::Approx(1.0f));
	}
}

TEST_CASE("[TreeMesh3D] Leaf quads face along their normals") {
	Ref<TreeMesh3D> tree = heap_new(TreeMesh3D);
	const Array leaves = tree->build_mesh()->surface_get_arrays(LEAVES);
	const PackedVector3Array vertices = leaves[Mesh::ARRAY_VERTEX];
	const PackedVector3Array normals = leaves[Mesh::ARRAY_NORMAL];
	const PackedInt32Array indices = leaves[Mesh::ARRAY_INDEX];
	for (int i = 0; i < indices.size(); i += 3) {
		const Plane face(vertices[indices[i]], vertices[indices[i + 1]], vertices[indices[i + 2]]);
		REQUIRE(face.normal.dot(normals[indices[i]]) > 0.0f);
	}
}

TEST_CASE("[TreeMesh3D] Growth makes a sapling a trunk, then adds branches, then leaves") {
	Ref<TreeMesh3D> tree = bare_tree(2, 2);
	tree->set_leaves_per_branch(3);

	tree->set_growth(0.0f);
	CHECK(tree->build_mesh()->get_surface_count() == 0);

	// Four stages share the range: the trunk, two branch levels and the leaves.
	tree->set_growth(0.2f);
	Ref<ArrayMesh> sapling = tree->build_mesh();
	CHECK(sapling->get_surface_count() == 1);
	CHECK(vertex_count(sapling, TRUNK) == 1 * 3 * 4);

	tree->set_growth(0.4f);
	// The trunk and the first level, which is part grown.
	CHECK(vertex_count(tree->build_mesh(), TRUNK) == 3 * 3 * 4);

	tree->set_growth(1.0f);
	Ref<ArrayMesh> grown = tree->build_mesh();
	CHECK(grown->get_surface_count() == 2);
	CHECK(vertex_count(grown, TRUNK) == 7 * 3 * 4);
}

TEST_CASE("[TreeMesh3D] A young tree is the same tree as a grown one, only smaller") {
	Ref<TreeMesh3D> tree = heap_new(TreeMesh3D);
	tree->set_seed(3);
	tree->set_growth(1.0f);
	const AABB full = tree->build_mesh()->get_aabb();
	tree->set_growth(0.5f);
	const AABB half = tree->build_mesh()->get_aabb();
	CHECK(half.size.y < full.size.y);

	// A trunk that has finished growing is the same at any later growth.
	tree->set_growth(0.8f);
	const Array a = tree->build_mesh()->surface_get_arrays(TRUNK);
	tree->set_growth(1.0f);
	const Array b = tree->build_mesh()->surface_get_arrays(TRUNK);
	const PackedVector3Array at_eight_tenths = a[Mesh::ARRAY_VERTEX];
	const PackedVector3Array at_full = b[Mesh::ARRAY_VERTEX];
	const int trunk_vertices = (tree->get_length_segments() + 1) * (tree->get_radial_segments() + 1);
	for (int i = 0; i < trunk_vertices; i++) {
		REQUIRE(at_eight_tenths[i].is_equal_approx(at_full[i]));
	}
}

TEST_CASE("[TreeMesh3D] Settings are clamped to what the generator can build") {
	Ref<TreeMesh3D> tree = heap_new(TreeMesh3D);
	tree->set_radial_segments(1);
	CHECK(tree->get_radial_segments() == 3);
	tree->set_branches_per_level(100);
	CHECK(tree->get_branches_per_level() == 12);
	tree->set_branch_levels(-2);
	CHECK(tree->get_branch_levels() == 0);
	tree->set_growth(3.0f);
	CHECK(tree->get_growth() == 1.0f);
	tree->set_trunk_height(-1.0f);
	CHECK(tree->get_trunk_height() > 0.0f);
}

TEST_CASE("[TreeMesh3D] A change emits changed") {
	Ref<TreeMesh3D> tree = heap_new(TreeMesh3D);
	SIGNAL_WATCH(tree.ptr(), CACHED_NAME("changed"));
	tree->set_seed(4);
	Array no_args = { {} };
	SIGNAL_CHECK(CACHED_NAME("changed"), no_args);
	SIGNAL_UNWATCH(tree.ptr(), CACHED_NAME("changed"));
}

} // namespace TestTreeMesh3D

#endif // SPATIAL_DISABLED
