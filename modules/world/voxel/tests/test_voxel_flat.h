/**************************************************************************/
/*  test_voxel_flat.h                                                     */

#pragma once

#include "test_voxel.h"

namespace TestVoxelFlat {

using TestVoxel::fill_ball_field;
using TestVoxel::S;

// Two triangles over a square, wound clockwise seen from above, so the face looks up.
static VoxelMesher::Output make_quad() {
	VoxelMesher::Output quad;
	quad.vertices.push_back(Vector3(0, 0, 0));
	quad.vertices.push_back(Vector3(1, 0, 0));
	quad.vertices.push_back(Vector3(1, 0, 1));
	quad.vertices.push_back(Vector3(0, 0, 1));
	for (int i = 0; i < 4; i++) {
		quad.normals.push_back(Vector3(0, 1, 0));
	}
	for (const int32_t index : { 0, 1, 2, 0, 2, 3 }) {
		quad.indices.push_back(index);
	}
	quad.surface_index_count = 6;
	return quad;
}

struct BallField {
	VoxelField field;
	VoxelMesher mesher;

	explicit BallField(const Vector3 &in_centre = Vector3(16, 8, 8)) { fill_ball_field(field, -1, 2, in_centre, 6.0f); }

	const VoxelMesher::Output &mesh(const Vector3i &in_chunk, float in_voxel_size, float in_skirt, const VoxelMeshStyle &in_style) {
		LocalVector<int16_t> padded;
		padded.resize(VoxelChunk::PADDED * VoxelChunk::PADDED * VoxelChunk::PADDED);
		field.copy_padded(in_chunk, padded.ptr());
		return mesher.build(padded.ptr(), in_voxel_size, in_skirt, in_style);
	}
};

static VoxelMeshStyle flat_style() {
	VoxelMeshStyle style;
	style.flat = true;
	return style;
}

static VoxelMeshStyle jitter_style(float in_jitter, const Vector3i &in_chunk) {
	VoxelMeshStyle style;
	style.jitter = in_jitter;
	style.cell_origin = in_chunk * S;
	return style;
}

TEST_CASE("[Voxel] Flattening a quad gives six vertices that face the way the quad faces") {
	const VoxelMesher::Output quad = make_quad();
	VoxelMesher::Output flat;
	VoxelMesher::flatten(quad, flat);
	REQUIRE_EQ(flat.vertices.size(), 6u);
	REQUIRE_EQ(flat.normals.size(), 6u);
	REQUIRE_EQ(flat.indices.size(), 6u);
	CHECK_EQ(flat.surface_index_count, 6u);
	for (uint32_t i = 0; i < 6; i++) {
		CHECK_EQ(flat.indices[i], int32_t(i));
		CHECK(flat.vertices[i].is_equal_approx(quad.vertices[quad.indices[i]]));
		CHECK(flat.normals[i].is_equal_approx(Vector3(0, 1, 0)));
	}
}

TEST_CASE("[Voxel] Flattening an empty mesh leaves it empty") {
	VoxelMesher::Output flat = make_quad();
	VoxelMesher::flatten(VoxelMesher::Output(), flat);
	CHECK_EQ(flat.vertices.size(), 0u);
	CHECK_EQ(flat.normals.size(), 0u);
	CHECK_EQ(flat.indices.size(), 0u);
	CHECK_EQ(flat.surface_index_count, 0u);
}

TEST_CASE("[Voxel] A triangle with no area keeps the normal of its first vertex") {
	VoxelMesher::Output line;
	line.vertices.push_back(Vector3(0, 0, 0));
	line.vertices.push_back(Vector3(1, 0, 0));
	line.vertices.push_back(Vector3(2, 0, 0));
	line.normals.push_back(Vector3(0, 0, 1));
	line.normals.push_back(Vector3(0, 1, 0));
	line.normals.push_back(Vector3(1, 0, 0));
	for (const int32_t index : { 0, 1, 2 }) {
		line.indices.push_back(index);
	}
	VoxelMesher::Output flat;
	VoxelMesher::flatten(line, flat);
	REQUIRE_EQ(flat.normals.size(), 3u);
	for (const Vector3 &normal : flat.normals) {
		CHECK(normal.is_equal_approx(Vector3(0, 0, 1)));
	}
}

TEST_CASE("[Voxel] Flattening twice into the same buffer starts from empty each time") {
	const VoxelMesher::Output quad = make_quad();
	VoxelMesher::Output flat;
	VoxelMesher::flatten(quad, flat);
	VoxelMesher::flatten(quad, flat);
	CHECK_EQ(flat.vertices.size(), 6u);
	CHECK_EQ(flat.indices.size(), 6u);
}

TEST_CASE("[Voxel] A flat ball has a vertex for each corner and faces that look out") {
	BallField ball;
	const VoxelMesher::Output smooth = ball.mesh(Vector3i(0, 0, 0), 1.0f, 0.0f, VoxelMeshStyle());
	const uint32_t smooth_count = smooth.indices.size();
	REQUIRE_GT(smooth_count, 0u);
	const VoxelMesher::Output &flat = ball.mesh(Vector3i(0, 0, 0), 1.0f, 0.0f, flat_style());
	REQUIRE_EQ(flat.vertices.size(), smooth_count);
	REQUIRE_EQ(flat.indices.size(), smooth_count);
	CHECK_EQ(flat.surface_index_count, smooth_count);
	for (uint32_t i = 0; i < smooth_count; i += 3) {
		const Vector3 normal = flat.normals[i];
		CHECK(normal.length() == doctest::Approx(1.0f));
		CHECK_EQ(flat.normals[i + 1], normal);
		CHECK_EQ(flat.normals[i + 2], normal);
		CHECK(Math::abs(normal.dot(flat.vertices[i + 1] - flat.vertices[i])) < 1e-4f);
		CHECK(Math::abs(normal.dot(flat.vertices[i + 2] - flat.vertices[i])) < 1e-4f);
		const Vector3 smooth_normal = smooth.normals[smooth.indices[i]] + smooth.normals[smooth.indices[i + 1]] + smooth.normals[smooth.indices[i + 2]];
		CHECK_GT(normal.dot(smooth_normal), 0.0f);
		for (uint32_t k = 0; k < 3; k++) {
			CHECK(flat.vertices[i + k].is_equal_approx(smooth.vertices[smooth.indices[i + k]]));
		}
	}
}

TEST_CASE("[Voxel] A flat skirt leaves the surface count alone and a smooth build after it is the same as before") {
	BallField ball;
	const VoxelMesher::Output first = ball.mesh(Vector3i(0, 0, 0), 1.0f, 2.0f, VoxelMeshStyle());
	const VoxelMesher::Output &flat = ball.mesh(Vector3i(0, 0, 0), 1.0f, 2.0f, flat_style());
	CHECK_EQ(flat.surface_index_count, first.surface_index_count);
	CHECK_GT(first.indices.size(), first.surface_index_count);
	CHECK_EQ(flat.vertices.size(), flat.indices.size());
	CHECK_EQ(flat.indices.size(), first.indices.size());
	const VoxelMesher::Output &again = ball.mesh(Vector3i(0, 0, 0), 1.0f, 2.0f, VoxelMeshStyle());
	REQUIRE_EQ(again.vertices.size(), first.vertices.size());
	REQUIRE_EQ(again.indices.size(), first.indices.size());
	CHECK_EQ(memcmp(again.vertices.ptr(), first.vertices.ptr(), first.vertices.size() * sizeof(Vector3)), 0);
	CHECK_EQ(memcmp(again.indices.ptr(), first.indices.ptr(), first.indices.size() * sizeof(int32_t)), 0);
}

TEST_CASE("[Voxel] The jitter of a cell is the same each time and lies in half a voxel") {
	Vector3 sum;
	const int count = 20;
	for (int x = -count; x < count; x++) {
		const Vector3i cell(x, x * 3 - 7, -x * 5);
		const Vector3 offset = VoxelMesher::jitter_offset(cell);
		CHECK_EQ(offset, VoxelMesher::jitter_offset(cell));
		for (int axis = 0; axis < 3; axis++) {
			CHECK_GE(offset[axis], -0.5f);
			CHECK_LT(offset[axis], 0.5f);
		}
		sum += offset;
	}
	// The offsets are spread around zero, so their mean is near it.
	CHECK((sum / float(count * 2)).length() < 0.2f);
	CHECK_NE(VoxelMesher::jitter_offset(Vector3i(1, 2, 3)), VoxelMesher::jitter_offset(Vector3i(3, 2, 1)));
	CHECK_NE(VoxelMesher::jitter_offset(Vector3i(0, 0, 0)).x, VoxelMesher::jitter_offset(Vector3i(0, 0, 0)).y);
}

TEST_CASE("[Voxel] No jitter gives the same bytes as a mesh with no style") {
	BallField ball;
	const VoxelMesher::Output plain = ball.mesh(Vector3i(0, 0, 0), 1.0f, 2.0f, VoxelMeshStyle());
	const VoxelMesher::Output &same = ball.mesh(Vector3i(0, 0, 0), 1.0f, 2.0f, jitter_style(0.0f, Vector3i(7, 8, 9)));
	REQUIRE_GT(plain.vertices.size(), 0u);
	REQUIRE_EQ(same.vertices.size(), plain.vertices.size());
	CHECK_EQ(memcmp(same.vertices.ptr(), plain.vertices.ptr(), plain.vertices.size() * sizeof(Vector3)), 0);
	CHECK_EQ(memcmp(same.normals.ptr(), plain.normals.ptr(), plain.normals.size() * sizeof(Vector3)), 0);
	CHECK_EQ(memcmp(same.indices.ptr(), plain.indices.ptr(), plain.indices.size() * sizeof(int32_t)), 0);
}

TEST_CASE("[Voxel] A jittered vertex moves by at most the jitter times the voxel size") {
	BallField ball;
	const float voxel = 2.0f;
	const float jitter = 0.5f;
	const VoxelMesher::Output plain = ball.mesh(Vector3i(0, 0, 0), voxel, 0.0f, VoxelMeshStyle());
	const VoxelMesher::Output &moved = ball.mesh(Vector3i(0, 0, 0), voxel, 0.0f, jitter_style(jitter, Vector3i(0, 0, 0)));
	REQUIRE_EQ(moved.vertices.size(), plain.vertices.size());
	REQUIRE_EQ(moved.indices.size(), plain.indices.size());
	CHECK_EQ(memcmp(moved.indices.ptr(), plain.indices.ptr(), plain.indices.size() * sizeof(int32_t)), 0);
	int changed = 0;
	for (uint32_t i = 0; i < plain.vertices.size(); i++) {
		const float distance = moved.vertices[i].distance_to(plain.vertices[i]);
		CHECK_LE(distance, jitter * voxel + 1e-4f);
		changed += distance > 1e-4f ? 1 : 0;
	}
	CHECK_GT(changed, int(plain.vertices.size() / 2));
}

// The world positions of the vertices whose unmoved position is in the cells from x to x + 1.
static Vector<Vector3> world_vertices_in_cell_column(const VoxelMesher::Output &in_moved, const VoxelMesher::Output &in_unmoved, const Vector3i &in_chunk, float in_x_arg) {
	Vector<Vector3> found;
	const Vector3 origin = Vector3(in_chunk) * S;
	for (uint32_t i = 0; i < in_unmoved.vertices.size(); i++) {
		const float x = origin.x + in_unmoved.vertices[i].x;
		if (x >= in_x_arg && x < in_x_arg + 1.0f) {
			found.push_back(origin + in_moved.vertices[i]);
		}
	}
	return found;
}

TEST_CASE("[Voxel] Two chunks that share a cell agree on where its vertices go") {
	BallField ball;
	const Vector3i left(0, 0, 0);
	const Vector3i right(1, 0, 0);
	const VoxelMesher::Output plain_left = ball.mesh(left, 1.0f, 0.0f, VoxelMeshStyle());
	const VoxelMesher::Output plain_right = ball.mesh(right, 1.0f, 0.0f, VoxelMeshStyle());
	const VoxelMesher::Output moved_left = ball.mesh(left, 1.0f, 0.0f, jitter_style(0.8f, left));
	const VoxelMesher::Output moved_right = ball.mesh(right, 1.0f, 0.0f, jitter_style(0.8f, right));
	// The cells at x from 15 to 16 are the last of the left chunk and the first of the right.
	// The right chunk's first cell is local cell -1, so its unmoved vertices start at x = -1.
	const Vector<Vector3> from_left = world_vertices_in_cell_column(moved_left, plain_left, left, S - 1);
	const Vector<Vector3> from_right = world_vertices_in_cell_column(moved_right, plain_right, right, S - 1);
	REQUIRE_GT(from_left.size(), 0);
	REQUIRE_EQ(from_left.size(), from_right.size());
	for (const Vector3 &position : from_left) {
		bool matched = false;
		for (const Vector3 &other : from_right) {
			matched = matched || position.is_equal_approx(other);
		}
		CHECK_MESSAGE(matched, "a shared vertex differs between the chunks");
	}
}

TEST_CASE("[Voxel] A chunk below zero jitters inside the bound too") {
	BallField ball(Vector3(-8, -8, -8));
	const Vector3i below(-1, -1, -1);
	const VoxelMesher::Output plain = ball.mesh(below, 1.0f, 0.0f, VoxelMeshStyle());
	const VoxelMesher::Output &moved = ball.mesh(below, 1.0f, 0.0f, jitter_style(1.0f, below));
	REQUIRE_GT(plain.vertices.size(), 0u);
	REQUIRE_EQ(moved.vertices.size(), plain.vertices.size());
	int changed = 0;
	for (uint32_t i = 0; i < plain.vertices.size(); i++) {
		const float distance = moved.vertices[i].distance_to(plain.vertices[i]);
		CHECK_LE(distance, 1.0f + 1e-4f);
		changed += distance > 1e-4f ? 1 : 0;
	}
	CHECK_GT(changed, 0);
}

} // namespace TestVoxelFlat
