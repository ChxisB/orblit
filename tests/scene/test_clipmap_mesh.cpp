/**************************************************************************/
/*  test_clipmap_mesh.cpp                                                 */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_clipmap_mesh)

#ifndef SPATIAL_DISABLED

#include "core/math/random_number_generator.h"
#include "core/math/vector2.h"
#include "core/math/vector2i.h"
#include "scene/resources/spatial/clipmap_mesh.h"

namespace TestClipmapMesh {

// Mirrors clipmap_place() in SHADER_FUNCTIONS. Change both together.
static Vector2 place(const Vector2i &in_index, int in_level, const Vector2 &in_camera, float in_spacing) {
	const float cell = in_spacing * float(1 << in_level);
	const Vector2 center = (in_camera / (2.0f * cell)).floor() * 2.0f * cell;
	Vector2 shift;
	if (in_level > 0 && MAX(Math::abs(in_index.x), Math::abs(in_index.y)) == ClipmapMesh::CELLS / 4) {
		shift = ((in_camera / cell).floor() * cell - center) / cell;
		shift = Vector2(Math::round(shift.x), Math::round(shift.y));
	}
	return center + (Vector2(in_index) + shift) * cell;
}

static Vector2 corner(const ClipmapMesh::Mesh &in_mesh, int in_index, const Vector2 &in_camera, float in_spacing) {
	const Vector3 vertex = in_mesh.vertices[in_mesh.indices[in_index]];
	return place(Vector2i(int(vertex.x), int(vertex.z)), int(vertex.y), in_camera, in_spacing);
}

// Twice the signed area. Positive is the front face, the one the renderer keeps.
static float area(const Vector2 &in_a_arg, const Vector2 &in_b_arg, const Vector2 &in_c) {
	return (in_b_arg - in_a_arg).cross(in_c - in_a_arg);
}

TEST_CASE("[ClipmapMesh] The mesh has the expected counts and every index is in range") {
	const ClipmapMesh::Mesh mesh = ClipmapMesh::build();
	const int cells = ClipmapMesh::CELLS;
	const int ring_cells = cells * cells - (cells / 2) * (cells / 2);
	const int ring_vertices = (cells + 1) * (cells + 1) - (cells / 2 - 1) * (cells / 2 - 1);
	CHECK(mesh.indices.size() == (cells * cells + (ClipmapMesh::LEVELS - 1) * ring_cells) * 6);
	CHECK(mesh.vertices.size() == (cells + 1) * (cells + 1) + (ClipmapMesh::LEVELS - 1) * ring_vertices);
	for (const int index : mesh.indices) {
		CHECK((index >= 0 && index < mesh.vertices.size()));
	}
	for (const Vector3 &vertex : mesh.vertices) {
		CHECK((vertex.y >= 0 && vertex.y < ClipmapMesh::LEVELS));
		CHECK((Math::abs(vertex.x) <= cells / 2 && Math::abs(vertex.z) <= cells / 2));
	}
}

static int count_covering(const ClipmapMesh::Mesh &in_mesh, const Vector2 &in_camera, float in_spacing, const Vector2 &in_point) {
	int covering = 0;
	for (int i = 0; i < in_mesh.indices.size(); i += 3) {
		const Vector2 a = corner(in_mesh, i, in_camera, in_spacing);
		const Vector2 b = corner(in_mesh, i + 1, in_camera, in_spacing);
		const Vector2 c = corner(in_mesh, i + 2, in_camera, in_spacing);
		if (area(a, b, c) <= 0.0f) {
			continue;
		}
		if (area(a, b, in_point) > 0.0f && area(b, c, in_point) > 0.0f && area(c, a, in_point) > 0.0f) {
			covering++;
		}
	}
	return covering;
}

TEST_CASE("[ClipmapMesh] Every point near the camera lies in exactly one front facing triangle") {
	const ClipmapMesh::Mesh mesh = ClipmapMesh::build();
	Ref<RandomNumberGenerator> random;
	random.instantiate();
	random->set_seed(7);
	// Each pair puts the camera in a different quarter of the lattice cell, so
	// the inner edge of every ring takes each of the four shifts.
	const Vector2 cameras[] = { Vector2(0.3f, 0.3f), Vector2(1.2f, 0.3f), Vector2(0.3f, 1.2f), Vector2(1.7f, 1.7f), Vector2(-5.3f, 7.9f), Vector2(123.4f, -77.7f), Vector2(7.25f, 3.75f), Vector2(-1000.5f, 250.25f) };
	for (const float spacing : { 1.0f, 0.5f }) {
		for (const Vector2 &camera : cameras) {
			for (int n = 0; n < 120; n++) {
				const float reach = n < 100 ? 300.0f * spacing : 3000.0f * spacing;
				const Vector2 point = camera + Vector2(random->randf_range(-reach, reach), random->randf_range(-reach, reach));
				CHECK_MESSAGE(count_covering(mesh, camera, spacing, point) == 1, "camera ", camera, " point ", point);
			}
		}
	}
}

TEST_CASE("[ClipmapMesh] Only the hole corner of a ring points backwards, once for each ring") {
	const ClipmapMesh::Mesh mesh = ClipmapMesh::build();
	// The hole corner of a ring can move onto the opposite corner of its own
	// cell. The flipped triangle then repeats its neighbor and culling hides
	// it. This camera gives every ring the shift of one cell in both axes.
	const Vector2 camera(254.5f, 254.5f);
	int flipped = 0;
	for (int i = 0; i < mesh.indices.size(); i += 3) {
		const Vector2 a = corner(mesh, i, camera, 1.0f);
		const Vector2 b = corner(mesh, i + 1, camera, 1.0f);
		const Vector2 c = corner(mesh, i + 2, camera, 1.0f);
		if (area(a, b, c) < 0.0f) {
			flipped++;
		}
	}
	CHECK(flipped == ClipmapMesh::LEVELS - 1);
}

} // namespace TestClipmapMesh

#endif // SPATIAL_DISABLED
