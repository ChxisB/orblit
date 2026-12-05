/**************************************************************************/
/*  test_voxel.h                                                          */

#pragma once

#include "../voxel_chunk.h"
#include "../voxel_field.h"
#include "../voxel_generator.h"
#include "../voxel_mesher.h"
#include "../voxel_save.h"
#include "../voxel_shape.h"
#include "../voxel_terrain_3d.h"

#include "core/containers/hash_map.h"
#include "core/os/os.h"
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
	const VoxelGenerator generator((VoxelGeneratorSettings{ 0, 8.0f, 0.0f, 0.01f, 0.0f }));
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
	stream(terrain, Vector3());
	terrain->edit_ball(Vector3(4, 8, 4), 5.0f, VoxelTerrain3D::EDIT_CARVE);
	stream(terrain, Vector3(S * 3.0f, 0, 0));
	terrain->undo();
	terrain->set_seed(in_round);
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
