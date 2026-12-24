/**************************************************************************/
/*  test_mesh_instance_tools.cpp                                          */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             ORBLIT ENGINE                              */
/*                        https://orblitengine.com                        */
/**************************************************************************/

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_mesh_instance_tools)

#if defined(TOOLS_ENABLED) && !defined(SPATIAL_DISABLED)

#include "editor/scene/spatial/mesh_collision_shapes.h"
#include "editor/scene/spatial/mesh_uv_rules.h"
#include "scene/resources/spatial/box_shape_spatial.h"
#include "scene/resources/spatial/capsule_shape_spatial.h"
#include "scene/resources/spatial/primitive_meshes.h"

namespace TestMeshInstanceTools {

// One triangle that is longest along X.
static Ref<ArrayMesh> flat_triangle_mesh(Mesh::PrimitiveType in_primitive) {
	Vector<Vector3> vertices;
	vertices.push_back(Vector3(0, 0, 0));
	vertices.push_back(Vector3(8, 0, 0));
	vertices.push_back(Vector3(0, 2, 2));
	Array arrays;
	arrays.resize(Mesh::ARRAY_MAX);
	arrays[Mesh::ARRAY_VERTEX] = vertices;

	Ref<ArrayMesh> mesh;
	mesh.instantiate();
	mesh->add_surface_from_arrays(in_primitive, arrays);
	return mesh;
}

TEST_CASE("[SceneTree][Editor][MeshTools] A built-in primitive gets its own shape") {
	Ref<BoxMesh> box;
	box.instantiate();
	box->set_size(Vector3(1, 2, 3));

	const MeshShapeFit fit = MeshCollisionShapes::fit(box, MeshShapeKind::PRIMITIVE, MeshShapeAxis::LONGEST);
	REQUIRE(fit.shapes.size() == 1);
	CHECK(Ref<BoxShape3D>(fit.shapes[0])->get_size() == Vector3(1, 2, 3));
	CHECK(fit.offset == Transform3D());

	const Ref<Mesh> other = flat_triangle_mesh(Mesh::PRIMITIVE_TRIANGLES);
	CHECK(MeshCollisionShapes::has_built_in_shape(box));
	CHECK_FALSE(MeshCollisionShapes::has_built_in_shape(other));
	CHECK(MeshCollisionShapes::fit(other, MeshShapeKind::PRIMITIVE, MeshShapeAxis::X).shapes.is_empty());
}

TEST_CASE("[SceneTree][Editor][MeshTools] Other meshes are fitted to their bounds") {
	const Ref<Mesh> mesh = flat_triangle_mesh(Mesh::PRIMITIVE_TRIANGLES);
	const MeshShapeFit fit = MeshCollisionShapes::fit(mesh, MeshShapeKind::CAPSULE, MeshShapeAxis::LONGEST);
	REQUIRE(fit.shapes.size() == 1);
	const Ref<CapsuleShape3D> capsule = fit.shapes[0];
	CHECK(capsule->get_height() == doctest::Approx(8));
	CHECK(capsule->get_radius() == doctest::Approx(1));
	CHECK(fit.offset.origin.is_equal_approx(Vector3(4, 1, 1)));
	// The capsule stands along Y and has to lie along X.
	CHECK(Math::abs(fit.offset.basis.xform(Vector3(0, 1, 0)).x) == doctest::Approx(1));
}

TEST_CASE("[SceneTree][Editor][MeshTools] The UV outline lists each directed edge once") {
	const Vector<Vector2> uv = { Vector2(0, 0), Vector2(1, 0), Vector2(1, 1), Vector2(0, 1) };
	MeshUVOutline outline;
	Vector<Vector2> lines;
	// The diagonal is walked once in each direction, so both copies stay.
	outline.add_surface(uv, { 0, 1, 2, 0, 2, 3 }, lines);
	CHECK(lines.size() == 6 * 2);
	// Repeats, half triangles and indices past the end add nothing.
	outline.add_surface(uv, { 0, 1, 2, 3, 0 }, lines);
	CHECK(lines.size() == 6 * 2);
	outline.add_surface(uv, { 4, 5, -1 }, lines);
	CHECK(lines.size() == 6 * 2);
}

TEST_CASE("[SceneTree][Editor][MeshTools] Only triangles with normals can be unwrapped") {
	CHECK(MeshUVRules::get_unwrap_refusal(flat_triangle_mesh(Mesh::PRIMITIVE_LINE_STRIP)) == "Only triangles are supported for lightmap unwrap.");
	CHECK(MeshUVRules::get_unwrap_refusal(flat_triangle_mesh(Mesh::PRIMITIVE_TRIANGLES)) == "Normals are required for lightmap unwrap.");
}

} // namespace TestMeshInstanceTools

#endif // TOOLS_ENABLED && !SPATIAL_DISABLED
