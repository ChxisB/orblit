/**************************************************************************/
/*  test_arraymesh.cpp                                                    */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_arraymesh)

#ifndef SPATIAL_DISABLED

#include "scene/resources/mesh.h"
#include "scene/resources/spatial/primitive_meshes.h"
#include "systems/rendering/rendering_system.h"

namespace TestArrayMesh {

constexpr float CYLINDER_RADIUS = 3.0f;
constexpr float CYLINDER_HEIGHT = 5.0f;
const Vector3 BOX_SIZE = Vector3(2.0f, 1.2f, 1.6f);

Array cylinder_arrays() {
	Ref<CylinderMesh> shape;
	shape.instantiate();
	Array arrays;
	arrays.resize(Mesh::ARRAY_MAX);
	shape->create_mesh_array(arrays, CYLINDER_RADIUS, CYLINDER_RADIUS, CYLINDER_HEIGHT);
	return arrays;
}

Array box_arrays() {
	Ref<BoxMesh> shape;
	shape.instantiate();
	Array arrays;
	arrays.resize(Mesh::ARRAY_MAX);
	shape->create_mesh_array(arrays, BOX_SIZE);
	return arrays;
}

AABB cylinder_bounds() {
	return AABB(Vector3(-CYLINDER_RADIUS, -CYLINDER_HEIGHT / 2, -CYLINDER_RADIUS), Vector3(2 * CYLINDER_RADIUS, CYLINDER_HEIGHT, 2 * CYLINDER_RADIUS));
}

AABB box_bounds() {
	return AABB(-BOX_SIZE / 2, BOX_SIZE);
}

// A morph target that copies the base surface, so it has the attributes a blend shape needs.
Array copy_as_blend_shape(const Array &in_arrays) {
	Array shape;
	shape.resize(Mesh::ARRAY_MAX);
	shape[Mesh::ARRAY_VERTEX] = in_arrays[Mesh::ARRAY_VERTEX];
	shape[Mesh::ARRAY_NORMAL] = in_arrays[Mesh::ARRAY_NORMAL];
	shape[Mesh::ARRAY_TANGENT] = in_arrays[Mesh::ARRAY_TANGENT];
	return shape;
}

Ref<ArrayMesh> mesh_with_blend_shapes(const StringName &in_first, const StringName &in_second) {
	Ref<ArrayMesh> mesh;
	mesh.instantiate();
	mesh->add_blend_shape(in_first);
	mesh->add_blend_shape(in_second);
	return mesh;
}

// Adds a cylinder surface that carries one blend shape per blend shape of the mesh.
void add_cylinder_with_blend_shapes(const Ref<ArrayMesh> &in_mesh) {
	const Array arrays = cylinder_arrays();
	Array blend_shapes;
	for (int i = 0; i < in_mesh->get_blend_shape_count(); i++) {
		blend_shapes.push_back(copy_as_blend_shape(arrays));
	}
	in_mesh->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, arrays, blend_shapes);
}

// Surface 0 is a cylinder and surface 1 is a box.
Ref<ArrayMesh> mesh_with_cylinder_and_box() {
	Ref<ArrayMesh> mesh;
	mesh.instantiate();
	mesh->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, cylinder_arrays());
	mesh->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, box_arrays());
	return mesh;
}

TEST_CASE("[Stage][ArrayMesh] Blend shapes keep the order they were added in") {
	Ref<ArrayMesh> mesh = mesh_with_blend_shapes("ShapeA", "ShapeB");
	CHECK(mesh->get_blend_shape_count() == 2);
	CHECK(mesh->get_blend_shape_name(0) == StringName("ShapeA"));
	CHECK(mesh->get_blend_shape_name(1) == StringName("ShapeB"));
}

TEST_CASE("[Stage][ArrayMesh] A repeated blend shape name gets a distinguishing suffix") {
	Ref<ArrayMesh> mesh;
	mesh.instantiate();
	for (int i = 0; i < 3; i++) {
		mesh->add_blend_shape("ShapeA");
	}

	CHECK(mesh->get_blend_shape_name(0) == StringName("ShapeA"));
	Dictionary seen_names;
	for (int i = 0; i < 3; i++) {
		const String name = mesh->get_blend_shape_name(i);
		CHECK_MESSAGE(name.contains("ShapeA"), name);
		seen_names[name] = true;
	}
	CHECK_MESSAGE(seen_names.size() == 3, "All three names should differ.");
}

TEST_CASE("[Stage][ArrayMesh] Every added blend shape is counted, even with a repeated name") {
	Ref<ArrayMesh> mesh = mesh_with_blend_shapes("ShapeA", "ShapeA");
	mesh->add_blend_shape("ShapeB");
	mesh->add_blend_shape("ShapeB");
	mesh->add_blend_shape("ShapeB");
	CHECK(mesh->get_blend_shape_count() == 5);
}

TEST_CASE("[Stage][ArrayMesh] A blend shape cannot be added once a surface exists") {
	Ref<ArrayMesh> mesh;
	mesh.instantiate();
	mesh->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, cylinder_arrays());

	MUTE_ERROR_PRINTING;
	mesh->add_blend_shape("ShapeA");
	UNMUTE_ERROR_PRINTING;
	CHECK(mesh->get_blend_shape_count() == 0);
}

TEST_CASE("[Stage][ArrayMesh] Blend shapes can be added again after the last surface is removed") {
	Ref<ArrayMesh> mesh;
	mesh.instantiate();
	mesh->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, cylinder_arrays());
	mesh->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, cylinder_arrays());

	mesh->surface_remove(0);
	MUTE_ERROR_PRINTING;
	mesh->add_blend_shape("ShapeA");
	UNMUTE_ERROR_PRINTING;
	CHECK_MESSAGE(mesh->get_blend_shape_count() == 0, "One surface is still left.");

	mesh->surface_remove(0);
	mesh->add_blend_shape("ShapeA");
	CHECK(mesh->get_blend_shape_count() == 1);
}

TEST_CASE("[Stage][ArrayMesh] A blend shape can be renamed") {
	Ref<ArrayMesh> mesh;
	mesh.instantiate();
	mesh->add_blend_shape("ShapeA");
	mesh->set_blend_shape_name(0, "Renamed");
	CHECK(mesh->get_blend_shape_name(0) == StringName("Renamed"));
}

TEST_CASE("[Stage][ArrayMesh] Renaming to a name in use adds a suffix") {
	Ref<ArrayMesh> mesh = mesh_with_blend_shapes("ShapeA", "ShapeB");
	mesh->set_blend_shape_name(0, "ShapeB");

	const String renamed = mesh->get_blend_shape_name(0);
	CHECK(renamed.contains("ShapeB"));
	CHECK(renamed.length() > String("ShapeB").length());
	CHECK(mesh->get_blend_shape_name(1) == StringName("ShapeB"));
}

TEST_CASE("[Stage][ArrayMesh] Blend shapes can be cleared while the mesh has no surface") {
	Ref<ArrayMesh> mesh = mesh_with_blend_shapes("ShapeA", "ShapeB");
	CHECK(mesh->get_blend_shape_count() == 2);
	mesh->clear_blend_shapes();
	CHECK(mesh->get_blend_shape_count() == 0);
}

TEST_CASE("[Stage][ArrayMesh] Blend shapes cannot be cleared while a surface uses them") {
	Ref<ArrayMesh> mesh = mesh_with_blend_shapes("ShapeA", "ShapeB");
	add_cylinder_with_blend_shapes(mesh);
	CHECK(mesh->get_surface_count() == 1);

	MUTE_ERROR_PRINTING;
	mesh->clear_blend_shapes();
	UNMUTE_ERROR_PRINTING;
	CHECK(mesh->get_blend_shape_count() == 2);
}

TEST_CASE("[Stage][ArrayMesh] Blend shapes can be cleared after the last surface is removed") {
	Ref<ArrayMesh> mesh = mesh_with_blend_shapes("ShapeA", "ShapeB");
	add_cylinder_with_blend_shapes(mesh);
	add_cylinder_with_blend_shapes(mesh);

	mesh->surface_remove(0);
	MUTE_ERROR_PRINTING;
	mesh->clear_blend_shapes();
	UNMUTE_ERROR_PRINTING;
	CHECK_MESSAGE(mesh->get_blend_shape_count() == 2, "One surface is still left.");

	mesh->surface_remove(0);
	mesh->clear_blend_shapes();
	CHECK(mesh->get_blend_shape_count() == 0);
}

TEST_CASE("[Stage][ArrayMesh] A surface needs one blend shape array for each blend shape of the mesh") {
	Ref<ArrayMesh> mesh = mesh_with_blend_shapes("ShapeA", "ShapeB");
	const Array arrays = cylinder_arrays();

	MUTE_ERROR_PRINTING;
	mesh->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, Array());
	CHECK_MESSAGE(mesh->get_surface_count() == 0, "Empty arrays are not a surface.");

	mesh->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, arrays);
	CHECK_MESSAGE(mesh->get_surface_count() == 0, "Both blend shape arrays are missing.");

	mesh->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, arrays, Array({ copy_as_blend_shape(arrays) }));
	CHECK_MESSAGE(mesh->get_surface_count() == 0, "One blend shape array is missing.");
	UNMUTE_ERROR_PRINTING;

	add_cylinder_with_blend_shapes(mesh);
	CHECK(mesh->get_surface_count() == 1);
}

TEST_CASE("[Stage][ArrayMesh] The blend shape mode can be changed") {
	Ref<ArrayMesh> mesh;
	mesh.instantiate();
	mesh->set_blend_shape_mode(Mesh::BLEND_SHAPE_MODE_RELATIVE);
	CHECK(mesh->get_blend_shape_mode() == Mesh::BLEND_SHAPE_MODE_RELATIVE);
	mesh->set_blend_shape_mode(Mesh::BLEND_SHAPE_MODE_NORMALIZED);
	CHECK(mesh->get_blend_shape_mode() == Mesh::BLEND_SHAPE_MODE_NORMALIZED);
}

TEST_CASE("[Stage][ArrayMesh] Surfaces are counted in the order they were added") {
	Ref<ArrayMesh> mesh = mesh_with_cylinder_and_box();
	CHECK(mesh->get_surface_count() == 2);

	const Array cylinder = cylinder_arrays();
	const Array box = box_arrays();
	CHECK(mesh->surface_get_arrays(0)[Mesh::ARRAY_VERTEX] == cylinder[Mesh::ARRAY_VERTEX]);
	CHECK(mesh->surface_get_arrays(1)[Mesh::ARRAY_VERTEX] == box[Mesh::ARRAY_VERTEX]);
}

TEST_CASE("[Stage][ArrayMesh] A surface reports its vertex and index counts") {
	Ref<ArrayMesh> mesh = mesh_with_cylinder_and_box();
	const Array sources[] = { cylinder_arrays(), box_arrays() };

	for (int surface = 0; surface < 2; surface++) {
		const PackedVector3Array vertices = sources[surface][Mesh::ARRAY_VERTEX];
		const PackedInt32Array indices = sources[surface][Mesh::ARRAY_INDEX];
		CHECK(mesh->surface_get_array_len(surface) == vertices.size());
		CHECK(mesh->surface_get_array_index_len(surface) == indices.size());
	}
}

TEST_CASE("[Stage][ArrayMesh] A surface keeps the primitive type it was added with") {
	Ref<ArrayMesh> mesh = mesh_with_cylinder_and_box();
	mesh->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLE_STRIP, box_arrays());

	CHECK(mesh->surface_get_primitive_type(0) == Mesh::PRIMITIVE_TRIANGLES);
	CHECK(mesh->surface_get_primitive_type(1) == Mesh::PRIMITIVE_TRIANGLES);
	CHECK(mesh->surface_get_primitive_type(2) == Mesh::PRIMITIVE_TRIANGLE_STRIP);
}

TEST_CASE("[Stage][ArrayMesh] A surface format lists the arrays it holds") {
	Ref<ArrayMesh> mesh = mesh_with_cylinder_and_box();
	const uint64_t wanted = RenderingSystemEnums::ARRAY_FORMAT_VERTEX | RenderingSystemEnums::ARRAY_FORMAT_TEX_UV | RenderingSystemEnums::ARRAY_FORMAT_INDEX;
	for (int surface = 0; surface < 2; surface++) {
		CHECK((mesh->surface_get_format(surface) & wanted) == wanted);
	}
}

TEST_CASE("[Stage][ArrayMesh] A surface can be found by its name") {
	Ref<ArrayMesh> mesh = mesh_with_cylinder_and_box();
	mesh->surface_set_name(1, "box");
	CHECK(mesh->surface_get_name(1) == "box");
	CHECK(mesh->surface_find_by_name("box") == 1);
	CHECK(mesh->surface_find_by_name("missing") == -1);
}

TEST_CASE("[Stage][ArrayMesh] Surfaces can share a material and swap it") {
	Ref<ArrayMesh> mesh = mesh_with_cylinder_and_box();
	Ref<Material> first;
	first.instantiate();
	Ref<Material> second;
	second.instantiate();

	mesh->surface_set_material(0, first);
	mesh->surface_set_material(1, first);
	CHECK(mesh->surface_get_material(0) == first);
	CHECK(mesh->surface_get_material(1) == first);

	mesh->surface_set_material(1, second);
	CHECK(mesh->surface_get_material(1) == second);
	CHECK_MESSAGE(mesh->surface_get_material(0) == first, "The other surface keeps its material.");

	mesh->surface_set_material(1, second);
	CHECK_MESSAGE(mesh->surface_get_material(1) == second, "Setting the same material again changes nothing.");
}

TEST_CASE("[Stage][ArrayMesh] A surface without extra data has no LODs and no blend shapes") {
	Ref<ArrayMesh> mesh = mesh_with_cylinder_and_box();
	mesh->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, cylinder_arrays(), TypedArray<Array>(), Dictionary());
	CHECK(mesh->surface_get_lods(2).is_empty());
	CHECK(mesh->surface_get_blend_shape_arrays(2).is_empty());
}

TEST_CASE("[Stage][ArrayMesh] The shadow mesh can be set, replaced and shared") {
	Ref<ArrayMesh> mesh = mesh_with_cylinder_and_box();
	Ref<ArrayMesh> other_mesh = mesh_with_cylinder_and_box();
	Ref<ArrayMesh> first_shadow;
	first_shadow.instantiate();
	Ref<ArrayMesh> second_shadow;
	second_shadow.instantiate();

	mesh->set_shadow_mesh(first_shadow);
	other_mesh->set_shadow_mesh(first_shadow);
	CHECK(mesh->get_shadow_mesh() == first_shadow);
	CHECK(other_mesh->get_shadow_mesh() == first_shadow);

	mesh->set_shadow_mesh(second_shadow);
	CHECK(mesh->get_shadow_mesh() == second_shadow);
	CHECK_MESSAGE(other_mesh->get_shadow_mesh() == first_shadow, "Another mesh keeps its shadow mesh.");
}

TEST_CASE("[Stage][ArrayMesh] The custom bounds can be set and replaced") {
	Ref<ArrayMesh> mesh = mesh_with_cylinder_and_box();
	const AABB first_bounds(Vector3(1, 2, 3), Vector3(4, 5, 6));
	const AABB second_bounds(Vector3(-1, -1, -1), Vector3(2, 2, 2));

	mesh->set_custom_aabb(first_bounds);
	CHECK(mesh->get_custom_aabb() == first_bounds);
	mesh->set_custom_aabb(second_bounds);
	CHECK(mesh->get_custom_aabb() == second_bounds);
}

TEST_CASE("[Stage][ArrayMesh] clear_surfaces removes every surface") {
	Ref<ArrayMesh> mesh = mesh_with_cylinder_and_box();
	mesh->clear_surfaces();
	CHECK(mesh->get_surface_count() == 0);
}

TEST_CASE("[Stage][ArrayMesh] The rendering side holds the same surfaces") {
	Ref<ArrayMesh> mesh = mesh_with_cylinder_and_box();
	CHECK(RS::get_singleton()->mesh_get_surface_count(mesh->get_rid()) == 2);
}

TEST_CASE("[Stage][ArrayMesh] A surface can be rebuilt from its raw data") {
	Ref<ArrayMesh> mesh = mesh_with_cylinder_and_box();
	const RenderingSystemTypes::SurfaceData raw = RS::get_singleton()->mesh_get_surface(mesh->get_rid(), 0);

	Ref<ArrayMesh> rebuilt;
	rebuilt.instantiate();
	rebuilt->add_surface(raw.format, Mesh::PRIMITIVE_TRIANGLES, raw.vertex_data, raw.attribute_data, raw.skin_data, raw.vertex_count, raw.index_data, raw.index_count, raw.aabb);

	CHECK(rebuilt->get_surface_count() == 1);
	CHECK(rebuilt->surface_get_primitive_type(0) == Mesh::PRIMITIVE_TRIANGLES);
	CHECK((rebuilt->surface_get_format(0) & raw.format) == raw.format);
	CHECK(rebuilt->get_aabb().is_equal_approx(raw.aabb));
	CHECK(rebuilt->get_aabb().is_equal_approx(cylinder_bounds()));
}

TEST_CASE("[Stage][ArrayMesh] The mesh bounds cover the surfaces that are left") {
	Ref<ArrayMesh> both = mesh_with_cylinder_and_box();
	CHECK(both->get_aabb().is_equal_approx(cylinder_bounds().merge(box_bounds())));

	Ref<ArrayMesh> box_left = mesh_with_cylinder_and_box();
	box_left->surface_remove(0);
	CHECK(box_left->get_surface_count() == 1);
	CHECK(box_left->get_aabb().is_equal_approx(box_bounds()));

	Ref<ArrayMesh> cylinder_left = mesh_with_cylinder_and_box();
	cylinder_left->surface_remove(1);
	CHECK(cylinder_left->get_surface_count() == 1);
	CHECK(cylinder_left->get_aabb().is_equal_approx(cylinder_bounds()));

	cylinder_left->surface_remove(0);
	CHECK(cylinder_left->get_surface_count() == 0);
	CHECK(cylinder_left->get_aabb() == AABB());
}

TEST_CASE("[Stage][ArrayMesh] Removing a surface that does not exist is refused") {
	Ref<ArrayMesh> mesh = mesh_with_cylinder_and_box();
	MUTE_ERROR_PRINTING;
	mesh->surface_remove(42);
	mesh->surface_remove(-1);
	UNMUTE_ERROR_PRINTING;
	CHECK(mesh->get_surface_count() == 2);
}

Array flat_arrays(const PackedVector3Array &in_vertices, const PackedInt32Array &in_indices = PackedInt32Array()) {
	PackedVector3Array normals;
	normals.resize(in_vertices.size());
	normals.fill(Vector3(0, 0, 1));
	Array arrays;
	arrays.resize(Mesh::ARRAY_MAX);
	arrays[Mesh::ARRAY_VERTEX] = in_vertices;
	arrays[Mesh::ARRAY_NORMAL] = normals;
	if (!in_indices.is_empty()) {
		arrays[Mesh::ARRAY_INDEX] = in_indices;
	}
	return arrays;
}

TEST_CASE("[Stage][ArrayMesh] Every face of a triangle strip faces the same way") {
	Ref<ArrayMesh> mesh;
	mesh.instantiate();
	mesh->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLE_STRIP, flat_arrays({ Vector3(0, 0, 0), Vector3(1, 0, 0), Vector3(0, 1, 0), Vector3(1, 1, 0), Vector3(0, 2, 0) }));

	const Vector<Face3> faces = mesh->get_faces();

	REQUIRE(faces.size() == 3);
	CHECK(faces[1].get_plane().normal.is_equal_approx(faces[0].get_plane().normal));
	CHECK(faces[2].get_plane().normal.is_equal_approx(faces[0].get_plane().normal));
}

TEST_CASE("[Stage][ArrayMesh] An index past the vertices is refused and not read") {
	Ref<ArrayMesh> mesh;
	mesh.instantiate();
	mesh->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, flat_arrays({ Vector3(0, 0, 0), Vector3(1, 0, 0), Vector3(0, 1, 0) }, { 0, 1, 7 }));

	MUTE_ERROR_PRINTING;
	CHECK(mesh->get_faces().is_empty());
	CHECK(mesh->create_outline(0.1).is_null());
	CHECK(mesh->lightmap_unwrap(Transform3D(), 0.1) != OK);
	UNMUTE_ERROR_PRINTING;
	CHECK(mesh->get_surface_count() == 1);
}

TEST_CASE("[Stage][ArrayMesh] A surface list with a broken entry changes nothing") {
	Ref<ArrayMesh> mesh = mesh_with_cylinder_and_box();
	Array surfaces = mesh->get("_surfaces");
	surfaces.push_back(Dictionary());

	MUTE_ERROR_PRINTING;
	mesh->set("_surfaces", surfaces);
	UNMUTE_ERROR_PRINTING;

	CHECK(mesh->get_surface_count() == 2);
}

TEST_CASE("[Stage][ArrayMesh] Blend shape data uses the stride of its surface") {
	Array arrays;
	arrays.resize(Mesh::ARRAY_MAX);
	arrays[Mesh::ARRAY_VERTEX] = PackedVector2Array({ Vector2(0, 0), Vector2(1, 0), Vector2(0, 1) });
	Array blend_shapes;
	blend_shapes.push_back(arrays.duplicate());

	RenderingSystemTypes::SurfaceData flat;
	const Error err = RenderingSystem::get_singleton()->mesh_create_surface_data_from_arrays(&flat, RenderingSystemEnums::PRIMITIVE_TRIANGLES, arrays, blend_shapes);
	CHECK(err == OK);
	CHECK(flat.blend_shape_data.size() == flat.vertex_data.size());

	arrays[Mesh::ARRAY_VERTEX] = PackedVector3Array({ Vector3(0, 0, 0), Vector3(1, 0, 0), Vector3(0, 1, 0) });
	blend_shapes[0] = arrays.duplicate();
	RenderingSystemTypes::SurfaceData packed;
	MUTE_ERROR_PRINTING;
	CHECK(RenderingSystem::get_singleton()->mesh_create_surface_data_from_arrays(&packed, RenderingSystemEnums::PRIMITIVE_TRIANGLES, arrays, blend_shapes, Dictionary(), Mesh::ARRAY_FLAG_COMPRESS_ATTRIBUTES) == OK);
	UNMUTE_ERROR_PRINTING;
	CHECK((packed.format & Mesh::ARRAY_FLAG_COMPRESS_ATTRIBUTES) == 0);
	CHECK(packed.blend_shape_data.size() == packed.vertex_data.size());
}

TEST_CASE("[Stage][ArrayMesh] Faces follow the surface after it is replaced") {
	Array arrays;
	arrays.resize(Mesh::ARRAY_MAX);
	arrays[Mesh::ARRAY_VERTEX] = PackedVector3Array({ Vector3(0, 0, 0), Vector3(1, 0, 0), Vector3(0, 1, 0) });
	Ref<ArrayMesh> mesh;
	mesh.instantiate();
	mesh->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, arrays);
	CHECK(mesh->get_surface_faces(0).size() == 1);

	mesh->clear_surfaces();
	arrays[Mesh::ARRAY_VERTEX] = PackedVector3Array({ Vector3(0, 0, 0), Vector3(1, 0, 0), Vector3(0, 1, 0), Vector3(2, 0, 0), Vector3(3, 0, 0), Vector3(2, 1, 0) });
	mesh->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, arrays);
	CHECK(mesh->get_surface_faces(0).size() == 2);
}

} // namespace TestArrayMesh

#endif // SPATIAL_DISABLED
