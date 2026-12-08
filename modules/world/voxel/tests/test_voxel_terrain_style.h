/**************************************************************************/
/*  test_voxel_terrain_style.h                                            */

#pragma once

#include "test_voxel_palette.h"

#include "scene/resources/spatial/concave_polygon_shape_spatial.h"
#include "scene/spatial/physics/collision_shape_spatial.h"
#include "scene/spatial/physics/static_body_spatial.h"

namespace TestVoxelTerrainStyle {

using TestVoxel::free_terrain;
using TestVoxel::make_flat_terrain;
using TestVoxel::stream;
using TestVoxelPalette::CLIFF;
using TestVoxelPalette::GRASS;
using TestVoxelPalette::ROCK;

struct MeshData {
	const MeshInstance3D *instance = nullptr;
	PackedVector3Array vertices;
	PackedVector3Array normals;
	PackedColorArray colors;
	PackedInt32Array indices;
};

// The meshes of the terrain: the chunks in view, or the coarse ones past them.
static Vector<MeshData> read_meshes(const VoxelTerrain3D *in_terrain, bool in_coarse) {
	Vector<MeshData> found;
	for (int i = 0; i < in_terrain->get_child_count(true); i++) {
		const MeshInstance3D *instance = Object::cast_to<MeshInstance3D>(in_terrain->get_child(i, true));
		if (instance == nullptr || instance->get_mesh().is_null()) {
			continue;
		}
		// A mesh of a chunk is 18 voxels wide at most, a coarse mesh is at least twice that.
		if ((instance->get_mesh()->get_aabb().size.x > 20.0f) != in_coarse) {
			continue;
		}
		const Array arrays = instance->get_mesh()->surface_get_arrays(0);
		MeshData data;
		data.instance = instance;
		data.vertices = arrays[Mesh::ARRAY_VERTEX];
		data.normals = arrays[Mesh::ARRAY_NORMAL];
		data.colors = arrays[Mesh::ARRAY_COLOR];
		data.indices = arrays[Mesh::ARRAY_INDEX];
		found.push_back(data);
	}
	return found;
}

static Ref<Gradient> make_two_bands(const Color &in_low, const Color &in_high) {
	Ref<Gradient> gradient;
	gradient.instantiate();
	gradient->set_interpolation_mode(Gradient::GRADIENT_INTERPOLATE_CONSTANT);
	gradient->set_offsets(Vector<float>{ 0.0f, 0.5f });
	gradient->set_colors(Vector<Color>{ in_low, in_high });
	return gradient;
}

// The flat ground at 8 meters with a low poly look and a palette that is grass up to 16 meters.
static VoxelTerrain3D *make_low_poly_terrain() {
	VoxelTerrain3D *terrain = make_flat_terrain();
	terrain->set_style(VoxelTerrain3D::STYLE_LOW_POLY);
	terrain->set_palette(make_two_bands(GRASS, ROCK));
	terrain->set_palette_min_height(0.0f);
	terrain->set_palette_max_height(32.0f);
	return terrain;
}

// A mesh keeps its colors as 8 bit channels, so a color read back is within a step of the one given.
static bool is_close(const Color &in_a_arg, const Color &in_b_arg) {
	return Math::abs(in_a_arg.r - in_b_arg.r) < 0.01f && Math::abs(in_a_arg.g - in_b_arg.g) < 0.01f && Math::abs(in_a_arg.b - in_b_arg.b) < 0.01f;
}

static bool all_colors_are(const Vector<MeshData> &in_meshes, const Color &in_color) {
	for (const MeshData &mesh : in_meshes) {
		for (const Color &color : mesh.colors) {
			if (!is_close(color, in_color)) {
				return false;
			}
		}
	}
	return true;
}

static bool any_color_is(const Vector<MeshData> &in_meshes, const Color &in_color) {
	for (const MeshData &mesh : in_meshes) {
		for (const Color &color : mesh.colors) {
			if (is_close(color, in_color)) {
				return true;
			}
		}
	}
	return false;
}

TEST_CASE("[Stage][VoxelTerrain3D] A new terrain is smooth with no colors and no jitter") {
	VoxelTerrain3D *terrain = make_flat_terrain();
	CHECK(terrain->get_style() == VoxelTerrain3D::STYLE_SMOOTH);
	CHECK_EQ(terrain->get_jitter(), 0.0f);
	CHECK(terrain->get_palette().is_null());
	stream(terrain, Vector3());
	const Vector<MeshData> meshes = read_meshes(terrain, false);
	REQUIRE_GT(meshes.size(), 0);
	for (const MeshData &mesh : meshes) {
		CHECK_EQ(mesh.colors.size(), 0);
		CHECK(mesh.instance->get_material_override().is_null());
		CHECK_LT(mesh.vertices.size(), mesh.indices.size());
	}
	free_terrain(terrain);
}

TEST_CASE("[Stage][VoxelTerrain3D] A low poly terrain has faces with their own normals and one color each") {
	VoxelTerrain3D *terrain = make_low_poly_terrain();
	stream(terrain, Vector3());
	const Vector<MeshData> meshes = read_meshes(terrain, false);
	REQUIRE_GT(meshes.size(), 0);
	for (const MeshData &mesh : meshes) {
		REQUIRE_EQ(mesh.vertices.size(), mesh.indices.size());
		REQUIRE_EQ(mesh.colors.size(), mesh.vertices.size());
		for (int i = 0; i < mesh.vertices.size(); i += 3) {
			CHECK_EQ(mesh.normals[i], mesh.normals[i + 1]);
			CHECK_EQ(mesh.normals[i], mesh.normals[i + 2]);
			CHECK_EQ(mesh.colors[i], mesh.colors[i + 1]);
			CHECK_EQ(mesh.colors[i], mesh.colors[i + 2]);
		}
	}
	// The ground is at 8 meters, which is a quarter of the way up the palette.
	CHECK(all_colors_are(meshes, GRASS));
	free_terrain(terrain);
}

TEST_CASE("[Stage][VoxelTerrain3D] A low poly terrain draws vertex colors with no material set") {
	VoxelTerrain3D *terrain = make_low_poly_terrain();
	stream(terrain, Vector3());
	const Vector<MeshData> meshes = read_meshes(terrain, false);
	REQUIRE_GT(meshes.size(), 0);
	for (const MeshData &mesh : meshes) {
		const Ref<StandardMaterial3D> drawn = mesh.instance->get_material_override();
		REQUIRE(drawn.is_valid());
		CHECK(drawn->get_flag(BaseMaterial3D::FLAG_ALBEDO_FROM_VERTEX_COLOR));
	}
	free_terrain(terrain);
}

TEST_CASE("[Stage][VoxelTerrain3D] A material that is set is drawn in place of the vertex color one") {
	VoxelTerrain3D *terrain = make_low_poly_terrain();
	Ref<StandardMaterial3D> own;
	own.instantiate();
	terrain->set_material(own);
	stream(terrain, Vector3());
	for (const MeshData &mesh : read_meshes(terrain, false)) {
		CHECK(mesh.instance->get_material_override() == Ref<Material>(own));
	}
	terrain->set_material(Ref<Material>());
	for (const MeshData &mesh : read_meshes(terrain, false)) {
		CHECK(mesh.instance->get_material_override().is_valid());
		CHECK(mesh.instance->get_material_override() != Ref<Material>(own));
	}
	free_terrain(terrain);
}

TEST_CASE("[Stage][VoxelTerrain3D] A low poly terrain with no palette has faces and no colors") {
	VoxelTerrain3D *terrain = make_low_poly_terrain();
	terrain->set_palette(Ref<Gradient>());
	stream(terrain, Vector3());
	const Vector<MeshData> meshes = read_meshes(terrain, false);
	REQUIRE_GT(meshes.size(), 0);
	for (const MeshData &mesh : meshes) {
		CHECK_EQ(mesh.vertices.size(), mesh.indices.size());
		CHECK_EQ(mesh.colors.size(), 0);
	}
	free_terrain(terrain);
}

TEST_CASE("[Stage][VoxelTerrain3D] Changing the style meshes every chunk again, near and coarse") {
	VoxelTerrain3D *terrain = make_flat_terrain();
	terrain->set_lod_levels(1);
	terrain->set_palette(make_two_bands(GRASS, ROCK));
	stream(terrain, Vector3());
	REQUIRE(terrain->is_streaming_complete());
	REQUIRE_GT(terrain->get_lod_mesh_count(), 0);
	CHECK_EQ(read_meshes(terrain, false)[0].colors.size(), 0);
	const int near_count = terrain->get_mesh_count();
	const int coarse_count = terrain->get_lod_mesh_count();

	terrain->set_style(VoxelTerrain3D::STYLE_LOW_POLY);
	CHECK_FALSE(terrain->is_streaming_complete());
	stream(terrain, Vector3());
	CHECK(terrain->is_streaming_complete());
	CHECK_EQ(terrain->get_mesh_count(), near_count);
	CHECK_EQ(terrain->get_lod_mesh_count(), coarse_count);
	for (const MeshData &mesh : read_meshes(terrain, false)) {
		CHECK_EQ(mesh.colors.size(), mesh.vertices.size());
	}
	for (const MeshData &mesh : read_meshes(terrain, true)) {
		CHECK_EQ(mesh.colors.size(), mesh.vertices.size());
	}

	terrain->set_style(VoxelTerrain3D::STYLE_SMOOTH);
	stream(terrain, Vector3());
	for (const MeshData &mesh : read_meshes(terrain, false)) {
		CHECK_EQ(mesh.colors.size(), 0);
		CHECK(mesh.instance->get_material_override().is_null());
	}
	for (const MeshData &mesh : read_meshes(terrain, true)) {
		CHECK_EQ(mesh.colors.size(), 0);
	}
	free_terrain(terrain);
}

TEST_CASE("[Stage][VoxelTerrain3D] Setting the style it already has meshes nothing again") {
	VoxelTerrain3D *terrain = make_low_poly_terrain();
	stream(terrain, Vector3());
	terrain->set_style(VoxelTerrain3D::STYLE_LOW_POLY);
	CHECK(terrain->is_streaming_complete());
	free_terrain(terrain);
}

TEST_CASE("[Stage][VoxelTerrain3D] Jitter is kept between none and one voxel and a number only") {
	VoxelTerrain3D *terrain = make_flat_terrain();
	terrain->set_jitter(0.4f);
	CHECK_EQ(terrain->get_jitter(), doctest::Approx(0.4f));
	terrain->set_jitter(5.0f);
	CHECK_EQ(terrain->get_jitter(), 1.0f);
	terrain->set_jitter(-2.0f);
	CHECK_EQ(terrain->get_jitter(), 0.0f);
	terrain->set_jitter(Math::NaN);
	CHECK_EQ(terrain->get_jitter(), 0.0f);
	free_terrain(terrain);
}

TEST_CASE("[Stage][VoxelTerrain3D] Jitter moves a low poly vertex and leaves a smooth one where it was") {
	VoxelTerrain3D *terrain = make_low_poly_terrain();
	terrain->set_jitter(1.0f);
	stream(terrain, Vector3());
	int off_the_plane = 0;
	for (const MeshData &mesh : read_meshes(terrain, false)) {
		for (const Vector3 &vertex : mesh.vertices) {
			off_the_plane += Math::abs(vertex.y + mesh.instance->get_position().y - 8.0f) > 0.01f ? 1 : 0;
		}
	}
	CHECK_GT(off_the_plane, 0);

	terrain->set_style(VoxelTerrain3D::STYLE_SMOOTH);
	stream(terrain, Vector3());
	for (const MeshData &mesh : read_meshes(terrain, false)) {
		for (const Vector3 &vertex : mesh.vertices) {
			CHECK(Math::abs(vertex.y + mesh.instance->get_position().y - 8.0f) < 0.51f);
		}
	}
	free_terrain(terrain);
}

TEST_CASE("[Stage][VoxelTerrain3D] The collision of a jittered chunk is the mesh the player sees") {
	VoxelTerrain3D *terrain = make_low_poly_terrain();
	terrain->set_jitter(1.0f);
	stream(terrain, Vector3());
	int checked = 0;
	for (const MeshData &mesh : read_meshes(terrain, false)) {
		const StaticBody3D *body = nullptr;
		for (int i = 0; i < mesh.instance->get_child_count(); i++) {
			body = body != nullptr ? body : Object::cast_to<StaticBody3D>(mesh.instance->get_child(i));
		}
		if (body == nullptr) {
			continue;
		}
		const CollisionShape3D *collider = Object::cast_to<CollisionShape3D>(body->get_child(0));
		REQUIRE(collider != nullptr);
		const Ref<ConcavePolygonShape3D> shape = collider->get_shape();
		REQUIRE(shape.is_valid());
		const Vector<Vector3> faces = shape->get_faces();
		REQUIRE_EQ(uint32_t(faces.size()), uint32_t(mesh.indices.size()));
		for (int i = 0; i < faces.size(); i++) {
			CHECK(faces[i].is_equal_approx(mesh.vertices[mesh.indices[i]]));
		}
		checked++;
	}
	CHECK_GT(checked, 0);
	free_terrain(terrain);
}

TEST_CASE("[Stage][VoxelTerrain3D] Two neighboring low poly chunks share their border vertices") {
	VoxelTerrain3D *terrain = make_low_poly_terrain();
	terrain->set_jitter(1.0f);
	stream(terrain, Vector3());
	// Every vertex on the border plane of a chunk is on the border plane of the chunk next to it.
	HashMap<Vector3i, int> seen;
	const float border = float(VoxelChunk::SIZE) - 1.0f;
	for (const MeshData &mesh : read_meshes(terrain, false)) {
		for (const Vector3 &vertex : mesh.vertices) {
			const Vector3 world = vertex + mesh.instance->get_position();
			if (world.x >= border && world.x < border + 1.0f) {
				const Vector3i key(Math::round(world.x * 256.0f), Math::round(world.y * 256.0f), Math::round(world.z * 256.0f));
				seen[key] += 1;
			}
		}
	}
	CHECK_GT(seen.size(), 0u);
	for (const KeyValue<Vector3i, int> &kv : seen) {
		CHECK_GE(kv.value, 2);
	}
	free_terrain(terrain);
}

TEST_CASE("[Stage][VoxelTerrain3D] A palette setting meshes the chunks again with the new colors") {
	VoxelTerrain3D *terrain = make_low_poly_terrain();
	stream(terrain, Vector3());
	CHECK(all_colors_are(read_meshes(terrain, false), GRASS));

	// The ground at 8 meters is two thirds of the way up a palette that ends at 12.
	terrain->set_palette_max_height(12.0f);
	CHECK_FALSE(terrain->is_streaming_complete());
	stream(terrain, Vector3());
	CHECK(all_colors_are(read_meshes(terrain, false), ROCK));

	terrain->set_palette_min_height(8.0f);
	terrain->set_palette_max_height(64.0f);
	stream(terrain, Vector3());
	CHECK(all_colors_are(read_meshes(terrain, false), GRASS));

	terrain->set_palette(make_two_bands(ROCK, GRASS));
	stream(terrain, Vector3());
	CHECK(all_colors_are(read_meshes(terrain, false), ROCK));
	free_terrain(terrain);
}

TEST_CASE("[Stage][VoxelTerrain3D] Editing the gradient meshes the chunks again") {
	VoxelTerrain3D *terrain = make_low_poly_terrain();
	const Ref<Gradient> gradient = terrain->get_palette();
	stream(terrain, Vector3());
	CHECK(all_colors_are(read_meshes(terrain, false), GRASS));
	gradient->set_colors(Vector<Color>{ ROCK, ROCK });
	CHECK_FALSE(terrain->is_streaming_complete());
	stream(terrain, Vector3());
	CHECK(all_colors_are(read_meshes(terrain, false), ROCK));
	// A gradient the terrain let go of no longer remeshes it.
	terrain->set_palette(Ref<Gradient>());
	stream(terrain, Vector3());
	gradient->set_colors(Vector<Color>{ GRASS, GRASS });
	CHECK(terrain->is_streaming_complete());
	free_terrain(terrain);
}

TEST_CASE("[Stage][VoxelTerrain3D] The cliff slope picks which faces take the cliff color") {
	VoxelTerrain3D *terrain = make_low_poly_terrain();
	terrain->set_height_scale(30.0f);
	terrain->set_cliff_color(CLIFF);
	terrain->set_cliff_slope(90.0f);
	stream(terrain, Vector3());
	CHECK_FALSE(any_color_is(read_meshes(terrain, false), CLIFF));

	terrain->set_cliff_slope(0.0f);
	stream(terrain, Vector3());
	CHECK(any_color_is(read_meshes(terrain, false), CLIFF));
	CHECK(any_color_is(read_meshes(terrain, false), GRASS));
	CHECK_EQ(terrain->get_cliff_slope(), 0.0f);
	CHECK_EQ(terrain->get_cliff_color(), CLIFF);
	free_terrain(terrain);
}

TEST_CASE("[Stage][VoxelTerrain3D] A palette that is not a number draws no color that is not a number") {
	VoxelTerrain3D *terrain = make_low_poly_terrain();
	terrain->set_palette_min_height(Math::NaN);
	terrain->set_palette_max_height(Math::INF);
	terrain->set_cliff_slope(Math::NaN);
	stream(terrain, Vector3());
	const Vector<MeshData> meshes = read_meshes(terrain, false);
	REQUIRE_GT(meshes.size(), 0);
	for (const MeshData &mesh : meshes) {
		for (const Color &color : mesh.colors) {
			CHECK(Math::is_finite(color.r + color.g + color.b + color.a));
		}
	}
	free_terrain(terrain);
}

static void run_style_leak_round() {
	VoxelTerrain3D *terrain = make_low_poly_terrain();
	terrain->set_lod_levels(1);
	terrain->set_jitter(0.5f);
	stream(terrain, Vector3());
	terrain->set_palette(make_two_bands(ROCK, GRASS));
	stream(terrain, Vector3());
	terrain->set_style(VoxelTerrain3D::STYLE_SMOOTH);
	stream(terrain, Vector3());
	terrain->set_style(VoxelTerrain3D::STYLE_LOW_POLY);
	free_terrain(terrain);
}

TEST_CASE("[Stage][VoxelTerrain3D] A gradient that outlives its terrain keeps no connection to it") {
	const Ref<Gradient> gradient = make_two_bands(GRASS, ROCK);
	VoxelTerrain3D *terrain = make_low_poly_terrain();
	terrain->set_palette(gradient);
	CHECK(gradient->has_connections(CoreStringName(changed)));
	free_terrain(terrain);
	CHECK_FALSE(gradient->has_connections(CoreStringName(changed)));
	// A later edit finds nothing to call.
	gradient->set_colors(Vector<Color>{ ROCK, GRASS });
}

TEST_CASE("[Stage][VoxelTerrain3D] Changing the style and the palette and freeing a terrain leaks nothing") {
	// The first round may create engine singletons that live to exit.
	run_style_leak_round();
	const int before = ObjectRegistry::get_object_count();
	for (int round = 0; round < 3; round++) {
		run_style_leak_round();
	}
	CHECK_EQ(ObjectRegistry::get_object_count(), before);
}

} // namespace TestVoxelTerrainStyle
