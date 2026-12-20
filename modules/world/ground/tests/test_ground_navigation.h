/**************************************************************************/
/*  test_ground_navigation.h                                              */

#pragma once

#ifndef NAVIGATION_SPATIAL_DISABLED

#include "../cover_texel.h"
#include "../ground_spatial.h"

#include "core/object/callable_mp.h"
#include "scene/resources/navigation_mesh.h"
#include "scene/resources/spatial/navigation_mesh_source_geometry_data_spatial.h"
#include "scene/resources/spatial/primitive_meshes.h"
#include "scene/spatial/mesh_instance_spatial.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "systems/navigation_spatial/navigation_system_spatial.h"
#include "tests/test_macros.h"

namespace TestGroundNavigation {

static constexpr int TILE = 64;
static constexpr float HEIGHT = 1.5f;

static Ref<GroundTile> make_tile() {
	Ref<GroundTile> tile;
	tile.instantiate();
	tile->set_size(TILE);
	for (int y = 0; y < TILE; y++) {
		for (int x = 0; x < TILE; x++) {
			tile->set_height(x, y, HEIGHT);
		}
	}
	return tile;
}

static void paint(const Ref<GroundTile> &in_tile, const Rect2i &in_texels) {
	for (int y = in_texels.position.y; y < in_texels.get_end().y; y++) {
		for (int x = in_texels.position.x; x < in_texels.get_end().x; x++) {
			in_tile->set_cover(x, y, CoverTexel::from_bits(in_tile->get_cover(x, y)).with_navigation(true).to_bits());
		}
	}
}

static void cut_hole(const Ref<GroundTile> &in_tile, int in_x_arg, int in_y_arg) {
	in_tile->set_cover(in_x_arg, in_y_arg, CoverTexel::from_bits(in_tile->get_cover(in_x_arg, in_y_arg)).with_hole(true).to_bits());
}

// A ground with one tile at the origin. A 4 by 3 painted area is 3 by 2 cells.
static Ground3D *make_ground(const Ref<GroundTile> &in_tile) {
	Ground3D *ground = heap_new(Ground3D);
	ground->set_tile_size(TILE);
	ground->add_tile(Vector2i(0, 0), in_tile);
	return ground;
}

static void enter(Ground3D *in_ground) {
	Stage::get_singleton()->get_root()->add_child(in_ground);
}

static void leave(Ground3D *in_ground) {
	Stage::get_singleton()->get_root()->remove_child(in_ground);
	heap_delete(in_ground);
}

static Ref<NavigationMeshSourceGeometryData3D> parse(Entity *in_node_arg, const Ref<NavigationMesh> &in_navigation_mesh) {
	Ref<NavigationMeshSourceGeometryData3D> data;
	data.instantiate();
	Ground3D::navmesh_parse_source_geometry(in_navigation_mesh, data, in_node_arg);
	return data;
}

static Ref<NavigationMesh> make_navigation_mesh() {
	Ref<NavigationMesh> mesh;
	mesh.instantiate();
	return mesh;
}

static int triangle_count(const Ref<NavigationMeshSourceGeometryData3D> &in_data_arg) {
	return in_data_arg->get_indices().size() / 3;
}

static Vector3 vertex_at(const Ref<NavigationMeshSourceGeometryData3D> &in_data_arg, int in_triangle, int in_corner) {
	const int index = in_data_arg->get_indices()[in_triangle * 3 + in_corner];
	const Vector<float> &vertices = in_data_arg->get_vertices();
	return Vector3(vertices[index * 3], vertices[index * 3 + 1], vertices[index * 3 + 2]);
}

// The baker reads the normal of a triangle from the stored order of its corners.
static float up_of(const Ref<NavigationMeshSourceGeometryData3D> &in_data_arg, int in_triangle) {
	const Vector3 a = vertex_at(in_data_arg, in_triangle, 0);
	return (vertex_at(in_data_arg, in_triangle, 1) - a).cross(vertex_at(in_data_arg, in_triangle, 2) - a).y;
}

TEST_CASE("[Stage][Ground][Navigation] A painted area gives two triangles for each cell") {
	Ref<GroundTile> tile = make_tile();
	paint(tile, Rect2i(10, 10, 4, 3));
	Ground3D *ground = make_ground(tile);
	enter(ground);

	const Ref<NavigationMeshSourceGeometryData3D> data = parse(ground, make_navigation_mesh());
	CHECK(triangle_count(data) == 12);

	leave(ground);
}

TEST_CASE("[Stage][Ground][Navigation] A tile with no navigation bit gives no faces") {
	Ground3D *ground = make_ground(make_tile());
	enter(ground);

	CHECK(triangle_count(parse(ground, make_navigation_mesh())) == 0);

	leave(ground);
}

TEST_CASE("[Stage][Ground][Navigation] A hole removes the cells that touch it") {
	Ref<GroundTile> tile = make_tile();
	paint(tile, Rect2i(10, 10, 4, 3));
	cut_hole(tile, 11, 11);
	Ground3D *ground = make_ground(tile);
	enter(ground);

	// Four of the six cells share the texel (11, 11). The two cells at x = 12 stay.
	const Ref<NavigationMeshSourceGeometryData3D> data = parse(ground, make_navigation_mesh());
	CHECK(triangle_count(data) == 4);
	for (int i = 0; i < triangle_count(data); i++) {
		CHECK(vertex_at(data, i, 0).x >= 12.0f);
	}

	leave(ground);
}

TEST_CASE("[Stage][Ground][Navigation] A cell on a tile edge needs the next tile") {
	Ref<GroundTile> left = make_tile();
	paint(left, Rect2i(TILE - 1, 10, 1, 2));
	Ground3D *ground = make_ground(left);
	enter(ground);
	const Ref<NavigationMesh> navigation_mesh = make_navigation_mesh();

	SUBCASE("A missing tile stops the cell") {
		CHECK(triangle_count(parse(ground, navigation_mesh)) == 0);
	}

	SUBCASE("A tile with no bit stops the cell") {
		ground->add_tile(Vector2i(1, 0), make_tile());
		CHECK(triangle_count(parse(ground, navigation_mesh)) == 0);
	}

	SUBCASE("A tile with the bit completes the cell") {
		Ref<GroundTile> right = make_tile();
		paint(right, Rect2i(0, 10, 1, 2));
		ground->add_tile(Vector2i(1, 0), right);
		const Ref<NavigationMeshSourceGeometryData3D> data = parse(ground, navigation_mesh);
		CHECK(triangle_count(data) == 2);
		CHECK(vertex_at(data, 0, 0).x == doctest::Approx(float(TILE - 1)));
	}

	leave(ground);
}

TEST_CASE("[Stage][Ground][Navigation] The triangles face up, as a plane mesh does") {
	Ref<GroundTile> tile = make_tile();
	paint(tile, Rect2i(10, 10, 4, 3));
	Ground3D *ground = make_ground(tile);
	enter(ground);

	Ref<NavigationMeshSourceGeometryData3D> control;
	control.instantiate();
	Ref<PlaneMesh> plane;
	plane.instantiate();
	control->add_mesh(plane, Transform3D());
	REQUIRE(triangle_count(control) > 0);
	CHECK(up_of(control, 0) > 0.0f);

	const Ref<NavigationMeshSourceGeometryData3D> data = parse(ground, make_navigation_mesh());
	REQUIRE(triangle_count(data) == 12);
	for (int i = 0; i < triangle_count(data); i++) {
		CHECK(up_of(data, i) > 0.0f);
	}

	leave(ground);
}

TEST_CASE("[Stage][Ground][Navigation] The faces follow the transform and the spacing") {
	Ref<GroundTile> tile = make_tile();
	paint(tile, Rect2i(10, 10, 2, 2));
	Ground3D *ground = make_ground(tile);
	ground->set_vertex_spacing(2.0f);
	ground->set_position(Vector3(10, 5, -3));
	enter(ground);

	const Ref<NavigationMeshSourceGeometryData3D> data = parse(ground, make_navigation_mesh());
	REQUIRE(triangle_count(data) == 2);
	AABB bounds(vertex_at(data, 0, 0), Vector3());
	for (int i = 0; i < 2; i++) {
		for (int corner = 0; corner < 3; corner++) {
			bounds.expand_to(vertex_at(data, i, corner));
		}
	}
	// Texel (10, 10) is at (20, 20) in the ground and (11, 11) is at (22, 22).
	CHECK(bounds.position.is_equal_approx(Vector3(30, 5 + HEIGHT, 17)));
	CHECK(bounds.get_end().is_equal_approx(Vector3(32, 5 + HEIGHT, 19)));

	leave(ground);
}

TEST_CASE("[Stage][Ground][Navigation] The bake mode and the collision mask gate the faces") {
	Ref<GroundTile> tile = make_tile();
	paint(tile, Rect2i(10, 10, 4, 3));
	Ground3D *ground = make_ground(tile);
	enter(ground);
	const Ref<NavigationMesh> navigation_mesh = make_navigation_mesh();

	navigation_mesh->set_parsed_geometry_type(NavigationMesh::PARSED_GEOMETRY_MESH_INSTANCES);
	CHECK(triangle_count(parse(ground, navigation_mesh)) == 0);
	navigation_mesh->set_parsed_geometry_type(NavigationMesh::PARSED_GEOMETRY_STATIC_COLLIDERS);
	CHECK(triangle_count(parse(ground, navigation_mesh)) == 12);
	navigation_mesh->set_parsed_geometry_type(NavigationMesh::PARSED_GEOMETRY_BOTH);
	CHECK(triangle_count(parse(ground, navigation_mesh)) == 12);

	navigation_mesh->set_collision_mask(2);
	CHECK(triangle_count(parse(ground, navigation_mesh)) == 0);
	ground->set_collision_layer(2);
	CHECK(triangle_count(parse(ground, navigation_mesh)) == 12);

	leave(ground);
}

TEST_CASE("[Stage][Ground][Navigation] A node that is not a ground adds nothing") {
	Entity3D *node = heap_new(Entity3D);
	Stage::get_singleton()->get_root()->add_child(node);

	CHECK(triangle_count(parse(node, make_navigation_mesh())) == 0);

	Stage::get_singleton()->get_root()->remove_child(node);
	heap_delete(node);
}

// The navigation system calls a parser with these three arguments.
TEST_CASE("[Stage][Ground][Navigation] The parser callback takes what the generator passes") {
	Ref<GroundTile> tile = make_tile();
	paint(tile, Rect2i(10, 10, 4, 3));
	Ground3D *ground = make_ground(tile);
	enter(ground);

	Ref<NavigationMeshSourceGeometryData3D> data;
	data.instantiate();
	const Callable callback = static_callable(&Ground3D::navmesh_parse_source_geometry);
	callback.call(make_navigation_mesh(), data, ground);
	CHECK(triangle_count(data) == 12);

	leave(ground);
}

// Test cases share the generator that start-up made, and a parser added here
// would replace the others in it. The mesh parser stands in for the ground's.
TEST_CASE("[Stage][Ground][Navigation] A bake skips the internal children of a node") {
	Entity3D *parent = heap_new(Entity3D);
	Stage::get_singleton()->get_root()->add_child(parent);
	Ref<PlaneMesh> plane;
	plane.instantiate();
	MeshInstance3D *drawn = heap_new(MeshInstance3D);
	drawn->set_mesh(plane);
	parent->add_child(drawn, false, Entity::INTERNAL_MODE_FRONT);

	Ref<NavigationMeshSourceGeometryData3D> data;
	data.instantiate();
	NavigationSystem3D::get_singleton()->parse_source_geometry_data(make_navigation_mesh(), data, parent);
	CHECK(triangle_count(data) == 0);

	SUBCASE("A child that is not internal is baked") {
		MeshInstance3D *plain = heap_new(MeshInstance3D);
		plain->set_mesh(plane);
		parent->add_child(plain);
		NavigationSystem3D::get_singleton()->parse_source_geometry_data(make_navigation_mesh(), data, parent);
		CHECK(triangle_count(data) == 2);
	}

	Stage::get_singleton()->get_root()->remove_child(parent);
	heap_delete(parent);
}

} // namespace TestGroundNavigation

#endif // NAVIGATION_SPATIAL_DISABLED
