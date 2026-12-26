/**************************************************************************/
/*  test_voxel.h                                                          */

#pragma once

#include "../voxel_chunk.h"
#include "../voxel_field.h"
#include "../voxel_generator.h"
#include "../voxel_height_map.h"
#include "../voxel_lod.h"
#include "../voxel_mesher.h"
#include "../voxel_save.h"
#include "../voxel_shape.h"
#include "../voxel_terrain_3d.h"

#include "core/containers/hash_map.h"
#include "core/io/image.h"
#include "core/os/os.h"
#include "scene/resources/mesh.h"
#include "scene/spatial/mesh_instance_spatial.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "tests/test_macros.h"
#include "tests/test_utils.h"

namespace TestVoxel {

constexpr int S = VoxelChunk::SIZE;

static VoxelChunk make_ball_chunk(const Vector3i &in_position, const Vector3 &in_centre, float in_radius) {
	VoxelChunk chunk;
	const VoxelShape ball = VoxelShape::ball(in_centre, in_radius);
	const Vector3 origin = Vector3(in_position) * S;
	for (int i = 0; i < VoxelChunk::COUNT; i++) {
		chunk.set_at(i, VoxelChunk::encode(ball.distance(origin + Vector3(i % S, (i / S) % S, i / (S * S)))));
	}
	chunk.collapse();
	return chunk;
}

static void fill_ball_field(VoxelField &out_field, int in_first, int in_last, const Vector3 &in_centre, float in_radius) {
	VoxelField::for_each_in_range(Vector3i(in_first, in_first, in_first), Vector3i(in_last, in_last, in_last), [&](const Vector3i &in_position) {
		out_field.put_chunk(in_position, make_ball_chunk(in_position, in_centre, in_radius));
	});
}

// A mesh of several chunks as triangles over vertices merged by position.
struct MergedMesh {
	HashMap<Vector3i, int> ids;
	LocalVector<Vector3> positions;
	LocalVector<Vector3> normals;
	LocalVector<int> triangles;

	int id_of(const Vector3 &in_world, const Vector3 &in_normal) {
		const Vector3i key(Math::round(in_world.x * 1024.0f), Math::round(in_world.y * 1024.0f), Math::round(in_world.z * 1024.0f));
		const HashMap<Vector3i, int>::Iterator it = ids.find(key);
		if (it != ids.end()) {
			return it->value;
		}
		const int id = positions.size();
		ids.insert(key, id);
		positions.push_back(in_world);
		normals.push_back(in_normal);
		return id;
	}

	void add_chunk(const VoxelField &in_field, const Vector3i &in_chunk, VoxelMesher &out_mesher) {
		LocalVector<int16_t> padded;
		padded.resize(VoxelChunk::PADDED * VoxelChunk::PADDED * VoxelChunk::PADDED);
		in_field.copy_padded(in_chunk, padded.ptr());
		const VoxelMesher::Output &mesh = out_mesher.build(padded.ptr(), 1.0f);
		const Vector3 origin = Vector3(in_chunk) * S;
		for (const int32_t index : mesh.indices) {
			triangles.push_back(id_of(origin + mesh.vertices[index], mesh.normals[index]));
		}
	}
};

static uint64_t edge_key(int in_from, int in_to) {
	return (uint64_t(uint32_t(in_from)) << 32) | uint32_t(in_to);
}

static MergedMesh mesh_ball(const Vector3 &in_centre, float in_radius) {
	VoxelField field;
	fill_ball_field(field, -1, 2, in_centre, in_radius);
	VoxelMesher mesher;
	MergedMesh merged;
	VoxelField::for_each_in_range(Vector3i(0, 0, 0), Vector3i(1, 1, 1), [&](const Vector3i &in_chunk) {
		merged.add_chunk(field, in_chunk, mesher);
	});
	return merged;
}

static void stream(VoxelTerrain3D *in_terrain, const Vector3 &in_viewer, int in_limit = 400) {
	for (int i = 0; i < in_limit && !in_terrain->is_streaming_complete(); i++) {
		in_terrain->update_streaming(in_viewer);
	}
}

// A flat plane at 8 voxels, so every chunk of the middle layer has a surface.
static VoxelTerrain3D *make_flat_terrain() {
	VoxelTerrain3D *terrain = heap_new(VoxelTerrain3D);
	terrain->set_height_scale(0.0f);
	terrain->set_base_height(8.0f);
	terrain->set_view_distance(1);
	terrain->set_view_height(1);
	Stage::get_singleton()->get_root()->add_child(terrain);
	return terrain;
}

static Ref<Image> make_height_image(int in_width_arg, int in_height_arg, float in_meters) {
	Ref<Image> image = Image::create_empty(in_width_arg, in_height_arg, false, Image::FORMAT_RF);
	for (int y = 0; y < in_height_arg; y++) {
		for (int x = 0; x < in_width_arg; x++) {
			image->set_pixel(x, y, Color(in_meters, 0, 0));
		}
	}
	return image;
}

static void free_terrain(VoxelTerrain3D *in_terrain) {
	Stage::get_singleton()->get_root()->remove_child(in_terrain);
	heap_delete(in_terrain);
}

TEST_CASE("[Voxel] A sample encodes to fixed point and clamps") {
	CHECK_EQ(VoxelChunk::encode(0.0f), 0);
	CHECK_EQ(VoxelChunk::encode(1.0f), 256);
	CHECK_EQ(VoxelChunk::encode(-0.5f), -128);
	CHECK_EQ(VoxelChunk::encode(1000.0f), VoxelChunk::AIR);
	CHECK_EQ(VoxelChunk::encode(-1000.0f), VoxelChunk::ROCK);
	CHECK_EQ(VoxelChunk::encode(Math::NaN), VoxelChunk::AIR);
	CHECK(VoxelChunk::decode(VoxelChunk::encode(2.25f)) == doctest::Approx(2.25f));
}

TEST_CASE("[Voxel] A chunk of equal samples costs no array") {
	VoxelChunk chunk;
	const uint64_t uniform_bytes = chunk.get_byte_count();
	CHECK(chunk.is_uniform());
	CHECK_EQ(chunk.get(3, 4, 5), VoxelChunk::AIR);
	chunk.set(3, 4, 5, -10);
	CHECK_FALSE(chunk.is_uniform());
	CHECK_EQ(chunk.get(3, 4, 5), -10);
	CHECK_EQ(chunk.get(4, 4, 5), VoxelChunk::AIR);
	CHECK_EQ(chunk.get_byte_count(), uniform_bytes + VoxelChunk::COUNT * sizeof(int16_t));
	chunk.set(3, 4, 5, VoxelChunk::AIR);
	chunk.collapse();
	CHECK(chunk.is_uniform());
	CHECK_EQ(chunk.get_byte_count(), uniform_bytes);
}

TEST_CASE("[Voxel] Swapping two chunks swaps samples and the edited flag") {
	VoxelChunk a;
	VoxelChunk b;
	a.set(1, 1, 1, 7);
	a.set_edited(true);
	b.fill(VoxelChunk::ROCK);
	a.swap(b);
	CHECK(a.is_uniform());
	CHECK_EQ(a.get(1, 1, 1), VoxelChunk::ROCK);
	CHECK_FALSE(a.is_edited());
	CHECK_EQ(b.get(1, 1, 1), 7);
	CHECK(b.is_edited());
}

TEST_CASE("[Voxel] A shape is negative inside and has bounds that hold it") {
	const VoxelShape ball = VoxelShape::ball(Vector3(1, 2, 3), 2.0f);
	CHECK(ball.distance(Vector3(1, 2, 3)) == doctest::Approx(-2.0f));
	CHECK(ball.distance(Vector3(5, 2, 3)) == doctest::Approx(2.0f));
	CHECK(ball.get_bounds().has_point(Vector3(1, 4, 3)));

	const VoxelShape box = VoxelShape::box(Vector3(), Vector3(-2, 1, 1));
	CHECK(box.distance(Vector3()) == doctest::Approx(-1.0f));
	CHECK(box.distance(Vector3(4, 0, 0)) == doctest::Approx(2.0f));

	const VoxelShape capsule = VoxelShape::capsule(Vector3(0, 0, 0), Vector3(10, 0, 0), 1.0f);
	CHECK(capsule.distance(Vector3(5, 3, 0)) == doctest::Approx(2.0f));
	CHECK(capsule.distance(Vector3(12, 0, 0)) == doctest::Approx(1.0f));
	CHECK(capsule.get_bounds().size.x == doctest::Approx(12.0f));

	CHECK(VoxelShape::ball(Vector3(), -3.0f).distance(Vector3()) == doctest::Approx(0.0f));
}

TEST_CASE("[Voxel] A padded copy reads the samples of the chunks around") {
	VoxelField field;
	VoxelField::for_each_in_range(Vector3i(-1, -1, -1), Vector3i(1, 1, 1), [&](const Vector3i &in_position) {
		VoxelChunk chunk;
		chunk.fill(int16_t(in_position.x * 100 + in_position.y * 10 + in_position.z));
		field.put_chunk(in_position, std::move(chunk));
	});
	CHECK(field.has_neighbours(Vector3i()));
	CHECK_FALSE(field.has_neighbours(Vector3i(1, 0, 0)));

	LocalVector<int16_t> padded;
	padded.resize(VoxelChunk::PADDED * VoxelChunk::PADDED * VoxelChunk::PADDED);
	field.copy_padded(Vector3i(), padded.ptr());
	constexpr int P = VoxelChunk::PADDED;
	CHECK_EQ(padded[(1 * P + 1) * P + 1], 0);
	CHECK_EQ(padded[(1 * P + 1) * P + 0], -100);
	CHECK_EQ(padded[(1 * P + 1) * P + (P - 1)], 100);
	CHECK_EQ(padded[(1 * P + 0) * P + 1], -10);
	CHECK_EQ(padded[((P - 1) * P + 1) * P + 1], 1);
	CHECK_EQ(padded[0], -111);
	CHECK_EQ(padded[P * P * P - 1], 111);
}

TEST_CASE("[Voxel] A distance blends the eight samples around a point") {
	VoxelField field;
	VoxelField::for_each_in_range(Vector3i(0, 0, 0), Vector3i(1, 0, 0), [&](const Vector3i &in_position) {
		VoxelChunk chunk;
		for (int i = 0; i < VoxelChunk::COUNT; i++) {
			chunk.set_at(i, VoxelChunk::encode(float(in_position.x * S + i % S) * 2.0f));
		}
		field.put_chunk(in_position, std::move(chunk));
	});
	CHECK(field.get_distance(Vector3(3.5f, 2, 2)) == doctest::Approx(7.0f));
	CHECK(field.get_distance(Vector3(15.5f, 2, 2)) == doctest::Approx(31.0f));
	CHECK(Math::is_nan(field.get_distance(Vector3(-0.5f, 2, 2))));
	CHECK(Math::is_nan(field.get_distance(Vector3(Math::NaN, 0, 0))));
	CHECK(Math::is_nan(field.get_distance(Vector3(1.0e20f, 0, 0))));
}

TEST_CASE("[Voxel] A uniform chunk makes no mesh") {
	VoxelField field;
	VoxelField::for_each_in_range(Vector3i(-1, -1, -1), Vector3i(1, 1, 1), [&](const Vector3i &in_position) {
		VoxelChunk chunk;
		chunk.fill(VoxelChunk::ROCK);
		field.put_chunk(in_position, std::move(chunk));
	});
	LocalVector<int16_t> padded;
	padded.resize(VoxelChunk::PADDED * VoxelChunk::PADDED * VoxelChunk::PADDED);
	field.copy_padded(Vector3i(), padded.ptr());
	VoxelMesher mesher;
	const VoxelMesher::Output &mesh = mesher.build(padded.ptr(), 1.0f);
	CHECK(mesh.vertices.is_empty());
	CHECK(mesh.indices.is_empty());
}

TEST_CASE("[Voxel] A ball over eight chunks is one closed mesh with outward faces") {
	const Vector3 center(16.3f, 15.8f, 16.1f);
	MergedMesh merged = mesh_ball(center, 9.0f);
	REQUIRE(merged.triangles.size() > 0);
	CHECK_EQ(merged.triangles.size() % 3, 0);

	HashMap<uint64_t, int> directed;
	for (uint32_t i = 0; i < merged.triangles.size(); i += 3) {
		for (int e = 0; e < 3; e++) {
			const uint64_t key = edge_key(merged.triangles[i + e], merged.triangles[i + (e + 1) % 3]);
			directed[key] += 1;
		}
	}
	int open_edges = 0;
	int flipped_edges = 0;
	for (const KeyValue<uint64_t, int> &kv : directed) {
		const uint64_t reverse = (kv.key << 32) | (kv.key >> 32);
		open_edges += directed.has(reverse) ? 0 : 1;
		flipped_edges += kv.value != 1 ? 1 : 0;
	}
	CHECK_EQ(open_edges, 0);
	CHECK_EQ(flipped_edges, 0);

	int inward_faces = 0;
	for (uint32_t i = 0; i < merged.triangles.size(); i += 3) {
		const Vector3 a = merged.positions[merged.triangles[i]];
		const Vector3 b = merged.positions[merged.triangles[i + 1]];
		const Vector3 c = merged.positions[merged.triangles[i + 2]];
		// Front faces are clockwise, so their cross product points into the ground.
		inward_faces += (b - a).cross(c - a).dot((a + b + c) / 3.0f - center) < 0.0f ? 0 : 1;
	}
	CHECK_EQ(inward_faces, 0);

	int bad_normals = 0;
	for (uint32_t i = 0; i < merged.positions.size(); i++) {
		bad_normals += merged.normals[i].dot((merged.positions[i] - center).normalized()) > 0.9f ? 0 : 1;
	}
	CHECK_EQ(bad_normals, 0);
}

TEST_CASE("[Voxel] A mesh sits on the surface it came from") {
	const Vector3 center(16.0f, 16.0f, 16.0f);
	MergedMesh merged = mesh_ball(center, 8.0f);
	float worst = 0.0f;
	for (const Vector3 &position : merged.positions) {
		worst = MAX(worst, Math::abs((position - center).length() - 8.0f));
	}
	CHECK_LT(worst, 0.1f);
}

TEST_CASE("[Voxel] The same input meshes to the same bytes") {
	VoxelField field;
	fill_ball_field(field, -1, 1, Vector3(7.7f, 8.1f, 8.4f), 6.0f);
	LocalVector<int16_t> padded;
	padded.resize(VoxelChunk::PADDED * VoxelChunk::PADDED * VoxelChunk::PADDED);
	field.copy_padded(Vector3i(), padded.ptr());
	VoxelMesher mesher;
	const VoxelMesher::Output first = mesher.build(padded.ptr(), 1.0f);
	const VoxelMesher::Output second = mesher.build(padded.ptr(), 1.0f);
	REQUIRE_EQ(first.vertices.size(), second.vertices.size());
	REQUIRE_EQ(first.indices.size(), second.indices.size());
	CHECK_EQ(memcmp(first.vertices.ptr(), second.vertices.ptr(), first.vertices.size() * sizeof(Vector3)), 0);
	CHECK_EQ(memcmp(first.indices.ptr(), second.indices.ptr(), first.indices.size() * sizeof(int32_t)), 0);
}

TEST_CASE("[Voxel] A generator gives the same chunk for the same seed") {
	VoxelGeneratorSettings settings;
	settings.seed = 5;
	settings.cave_size = 0.5f;
	const VoxelGenerator a(settings);
	const VoxelGenerator b(settings);
	CHECK(a.make_chunk(Vector3i(2, 0, -1)) == b.make_chunk(Vector3i(2, 0, -1)));
	settings.seed = 6;
	const VoxelGenerator other(settings);
	CHECK_FALSE(a.make_chunk(Vector3i(2, 0, -1)) == other.make_chunk(Vector3i(2, 0, -1)));
}

TEST_CASE("[Voxel] Chunks far above or below the ground are uniform") {
	const VoxelGenerator generator((VoxelGeneratorSettings()));
	const VoxelChunk sky = generator.make_chunk(Vector3i(0, 40, 0));
	const VoxelChunk deep = generator.make_chunk(Vector3i(0, -40, 0));
	CHECK(sky.is_uniform());
	CHECK(deep.is_uniform());
	CHECK_EQ(sky.get(0, 0, 0), VoxelChunk::AIR);
	CHECK_LT(deep.get(0, 0, 0), 0);
}

TEST_CASE("[Voxel] Caves change the chunks under the ground") {
	VoxelGeneratorSettings settings;
	settings.cave_size = 0.0f;
	const VoxelGenerator solid(settings);
	settings.cave_size = 1.0f;
	const VoxelGenerator hollow(settings);
	int different = 0;
	for (int y = -3; y < 0; y++) {
		different += solid.make_chunk(Vector3i(0, y, 0)) == hollow.make_chunk(Vector3i(0, y, 0)) ? 0 : 1;
	}
	CHECK_GT(different, 0);
}

TEST_CASE("[Voxel] A generator makes its settings valid") {
	VoxelGeneratorSettings settings;
	settings.height_scale = -4.0f;
	settings.frequency = 0.0f;
	settings.cave_size = 9.0f;
	const VoxelGenerator generator(settings);
	CHECK_EQ(generator.get_settings().height_scale, 0.0f);
	CHECK_GT(generator.get_settings().frequency, 0.0f);
	CHECK_EQ(generator.get_settings().cave_size, 1.0f);
}

static VoxelField make_flat_field() {
	VoxelField field;
	VoxelGeneratorSettings settings;
	settings.base_height = 8.0f;
	settings.height_scale = 0.0f;
	const VoxelGenerator generator(settings);
	VoxelField::for_each_in_range(Vector3i(-2, -2, -2), Vector3i(2, 2, 2), [&](const Vector3i &in_position) {
		field.put_chunk(in_position, generator.make_chunk(in_position));
	});
	return field;
}

TEST_CASE("[Voxel] Carving turns ground to air and undo gives the samples back") {
	VoxelField field = make_flat_field();
	const float before = field.get_distance(Vector3(4, 6, 4));
	CHECK(before == doctest::Approx(-2.0f));
	VoxelEdit edit = field.edit(VoxelShape::ball(Vector3(4, 8, 4), 5.0f), VoxelField::CARVE);
	CHECK_GT(edit.entries.size(), 0);
	CHECK(field.get_distance(Vector3(4, 6, 4)) == doctest::Approx(3.0f));
	CHECK_EQ(field.count_edited_chunks(), int(edit.entries.size()));
	field.swap_edit(edit);
	CHECK_EQ(field.get_distance(Vector3(4, 6, 4)), before);
	CHECK_EQ(field.count_edited_chunks(), 0);
	field.swap_edit(edit);
	CHECK(field.get_distance(Vector3(4, 6, 4)) == doctest::Approx(3.0f));
}

TEST_CASE("[Voxel] Adding into air makes ground and a brush on a border changes both chunks") {
	VoxelField field = make_flat_field();
	CHECK_GT(field.get_distance(Vector3(0, 14, 0)), 0.0f);
	const VoxelEdit edit = field.edit(VoxelShape::ball(Vector3(0, 14, 0), 3.0f), VoxelField::ADD);
	CHECK_LT(field.get_distance(Vector3(0, 14, 0)), 0.0f);
	LocalVector<Vector3i> positions;
	for (const VoxelEdit::Entry &entry : edit.entries) {
		positions.push_back(entry.position);
	}
	CHECK(positions.has(Vector3i(0, 0, 0)));
	CHECK(positions.has(Vector3i(-1, 0, -1)));
}

TEST_CASE("[Voxel] A brush in the middle of a chunk marks that chunk's mesh only") {
	Vector3i first;
	Vector3i last;
	VoxelField::get_mesh_range(VoxelShape::ball(Vector3(8, 8, 8), 2.0f).get_bounds(), first, last);
	CHECK_EQ(first, Vector3i(0, 0, 0));
	CHECK_EQ(last, Vector3i(0, 0, 0));
	VoxelField::get_mesh_range(VoxelShape::ball(Vector3(15, 8, 8), 2.0f).get_bounds(), first, last);
	CHECK_EQ(first, Vector3i(0, 0, 0));
	CHECK_EQ(last, Vector3i(1, 0, 0));
}

TEST_CASE("[Voxel] Saved edits load back exactly and only edited chunks are written") {
	VoxelField field = make_flat_field();
	field.edit(VoxelShape::capsule(Vector3(-3, 8, 2), Vector3(9, 6, 5), 3.0f), VoxelField::CARVE);
	const int edited = field.count_edited_chunks();
	REQUIRE_GT(edited, 0);
	const Vector<uint8_t> bytes = VoxelSave::encode(field);
	VoxelEdit loaded;
	REQUIRE_EQ(VoxelSave::decode(bytes, loaded), OK);
	CHECK_EQ(int(loaded.entries.size()), edited);
	for (const VoxelEdit::Entry &entry : loaded.entries) {
		const VoxelChunk *original = field.find_chunk(entry.position);
		REQUIRE(original != nullptr);
		CHECK(*original == entry.chunk);
		CHECK(entry.chunk.is_edited());
	}
}

TEST_CASE("[Voxel] A file that is wrong in any part loads nothing") {
	VoxelField field = make_flat_field();
	field.edit(VoxelShape::ball(Vector3(4, 8, 4), 4.0f), VoxelField::CARVE);
	const Vector<uint8_t> good = VoxelSave::encode(field);
	VoxelEdit loaded;

	Vector<uint8_t> truncated = good;
	truncated.resize(good.size() - 5);
	CHECK_EQ(VoxelSave::decode(truncated, loaded), ERR_FILE_CORRUPT);
	CHECK(loaded.entries.is_empty());

	Vector<uint8_t> trailing = good;
	trailing.push_back(0);
	CHECK_EQ(VoxelSave::decode(trailing, loaded), ERR_FILE_CORRUPT);

	Vector<uint8_t> bad_magic = good;
	bad_magic.write[0] ^= 0xFF;
	CHECK_EQ(VoxelSave::decode(bad_magic, loaded), ERR_FILE_UNRECOGNIZED);

	Vector<uint8_t> bad_version = good;
	bad_version.write[4] = 99;
	CHECK_EQ(VoxelSave::decode(bad_version, loaded), ERR_FILE_UNRECOGNIZED);

	Vector<uint8_t> huge_count = good;
	huge_count.write[12] = 0xFF;
	huge_count.write[13] = 0xFF;
	huge_count.write[14] = 0xFF;
	huge_count.write[15] = 0x7F;
	CHECK_EQ(VoxelSave::decode(huge_count, loaded), ERR_FILE_CORRUPT);

	CHECK_EQ(VoxelSave::decode(Vector<uint8_t>(), loaded), ERR_FILE_CORRUPT);
	CHECK(loaded.entries.is_empty());
}

TEST_CASE("[Stage][VoxelTerrain3D] Streaming stops when every chunk in view has its mesh") {
	VoxelTerrain3D *terrain = make_flat_terrain();
	stream(terrain, Vector3());
	CHECK(terrain->is_streaming_complete());
	CHECK_EQ(terrain->get_mesh_count(), 9);
	CHECK_EQ(terrain->get_body_count(), 9);
	CHECK_LE(terrain->get_chunk_count(), 5 * 5 * 5);
	CHECK_GT(terrain->get_memory_bytes(), 0);
	const int chunks = terrain->get_chunk_count();
	terrain->update_streaming(Vector3());
	CHECK_EQ(terrain->get_chunk_count(), chunks);
	free_terrain(terrain);
}

TEST_CASE("[Stage][VoxelTerrain3D] A frame makes no more chunks than the budget allows") {
	VoxelTerrain3D *terrain = make_flat_terrain();
	terrain->set_generate_per_frame(3);
	terrain->set_mesh_per_frame(1);
	terrain->update_streaming(Vector3());
	CHECK_EQ(terrain->get_chunk_count(), 3);
	CHECK_EQ(terrain->get_mesh_count(), 0);
	CHECK_FALSE(terrain->is_streaming_complete());
	int frames = 1;
	int meshes = 0;
	while (!terrain->is_streaming_complete() && frames < 400) {
		terrain->update_streaming(Vector3());
		CHECK_LE(terrain->get_mesh_count() - meshes, 1);
		meshes = terrain->get_mesh_count();
		frames++;
	}
	CHECK_EQ(terrain->get_mesh_count(), 9);
	free_terrain(terrain);
}

TEST_CASE("[Stage][VoxelTerrain3D] Only chunks near the viewer have a body") {
	VoxelTerrain3D *terrain = make_flat_terrain();
	terrain->set_view_distance(3);
	terrain->set_collision_distance(1);
	stream(terrain, Vector3());
	CHECK_EQ(terrain->get_mesh_count(), 49);
	CHECK_EQ(terrain->get_body_count(), 9);
	stream(terrain, Vector3(S * 2.0f, 0, 0));
	CHECK_EQ(terrain->get_body_count(), 9);
	terrain->set_collision_distance(0);
	stream(terrain, Vector3(S * 2.0f, 0, 0));
	CHECK_EQ(terrain->get_body_count(), 0);
	free_terrain(terrain);
}

TEST_CASE("[Stage][VoxelTerrain3D] Carving and undo change the distance and the mesh") {
	VoxelTerrain3D *terrain = make_flat_terrain();
	stream(terrain, Vector3());
	CHECK(terrain->get_distance_at(Vector3(4, 6, 4)) == doctest::Approx(-2.0f));
	terrain->edit_ball(Vector3(4, 8, 4), 5.0f, VoxelTerrain3D::EDIT_CARVE);
	CHECK_EQ(terrain->get_undo_count(), 1);
	CHECK(terrain->get_distance_at(Vector3(4, 6, 4)) == doctest::Approx(3.0f));
	CHECK_FALSE(terrain->is_streaming_complete());
	stream(terrain, Vector3());
	CHECK(terrain->is_streaming_complete());
	CHECK_GT(terrain->get_edited_chunk_count(), 0);
	terrain->undo();
	CHECK_EQ(terrain->get_undo_count(), 0);
	CHECK_EQ(terrain->get_redo_count(), 1);
	CHECK(terrain->get_distance_at(Vector3(4, 6, 4)) == doctest::Approx(-2.0f));
	CHECK_EQ(terrain->get_edited_chunk_count(), 0);
	terrain->redo();
	CHECK(terrain->get_distance_at(Vector3(4, 6, 4)) == doctest::Approx(3.0f));
	terrain->undo();
	terrain->edit_box(Vector3(4, 8, 4), Vector3(2, 2, 2), VoxelTerrain3D::EDIT_CARVE);
	CHECK_EQ(terrain->get_redo_count(), 0);
	free_terrain(terrain);
}

TEST_CASE("[Stage][VoxelTerrain3D] A brush that is huge or not a number changes nothing") {
	VoxelTerrain3D *terrain = make_flat_terrain();
	stream(terrain, Vector3());
	MUTE_ERROR_PRINTING;
	terrain->edit_ball(Vector3(4, 8, 4), 500.0f, VoxelTerrain3D::EDIT_CARVE);
	terrain->edit_ball(Vector3(Math::NaN, 8, 4), 3.0f, VoxelTerrain3D::EDIT_CARVE);
	terrain->edit_ball(Vector3(1.0e30f, 8, 4), 3.0f, VoxelTerrain3D::EDIT_CARVE);
	terrain->edit_box(Vector3(4, 8, 4), Vector3(Math::INF, 1, 1), VoxelTerrain3D::EDIT_CARVE);
	UNMUTE_ERROR_PRINTING;
	CHECK_EQ(terrain->get_undo_count(), 0);
	CHECK_EQ(terrain->get_edited_chunk_count(), 0);
	free_terrain(terrain);
}

TEST_CASE("[Stage][VoxelTerrain3D] The undo list keeps the newest edits") {
	VoxelTerrain3D *terrain = make_flat_terrain();
	stream(terrain, Vector3());
	terrain->set_max_undo(2);
	for (int i = 0; i < 4; i++) {
		terrain->edit_ball(Vector3(i * 3.0f, 8, 4), 2.0f, VoxelTerrain3D::EDIT_CARVE);
	}
	CHECK_EQ(terrain->get_undo_count(), 2);
	terrain->set_max_undo(1);
	CHECK_EQ(terrain->get_undo_count(), 1);
	free_terrain(terrain);
}

TEST_CASE("[Stage][VoxelTerrain3D] Edited chunks stay when the viewer leaves and the rest are dropped") {
	VoxelTerrain3D *terrain = make_flat_terrain();
	stream(terrain, Vector3());
	terrain->edit_ball(Vector3(4, 8, 4), 5.0f, VoxelTerrain3D::EDIT_CARVE);
	const int edited = terrain->get_edited_chunk_count();
	REQUIRE_GT(edited, 0);
	stream(terrain, Vector3(S * 40.0f, 0, 0));
	CHECK_EQ(terrain->get_edited_chunk_count(), edited);
	CHECK_LE(terrain->get_chunk_count(), 5 * 5 * 5 + edited);
	CHECK_EQ(terrain->get_mesh_count(), 9);
	stream(terrain, Vector3());
	CHECK(terrain->get_distance_at(Vector3(4, 6, 4)) == doctest::Approx(3.0f));
	free_terrain(terrain);
}

TEST_CASE("[Stage][VoxelTerrain3D] Saved edits load into another terrain") {
	const String path = TestUtils::get_temp_path("voxel_edits.ovox");
	VoxelTerrain3D *terrain = make_flat_terrain();
	stream(terrain, Vector3());
	terrain->edit_capsule(Vector3(-4, 8, 4), Vector3(10, 7, 4), 3.0f, VoxelTerrain3D::EDIT_CARVE);
	const int edited = terrain->get_edited_chunk_count();
	REQUIRE_EQ(terrain->save_edits(path), OK);

	VoxelTerrain3D *other = make_flat_terrain();
	REQUIRE_EQ(other->load_edits(path), OK);
	CHECK_EQ(other->get_edited_chunk_count(), edited);
	stream(other, Vector3());
	CHECK(other->get_distance_at(Vector3(4, 6, 4)) == doctest::Approx(terrain->get_distance_at(Vector3(4, 6, 4))));
	CHECK_EQ(other->get_undo_count(), 0);

	MUTE_ERROR_PRINTING;
	CHECK_NE(other->load_edits(TestUtils::get_temp_path("voxel_missing.ovox")), OK);
	UNMUTE_ERROR_PRINTING;
	CHECK_EQ(other->get_edited_chunk_count(), edited);
	free_terrain(other);
	free_terrain(terrain);
}

TEST_CASE("[Stage][VoxelTerrain3D] A new seed drops the generated chunks and keeps the edited ones") {
	VoxelTerrain3D *terrain = heap_new(VoxelTerrain3D);
	terrain->set_view_distance(1);
	terrain->set_view_height(1);
	Stage::get_singleton()->get_root()->add_child(terrain);
	stream(terrain, Vector3());
	terrain->edit_ball(Vector3(4, 8, 4), 3.0f, VoxelTerrain3D::EDIT_CARVE);
	const int edited = terrain->get_edited_chunk_count();
	terrain->set_seed(77);
	CHECK_EQ(terrain->get_seed(), 77);
	CHECK_EQ(terrain->get_chunk_count(), edited);
	CHECK_EQ(terrain->get_mesh_count(), 0);
	stream(terrain, Vector3());
	CHECK(terrain->is_streaming_complete());
	free_terrain(terrain);
}

TEST_CASE("[Stage][VoxelTerrain3D] Settings are made valid") {
	VoxelTerrain3D *terrain = heap_new(VoxelTerrain3D);
	terrain->set_voxel_size(-1.0f);
	CHECK_GT(terrain->get_voxel_size(), 0.0f);
	terrain->set_view_distance(500);
	CHECK_LE(terrain->get_view_distance(), 12);
	terrain->set_view_height(0);
	CHECK_EQ(terrain->get_view_height(), 1);
	terrain->set_generate_per_frame(0);
	CHECK_EQ(terrain->get_generate_per_frame(), 1);
	terrain->set_max_undo(-4);
	CHECK_EQ(terrain->get_max_undo(), 0);
	terrain->set_cave_size(5.0f);
	CHECK_EQ(terrain->get_cave_size(), 1.0f);
	heap_delete(terrain);
}

TEST_CASE("[Stage][VoxelTerrain3D] A terrain off the stage answers nothing and does not crash") {
	VoxelTerrain3D *terrain = heap_new(VoxelTerrain3D);
	MUTE_ERROR_PRINTING;
	terrain->update_streaming(Vector3());
	terrain->edit_ball(Vector3(), 2.0f, VoxelTerrain3D::EDIT_CARVE);
	CHECK(Math::is_nan(terrain->get_distance_at(Vector3())));
	UNMUTE_ERROR_PRINTING;
	CHECK_EQ(terrain->get_chunk_count(), 0);
	heap_delete(terrain);
}

TEST_CASE("[Stage][VoxelTerrain3D] A scaled voxel moves the meshes with it") {
	VoxelTerrain3D *terrain = make_flat_terrain();
	terrain->set_voxel_size(0.5f);
	stream(terrain, Vector3());
	// A voxel of half a meter puts the 8 voxel plane at 4 meters.
	CHECK(terrain->get_distance_at(Vector3(2, 3, 2)) == doctest::Approx(-1.0f).epsilon(0.02));
	CHECK(terrain->get_distance_at(Vector3(2, 5, 2)) == doctest::Approx(1.0f).epsilon(0.02));
	free_terrain(terrain);
}

static void run_leak_round(int in_round) {
	VoxelTerrain3D *terrain = make_flat_terrain();
	Ref<StandardMaterial3D> material;
	material.instantiate();
	terrain->set_material(material);
	terrain->set_lod_levels(2);
	stream(terrain, Vector3());
	terrain->edit_ball(Vector3(4, 8, 4), 5.0f, VoxelTerrain3D::EDIT_CARVE);
	stream(terrain, Vector3(S * 3.0f, 0, 0));
	terrain->undo();
	terrain->set_seed(in_round);
	stream(terrain, Vector3());
	terrain->set_height_map(make_height_image(8, 8, 12.0f), Vector2(), 1.0f);
	stream(terrain, Vector3());
	terrain->set_lod_levels(0);
	terrain->set_height_map(Ref<Image>(), Vector2(), 1.0f);
	stream(terrain, Vector3());
	free_terrain(terrain);
}

TEST_CASE("[Stage][VoxelTerrain3D] Streaming, editing and freeing a terrain leaks nothing") {
	// The first round may create engine singletons that live to exit.
	run_leak_round(0);
	const int before = ObjectRegistry::get_object_count();
	for (int round = 1; round <= 3; round++) {
		run_leak_round(round);
	}
	CHECK_EQ(ObjectRegistry::get_object_count(), before);
}

TEST_CASE("[Voxel] A height map blends the four pixels around a point") {
	Ref<Image> image = make_height_image(4, 4, 0.0f);
	for (int y = 1; y <= 2; y++) {
		image->set_pixel(1, y, Color(4, 0, 0));
		image->set_pixel(2, y, Color(8, 0, 0));
	}
	const VoxelHeightMap map(image, Vector2(10, 20), 2.0f);
	REQUIRE_FALSE(map.is_empty());
	CHECK(map.sample(13.0f, 23.0f) == doctest::Approx(6.0f));
	CHECK(map.sample(12.0f, 22.0f) == doctest::Approx(4.0f));
	CHECK(map.sample(14.0f, 22.0f) == doctest::Approx(8.0f));
	// The last pixel is part of the map.
	CHECK(map.sample(16.0f, 26.0f) == doctest::Approx(0.0f));
	CHECK(Math::is_nan(map.sample(9.9f, 23.0f)));
	CHECK(Math::is_nan(map.sample(16.1f, 23.0f)));
	CHECK(Math::is_nan(map.sample(13.0f, 26.1f)));
	CHECK(Math::is_nan(map.sample(Math::NaN, 23.0f)));
	CHECK_EQ(map.get_byte_count(), 4u * 4u * sizeof(float));
}

TEST_CASE("[Voxel] A height map holds no height where a pixel is not a number") {
	Ref<Image> image = make_height_image(4, 4, 5.0f);
	image->set_pixel(3, 3, Color(Math::NaN, 0, 0));
	const VoxelHeightMap map(image, Vector2(), 1.0f);
	CHECK(map.sample(0.5f, 0.5f) == doctest::Approx(5.0f));
	CHECK(map.sample(1.9f, 1.9f) == doctest::Approx(5.0f));
	CHECK(Math::is_nan(map.sample(2.5f, 2.5f)));
	CHECK(Math::is_nan(map.sample(3.0f, 3.0f)));
}

TEST_CASE("[Voxel] A height map keeps its own copy of the pixels") {
	Ref<Image> image = make_height_image(2, 2, 3.0f);
	const VoxelHeightMap map(image, Vector2(), 1.0f);
	image->set_pixel(0, 0, Color(99, 0, 0));
	CHECK(map.sample(0.0f, 0.0f) == doctest::Approx(3.0f));
}

TEST_CASE("[Voxel] A picture that is not a usable height map gives an empty map") {
	CHECK_FALSE(VoxelHeightMap::is_usable(Ref<Image>(), Vector2(), 1.0f));
	CHECK_FALSE(VoxelHeightMap::is_usable(Image::create_empty(4, 4, false, Image::FORMAT_RGBA8), Vector2(), 1.0f));
	CHECK_FALSE(VoxelHeightMap::is_usable(make_height_image(1, 4, 1.0f), Vector2(), 1.0f));
	CHECK_FALSE(VoxelHeightMap::is_usable(make_height_image(4097, 2, 1.0f), Vector2(), 1.0f));
	CHECK_FALSE(VoxelHeightMap::is_usable(make_height_image(4, 4, 1.0f), Vector2(Math::NaN, 0), 1.0f));
	CHECK_FALSE(VoxelHeightMap::is_usable(make_height_image(4, 4, 1.0f), Vector2(0, Math::INF), 1.0f));
	CHECK_FALSE(VoxelHeightMap::is_usable(make_height_image(4, 4, 1.0f), Vector2(), 0.0f));
	CHECK_FALSE(VoxelHeightMap::is_usable(make_height_image(4, 4, 1.0f), Vector2(), Math::NaN));
	CHECK(VoxelHeightMap::is_usable(make_height_image(4096, 2, 1.0f), Vector2(), 0.5f));
	const VoxelHeightMap map(Image::create_empty(4, 4, false, Image::FORMAT_RGBA8), Vector2(), 1.0f);
	CHECK(map.is_empty());
	CHECK(Math::is_nan(map.sample(1.0f, 1.0f)));
	CHECK_EQ(map.get_byte_count(), 0u);
}

TEST_CASE("[Voxel] A generator takes the ground from a height map and from noise outside it") {
	VoxelGeneratorSettings settings;
	settings.base_height = 8.0f;
	settings.height_scale = 0.0f;
	settings.heights = VoxelHeightMap(make_height_image(16, 16, 12.0f), Vector2(0, 0), 1.0f);
	const VoxelGenerator generator(settings);
	const VoxelChunk inside = generator.make_chunk(Vector3i(0, 0, 0));
	const VoxelChunk outside = generator.make_chunk(Vector3i(-1, 0, 0));
	// The ground is a plane at 12 meters over the map and at 8 where the map ends.
	CHECK_EQ(inside.get(4, 11, 4), VoxelChunk::encode(-1.0f));
	CHECK_EQ(inside.get(4, 13, 4), VoxelChunk::encode(1.0f));
	CHECK_EQ(outside.get(4, 7, 4), VoxelChunk::encode(-1.0f));
	CHECK_EQ(outside.get(4, 9, 4), VoxelChunk::encode(1.0f));
}

TEST_CASE("[Voxel] A generator fills the padded samples a step apart") {
	VoxelGeneratorSettings settings;
	settings.base_height = 8.0f;
	settings.height_scale = 0.0f;
	const VoxelGenerator generator(settings);
	constexpr int P = VoxelChunk::PADDED;
	LocalVector<int16_t> fine;
	LocalVector<int16_t> coarse;
	fine.resize(P * P * P);
	coarse.resize(P * P * P);
	generator.fill_padded(Vector3(0, 0, 0), 1.0f, fine.ptr());
	generator.fill_padded(Vector3(0, 0, 0), 2.0f, coarse.ptr());
	// Sample 1 is the origin. Fine sample y = 9 is 8 voxels up. Coarse sample y = 5 is 8 up too.
	CHECK_EQ(fine[(1 * P + 9) * P + 1], VoxelChunk::encode(0.0f));
	CHECK_EQ(coarse[(1 * P + 5) * P + 1], VoxelChunk::encode(0.0f));
	CHECK_EQ(fine[(1 * P + 10) * P + 1], VoxelChunk::encode(1.0f));
	// A coarse step is two voxels, so the same height is two samples of one step.
	CHECK_EQ(coarse[(1 * P + 6) * P + 1], VoxelChunk::encode(1.0f));
	// The grid agrees with a chunk where the steps are one voxel.
	const VoxelChunk chunk = generator.make_chunk(Vector3i(0, 0, 0));
	CHECK_EQ(fine[((3 + 1) * P + (5 + 1)) * P + (2 + 1)], chunk.get(2, 5, 3));
}

TEST_CASE("[Stage][VoxelTerrain3D] A height map sets the ground and a null map gives the noise back") {
	VoxelTerrain3D *terrain = make_flat_terrain();
	CHECK_FALSE(terrain->has_height_map());
	const int64_t bare = terrain->get_memory_bytes();
	terrain->set_height_map(make_height_image(16, 16, 12.0f), Vector2(0, 0), 1.0f);
	CHECK(terrain->has_height_map());
	CHECK_EQ(terrain->get_memory_bytes() - bare, int64_t(16 * 16 * sizeof(float)));
	stream(terrain, Vector3());
	CHECK(terrain->get_distance_at(Vector3(4, 10, 4)) == doctest::Approx(-2.0f).epsilon(0.02));
	CHECK(terrain->get_distance_at(Vector3(4, 14, 4)) == doctest::Approx(2.0f).epsilon(0.02));
	// Past the map the noise takes over, which this terrain makes a plane at 8.
	CHECK(terrain->get_distance_at(Vector3(-8, 10, 4)) == doctest::Approx(2.0f).epsilon(0.02));
	terrain->set_height_map(Ref<Image>(), Vector2(), 1.0f);
	CHECK_FALSE(terrain->has_height_map());
	CHECK_EQ(terrain->get_memory_bytes(), bare);
	stream(terrain, Vector3());
	CHECK(terrain->get_distance_at(Vector3(4, 10, 4)) == doctest::Approx(2.0f).epsilon(0.02));
	free_terrain(terrain);
}

TEST_CASE("[Stage][VoxelTerrain3D] A height map is in meters whatever the voxel size") {
	VoxelTerrain3D *terrain = make_flat_terrain();
	terrain->set_height_map(make_height_image(16, 16, 12.0f), Vector2(0, 0), 1.0f);
	terrain->set_voxel_size(0.5f);
	stream(terrain, Vector3());
	CHECK(terrain->get_distance_at(Vector3(4, 11, 4)) == doctest::Approx(-1.0f).epsilon(0.03));
	CHECK(terrain->get_distance_at(Vector3(4, 13, 4)) == doctest::Approx(1.0f).epsilon(0.03));
	terrain->set_voxel_size(1.0f);
	stream(terrain, Vector3());
	CHECK(terrain->get_distance_at(Vector3(4, 11, 4)) == doctest::Approx(-1.0f).epsilon(0.03));
	free_terrain(terrain);
}

TEST_CASE("[Stage][VoxelTerrain3D] A picture that is not a height map is refused and the ground stays") {
	VoxelTerrain3D *terrain = make_flat_terrain();
	MUTE_ERROR_PRINTING;
	terrain->set_height_map(Image::create_empty(8, 8, false, Image::FORMAT_RGBA8), Vector2(), 1.0f);
	terrain->set_height_map(make_height_image(8, 8, 3.0f), Vector2(Math::NaN, 0), 1.0f);
	terrain->set_height_map(make_height_image(8, 8, 3.0f), Vector2(), 0.0f);
	UNMUTE_ERROR_PRINTING;
	CHECK_FALSE(terrain->has_height_map());
	stream(terrain, Vector3());
	CHECK(terrain->get_distance_at(Vector3(4, 10, 4)) == doctest::Approx(2.0f).epsilon(0.02));
	free_terrain(terrain);
}

static Dictionary cast_ray(const VoxelTerrain3D *in_terrain, const Vector3 &in_from, const Vector3 &in_direction, float in_max) {
	return in_terrain->raycast(in_from, in_direction, in_max);
}

TEST_CASE("[Stage][VoxelTerrain3D] A ray down hits the ground at its height with an upward normal") {
	VoxelTerrain3D *terrain = make_flat_terrain();
	stream(terrain, Vector3());
	const Dictionary hit = cast_ray(terrain, Vector3(4, 20, 4), Vector3(0, -1, 0), 30.0f);
	REQUIRE(bool(hit["hit"]));
	const Vector3 position = hit["position"];
	const Vector3 normal = hit["normal"];
	CHECK(position.y == doctest::Approx(8.0f).epsilon(0.01));
	CHECK(position.x == doctest::Approx(4.0f).epsilon(0.01));
	CHECK(float(hit["distance"]) == doctest::Approx(12.0f).epsilon(0.01));
	CHECK_GT(normal.y, 0.99f);
	// A slanted ray ends at the same plane, 12 meters down and 12 across.
	const Dictionary slant = cast_ray(terrain, Vector3(0, 20, 0), Vector3(1, -1, 0), 30.0f);
	REQUIRE(bool(slant["hit"]));
	const Vector3 slant_position = slant["position"];
	CHECK(slant_position.y == doctest::Approx(8.0f).epsilon(0.01));
	CHECK(slant_position.x == doctest::Approx(12.0f).epsilon(0.01));
	free_terrain(terrain);
}

TEST_CASE("[Stage][VoxelTerrain3D] A ray that misses says so and holds no position") {
	VoxelTerrain3D *terrain = make_flat_terrain();
	stream(terrain, Vector3());
	const Dictionary up = cast_ray(terrain, Vector3(4, 10, 4), Vector3(0, 1, 0), 20.0f);
	CHECK_FALSE(bool(up["hit"]));
	CHECK_FALSE(up.has("position"));
	CHECK_FALSE(bool(cast_ray(terrain, Vector3(4, 20, 4), Vector3(0, -1, 0), 5.0f)["hit"]));
	// A ray along the air past the loaded chunks stops there and does not hang.
	CHECK_FALSE(bool(cast_ray(terrain, Vector3(4, 20, 4), Vector3(1, 0, 0), 400.0f)["hit"]));
	free_terrain(terrain);
}

TEST_CASE("[Stage][VoxelTerrain3D] A ray that starts in the ground hits at once") {
	VoxelTerrain3D *terrain = make_flat_terrain();
	stream(terrain, Vector3());
	const Dictionary hit = cast_ray(terrain, Vector3(4, 4, 4), Vector3(0, 1, 0), 20.0f);
	REQUIRE(bool(hit["hit"]));
	CHECK_EQ(float(hit["distance"]), 0.0f);
	free_terrain(terrain);
}

TEST_CASE("[Stage][VoxelTerrain3D] A ray follows a carved hole") {
	VoxelTerrain3D *terrain = make_flat_terrain();
	stream(terrain, Vector3());
	terrain->edit_ball(Vector3(4, 8, 4), 5.0f, VoxelTerrain3D::EDIT_CARVE);
	const Dictionary hit = cast_ray(terrain, Vector3(4, 20, 4), Vector3(0, -1, 0), 30.0f);
	REQUIRE(bool(hit["hit"]));
	const Vector3 position = hit["position"];
	CHECK(position.y == doctest::Approx(3.0f).epsilon(0.03));
	const Vector3 normal = hit["normal"];
	CHECK_GT(normal.y, 0.9f);
	terrain->undo();
	CHECK(float(cast_ray(terrain, Vector3(4, 20, 4), Vector3(0, -1, 0), 30.0f)["distance"]) == doctest::Approx(12.0f).epsilon(0.01));
	free_terrain(terrain);
}

TEST_CASE("[Stage][VoxelTerrain3D] A ray works in world meters for a moved and scaled terrain") {
	VoxelTerrain3D *terrain = make_flat_terrain();
	terrain->set_voxel_size(0.5f);
	terrain->set_position(Vector3(100, 5, 0));
	stream(terrain, Vector3(100, 5, 0));
	// The plane is 8 voxels of half a meter above the terrain, so 5 + 4 meters up.
	const Dictionary hit = cast_ray(terrain, Vector3(102, 20, 2), Vector3(0, -1, 0), 30.0f);
	REQUIRE(bool(hit["hit"]));
	const Vector3 position = hit["position"];
	CHECK(position.y == doctest::Approx(9.0f).epsilon(0.01));
	CHECK(position.x == doctest::Approx(102.0f).epsilon(0.01));
	CHECK(float(hit["distance"]) == doctest::Approx(11.0f).epsilon(0.01));
	free_terrain(terrain);
}

TEST_CASE("[Stage][VoxelTerrain3D] A ray with no direction, no length or no number is refused") {
	VoxelTerrain3D *terrain = make_flat_terrain();
	stream(terrain, Vector3());
	MUTE_ERROR_PRINTING;
	CHECK_FALSE(bool(cast_ray(terrain, Vector3(4, 20, 4), Vector3(), 30.0f)["hit"]));
	CHECK_FALSE(bool(cast_ray(terrain, Vector3(4, 20, 4), Vector3(0, -1, 0), 0.0f)["hit"]));
	CHECK_FALSE(bool(cast_ray(terrain, Vector3(4, 20, 4), Vector3(0, -1, 0), -3.0f)["hit"]));
	CHECK_FALSE(bool(cast_ray(terrain, Vector3(4, 20, 4), Vector3(0, -1, 0), Math::NaN)["hit"]));
	CHECK_FALSE(bool(cast_ray(terrain, Vector3(4, 20, 4), Vector3(0, Math::NaN, 0), 30.0f)["hit"]));
	CHECK_FALSE(bool(cast_ray(terrain, Vector3(Math::INF, 20, 4), Vector3(0, -1, 0), 30.0f)["hit"]));
	CHECK_FALSE(bool(cast_ray(terrain, Vector3(4, 20, 4), Vector3(0, -1, 0), 1.0e30f)["hit"]));
	UNMUTE_ERROR_PRINTING;
	free_terrain(terrain);
	VoxelTerrain3D *loose = heap_new(VoxelTerrain3D);
	MUTE_ERROR_PRINTING;
	CHECK_FALSE(bool(cast_ray(loose, Vector3(4, 20, 4), Vector3(0, -1, 0), 30.0f)["hit"]));
	UNMUTE_ERROR_PRINTING;
	heap_delete(loose);
}

static int count_drawers(const VoxelLod &in_lod, const Vector3i &in_chunk) {
	int count = 0;
	for (int level = 0; level <= in_lod.get_levels(); level++) {
		count += in_lod.is_drawn(level, VoxelLod::to_cell(in_chunk, level)) ? 1 : 0;
	}
	return count;
}

TEST_CASE("[Voxel] A cell holds the chunks under it, for negative chunks too") {
	CHECK_EQ(VoxelLod::to_cell(Vector3i(5, 0, 7), 1), Vector3i(2, 0, 3));
	CHECK_EQ(VoxelLod::to_cell(Vector3i(-1, -2, -3), 1), Vector3i(-1, -1, -2));
	CHECK_EQ(VoxelLod::to_cell(Vector3i(-8, -9, 7), 3), Vector3i(-1, -2, 0));
	CHECK_EQ(VoxelLod::to_cell(Vector3i(-5, 4, 9), 0), Vector3i(-5, 4, 9));
}

TEST_CASE("[Voxel] Levels of detail draw every chunk around a viewer once") {
	const Vector3i viewers[] = { Vector3i(0, 0, 0), Vector3i(-1, -1, -1), Vector3i(7, -9, 3), Vector3i(-17, 5, -33) };
	for (int levels = 1; levels <= VoxelLod::MAX_LEVELS; levels++) {
		for (const int radius : { 1, 3 }) {
			for (const int height : { 1, 2 }) {
				for (const Vector3i &viewer : viewers) {
					VoxelLod lod;
					lod.configure(levels, radius, height);
					lod.set_viewer(viewer);
					const VoxelLodBox outer = lod.get_box(levels);
					const int width = 1 << levels;
					const Vector3i margin(1, 1, 1);
					int holes = 0;
					int overlaps = 0;
					int strays = 0;
					VoxelField::for_each_in_range(outer.first * width - margin, (outer.last + margin) * width + margin * (width - 1), [&](const Vector3i &in_chunk) {
						const int drawers = count_drawers(lod, in_chunk);
						const bool inside = outer.contains(VoxelLod::to_cell(in_chunk, levels));
						holes += inside && drawers == 0 ? 1 : 0;
						overlaps += drawers > 1 ? 1 : 0;
						strays += !inside && drawers != 0 ? 1 : 0;
					});
					CAPTURE(levels);
					CAPTURE(radius);
					CAPTURE(height);
					CHECK_EQ(holes, 0);
					CHECK_EQ(overlaps, 0);
					CHECK_EQ(strays, 0);
				}
			}
		}
	}
}

TEST_CASE("[Voxel] Level 0 keeps at least the chunks the view asks for") {
	VoxelLod lod;
	lod.configure(3, 5, 2);
	lod.set_viewer(Vector3i(-3, 4, 9));
	int missing = 0;
	VoxelField::for_each_in_range(Vector3i(-8, 2, 4), Vector3i(2, 6, 14), [&](const Vector3i &in_chunk) {
		missing += lod.is_drawn(0, in_chunk) ? 0 : 1;
	});
	CHECK_EQ(missing, 0);
}

TEST_CASE("[Voxel] A level lists its cells nearest the viewer first") {
	VoxelLod lod;
	lod.configure(2, 3, 2);
	lod.set_viewer(Vector3i(5, -3, -6));
	for (int level = 1; level <= 2; level++) {
		LocalVector<Vector3i> cells;
		lod.collect(level, cells);
		const VoxelLodBox box = lod.get_box(level);
		int expected = 0;
		VoxelField::for_each_in_range(box.first, box.last, [&](const Vector3i &in_cell) {
			expected += lod.is_drawn(level, in_cell) ? 1 : 0;
		});
		CHECK_EQ(int(cells.size()), expected);
		const Vector3i center = VoxelLod::to_cell(Vector3i(5, -3, -6), level);
		int last = 0;
		int unordered = 0;
		int undrawn = 0;
		for (const Vector3i &cell : cells) {
			const int distance = (cell - center).length_squared();
			unordered += distance < last ? 1 : 0;
			undrawn += lod.is_drawn(level, cell) ? 0 : 1;
			last = distance;
		}
		CHECK_EQ(unordered, 0);
		CHECK_EQ(undrawn, 0);
	}
}

TEST_CASE("[Voxel] A level never draws what the level before it draws") {
	VoxelLod lod;
	lod.configure(0, 4, 2);
	lod.set_viewer(Vector3i(1, 1, 1));
	CHECK_EQ(lod.get_levels(), 0);
	CHECK(lod.is_drawn(0, Vector3i(5, 3, 1)));
	CHECK_FALSE(lod.is_drawn(0, Vector3i(6, 1, 1)));
	lod.configure(9, 4, 2);
	CHECK_EQ(lod.get_levels(), VoxelLod::MAX_LEVELS);
	lod.configure(-1, 0, 0);
	CHECK_EQ(lod.get_levels(), 0);
	CHECK(lod.is_drawn(0, Vector3i(1, 1, 1)));
}

static float get_lowest_coarse_y(const VoxelTerrain3D *in_terrain) {
	float lowest = Math::INF;
	for (int i = 0; i < in_terrain->get_child_count(true); i++) {
		const MeshInstance3D *instance = Object::cast_to<MeshInstance3D>(in_terrain->get_child(i, true));
		// A mesh of a chunk is 18 voxels wide at most, a coarse mesh is at least twice that.
		if (instance && instance->get_mesh().is_valid() && instance->get_mesh()->get_aabb().size.x > 20.0f) {
			lowest = MIN(lowest, instance->get_position().y + instance->get_mesh()->get_aabb().position.y);
		}
	}
	return lowest;
}

TEST_CASE("[Stage][VoxelTerrain3D] Coarse levels draw past the view once the view is complete") {
	VoxelTerrain3D *terrain = make_flat_terrain();
	terrain->set_lod_levels(2);
	CHECK_EQ(terrain->get_lod_levels(), 2);
	terrain->update_streaming(Vector3());
	CHECK_EQ(terrain->get_lod_mesh_count(), 0);
	stream(terrain, Vector3());
	CHECK(terrain->is_streaming_complete());
	CHECK_GT(terrain->get_lod_mesh_count(), 0);
	CHECK_EQ(terrain->get_mesh_count(), 16);
	// The ground is a plane at 8, so the lowest a skirt of a level 1 cell can hang is 8 - 4.
	CHECK_GT(get_lowest_coarse_y(terrain), 8.0f - 2.0f * 4.0f - 0.1f);
	const int coarse = terrain->get_lod_mesh_count();
	const int fine = terrain->get_mesh_count();
	terrain->update_streaming(Vector3());
	CHECK(terrain->is_streaming_complete());
	CHECK_EQ(terrain->get_lod_mesh_count(), coarse);
	CHECK_EQ(terrain->get_mesh_count(), fine);
	free_terrain(terrain);
}

TEST_CASE("[Stage][VoxelTerrain3D] A frame makes no more coarse cells than the budget allows") {
	VoxelTerrain3D *terrain = make_flat_terrain();
	terrain->set_lod_levels(1);
	terrain->set_generate_per_frame(2);
	int frames = 0;
	int coarse = 0;
	int peak = 0;
	while (!terrain->is_streaming_complete() && frames < 800) {
		terrain->update_streaming(Vector3());
		peak = MAX(peak, terrain->get_lod_mesh_count() - coarse);
		coarse = terrain->get_lod_mesh_count();
		frames++;
	}
	CHECK(terrain->is_streaming_complete());
	CHECK_GT(coarse, 0);
	CHECK_LE(peak, 2);
	free_terrain(terrain);
}

TEST_CASE("[Stage][VoxelTerrain3D] An edit past the view changes the coarse mesh over it") {
	VoxelTerrain3D *terrain = make_flat_terrain();
	terrain->set_lod_levels(1);
	stream(terrain, Vector3());
	REQUIRE(terrain->is_streaming_complete());
	const float before = get_lowest_coarse_y(terrain);
	// 48 voxels along is past the view, so only a coarse cell shows the hole.
	terrain->edit_ball(Vector3(48, 8, 8), 6.0f, VoxelTerrain3D::EDIT_CARVE);
	CHECK_FALSE(terrain->is_streaming_complete());
	stream(terrain, Vector3());
	CHECK(terrain->is_streaming_complete());
	const float after = get_lowest_coarse_y(terrain);
	CHECK_LT(after, before - 1.0f);
	terrain->undo();
	stream(terrain, Vector3());
	CHECK(get_lowest_coarse_y(terrain) == doctest::Approx(before).epsilon(0.01));
	free_terrain(terrain);
}

TEST_CASE("[Stage][VoxelTerrain3D] Moving the viewer moves the coarse cells and frees the ones left behind") {
	VoxelTerrain3D *terrain = make_flat_terrain();
	terrain->set_lod_levels(2);
	stream(terrain, Vector3());
	const int home = terrain->get_lod_mesh_count();
	stream(terrain, Vector3(S * 60.0f, 0, 0));
	CHECK(terrain->is_streaming_complete());
	CHECK_GT(terrain->get_lod_mesh_count(), 0);
	CHECK_LE(terrain->get_lod_mesh_count(), home + 12);
	stream(terrain, Vector3());
	CHECK_EQ(terrain->get_lod_mesh_count(), home);
	terrain->set_lod_levels(0);
	CHECK_EQ(terrain->get_lod_mesh_count(), 0);
	free_terrain(terrain);
}

static Vector<int32_t> copy_indices(const VoxelMesher::Output &in_mesh) {
	Vector<int32_t> copy;
	copy.resize(in_mesh.indices.size());
	memcpy(copy.ptrw(), in_mesh.indices.ptr(), in_mesh.indices.size() * sizeof(int32_t));
	return copy;
}

TEST_CASE("[Voxel] A skirt hangs from every open edge and leaves the surface alone") {
	VoxelGeneratorSettings settings;
	settings.base_height = 8.0f;
	settings.height_scale = 0.0f;
	const VoxelGenerator generator(settings);
	constexpr int P = VoxelChunk::PADDED;
	LocalVector<int16_t> padded;
	padded.resize(P * P * P);
	generator.fill_padded(Vector3(0, 0, 0), 1.0f, padded.ptr());
	VoxelMesher mesher;
	const VoxelMesher::Output plain = mesher.build(padded.ptr(), 1.0f);
	const Vector<int32_t> plain_indices = copy_indices(plain);
	const uint32_t plain_vertices = plain.vertices.size();
	CHECK_EQ(plain.surface_index_count, plain.indices.size());
	const VoxelMesher::Output &skirted = mesher.build(padded.ptr(), 1.0f, 2.0f);
	REQUIRE_EQ(skirted.surface_index_count, plain_indices.size());
	CHECK_EQ(memcmp(skirted.indices.ptr(), plain_indices.ptr(), plain_indices.size() * sizeof(int32_t)), 0);
	REQUIRE_GT(skirted.indices.size(), skirted.surface_index_count);
	CHECK_EQ(skirted.indices.size() % 3, 0u);
	// The plane is 16 by 16 cells with 4 open sides, and a wall is two triangles a cell edge.
	CHECK_EQ(skirted.indices.size() - skirted.surface_index_count, uint32_t(4 * 16 * 6));

	int high = 0;
	for (uint32_t i = plain_vertices; i < skirted.vertices.size(); i++) {
		high += Math::abs(skirted.vertices[i].y - 6.0f) < 0.05f ? 0 : 1;
	}
	CHECK_EQ(high, 0);
	// A wall faces away from the surface it hangs from, so its back faces the middle of the patch.
	int turned = 0;
	for (uint32_t i = skirted.surface_index_count; i < skirted.indices.size(); i += 3) {
		const Vector3 a = skirted.vertices[skirted.indices[i]];
		const Vector3 b = skirted.vertices[skirted.indices[i + 1]];
		const Vector3 c = skirted.vertices[skirted.indices[i + 2]];
		const Vector3 outward = (a + b + c) / 3.0f - Vector3(8, 8, 8);
		turned += (b - a).cross(c - a).dot(Vector3(outward.x, 0, outward.z)) < 0.0f ? 0 : 1;
	}
	CHECK_EQ(turned, 0);
}

TEST_CASE("[Voxel] A closed surface gets no skirt and a skirt is rebuilt the same each time") {
	VoxelField field;
	fill_ball_field(field, -1, 1, Vector3(8, 8, 8), 5.0f);
	LocalVector<int16_t> padded;
	padded.resize(VoxelChunk::PADDED * VoxelChunk::PADDED * VoxelChunk::PADDED);
	field.copy_padded(Vector3i(), padded.ptr());
	VoxelMesher mesher;
	const VoxelMesher::Output &ball = mesher.build(padded.ptr(), 1.0f, 2.0f);
	CHECK_GT(ball.surface_index_count, 0u);
	CHECK_EQ(ball.indices.size(), ball.surface_index_count);

	VoxelGeneratorSettings settings;
	settings.base_height = 8.0f;
	settings.height_scale = 0.0f;
	const VoxelGenerator generator(settings);
	generator.fill_padded(Vector3(0, 0, 0), 1.0f, padded.ptr());
	const VoxelMesher::Output &ground = mesher.build(padded.ptr(), 1.0f, 2.0f);
	// A mesh with no skirt, or no mesh at all, would match itself and prove nothing.
	REQUIRE_GT(ground.indices.size(), ground.surface_index_count);
	const Vector<int32_t> first = copy_indices(ground);
	const Vector<int32_t> second = copy_indices(mesher.build(padded.ptr(), 1.0f, 2.0f));
	REQUIRE_EQ(first.size(), second.size());
	CHECK_EQ(memcmp(first.ptr(), second.ptr(), first.size() * sizeof(int32_t)), 0);
}

TEST_CASE("[Voxel] Time to generate and mesh a chunk") {
	VoxelGeneratorSettings settings;
	settings.cave_size = 0.5f;
	const VoxelGenerator generator(settings);
	VoxelField field;
	constexpr int SIDE = 6;
	const uint64_t generate_start = OS::get_singleton()->get_ticks_usec();
	VoxelField::for_each_in_range(Vector3i(0, -1, 0), Vector3i(SIDE - 1, 1, SIDE - 1), [&](const Vector3i &in_position) {
		field.put_chunk(in_position, generator.make_chunk(in_position));
	});
	const uint64_t generate_us = OS::get_singleton()->get_ticks_usec() - generate_start;
	VoxelMesher mesher;
	LocalVector<int16_t> padded;
	padded.resize(VoxelChunk::PADDED * VoxelChunk::PADDED * VoxelChunk::PADDED);
	int meshed = 0;
	uint64_t triangles = 0;
	const uint64_t mesh_start = OS::get_singleton()->get_ticks_usec();
	VoxelField::for_each_in_range(Vector3i(1, 0, 1), Vector3i(SIDE - 2, 0, SIDE - 2), [&](const Vector3i &in_position) {
		field.copy_padded(in_position, padded.ptr());
		triangles += mesher.build(padded.ptr(), 1.0f).indices.size() / 3;
		meshed++;
	});
	const uint64_t mesh_us = OS::get_singleton()->get_ticks_usec() - mesh_start;
	MESSAGE(vformat("Generate: %d us a chunk. Mesh: %d us a chunk, %d triangles a chunk.", int64_t(generate_us / (SIDE * 3 * SIDE)), int64_t(mesh_us / meshed), int64_t(triangles / meshed)));
	CHECK_GT(meshed, 0);
}

} //namespace TestVoxel
