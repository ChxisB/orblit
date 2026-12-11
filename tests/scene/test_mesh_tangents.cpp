/**************************************************************************/
/*  test_mesh_tangents.cpp                                                */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_mesh_tangents)

#include "core/containers/local_vector.h"
#include "core/math/math_funcs.h"
#include "core/math/vector2.h"
#include "core/math/vector3.h"
#include "core/os/os.h"
#include "scene/resources/mesh_tools.h"

namespace TestMeshTangents {

using MeshTools::TangentVertex;

struct TangentMesh final {
	LocalVector<uint32_t> indices;
	LocalVector<TangentVertex> vertices;
};

// A braced list of indices would also match the span of a pointer and a length.
LocalVector<uint32_t> make_indices(std::initializer_list<uint32_t> in_indices_arg) {
	return LocalVector<uint32_t>(in_indices_arg);
}

TangentVertex make_vertex(const Vector3 &in_position, const Vector3 &in_normal, const Vector2 &in_uv) {
	TangentVertex vertex;
	for (int axis = 0; axis < 3; axis++) {
		vertex.position[axis] = in_position[axis];
		vertex.normal[axis] = in_normal[axis];
	}
	vertex.uv[0] = in_uv.x;
	vertex.uv[1] = in_uv.y;
	return vertex;
}

Vector3 get_normal(const TangentVertex &in_vertex) {
	return Vector3(in_vertex.normal[0], in_vertex.normal[1], in_vertex.normal[2]);
}

// A UV sphere with U running round it. Over the half past U of 0.5 it runs the other way when in_mirror_half is set.
// The seam and the poles repeat positions with different UVs.
TangentMesh make_sphere(uint32_t in_rings, uint32_t in_segments, bool in_mirror_half = false) {
	TangentMesh mesh;
	for (uint32_t ring = 0; ring <= in_rings; ring++) {
		for (uint32_t segment = 0; segment <= in_segments; segment++) {
			const double theta = Math::PI * ring / in_rings;
			const double phi = Math::TAU * (segment % in_segments) / in_segments;
			Vector3 position(Math::sin(theta) * Math::cos(phi), Math::cos(theta), Math::sin(theta) * Math::sin(phi));
			if (ring == 0 || ring == in_rings) {
				position = Vector3(0, ring == 0 ? 1 : -1, 0);
			}
			float u = float(segment) / in_segments;
			if (in_mirror_half && u > 0.5f) {
				u = 1.5f - u;
			}
			mesh.vertices.push_back(make_vertex(position, position, Vector2(u, float(ring) / in_rings)));
		}
	}
	const uint32_t row = in_segments + 1;
	for (uint32_t ring = 0; ring < in_rings; ring++) {
		for (uint32_t segment = 0; segment < in_segments; segment++) {
			const uint32_t corner = ring * row + segment;
			const uint32_t corners[6] = { corner, corner + row, corner + 1, corner + 1, corner + row, corner + row + 1 };
			for (const uint32_t index : corners) {
				mesh.indices.push_back(index);
			}
		}
	}
	return mesh;
}

// The corners of the mesh in order, each with its own vertex.
TangentMesh get_unindexed(const TangentMesh &in_mesh) {
	TangentMesh mesh;
	for (const uint32_t index : in_mesh.indices) {
		mesh.indices.push_back(mesh.vertices.size());
		mesh.vertices.push_back(in_mesh.vertices[index]);
	}
	return mesh;
}

// One triangle in the plane of the first two axes, facing +Z.
TangentMesh make_triangle(const Vector2 &in_uv_a, const Vector2 &in_uv_b, const Vector2 &in_uv_c) {
	TangentMesh mesh;
	const Vector3 normal(0, 0, 1);
	mesh.vertices.push_back(make_vertex(Vector3(0, 0, 0), normal, in_uv_a));
	mesh.vertices.push_back(make_vertex(Vector3(1, 0, 0), normal, in_uv_b));
	mesh.vertices.push_back(make_vertex(Vector3(0, 1, 0), normal, in_uv_c));
	mesh.indices = make_indices({ 0, 1, 2 });
	return mesh;
}

LocalVector<float> get_tangents(const TangentMesh &in_mesh) {
	LocalVector<float> tangents;
	tangents.resize(in_mesh.indices.size() * 4);
	MeshTools::generate_tangents(tangents.ptr(), in_mesh.indices, in_mesh.vertices);
	return tangents;
}

Vector3 get_tangent(const LocalVector<float> &in_tangents_arg, uint32_t in_corner) {
	return Vector3(in_tangents_arg[in_corner * 4], in_tangents_arg[in_corner * 4 + 1], in_tangents_arg[in_corner * 4 + 2]);
}

float get_w(const LocalVector<float> &in_tangents_arg, uint32_t in_corner) {
	return in_tangents_arg[in_corner * 4 + 3];
}

bool is_close(const Vector3 &in_a_arg, const Vector3 &in_b_arg) {
	return (in_a_arg - in_b_arg).length() < 1e-4;
}

// Whether every corner has a unit tangent across its normal and a w of 1 or -1.
bool are_tangents_valid(const TangentMesh &in_mesh, const LocalVector<float> &in_tangents_arg) {
	for (uint32_t corner = 0; corner < in_mesh.indices.size(); corner++) {
		const Vector3 tangent = get_tangent(in_tangents_arg, corner);
		const Vector3 normal = get_normal(in_mesh.vertices[in_mesh.indices[corner]]);
		const float w = get_w(in_tangents_arg, corner);
		const bool is_valid = Math::abs(tangent.length() - 1) < 1e-4 && Math::abs(tangent.dot(normal)) < 1e-4 && (w == 1.0f || w == -1.0f);
		if (!is_valid) {
			return false;
		}
	}
	return true;
}

TEST_CASE("[MeshTangents] Every corner gets a unit tangent across its normal") {
	for (const bool is_mirrored : { false, true }) {
		const TangentMesh mesh = make_sphere(12, 24, is_mirrored);
		CHECK(are_tangents_valid(mesh, get_tangents(mesh)));
	}
}

TEST_CASE("[MeshTangents] A face keeps the tangent along U and w says whether the UVs turn it over") {
	struct Expected final {
		Vector2 uv_a, uv_b, uv_c;
		Vector3 tangent;
		float w;
	};
	const Expected cases[] = {
		{ Vector2(0, 0), Vector2(1, 0), Vector2(0, 1), Vector3(1, 0, 0), 1 },
		// U grows toward -X, which flips the bitangent.
		{ Vector2(1, 0), Vector2(0, 0), Vector2(1, 1), Vector3(-1, 0, 0), -1 },
		// U grows toward +Y and V toward +X.
		{ Vector2(0, 0), Vector2(0, 1), Vector2(1, 0), Vector3(0, 1, 0), -1 },
		// The size of the UVs does not change the tangent.
		{ Vector2(0, 0), Vector2(4, 0), Vector2(0, 4), Vector3(1, 0, 0), 1 },
	};
	for (const Expected &expected : cases) {
		const LocalVector<float> tangents = get_tangents(make_triangle(expected.uv_a, expected.uv_b, expected.uv_c));
		for (uint32_t corner = 0; corner < 3; corner++) {
			CHECK(is_close(get_tangent(tangents, corner), expected.tangent));
			CHECK(get_w(tangents, corner) == expected.w);
		}
	}
}

// Two faces meet at the origin, where both have the same position, normal and UV.
// The second is turned over in UV space, and its corners lie on the other side of the origin.
TEST_CASE("[MeshTangents] Faces that turn the other way in UV space keep their own tangent at a shared vertex") {
	TangentMesh mesh;
	const Vector3 normal(0, 0, 1);
	mesh.vertices.push_back(make_vertex(Vector3(0, 0, 0), normal, Vector2(0, 0)));
	mesh.vertices.push_back(make_vertex(Vector3(1, 0, 0), normal, Vector2(1, 0)));
	mesh.vertices.push_back(make_vertex(Vector3(0, 1, 0), normal, Vector2(0, 1)));
	mesh.vertices.push_back(make_vertex(Vector3(-1, 0, 0), normal, Vector2(0, 1)));
	mesh.vertices.push_back(make_vertex(Vector3(0, -1, 0), normal, Vector2(1, 0)));
	mesh.indices = make_indices({ 0, 1, 2, 0, 3, 4 });
	const LocalVector<float> tangents = get_tangents(mesh);
	CHECK(is_close(get_tangent(tangents, 0), Vector3(1, 0, 0)));
	CHECK(get_w(tangents, 0) == 1);
	CHECK(is_close(get_tangent(tangents, 3), Vector3(0, -1, 0)));
	CHECK(get_w(tangents, 3) == -1);
}

TEST_CASE("[MeshTangents] Faces that turn the same way share the sum of their tangents at a vertex") {
	// Both faces have a right angle at the origin, with U along +X on the first and +Y on the second.
	TangentMesh mesh;
	const Vector3 normal(0, 0, 1);
	mesh.vertices.push_back(make_vertex(Vector3(0, 0, 0), normal, Vector2(0, 0)));
	mesh.vertices.push_back(make_vertex(Vector3(1, 0, 0), normal, Vector2(1, 0)));
	mesh.vertices.push_back(make_vertex(Vector3(0, 1, 0), normal, Vector2(0, 1)));
	mesh.vertices.push_back(make_vertex(Vector3(0, 1, 0), normal, Vector2(1, 0)));
	mesh.vertices.push_back(make_vertex(Vector3(-1, 0, 0), normal, Vector2(0, 1)));
	mesh.indices = make_indices({ 0, 1, 2, 0, 3, 4 });
	const LocalVector<float> tangents = get_tangents(mesh);
	const Vector3 expected = Vector3(1, 1, 0).normalized();
	CHECK(is_close(get_tangent(tangents, 0), expected));
	CHECK(is_close(get_tangent(tangents, 3), expected));
	CHECK(get_w(tangents, 0) == 1);
	CHECK(get_w(tangents, 3) == 1);
}

TEST_CASE("[MeshTangents] A face with no tangent of its own still gets a unit tangent across its normal") {
	const Vector3 normal(0, 0, 1);
	TangentMesh no_uv_area = make_triangle(Vector2(0.5, 0.5), Vector2(0.5, 0.5), Vector2(0.5, 0.5));
	TangentMesh uv_line = make_triangle(Vector2(0, 0), Vector2(1, 1), Vector2(2, 2));
	TangentMesh no_area;
	no_area.vertices.push_back(make_vertex(Vector3(0, 0, 0), normal, Vector2(0, 0)));
	no_area.vertices.push_back(make_vertex(Vector3(1, 0, 0), normal, Vector2(1, 0)));
	no_area.vertices.push_back(make_vertex(Vector3(2, 0, 0), normal, Vector2(0, 1)));
	no_area.indices = make_indices({ 0, 1, 2 });
	// The only tangent the UVs give is along the normal.
	TangentMesh along_normal = make_triangle(Vector2(0, 0), Vector2(1, 0), Vector2(0, 1));
	for (TangentVertex &vertex : along_normal.vertices) {
		vertex.normal[0] = 1;
		vertex.normal[1] = 0;
		vertex.normal[2] = 0;
	}
	for (const TangentMesh *mesh : { &no_uv_area, &uv_line, &no_area, &along_normal }) {
		CHECK(are_tangents_valid(*mesh, get_tangents(*mesh)));
	}
}

TEST_CASE("[MeshTangents] Unindexed vertices give the tangents of the indexed ones") {
	for (const bool is_mirrored : { false, true }) {
		const TangentMesh indexed = make_sphere(12, 24, is_mirrored);
		const TangentMesh unindexed = get_unindexed(indexed);
		const LocalVector<float> expected = get_tangents(indexed);
		LocalVector<float> tangents;
		tangents.resize(unindexed.vertices.size() * 4);
		MeshTools::generate_tangents(tangents.ptr(), unindexed.vertices);
		REQUIRE(tangents.size() == expected.size());
		bool same = true;
		for (uint32_t i = 0; i < tangents.size(); i++) {
			same = same && Math::abs(tangents[i] - expected[i]) < 1e-6;
		}
		CHECK(same);
	}
}

// The mean angle in degrees between the tangent of each corner and the way U runs round the sphere, in either direction.
// Corners near a pole are left out, as U has no direction there.
double get_mean_angle_off_sphere_tangent(const TangentMesh &in_mesh, const LocalVector<float> &in_tangents_arg) {
	double total = 0.0;
	uint32_t counted = 0;
	for (uint32_t corner = 0; corner < in_mesh.indices.size(); corner++) {
		const Vector3 position(in_mesh.vertices[in_mesh.indices[corner]].position[0], 0, in_mesh.vertices[in_mesh.indices[corner]].position[2]);
		const double ring_radius = position.length();
		if (ring_radius < 0.2) {
			continue;
		}
		const Vector3 round_the_sphere = Vector3(-position.z, 0, position.x) / ring_radius;
		const double cosine = Math::abs(get_tangent(in_tangents_arg, corner).dot(round_the_sphere));
		total += Math::rad_to_deg(Math::acos(MIN(cosine, 1.0)));
		counted++;
	}
	return total / counted;
}

// The mean angles of the third-party generator in its MikkTSpace mode on these two spheres, 0.1932 and 0.3807 degrees, plus 1%.
// Its default mode, which the engine called, is at 0.6128 and 0.7821.
TEST_CASE("[MeshTangents] Tangents stay as close to the direction of U as the third-party ones") {
	const TangentMesh sphere = make_sphere(12, 24);
	CHECK(get_mean_angle_off_sphere_tangent(sphere, get_tangents(sphere)) <= 0.1951);
	const TangentMesh mirrored = make_sphere(12, 24, true);
	CHECK(get_mean_angle_off_sphere_tangent(mirrored, get_tangents(mirrored)) <= 0.3845);
}

TEST_CASE("[MeshTangents] The w of a corner says which way the UVs turn its face") {
	const TangentMesh mesh = make_sphere(12, 24, true);
	const LocalVector<float> tangents = get_tangents(mesh);
	uint32_t kept_count = 0;
	uint32_t turned_over_count = 0;
	bool is_right = true;
	for (uint32_t face = 0; face < mesh.indices.size() / 3; face++) {
		const TangentVertex *corners[3] = { &mesh.vertices[mesh.indices[face * 3]], &mesh.vertices[mesh.indices[face * 3 + 1]], &mesh.vertices[mesh.indices[face * 3 + 2]] };
		// Faces at a pole collapse to a line, where no tangent comes from the face.
		if (Math::abs(corners[0]->position[1]) > 0.9f || Math::abs(corners[1]->position[1]) > 0.9f || Math::abs(corners[2]->position[1]) > 0.9f) {
			continue;
		}
		const float area = (corners[1]->uv[0] - corners[0]->uv[0]) * (corners[2]->uv[1] - corners[0]->uv[1]) - (corners[2]->uv[0] - corners[0]->uv[0]) * (corners[1]->uv[1] - corners[0]->uv[1]);
		kept_count += area > 0.0f ? 1 : 0;
		turned_over_count += area < 0.0f ? 1 : 0;
		for (uint32_t corner = face * 3; corner < face * 3 + 3; corner++) {
			is_right = is_right && get_w(tangents, corner) == (area > 0.0f ? 1.0f : -1.0f);
		}
	}
	CHECK(is_right);
	CHECK(kept_count > 0);
	CHECK(turned_over_count > 0);
}

TEST_CASE("[MeshTangents] Bad input is refused and nothing is written") {
	TangentMesh mesh = make_triangle(Vector2(0, 0), Vector2(1, 0), Vector2(0, 1));
	float tangents[8];
	for (float &value : tangents) {
		value = 7.0f;
	}
	MUTE_ERROR_PRINTING;
	// An index past the last vertex.
	mesh.indices = make_indices({ 0, 1, 3 });
	MeshTools::generate_tangents(tangents, mesh.indices, mesh.vertices);
	// Two indices, which are not a triangle.
	mesh.indices = make_indices({ 0, 1 });
	MeshTools::generate_tangents(tangents, mesh.indices, mesh.vertices);
	UNMUTE_ERROR_PRINTING;
	bool untouched = true;
	for (const float value : tangents) {
		untouched = untouched && value == 7.0f;
	}
	CHECK(untouched);
}

TEST_CASE("[MeshTangents] No faces give no tangents") {
	const TangentMesh mesh = make_triangle(Vector2(0, 0), Vector2(1, 0), Vector2(0, 1));
	MeshTools::generate_tangents(nullptr, Span<uint32_t>(), mesh.vertices);
	MeshTools::generate_tangents(nullptr, Span<uint32_t>(), Span<TangentVertex>());
	MeshTools::generate_tangents(nullptr, Span<TangentVertex>());
}

// Runs in_run in_repeats times, three rounds, and returns the fastest round in microseconds.
template <typename F>
uint64_t time_fastest(uint32_t in_repeats, F in_run) {
	uint64_t fastest = UINT64_MAX;
	for (int round = 0; round < 3; round++) {
		const uint64_t start = OS::get_singleton()->get_ticks_usec();
		for (uint32_t i = 0; i < in_repeats; i++) {
			in_run();
		}
		fastest = MIN(fastest, OS::get_singleton()->get_ticks_usec() - start);
	}
	return fastest;
}

void bench_tangents(const char *in_name_arg, const TangentMesh &in_mesh, uint32_t in_repeats) {
	LocalVector<float> tangents;
	tangents.resize(in_mesh.indices.size() * 4);
	const bool is_indexed = in_mesh.vertices.size() != in_mesh.indices.size();
	const uint64_t elapsed = time_fastest(in_repeats, [&]() {
		if (is_indexed) {
			MeshTools::generate_tangents(tangents.ptr(), in_mesh.indices, in_mesh.vertices);
		} else {
			MeshTools::generate_tangents(tangents.ptr(), in_mesh.vertices);
		}
	});
	print_line(vformat("%s, %d triangles, %d runs: %.2f ms", in_name_arg, in_mesh.indices.size() / 3, in_repeats, elapsed / 1000.0 / in_repeats));
}

TEST_CASE("[MeshTangents][Bench] Tangents" * doctest::skip()) {
	const TangentMesh sphere = make_sphere(512, 1024);
	bench_tangents("sphere", sphere, 3);
	bench_tangents("unindexed sphere", get_unindexed(sphere), 3);
	bench_tangents("small sphere", make_sphere(12, 24), 3000);
}

} // namespace TestMeshTangents
