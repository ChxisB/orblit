/**************************************************************************/
/*  test_surface_tool.cpp                                                 */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_surface_tool)

#include "scene/resources/surface_tool.h"

namespace TestSurfaceTool {

static Array make_triangle_arrays() {
	Array arrays;
	arrays.resize(Mesh::ARRAY_MAX);
	arrays[Mesh::ARRAY_VERTEX] = Vector<Vector3>{ Vector3(0, 0, 0), Vector3(1, 0, 0), Vector3(0, 1, 0) };
	return arrays;
}

static Array make_skinned_arrays(int in_influences) {
	Array arrays = make_triangle_arrays();
	Vector<int> bones;
	Vector<float> weights;
	for (int i = 0; i < 3 * in_influences; i++) {
		bones.push_back(i % in_influences);
		weights.push_back(1.0f / in_influences);
	}
	arrays[Mesh::ARRAY_BONES] = bones;
	arrays[Mesh::ARRAY_WEIGHTS] = weights;
	return arrays;
}

static Ref<ArrayMesh> make_mesh(const Array &in_arrays) {
	Ref<ArrayMesh> mesh;
	mesh.instantiate();
	const uint64_t flags = PackedFloat32Array(in_arrays[Mesh::ARRAY_WEIGHTS]).size() == 24 ? uint64_t(Mesh::ARRAY_FLAG_USE_8_BONE_WEIGHTS) : 0;
	mesh->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, in_arrays, Array(), Dictionary(), flags);
	return mesh;
}

static Ref<SurfaceTool> begin_triangles() {
	Ref<SurfaceTool> tool;
	tool.instantiate();
	tool->begin(Mesh::PRIMITIVE_TRIANGLES);
	return tool;
}

TEST_CASE("[SurfaceTool] Too many bone influences keep the strongest ones") {
	Ref<SurfaceTool> tool = begin_triangles();
	tool->set_bones({ 1, 2, 3, 4, 5, 6 });
	tool->set_weights({ 0.05, 0.1, 0.15, 0.2, 0.2, 0.3 });
	tool->add_vertex(Vector3());

	const SurfaceTool::Vertex &vertex = tool->get_vertex_array()[0];
	REQUIRE(vertex.bones.size() == 4);
	CHECK(vertex.bones[0] == 6);
	CHECK_FALSE(vertex.bones.has(1));
	CHECK_FALSE(vertex.bones.has(2));
	CHECK(vertex.weights[0] == doctest::Approx(0.3 / 0.85));
}

TEST_CASE("[SurfaceTool] The skin weight count chosen before begin() is kept") {
	Ref<SurfaceTool> tool;
	tool.instantiate();
	tool->set_skin_weight_count(SurfaceTool::SKIN_8_WEIGHTS);
	tool->begin(Mesh::PRIMITIVE_TRIANGLES);
	CHECK(tool->get_skin_weight_count() == SurfaceTool::SKIN_8_WEIGHTS);
	tool->clear();
	CHECK(tool->get_skin_weight_count() == SurfaceTool::SKIN_4_WEIGHTS);
}

TEST_CASE("[SceneTree][SurfaceTool] Eight influences survive loading a mesh") {
	Ref<SurfaceTool> tool;
	tool.instantiate();
	tool->create_from(make_mesh(make_skinned_arrays(8)), 0);

	CHECK(tool->get_skin_weight_count() == SurfaceTool::SKIN_8_WEIGHTS);
	const PackedFloat32Array weights = tool->commit_to_arrays()[Mesh::ARRAY_WEIGHTS];
	REQUIRE(weights.size() == 24);
	CHECK(weights[0] > 0.0);
}

TEST_CASE("[SceneTree][SurfaceTool] Appending widens four influences to eight") {
	Ref<SurfaceTool> tool;
	tool.instantiate();
	tool->create_from(make_mesh(make_skinned_arrays(4)), 0);
	tool->append_from(make_mesh(make_skinned_arrays(8)), 0, Transform3D());

	const PackedFloat32Array weights = tool->commit_to_arrays()[Mesh::ARRAY_WEIGHTS];
	REQUIRE(weights.size() == 48);
	CHECK(weights[0] > 0.0);
	CHECK(weights[47] > 0.0);
}

TEST_CASE("[SceneTree][SurfaceTool] Appending keeps the custom format that was chosen") {
	Ref<SurfaceTool> tool = begin_triangles();
	tool->set_custom_format(0, SurfaceTool::CUSTOM_RGBA_FLOAT);
	tool->set_custom(0, Color(2, 3, 4, 5));
	for (const Vector3 &corner : { Vector3(0, 0, 0), Vector3(1, 0, 0), Vector3(0, 1, 0) }) {
		tool->add_vertex(corner);
	}
	tool->append_from(make_mesh(make_triangle_arrays()), 0, Transform3D());

	CHECK(tool->get_custom_format(0) == SurfaceTool::CUSTOM_RGBA_FLOAT);
}

TEST_CASE("[SceneTree][SurfaceTool] Appending indexed to unindexed keeps every triangle") {
	Array indexed = make_triangle_arrays();
	indexed[Mesh::ARRAY_INDEX] = Vector<int>{ 0, 1, 2 };

	Ref<SurfaceTool> tool;
	tool.instantiate();
	tool->create_from(make_mesh(make_triangle_arrays()), 0);
	tool->append_from(make_mesh(indexed), 0, Transform3D());
	tool->append_from(make_mesh(make_triangle_arrays()), 0, Transform3D());

	const PackedInt32Array indices = tool->commit_to_arrays()[Mesh::ARRAY_INDEX];
	CHECK(indices == PackedInt32Array{ 0, 1, 2, 3, 4, 5, 6, 7, 8 });
}

TEST_CASE("[SceneTree][SurfaceTool] Appended normals follow a non-uniform scale") {
	Array arrays = make_triangle_arrays();
	const Vector3 slope = Vector3(1, 1, 0).normalized();
	arrays[Mesh::ARRAY_NORMAL] = Vector<Vector3>{ slope, slope, slope };

	Ref<SurfaceTool> tool;
	tool.instantiate();
	tool->append_from(make_mesh(arrays), 0, Transform3D(Basis::from_scale(Vector3(2, 1, 1)), Vector3()));

	const PackedVector3Array normals = tool->commit_to_arrays()[Mesh::ARRAY_NORMAL];
	REQUIRE(normals.size() == 3);
	CHECK(normals[0].distance_to(Vector3(1, 2, 0).normalized()) < 0.001);
}

TEST_CASE("[SurfaceTool] Arrays too short for their vertices are refused") {
	Array arrays = make_triangle_arrays();
	arrays[Mesh::ARRAY_NORMAL] = Vector<Vector3>{ Vector3(0, 0, 1) };
	LocalVector<SurfaceTool::Vertex> vertices;
	uint64_t format = 7;

	MUTE_ERROR_PRINTING;
	SurfaceTool::create_vertex_array_from_arrays(arrays, vertices, &format);
	CHECK(vertices.is_empty());
	CHECK(format == 0);

	arrays = make_triangle_arrays();
	PackedFloat32Array too_wide;
	too_wide.resize_initialized(15);
	arrays[Mesh::ARRAY_CUSTOM0] = too_wide;
	SurfaceTool::create_vertex_array_from_arrays(arrays, vertices, &format);
	CHECK(vertices.is_empty());

	arrays.resize(Mesh::ARRAY_MAX - 1);
	SurfaceTool::create_vertex_array_from_arrays(arrays, vertices, &format);
	CHECK(vertices.is_empty());
	UNMUTE_ERROR_PRINTING;
}

TEST_CASE("[SurfaceTool] A surface that cannot be rebuilt is left as it was") {
	Ref<SurfaceTool> tool = begin_triangles();
	tool->set_uv(Vector2());
	tool->set_normal(Vector3(0, 0, 1));
	tool->add_vertex(Vector3(0, 0, 0));
	tool->add_vertex(Vector3(1, 0, 0));
	tool->add_index(0);
	tool->add_index(1);
	tool->add_index(9);

	MUTE_ERROR_PRINTING;
	tool->deindex();
	tool->generate_tangents();
	CHECK(tool->get_vertex_array().size() == 2);

	tool->generate_normals();
	CHECK(tool->get_vertex_array().size() == 2);
	UNMUTE_ERROR_PRINTING;
}

TEST_CASE("[SurfaceTool] Stripping drops every repeated triangle") {
	PackedVector3Array vertices = { Vector3(0, 0, 0), Vector3(1, 0, 0), Vector3(0, 1, 0), Vector3(0, 0, 1) };
	// A flat one comes first, so later triangles move down over their old places.
	PackedInt32Array indices = { 0, 0, 1, 0, 1, 2, 0, 2, 3, 2, 1, 0 };

	SurfaceTool::strip_mesh_arrays(vertices, indices);
	CHECK(indices.size() == 6);
}

} // namespace TestSurfaceTool
