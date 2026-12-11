/**************************************************************************/
/*  test_mesh_simplify.cpp                                                */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_mesh_simplify)

#include "core/containers/local_vector.h"
#include "core/math/math_funcs.h"
#include "core/os/os.h"
#include "scene/resources/mesh_tools.h"

#include <cmath>
#include <cstring>
#include <memory>

namespace TestMeshSimplify {

using MeshTools::MeshSimplifier;
using MeshTools::SimplifyMesh;
using MeshTools::SimplifyTarget;

struct Point final {
	double x = 0.0;
	double y = 0.0;
	double z = 0.0;
};

Point operator-(const Point &in_a_arg, const Point &in_b_arg) {
	return { in_a_arg.x - in_b_arg.x, in_a_arg.y - in_b_arg.y, in_a_arg.z - in_b_arg.z };
}

Point operator+(const Point &in_a_arg, const Point &in_b_arg) {
	return { in_a_arg.x + in_b_arg.x, in_a_arg.y + in_b_arg.y, in_a_arg.z + in_b_arg.z };
}

Point operator*(const Point &in_a_arg, double in_scale) {
	return { in_a_arg.x * in_scale, in_a_arg.y * in_scale, in_a_arg.z * in_scale };
}

double dot(const Point &in_a_arg, const Point &in_b_arg) {
	return in_a_arg.x * in_b_arg.x + in_a_arg.y * in_b_arg.y + in_a_arg.z * in_b_arg.z;
}

Point cross(const Point &in_a_arg, const Point &in_b_arg) {
	return { in_a_arg.y * in_b_arg.z - in_a_arg.z * in_b_arg.y, in_a_arg.z * in_b_arg.x - in_a_arg.x * in_b_arg.z, in_a_arg.x * in_b_arg.y - in_a_arg.y * in_b_arg.x };
}

struct Mesh final {
	LocalVector<float> positions;
	LocalVector<float> normals;
	// Two floats for each vertex.
	LocalVector<float> uvs;
	LocalVector<uint32_t> indices;

	uint32_t get_vertex_count() const { return positions.size() / 3; }

	void add_vertex(const Point &in_position, const Point &in_normal, double in_u_arg = 0.0, double in_v_arg = 0.0) {
		const double length = std::sqrt(dot(in_normal, in_normal));
		const Point normal = in_normal * (1.0 / length);
		const double position_values[3] = { in_position.x, in_position.y, in_position.z };
		const double normal_values[3] = { normal.x, normal.y, normal.z };
		for (int i = 0; i < 3; i++) {
			positions.push_back(float(position_values[i]));
			normals.push_back(float(normal_values[i]));
		}
		uvs.push_back(float(in_u_arg));
		uvs.push_back(float(in_v_arg));
	}

	void add_triangle(uint32_t in_a_arg, uint32_t in_b_arg, uint32_t in_c) {
		indices.push_back(in_a_arg);
		indices.push_back(in_b_arg);
		indices.push_back(in_c);
	}
};

double get_height(double in_x_arg, double in_z) {
	const double hill = Math::exp(-((in_x_arg - 0.3) * (in_x_arg - 0.3) + (in_z - 0.7) * (in_z - 0.7)) / 0.02);
	return 0.15 * Math::sin(6.0 * in_x_arg) * Math::cos(5.0 * in_z) + 0.1 * hill;
}

// Two triangles for each cell of a grid of vertices that is in_cells + 1 wide, facing up.
void add_grid_triangles(Mesh &out_mesh, uint32_t in_cells) {
	for (uint32_t row = 0; row < in_cells; row++) {
		for (uint32_t column = 0; column < in_cells; column++) {
			const uint32_t corner = row * (in_cells + 1) + column;
			out_mesh.add_triangle(corner, corner + in_cells + 1, corner + 1);
			out_mesh.add_triangle(corner + 1, corner + in_cells + 1, corner + in_cells + 2);
		}
	}
}

// A square of in_cells by in_cells that rises and falls, facing up. Its border is open.
Mesh make_sheet(uint32_t in_cells) {
	Mesh mesh;
	const double step = 1e-4;
	for (uint32_t row = 0; row <= in_cells; row++) {
		for (uint32_t column = 0; column <= in_cells; column++) {
			const double x = double(column) / in_cells;
			const double z = double(row) / in_cells;
			const double slope_x = (get_height(x + step, z) - get_height(x - step, z)) / (2.0 * step);
			const double slope_z = (get_height(x, z + step) - get_height(x, z - step)) / (2.0 * step);
			mesh.add_vertex({ x, get_height(x, z), z }, { -slope_x, 1.0, -slope_z }, x, z);
		}
	}
	add_grid_triangles(mesh, in_cells);
	return mesh;
}

// A flat square whose normals lean over inside a round patch, like a bump map would. Only the normals show the patch.
Mesh make_patch_sheet(uint32_t in_cells) {
	Mesh mesh;
	for (uint32_t row = 0; row <= in_cells; row++) {
		for (uint32_t column = 0; column <= in_cells; column++) {
			const double x = double(column) / in_cells;
			const double z = double(row) / in_cells;
			const bool in_patch = (x - 0.5) * (x - 0.5) + (z - 0.5) * (z - 0.5) < 0.04;
			mesh.add_vertex({ x, 0.0, z }, in_patch ? Point{ 0.6, 1.0, 0.0 } : Point{ 0.0, 1.0, 0.0 }, x, z);
		}
	}
	add_grid_triangles(mesh, in_cells);
	return mesh;
}

// A sphere of radius in_radius around in_center. The seam and the poles repeat positions, like an imported mesh does.
// Triangles at the poles have no area.
Mesh make_sphere(uint32_t in_rings, uint32_t in_segments, double in_radius = 1.0, double in_center = 0.0) {
	Mesh mesh;
	for (uint32_t ring = 0; ring <= in_rings; ring++) {
		for (uint32_t segment = 0; segment <= in_segments; segment++) {
			// The seam and the poles use exact values, so the vertices there share a position to the bit.
			const bool is_pole = ring == 0 || ring == in_rings;
			const double theta = Math::PI * ring / in_rings;
			const double phi = Math::TAU * (segment % in_segments) / in_segments;
			const double x = is_pole ? 0.0 : Math::sin(theta) * Math::cos(phi);
			const double y = is_pole ? (ring == 0 ? 1.0 : -1.0) : Math::cos(theta);
			const double z = is_pole ? 0.0 : Math::sin(theta) * Math::sin(phi);
			mesh.add_vertex({ in_center + in_radius * x, in_radius * y, in_radius * z }, { x, y, z }, double(segment) / in_segments, double(ring) / in_rings);
		}
	}
	const uint32_t row = in_segments + 1;
	for (uint32_t ring = 0; ring < in_rings; ring++) {
		for (uint32_t segment = 0; segment < in_segments; segment++) {
			const uint32_t corner = ring * row + segment;
			mesh.add_triangle(corner, corner + 1, corner + row);
			mesh.add_triangle(corner + 1, corner + row + 1, corner + row);
		}
	}
	return mesh;
}

// A ring of in_segments by in_sides, with a hole through it.
Mesh make_torus(uint32_t in_segments, uint32_t in_sides) {
	Mesh mesh;
	for (uint32_t side = 0; side <= in_sides; side++) {
		for (uint32_t segment = 0; segment <= in_segments; segment++) {
			const double u = Math::TAU * (segment % in_segments) / in_segments;
			const double v = Math::TAU * (side % in_sides) / in_sides;
			const double nx = Math::cos(v) * Math::cos(u);
			const double ny = Math::sin(v);
			const double nz = Math::cos(v) * Math::sin(u);
			mesh.add_vertex({ Math::cos(u) + 0.35 * nx, 0.35 * ny, Math::sin(u) + 0.35 * nz }, { nx, ny, nz });
		}
	}
	const uint32_t row = in_segments + 1;
	for (uint32_t side = 0; side < in_sides; side++) {
		for (uint32_t segment = 0; segment < in_segments; segment++) {
			const uint32_t corner = side * row + segment;
			mesh.add_triangle(corner, corner + row, corner + 1);
			mesh.add_triangle(corner + 1, corner + row, corner + row + 1);
		}
	}
	return mesh;
}

// Appends a mesh. Its triangles keep their winding.
void append(Mesh &out_mesh, const Mesh &in_other) {
	const uint32_t base = out_mesh.get_vertex_count();
	for (uint32_t i = 0; i < in_other.positions.size(); i++) {
		out_mesh.positions.push_back(in_other.positions[i]);
		out_mesh.normals.push_back(in_other.normals[i]);
	}
	for (const float uv : in_other.uvs) {
		out_mesh.uvs.push_back(uv);
	}
	for (const uint32_t index : in_other.indices) {
		out_mesh.indices.push_back(base + index);
	}
}

// Shuffles vertices and triangles with a fixed sequence, so the simplifier gets no help from the order.
Mesh get_shuffled(const Mesh &in_mesh) {
	uint32_t state = 12345;
	const auto next = [&state](uint32_t in_limit) {
		state = state * 1664525u + 1013904223u;
		return (state >> 8) % in_limit;
	};
	const uint32_t vertex_count = in_mesh.get_vertex_count();
	LocalVector<uint32_t> order;
	for (uint32_t i = 0; i < vertex_count; i++) {
		order.push_back(i);
	}
	for (uint32_t i = vertex_count - 1; i > 0; i--) {
		SWAP(order[i], order[next(i + 1)]);
	}
	// order[old] is the new place of an old vertex.
	Mesh mesh;
	mesh.positions.resize(in_mesh.positions.size());
	mesh.normals.resize(in_mesh.normals.size());
	mesh.uvs.resize(in_mesh.uvs.size());
	for (uint32_t old_index = 0; old_index < vertex_count; old_index++) {
		memcpy(&mesh.positions[order[old_index] * 3], &in_mesh.positions[old_index * 3], 3 * sizeof(float));
		memcpy(&mesh.normals[order[old_index] * 3], &in_mesh.normals[old_index * 3], 3 * sizeof(float));
		memcpy(&mesh.uvs[order[old_index] * 2], &in_mesh.uvs[old_index * 2], 2 * sizeof(float));
	}
	const uint32_t triangle_count = in_mesh.indices.size() / 3;
	LocalVector<uint32_t> triangles;
	for (uint32_t i = 0; i < triangle_count; i++) {
		triangles.push_back(i);
	}
	for (uint32_t i = triangle_count - 1; i > 0; i--) {
		SWAP(triangles[i], triangles[next(i + 1)]);
	}
	for (const uint32_t triangle : triangles) {
		mesh.add_triangle(order[in_mesh.indices[triangle * 3]], order[in_mesh.indices[triangle * 3 + 1]], order[in_mesh.indices[triangle * 3 + 2]]);
	}
	return mesh;
}

Point get_point(const LocalVector<float> &in_values_arg, uint32_t in_index) {
	return { in_values_arg[in_index * 3], in_values_arg[in_index * 3 + 1], in_values_arg[in_index * 3 + 2] };
}

// The distance from in_point to the triangle, by the closest point of the triangle's plane region.
double get_triangle_distance(const Point &in_point, const Point &in_a_arg, const Point &in_b_arg, const Point &in_c) {
	const Point ab = in_b_arg - in_a_arg;
	const Point ac = in_c - in_a_arg;
	const Point normal = cross(ab, ac);
	const double normal_squared = dot(normal, normal);
	if (normal_squared == 0.0) {
		return 1e30;
	}
	// Inside test by the three edge planes. Outside, the closest point lies on an edge.
	const Point corners[3] = { in_a_arg, in_b_arg, in_c };
	double best = 1e30;
	bool inside = true;
	for (int i = 0; i < 3; i++) {
		const Point from = corners[i];
		const Point edge = corners[(i + 1) % 3] - from;
		if (dot(cross(edge, in_point - from), normal) < 0.0) {
			inside = false;
		}
		const double along = CLAMP(dot(in_point - from, edge) / dot(edge, edge), 0.0, 1.0);
		const Point offset = in_point - (from + edge * along);
		best = MIN(best, std::sqrt(dot(offset, offset)));
	}
	if (inside) {
		return std::abs(dot(in_point - in_a_arg, normal)) / std::sqrt(normal_squared);
	}
	return best;
}

struct Quality final {
	// The largest distance from a vertex of the original to the simplified surface, in units of the mesh's extent.
	double max_distance = 0.0;
	// The mean angle in degrees between a vertex normal of the original and the normal of the closest triangle.
	double mean_normal_angle = 0.0;
	// Triangles that face away from their vertex normals.
	uint32_t flipped = 0;
	// The mean of 4 * sqrt(3) * area / the sum of squared edge lengths, which is 1 for an equilateral triangle.
	double mean_shape = 0.0;
};

Quality get_quality(const Mesh &in_original, Span<uint32_t> in_indices_arg, double in_extent) {
	Quality quality;
	const uint32_t triangle_count = in_indices_arg.size() / 3;
	double angle_sum = 0.0;
	for (uint32_t vertex = 0; vertex < in_original.get_vertex_count(); vertex++) {
		const Point point = get_point(in_original.positions, vertex);
		double best = 1e30;
		Point best_normal;
		for (uint32_t triangle = 0; triangle < triangle_count; triangle++) {
			const Point a = get_point(in_original.positions, in_indices_arg[triangle * 3]);
			const Point b = get_point(in_original.positions, in_indices_arg[triangle * 3 + 1]);
			const Point c = get_point(in_original.positions, in_indices_arg[triangle * 3 + 2]);
			const double distance = get_triangle_distance(point, a, b, c);
			if (distance < best) {
				best = distance;
				best_normal = cross(b - a, c - a);
			}
		}
		quality.max_distance = MAX(quality.max_distance, best / in_extent);
		const Point normal = get_point(in_original.normals, vertex);
		const double length = std::sqrt(dot(best_normal, best_normal));
		angle_sum += std::acos(CLAMP(dot(normal, best_normal) / length, -1.0, 1.0)) * 180.0 / Math::PI;
	}
	quality.mean_normal_angle = angle_sum / in_original.get_vertex_count();
	double shape_sum = 0.0;
	for (uint32_t triangle = 0; triangle < triangle_count; triangle++) {
		const Point a = get_point(in_original.positions, in_indices_arg[triangle * 3]);
		const Point b = get_point(in_original.positions, in_indices_arg[triangle * 3 + 1]);
		const Point c = get_point(in_original.positions, in_indices_arg[triangle * 3 + 2]);
		const Point normal = cross(b - a, c - a);
		Point average;
		for (uint32_t corner = 0; corner < 3; corner++) {
			average = average + get_point(in_original.normals, in_indices_arg[triangle * 3 + corner]);
		}
		quality.flipped += dot(normal, average) <= 0.0 ? 1 : 0;
		const double edges = dot(b - a, b - a) + dot(c - b, c - b) + dot(a - c, a - c);
		shape_sum += 4.0 * std::sqrt(3.0) * 0.5 * std::sqrt(dot(normal, normal)) / edges;
	}
	quality.mean_shape = shape_sum / triangle_count;
	return quality;
}

double get_extent(const Mesh &in_mesh) {
	return MeshTools::get_simplify_scale(in_mesh.positions.ptr(), in_mesh.get_vertex_count());
}

struct EdgeCounts final {
	// Edges that one triangle uses, as pairs of position numbers.
	LocalVector<uint64_t> open;
	uint32_t non_manifold = 0;
	// Distinct edges and the positions they join.
	uint32_t edges = 0;
	uint32_t vertices = 0;

	// The Euler characteristic: 2 for a sphere and 0 for a torus.
	int32_t get_euler(uint32_t in_triangle_count) const { return int32_t(vertices) - int32_t(edges) + int32_t(in_triangle_count); }
};

// Edges are matched by position, so a seam where two vertices share a position is not open.
EdgeCounts get_edge_counts(const Mesh &in_mesh, Span<uint32_t> in_indices_arg) {
	LocalVector<uint32_t> identity;
	for (uint32_t i = 0; i < in_mesh.get_vertex_count(); i++) {
		identity.push_back(i);
	}
	LocalVector<uint32_t> place;
	place.resize(in_mesh.get_vertex_count());
	const uint32_t unique = MeshTools::generate_vertex_remap(place.ptr(), identity, Span<uint8_t>(reinterpret_cast<const uint8_t *>(in_mesh.positions.ptr()), in_mesh.positions.size() * sizeof(float)), 3 * sizeof(float));

	LocalVector<uint8_t> used;
	used.resize_initialized(unique);
	LocalVector<uint64_t> keys;
	for (uint32_t triangle = 0; triangle < in_indices_arg.size() / 3; triangle++) {
		for (uint32_t corner = 0; corner < 3; corner++) {
			const uint32_t from = place[in_indices_arg[triangle * 3 + corner]];
			const uint32_t to = place[in_indices_arg[triangle * 3 + (corner + 1) % 3]];
			used[from] = 1;
			keys.push_back((uint64_t(MIN(from, to)) << 32) | MAX(from, to));
		}
	}
	keys.sort();
	EdgeCounts counts;
	for (uint32_t i = 0; i < keys.size();) {
		uint32_t run = 1;
		while (i + run < keys.size() && keys[i + run] == keys[i]) {
			run++;
		}
		if (run == 1) {
			counts.open.push_back(keys[i]);
		} else if (run > 2) {
			counts.non_manifold++;
		}
		counts.edges++;
		i += run;
	}
	for (const uint8_t flag : used) {
		counts.vertices += flag;
	}
	return counts;
}

bool is_valid(const Mesh &in_mesh, Span<uint32_t> in_indices_arg) {
	for (const uint32_t index : in_indices_arg) {
		if (index >= in_mesh.get_vertex_count()) {
			return false;
		}
	}
	return in_indices_arg.size() % 3 == 0;
}

template <typename T>
bool is_equal(const LocalVector<T> &in_a_arg, const LocalVector<T> &in_b_arg) {
	if (in_a_arg.size() != in_b_arg.size()) {
		return false;
	}
	for (uint32_t i = 0; i < in_a_arg.size(); i++) {
		if (in_a_arg[i] != in_b_arg[i]) {
			return false;
		}
	}
	return true;
}

struct Attributes final {
	const float *values = nullptr;
	uint32_t count = 0;
};

struct Result final {
	uint32_t index_count = 0;
	float error = 0.0f;
};

SimplifyTarget make_target(uint32_t in_index_count, float in_error_arg, uint32_t in_options = 0) {
	SimplifyTarget target;
	target.index_count = in_index_count;
	target.error = in_error_arg;
	target.options = in_options;
	return target;
}

const float UNIT_WEIGHTS[3] = { 1.0f, 1.0f, 1.0f };

SimplifyMesh make_input(const Mesh &in_mesh, const Attributes &in_attributes) {
	SimplifyMesh input;
	input.indices = in_mesh.indices;
	input.positions = in_mesh.positions.ptr();
	input.vertex_count = in_mesh.get_vertex_count();
	input.attributes = in_attributes.values;
	input.attribute_weights = Span<float>(UNIT_WEIGHTS, in_attributes.count);
	return input;
}

// Simplifies into out_indices, which ends up as long as the result.
Result simplify(const Mesh &in_mesh, const SimplifyTarget &in_target, LocalVector<uint32_t> &out_indices, const Attributes &in_attributes = Attributes()) {
	out_indices.resize(in_mesh.indices.size());
	Result result;
	result.index_count = MeshTools::simplify(out_indices.ptr(), make_input(in_mesh, in_attributes), in_target, &result.error);
	out_indices.resize(result.index_count);
	return result;
}

Attributes get_normals(const Mesh &in_mesh) {
	return { in_mesh.normals.ptr(), 3 };
}

Attributes get_uvs(const Mesh &in_mesh) {
	return { in_mesh.uvs.ptr(), 2 };
}

TEST_CASE("[MeshSimplify] A sheet reaches its target and stays close to the original") {
	const Mesh sheet = make_sheet(24);
	const double extent = get_extent(sheet);
	const uint32_t full = sheet.indices.size();
	LocalVector<uint32_t> indices;

	const Result half = simplify(sheet, make_target(full / 2, 1.0f), indices);
	CHECK_LE(half.index_count, full / 2);
	CHECK_GE(half.index_count, full / 2 - 6);
	CHECK(is_valid(sheet, indices));
	const Quality half_quality = get_quality(sheet, indices, extent);
	CHECK_LT(half_quality.max_distance, 0.008);
	CHECK_EQ(half_quality.flipped, 0u);
	CHECK_LT(half.error, 0.003f);

	const Result fifth = simplify(sheet, make_target(full / 5, 1.0f), indices);
	CHECK_LE(fifth.index_count, full / 5 + 6);
	const Quality fifth_quality = get_quality(sheet, indices, extent);
	CHECK_LT(fifth_quality.max_distance, 0.02);
	CHECK_EQ(fifth_quality.flipped, 0u);
	CHECK_GT(fifth.error, half.error);
}

TEST_CASE("[MeshSimplify] Shuffled indices give the same quality") {
	const Mesh sheet = get_shuffled(make_sheet(24));
	LocalVector<uint32_t> indices;
	const Result result = simplify(sheet, make_target(sheet.indices.size() / 4, 1.0f), indices);
	CHECK_LE(result.index_count, sheet.indices.size() / 4);
	const Quality quality = get_quality(sheet, indices, get_extent(sheet));
	CHECK_LT(quality.max_distance, 0.012);
	CHECK_EQ(quality.flipped, 0u);
}

TEST_CASE("[MeshSimplify] A shuffled closed mesh stays closed, with and without normals") {
	const Mesh sphere = get_shuffled(make_sphere(32, 48));
	LocalVector<uint32_t> indices;
	for (const bool with_normals : { false, true }) {
		const uint32_t target = sphere.indices.size() / 4;
		const Result result = simplify(sphere, make_target(target, 1.0f), indices, with_normals ? get_normals(sphere) : Attributes());
		CHECK_LE(result.index_count, target);
		const EdgeCounts edges = get_edge_counts(sphere, indices);
		CHECK_EQ(edges.open.size(), 0u);
		CHECK_EQ(edges.non_manifold, 0u);
		CHECK_EQ(edges.get_euler(indices.size() / 3), 2);
		const Quality quality = get_quality(sphere, indices, get_extent(sphere));
		CHECK_EQ(quality.flipped, 0u);
		CHECK_LT(quality.max_distance, 0.01);
	}
}

TEST_CASE("[MeshSimplify] Closed meshes stay closed and keep their genus") {
	const Mesh sphere = make_sphere(32, 48);
	const Mesh torus = make_torus(40, 20);
	LocalVector<uint32_t> indices;

	const Result sphere_result = simplify(sphere, make_target(sphere.indices.size() / 4, 1.0f), indices);
	CHECK_LE(sphere_result.index_count, sphere.indices.size() / 4);
	const EdgeCounts sphere_edges = get_edge_counts(sphere, indices);
	CHECK_EQ(sphere_edges.open.size(), 0u);
	CHECK_EQ(sphere_edges.non_manifold, 0u);
	CHECK_EQ(sphere_edges.get_euler(indices.size() / 3), 2);
	const Quality sphere_quality = get_quality(sphere, indices, get_extent(sphere));
	CHECK_EQ(sphere_quality.flipped, 0u);
	CHECK_LT(sphere_quality.max_distance, 0.01);

	const Result torus_result = simplify(torus, make_target(torus.indices.size() / 4, 1.0f), indices);
	CHECK_LE(torus_result.index_count, torus.indices.size() / 4);
	const EdgeCounts torus_edges = get_edge_counts(torus, indices);
	CHECK_EQ(torus_edges.open.size(), 0u);
	CHECK_EQ(torus_edges.non_manifold, 0u);
	CHECK_EQ(torus_edges.get_euler(indices.size() / 3), 0);
	const Quality torus_quality = get_quality(torus, indices, get_extent(torus));
	CHECK_EQ(torus_quality.flipped, 0u);
	CHECK_LT(torus_quality.max_distance, 0.016);
}

TEST_CASE("[MeshSimplify] Normals as attributes keep the shading close") {
	const Mesh sphere = make_sphere(32, 48);
	LocalVector<uint32_t> indices;
	const uint32_t target = sphere.indices.size() / 8;

	const Result result = simplify(sphere, make_target(target, 1.0f), indices, get_normals(sphere));
	CHECK_LE(result.index_count, target);
	const Quality quality = get_quality(sphere, indices, get_extent(sphere));
	CHECK_LT(quality.mean_normal_angle, 8.5);
	CHECK_EQ(quality.flipped, 0u);
}

TEST_CASE("[MeshSimplify] Attributes keep detail that the shape does not show") {
	const Mesh sheet = make_patch_sheet(24);
	LocalVector<uint32_t> indices;

	const Result plain = simplify(sheet, make_target(0, 0.005f), indices);
	const Result shaded = simplify(sheet, make_target(0, 0.005f), indices, get_normals(sheet));
	// The rim of the patch stays, because its normals differ from those outside.
	CHECK_GT(shaded.index_count, plain.index_count + 60);
}

TEST_CASE("[MeshSimplify] A seam in the attributes holds") {
	const Mesh sphere = make_sphere(24, 36);
	LocalVector<uint32_t> indices;
	const Result result = simplify(sphere, make_target(sphere.indices.size() / 4, 1.0f), indices, get_uvs(sphere));
	CHECK_LE(result.index_count, sphere.indices.size() / 4);
	// A triangle that took corners from both sides of the seam would run U from 0 to nearly 1.
	float widest = 0.0f;
	for (uint32_t triangle = 0; triangle < indices.size() / 3; triangle++) {
		float low = 2.0f;
		float high = -1.0f;
		for (uint32_t corner = 0; corner < 3; corner++) {
			const float u = sphere.uvs[indices[triangle * 3 + corner] * 2];
			low = MIN(low, u);
			high = MAX(high, u);
		}
		widest = MAX(widest, high - low);
	}
	CHECK_LT(widest, 0.8f);
}

TEST_CASE("[MeshSimplify] Open edges never move") {
	const Mesh sheet = make_sheet(24);
	LocalVector<uint32_t> indices;
	const Result result = simplify(sheet, make_target(sheet.indices.size() / 8, 1.0f), indices);
	CHECK_LT(result.index_count, sheet.indices.size() / 2);
	const EdgeCounts before = get_edge_counts(sheet, sheet.indices);
	const EdgeCounts after = get_edge_counts(sheet, indices);
	CHECK_EQ(before.open.size(), 96u);
	CHECK(is_equal(before.open, after.open));
}

TEST_CASE("[MeshSimplify] The error limit stops the collapses") {
	const Mesh sheet = make_sheet(24);
	const double extent = get_extent(sheet);
	LocalVector<uint32_t> indices;

	uint32_t previous = 0;
	for (const float limit : { 0.0005f, 0.002f, 0.008f }) {
		const Result result = simplify(sheet, make_target(0, limit), indices);
		CHECK_LE(result.error, limit);
		CHECK_GT(result.index_count, 3u);
		CHECK_LT(get_quality(sheet, indices, extent).max_distance, limit * 3.0);
		if (previous != 0) {
			CHECK_LT(result.index_count, previous);
		}
		previous = result.index_count;
	}
}

TEST_CASE("[MeshSimplify] Pruning removes small separate pieces") {
	Mesh mesh = make_sphere(16, 24);
	const uint32_t body_vertices = mesh.get_vertex_count();
	append(mesh, make_sphere(4, 6, 0.02, 3.0));
	LocalVector<uint32_t> indices;

	const Result kept = simplify(mesh, make_target(0, 0.05f), indices);
	uint32_t kept_small = 0;
	for (const uint32_t index : indices) {
		kept_small += index >= body_vertices ? 1 : 0;
	}
	CHECK_GT(kept.index_count, 0u);
	CHECK_GT(kept_small, 0u);

	const Result pruned = simplify(mesh, make_target(0, 0.05f, MeshTools::SIMPLIFY_PRUNE), indices);
	for (const uint32_t index : indices) {
		CHECK_LT(index, body_vertices);
	}
	CHECK_GT(pruned.index_count, 0u);
}

TEST_CASE("[MeshSimplify] Regularizing keeps the triangles rounder") {
	const Mesh torus = make_torus(40, 20);
	const double extent = get_extent(torus);
	LocalVector<uint32_t> indices;
	const uint32_t target = torus.indices.size() / 4;

	const Result plain = simplify(torus, make_target(target, 1.0f), indices);
	const Quality plain_quality = get_quality(torus, indices, extent);
	const Result regular = simplify(torus, make_target(target, 1.0f, MeshTools::SIMPLIFY_REGULARIZE), indices);
	const Quality regular_quality = get_quality(torus, indices, extent);
	CHECK_LE(plain.index_count, target);
	CHECK_LE(regular.index_count, target);
	CHECK_GT(regular_quality.mean_shape, plain_quality.mean_shape + 0.1);
	CHECK_LT(regular_quality.max_distance, 0.02);
}

TEST_CASE("[MeshSimplify] The same input gives the same output, in place or not") {
	const Mesh mesh = get_shuffled(make_sphere(32, 48));
	const SimplifyTarget target = make_target(mesh.indices.size() / 5, 1.0f);
	LocalVector<uint32_t> first;
	LocalVector<uint32_t> second;
	const Result a = simplify(mesh, target, first, get_normals(mesh));
	const Result b = simplify(mesh, target, second, get_normals(mesh));
	CHECK_EQ(a.index_count, b.index_count);
	CHECK(is_equal(first, second));

	LocalVector<uint32_t> in_place(mesh.indices);
	SimplifyMesh input;
	input.indices = in_place;
	input.positions = mesh.positions.ptr();
	input.vertex_count = mesh.get_vertex_count();
	input.attributes = mesh.normals.ptr();
	const float weights[3] = { 1.0f, 1.0f, 1.0f };
	input.attribute_weights = Span<float>(weights, 3);
	const uint32_t count = MeshTools::simplify(in_place.ptr(), input, target, nullptr);
	in_place.resize(count);
	CHECK(is_equal(first, in_place));
}

TEST_CASE("[MeshSimplify] Triangles with no area are dropped") {
	Mesh sheet = make_sheet(8);
	const uint32_t full = sheet.indices.size();
	sheet.add_triangle(0, 0, 1);
	sheet.add_triangle(4, 5, 4);
	LocalVector<uint32_t> indices;
	const Result result = simplify(sheet, make_target(sheet.indices.size(), 1.0f), indices);
	CHECK_EQ(result.index_count, full);
	CHECK(is_valid(sheet, indices));
}

TEST_CASE("[MeshSimplify] Bad input is reported and the indices stay as they were") {
	Mesh sheet = make_sheet(8);
	LocalVector<uint32_t> indices;
	MUTE_ERROR_PRINTING;
	sheet.indices[10] = sheet.get_vertex_count();
	const Result out_of_range = simplify(sheet, make_target(6, 1.0f), indices);
	CHECK_EQ(out_of_range.index_count, sheet.indices.size());
	CHECK(is_equal(indices, sheet.indices));

	sheet.indices[10] = 0;
	SimplifyMesh input;
	input.indices = sheet.indices;
	input.positions = sheet.positions.ptr();
	input.vertex_count = sheet.get_vertex_count();
	const float weights[3] = { 1.0f, 1.0f, 1.0f };
	input.attribute_weights = Span<float>(weights, 3);
	indices.resize(sheet.indices.size());
	CHECK_EQ(MeshTools::simplify(indices.ptr(), input, make_target(6, 1.0f), nullptr), sheet.indices.size());
	CHECK(is_equal(indices, sheet.indices));

	sheet.indices[10] = sheet.get_vertex_count();
	const std::unique_ptr<MeshSimplifier> inert = MeshTools::create_simplifier(make_input(sheet, Attributes()), 0, 1.0f);
	inert->simplify_to(0);
	CHECK_EQ(inert->write(indices.ptr()), sheet.indices.size());
	CHECK(is_equal(indices, sheet.indices));
	CHECK_EQ(inert->get_error(), 0.0f);
	UNMUTE_ERROR_PRINTING;
}

TEST_CASE("[MeshSimplify] A mesh with no triangles stays empty") {
	const Mesh empty;
	LocalVector<uint32_t> indices;
	CHECK_EQ(simplify(empty, make_target(0, 1.0f), indices).index_count, 0u);
	CHECK_EQ(MeshTools::get_simplify_scale(nullptr, 0), 1.0f);
}

TEST_CASE("[MeshSimplify] A chain of levels starts as one step does and goes on from there") {
	const Mesh sphere = make_sphere(32, 48);
	const uint32_t full = sphere.indices.size();
	LocalVector<uint32_t> one_step;
	const Result step = simplify(sphere, make_target(full / 4, 1.0f), one_step, get_normals(sphere));

	const std::unique_ptr<MeshSimplifier> chain = MeshTools::create_simplifier(make_input(sphere, get_normals(sphere)), 0, 1.0f);
	LocalVector<uint32_t> level;
	level.resize(full);
	chain->simplify_to(full / 4);
	level.resize(chain->write(level.ptr()));
	CHECK(is_equal(level, one_step));
	CHECK_EQ(chain->get_error(), step.error);

	chain->simplify_to(full);
	level.resize(full);
	CHECK_EQ(chain->write(level.ptr()), one_step.size());

	chain->simplify_to(full / 16);
	level.resize(chain->write(level.ptr()));
	CHECK_LE(level.size(), full / 16);
	CHECK(is_valid(sphere, level));
	CHECK_GE(chain->get_error(), step.error);
	CHECK_EQ(get_quality(sphere, level, get_extent(sphere)).flipped, 0u);
}

TEST_CASE("[MeshSimplify] A chain stops where one step stops") {
	const Mesh sheet = make_sheet(16);
	const uint32_t full = sheet.indices.size();
	LocalVector<uint32_t> one_step;
	const Result step = simplify(sheet, make_target(0, 0.002f), one_step);
	CHECK_GT(step.index_count, 0u);
	CHECK_LT(step.index_count, full);

	const std::unique_ptr<MeshSimplifier> chain = MeshTools::create_simplifier(make_input(sheet, Attributes()), 0, 0.002f);
	LocalVector<uint32_t> level;
	for (const uint32_t goal : { full / 2, 0u, 0u }) {
		chain->simplify_to(goal);
	}
	level.resize(full);
	level.resize(chain->write(level.ptr()));
	CHECK_EQ(level.size(), step.index_count);
	CHECK_LE(chain->get_error(), 0.002f);
}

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

void bench_simplify(const char *in_name_arg, const Mesh &in_mesh, const Attributes &in_attributes, uint32_t in_repeats) {
	LocalVector<uint32_t> indices;
	const SimplifyTarget target = make_target(in_mesh.indices.size() / 2, 1.0f);
	const uint64_t elapsed = time_fastest(in_repeats, [&]() {
		const Result result = simplify(in_mesh, target, indices, in_attributes);
		CHECK_GT(result.index_count, 0u);
	});
	print_line(vformat("%s, %d triangles to half, %d runs: %.2f ms", in_name_arg, in_mesh.indices.size() / 3, in_repeats, elapsed / 1000.0 / in_repeats));
}

TEST_CASE("[MeshSimplify][Bench] Simplify" * doctest::skip()) {
	const Mesh sphere = get_shuffled(make_sphere(512, 1024));
	bench_simplify("shuffled sphere", sphere, Attributes(), 2);
	bench_simplify("shuffled sphere with normals", sphere, get_normals(sphere), 2);
}

} // namespace TestMeshSimplify
