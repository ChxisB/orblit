/**************************************************************************/
/*  test_mesh_tools.cpp                                                   */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_mesh_tools)

#include "core/math/math_funcs.h"
#include "core/os/os.h"
#include "scene/resources/mesh_tools.h"
#include "scene/resources/surface_tool.h"

#ifndef SPATIAL_DISABLED
#include "scene/resources/spatial/importer_mesh.h"
#endif // SPATIAL_DISABLED

namespace TestMeshTools {

using MeshTools::UNUSED_VERTEX;

struct Corpus final {
	const char *name = "";
	LocalVector<uint32_t> indices;
	LocalVector<uint8_t> vertices;
	uint32_t vertex_size = 0;

	uint32_t get_vertex_count() const { return vertices.size() / vertex_size; }
	const uint8_t *get_vertex(uint32_t in_index) const { return vertices.ptr() + in_index * vertex_size; }
};

template <typename T>
void push_bytes(LocalVector<uint8_t> &out_bytes_arg, const T &in_value) {
	const uint32_t at = out_bytes_arg.size();
	out_bytes_arg.resize(at + sizeof(T));
	memcpy(out_bytes_arg.ptr() + at, &in_value, sizeof(T));
}

// Two triangles over the corners in_corner, in_corner + 1 and the same two one row of in_row_arg further on.
void push_quad(LocalVector<uint32_t> &out_indices, uint32_t in_corner, uint32_t in_row_arg) {
	const uint32_t corners[6] = { in_corner, in_corner + in_row_arg, in_corner + 1, in_corner + 1, in_corner + in_row_arg, in_corner + in_row_arg + 1 };
	for (const uint32_t corner : corners) {
		out_indices.push_back(corner);
	}
}

// A textured UV sphere. The seam and the poles repeat positions with different UVs.
Corpus make_sphere(uint32_t in_rings, uint32_t in_segments) {
	Corpus corpus;
	corpus.name = "sphere";
	corpus.vertex_size = sizeof(Vector3) + sizeof(Vector2);
	for (uint32_t ring = 0; ring <= in_rings; ring++) {
		for (uint32_t segment = 0; segment <= in_segments; segment++) {
			const double theta = Math::PI * ring / in_rings;
			const double phi = Math::TAU * (segment % in_segments) / in_segments;
			Vector3 position(Math::sin(theta) * Math::cos(phi), Math::cos(theta), Math::sin(theta) * Math::sin(phi));
			if (ring == 0 || ring == in_rings) {
				position = Vector3(0, ring == 0 ? 1 : -1, 0);
			}
			push_bytes(corpus.vertices, position);
			push_bytes(corpus.vertices, Vector2(float(segment) / in_segments, float(ring) / in_rings));
		}
	}
	for (uint32_t ring = 0; ring < in_rings; ring++) {
		for (uint32_t segment = 0; segment < in_segments; segment++) {
			push_quad(corpus.indices, ring * (in_segments + 1) + segment, in_segments + 1);
		}
	}
	return corpus;
}

// The same mesh with only the position of each vertex, so the seam and poles merge.
Corpus get_positions(const Corpus &in_corpus) {
	Corpus corpus;
	corpus.name = "sphere positions";
	corpus.vertex_size = sizeof(Vector3);
	corpus.indices = in_corpus.indices;
	for (uint32_t i = 0; i < in_corpus.get_vertex_count(); i++) {
		Vector3 position;
		memcpy(&position, in_corpus.get_vertex(i), sizeof(Vector3));
		push_bytes(corpus.vertices, position);
	}
	return corpus;
}

// Each face has its own four corners and normal, so no corner merges with another face's.
Corpus make_box() {
	Corpus corpus;
	corpus.name = "box";
	corpus.vertex_size = 2 * sizeof(Vector3);
	for (int axis = 0; axis < 3; axis++) {
		for (int side = -1; side <= 1; side += 2) {
			Vector3 normal;
			normal[axis] = side;
			Vector3 across;
			across[(axis + 1) % 3] = 1;
			Vector3 up;
			up[(axis + 2) % 3] = 1;
			push_quad(corpus.indices, corpus.get_vertex_count(), 2);
			for (int corner = 0; corner < 4; corner++) {
				push_bytes(corpus.vertices, normal + across * ((corner & 1) ? 1 : -1) + up * ((corner & 2) ? 1 : -1));
				push_bytes(corpus.vertices, normal);
			}
		}
	}
	return corpus;
}

// Every quad has its own four corners, so neighbors repeat each corner they share.
Corpus make_grid(uint32_t in_size_arg) {
	Corpus corpus;
	corpus.name = "grid";
	corpus.vertex_size = sizeof(Vector3);
	for (uint32_t y = 0; y < in_size_arg; y++) {
		for (uint32_t x = 0; x < in_size_arg; x++) {
			push_quad(corpus.indices, corpus.get_vertex_count(), 2);
			for (uint32_t corner = 0; corner < 4; corner++) {
				push_bytes(corpus.vertices, Vector3(x + (corner & 1), 0, y + (corner >> 1)));
			}
		}
	}
	return corpus;
}

// Neighboring quads share their corners, as most meshes do.
Corpus make_shared_grid(uint32_t in_size_arg) {
	Corpus corpus;
	corpus.name = "shared grid";
	corpus.vertex_size = sizeof(Vector3);
	for (uint32_t y = 0; y <= in_size_arg; y++) {
		for (uint32_t x = 0; x <= in_size_arg; x++) {
			push_bytes(corpus.vertices, Vector3(x, 0, y));
		}
	}
	for (uint32_t y = 0; y < in_size_arg; y++) {
		for (uint32_t x = 0; x < in_size_arg; x++) {
			push_quad(corpus.indices, y * (in_size_arg + 1) + x, in_size_arg + 1);
		}
	}
	return corpus;
}

// The flipped quads repeat every five columns, a pattern that a CPU learns to predict.
bool is_flipped_in_pattern(uint32_t in_x_arg, uint32_t in_y_arg) {
	return (in_x_arg * 7 + in_y_arg * 13) % 5 < 2;
}

// The flipped quads follow a hash, so nothing repeats and the CPU mispredicts as it does on a scanned mesh.
bool is_flipped_by_hash(uint32_t in_x_arg, uint32_t in_y_arg) {
	uint32_t hash = (in_x_arg * 73856093u) ^ (in_y_arg * 19349663u);
	hash = (hash ^ (hash >> 13)) * 0x5bd1e995u;
	return (hash >> 15) & 1;
}

// A shared grid whose quads split along either diagonal, so vertices have four to eight triangles as in a sculpted mesh.
Corpus make_mixed_grid(uint32_t in_size_arg, const char *in_name_arg, bool (*in_is_flipped)(uint32_t in_x_arg, uint32_t in_y_arg)) {
	Corpus corpus = make_shared_grid(in_size_arg);
	corpus.name = in_name_arg;
	corpus.indices.clear();
	const uint32_t row = in_size_arg + 1;
	for (uint32_t y = 0; y < in_size_arg; y++) {
		for (uint32_t x = 0; x < in_size_arg; x++) {
			const uint32_t corner = y * row + x;
			if (in_is_flipped(x, y)) {
				const uint32_t corners[6] = { corner, corner + row, corner + row + 1, corner, corner + row + 1, corner + 1 };
				for (const uint32_t index : corners) {
					corpus.indices.push_back(index);
				}
			} else {
				push_quad(corpus.indices, corner, row);
			}
		}
	}
	return corpus;
}

// The same triangles in a scattered order, so the input order gives the cache little to reuse.
Corpus make_scattered(const Corpus &in_corpus) {
	Corpus corpus = in_corpus;
	corpus.name = "scattered grid";
	const uint32_t triangle_count = corpus.indices.size() / 3;
	for (uint32_t i = 0; i < triangle_count; i++) {
		// A prime step visits every triangle once while the count is not a multiple of it.
		const uint32_t from = uint64_t(i) * 7919 % triangle_count;
		memcpy(corpus.indices.ptr() + i * 3, in_corpus.indices.ptr() + from * 3, 3 * sizeof(uint32_t));
	}
	return corpus;
}

// Zero area triangles over 14 byte vertices. Vertices 5 to 9 repeat 0 to 4, and no index names vertex 10.
Corpus make_degenerate_strip() {
	Corpus corpus;
	corpus.name = "degenerate strip";
	corpus.vertex_size = 7 * sizeof(uint16_t);
	for (uint16_t i = 0; i < 11; i++) {
		const uint16_t vertex[7] = { uint16_t(i % 5), 1, 2, 3, 4, 5, uint16_t(i == 10 ? 9 : 6) };
		push_bytes(corpus.vertices, vertex);
	}
	for (uint32_t i = 0; i < 9; i++) {
		corpus.indices.push_back(i);
		corpus.indices.push_back(i);
		corpus.indices.push_back(i + 1);
	}
	return corpus;
}

LocalVector<Corpus> make_corpus() {
	LocalVector<Corpus> corpus;
	corpus.push_back(make_sphere(8, 12));
	corpus.push_back(get_positions(corpus[0]));
	corpus.push_back(make_box());
	corpus.push_back(make_grid(8));
	corpus.push_back(make_shared_grid(32));
	corpus.push_back(make_scattered(corpus[4]));
	corpus.push_back(make_mixed_grid(32, "mixed grid", is_flipped_in_pattern));
	corpus.push_back(make_mixed_grid(32, "irregular grid", is_flipped_by_hash));
	corpus.push_back(make_degenerate_strip());
	Corpus empty;
	empty.name = "empty";
	empty.vertex_size = sizeof(Vector3);
	corpus.push_back(empty);
	return corpus;
}

// The remap by a plain search of every unique vertex so far, to check the hashed one against.
uint32_t remap_by_search(const Corpus &in_corpus, LocalVector<uint32_t> &out_remap) {
	out_remap.resize(in_corpus.get_vertex_count());
	for (uint32_t &entry : out_remap) {
		entry = UNUSED_VERTEX;
	}
	LocalVector<uint32_t> firsts;
	for (const uint32_t index : in_corpus.indices) {
		if (out_remap[index] != UNUSED_VERTEX) {
			continue;
		}
		out_remap[index] = firsts.size();
		for (uint32_t i = 0; i < firsts.size(); i++) {
			if (memcmp(in_corpus.get_vertex(firsts[i]), in_corpus.get_vertex(index), in_corpus.vertex_size) == 0) {
				out_remap[index] = i;
				break;
			}
		}
		if (out_remap[index] == firsts.size()) {
			firsts.push_back(index);
		}
	}
	return firsts.size();
}

uint32_t remap_by_hash(const Corpus &in_corpus, LocalVector<uint32_t> &out_remap) {
	out_remap.resize(in_corpus.get_vertex_count());
	return MeshTools::generate_vertex_remap(out_remap.ptr(), in_corpus.indices, in_corpus.vertices, in_corpus.vertex_size);
}

TEST_CASE("[MeshTools] Vertex remap keeps the first of each set of equal vertices") {
	for (const Corpus &corpus : make_corpus()) {
		INFO(String(corpus.name));
		LocalVector<uint32_t> expected;
		const uint32_t expected_count = remap_by_search(corpus, expected);
		LocalVector<uint32_t> remap;
		CHECK(remap_by_hash(corpus, remap) == expected_count);
		CHECK(remap.span() == expected.span());
	}
}

TEST_CASE("[MeshTools] Vertex remap counts the unique vertices") {
	LocalVector<uint32_t> remap;
	CHECK(remap_by_hash(make_sphere(8, 12), remap) == 9 * 13);
	CHECK(remap_by_hash(get_positions(make_sphere(8, 12)), remap) == 2 + 7 * 12);
	CHECK(remap_by_hash(make_box(), remap) == 24);
	CHECK(remap_by_hash(make_grid(8), remap) == 9 * 9);
	CHECK(remap_by_hash(make_degenerate_strip(), remap) == 5);
	CHECK(remap[10] == UNUSED_VERTEX);
}

TEST_CASE("[MeshTools] Remapped indices name the same vertex bytes") {
	for (const Corpus &corpus : make_corpus()) {
		INFO(String(corpus.name));
		LocalVector<uint32_t> remap;
		const uint32_t count = remap_by_hash(corpus, remap);
		LocalVector<uint8_t> vertices;
		vertices.resize(corpus.vertices.size());
		MeshTools::remap_vertices(vertices.ptr(), corpus.vertices, corpus.vertex_size, remap);
		LocalVector<uint32_t> indices;
		indices.resize(corpus.indices.size());
		MeshTools::remap_indices(indices.ptr(), corpus.indices, remap);

		bool same = true;
		for (uint32_t i = 0; i < indices.size(); i++) {
			same = same && indices[i] < count && memcmp(vertices.ptr() + indices[i] * corpus.vertex_size, corpus.get_vertex(corpus.indices[i]), corpus.vertex_size) == 0;
		}
		CHECK(same);
	}
}

TEST_CASE("[MeshTools] Remap in place matches remap to a new array") {
	// The grid names corner 2 before corner 1, so writing in place would overwrite a corner before it is read.
	Corpus corpus = make_grid(4);
	LocalVector<uint32_t> remap;
	const uint32_t count = remap_by_hash(corpus, remap);
	LocalVector<uint8_t> apart;
	apart.resize(corpus.vertices.size());
	MeshTools::remap_vertices(apart.ptr(), corpus.vertices, corpus.vertex_size, remap);
	LocalVector<uint32_t> indices_apart;
	indices_apart.resize(corpus.indices.size());
	MeshTools::remap_indices(indices_apart.ptr(), corpus.indices, remap);

	MeshTools::remap_vertices(corpus.vertices.ptr(), corpus.vertices, corpus.vertex_size, remap);
	MeshTools::remap_indices(corpus.indices.ptr(), corpus.indices, remap);
	CHECK(memcmp(apart.ptr(), corpus.vertices.ptr(), count * corpus.vertex_size) == 0);
	CHECK(indices_apart.span() == corpus.indices.span());
}

TEST_CASE("[MeshTools] An index past the last vertex is refused") {
	Corpus corpus = make_grid(1);
	corpus.indices.push_back(4);
	corpus.indices.push_back(0);
	corpus.indices.push_back(1);
	LocalVector<uint32_t> remap;
	LocalVector<uint32_t> ordered;
	ordered.resize(corpus.indices.size());
	for (uint32_t &index : ordered) {
		index = UNUSED_VERTEX;
	}
	MUTE_ERROR_PRINTING;
	CHECK(remap_by_hash(corpus, remap) == 0);
	CHECK(MeshTools::optimize_vertex_fetch_remap(remap.ptr(), corpus.indices, corpus.get_vertex_count()) == 0);
	MeshTools::optimize_vertex_cache(ordered.ptr(), corpus.indices, corpus.get_vertex_count());
	UNMUTE_ERROR_PRINTING;
	bool untouched = true;
	for (const uint32_t index : ordered) {
		untouched = untouched && index == UNUSED_VERTEX;
	}
	CHECK(untouched);
}

// Vertex reads that miss a first in first out cache of in_cache_size vertices.
uint32_t count_cache_misses(Span<uint32_t> in_indices_arg, uint32_t in_vertex_count, uint32_t in_cache_size = 16) {
	// The miss count when each vertex last entered the cache. It leaves after in_cache_size more misses.
	LocalVector<uint32_t> entered;
	entered.resize(in_vertex_count);
	for (uint32_t &entry : entered) {
		entry = UINT32_MAX;
	}
	uint32_t misses = 0;
	for (const uint32_t index : in_indices_arg) {
		if (entered[index] == UINT32_MAX || misses - entered[index] >= in_cache_size) {
			entered[index] = misses++;
		}
	}
	return misses;
}

LocalVector<Vector3i> get_sorted_triangles(Span<uint32_t> in_indices_arg) {
	LocalVector<Vector3i> triangles;
	for (uint64_t i = 0; i < in_indices_arg.size(); i += 3) {
		triangles.push_back(Vector3i(in_indices_arg[i], in_indices_arg[i + 1], in_indices_arg[i + 2]));
	}
	triangles.sort();
	return triangles;
}

LocalVector<uint32_t> order_for_cache(const Corpus &in_corpus) {
	LocalVector<uint32_t> indices;
	indices.resize(in_corpus.indices.size());
	MeshTools::optimize_vertex_cache(indices.ptr(), in_corpus.indices, in_corpus.get_vertex_count());
	return indices;
}

TEST_CASE("[MeshTools] Cache order keeps every triangle") {
	for (const Corpus &corpus : make_corpus()) {
		INFO(String(corpus.name));
		CHECK(get_sorted_triangles(order_for_cache(corpus)).span() == get_sorted_triangles(corpus.indices).span());
	}
}

// GPUs hold 16 to 32 vertices in a first in first out cache.
constexpr uint32_t BAR_CACHE_SIZES[4] = { 16, 20, 24, 32 };

// The most misses allowed on a corpus mesh at each of those cache sizes.
// They are the misses of the third-party order that this one took over from.
struct MissBar final {
	const char *name = "";
	uint32_t misses[4] = {};
};
constexpr MissBar MISS_BARS[] = {
	{ "sphere", { 128, 127, 127, 126 } },
	{ "sphere positions", { 128, 127, 127, 126 } },
	{ "box", { 24, 24, 24, 24 } },
	{ "grid", { 256, 256, 256, 256 } },
	{ "shared grid", { 1300, 1299, 1293, 1286 } },
	{ "scattered grid", { 1300, 1299, 1293, 1286 } },
	{ "mixed grid", { 1385, 1347, 1328, 1300 } },
	{ "irregular grid", { 1418, 1381, 1359, 1319 } },
	{ "degenerate strip", { 10, 10, 10, 10 } },
	{ "empty", { 0, 0, 0, 0 } },
};

TEST_CASE("[MeshTools] Cache order misses no more than its bar") {
	const LocalVector<Corpus> corpus = make_corpus();
	REQUIRE(corpus.size() == std_size(MISS_BARS));
	for (uint32_t mesh = 0; mesh < corpus.size(); mesh++) {
		INFO(String(corpus[mesh].name));
		REQUIRE(String(corpus[mesh].name) == MISS_BARS[mesh].name);
		const LocalVector<uint32_t> ordered = order_for_cache(corpus[mesh]);
		for (uint32_t size = 0; size < std_size(BAR_CACHE_SIZES); size++) {
			INFO(BAR_CACHE_SIZES[size]);
			CHECK(count_cache_misses(ordered, corpus[mesh].get_vertex_count(), BAR_CACHE_SIZES[size]) <= MISS_BARS[mesh].misses[size]);
		}
	}
}

TEST_CASE("[MeshTools] Cache order misses less than a scattered order") {
	const Corpus corpus = make_scattered(make_shared_grid(32));
	const uint32_t vertex_count = corpus.get_vertex_count();
	CHECK(count_cache_misses(order_for_cache(corpus), vertex_count) < count_cache_misses(corpus.indices, vertex_count) / 2);
}

TEST_CASE("[MeshTools] Cache order in place matches a new array") {
	Corpus corpus = make_scattered(make_shared_grid(8));
	const LocalVector<uint32_t> apart = order_for_cache(corpus);
	MeshTools::optimize_vertex_cache(corpus.indices.ptr(), corpus.indices, corpus.get_vertex_count());
	CHECK(apart.span() == corpus.indices.span());
}

TEST_CASE("[MeshTools] Fetch remap numbers vertices in the order of first use") {
	for (const Corpus &corpus : make_corpus()) {
		INFO(String(corpus.name));
		const uint32_t vertex_count = corpus.get_vertex_count();
		LocalVector<uint32_t> expected;
		expected.resize(vertex_count);
		for (uint32_t &entry : expected) {
			entry = UNUSED_VERTEX;
		}
		uint32_t expected_count = 0;
		for (const uint32_t index : corpus.indices) {
			if (expected[index] == UNUSED_VERTEX) {
				expected[index] = expected_count++;
			}
		}
		LocalVector<uint32_t> remap;
		remap.resize(vertex_count);
		CHECK(MeshTools::optimize_vertex_fetch_remap(remap.ptr(), corpus.indices, vertex_count) == expected_count);
		CHECK(remap.span() == expected.span());
	}
}

TEST_CASE("[MeshTools] Fetch remap leaves out a vertex no index names") {
	const Corpus corpus = make_degenerate_strip();
	LocalVector<uint32_t> remap;
	remap.resize(corpus.get_vertex_count());
	CHECK(MeshTools::optimize_vertex_fetch_remap(remap.ptr(), corpus.indices, corpus.get_vertex_count()) == 10);
	CHECK(remap[0] == 0);
	CHECK(remap[9] == 9);
	CHECK(remap[10] == UNUSED_VERTEX);
}

// The vertices of a corpus mesh that holds positions only.
PackedVector3Array get_position_array(const Corpus &in_corpus) {
	PackedVector3Array positions;
	positions.resize(in_corpus.get_vertex_count());
	memcpy(positions.ptrw(), in_corpus.vertices.ptr(), in_corpus.vertices.size());
	return positions;
}

TEST_CASE("[MeshTools] SurfaceTool strips repeated vertices in place") {
	// Two triangles that repeat the corners they share. No index names the last vertex.
	PackedVector3Array vertices = { Vector3(0, 0, 0), Vector3(1, 0, 0), Vector3(0, 1, 0), Vector3(1, 0, 0), Vector3(0, 1, 0), Vector3(1, 1, 0), Vector3(9, 9, 9) };
	PackedInt32Array indices = { 0, 1, 2, 3, 5, 4 };
	SurfaceTool::strip_mesh_arrays(vertices, indices);
	CHECK(vertices == PackedVector3Array({ Vector3(0, 0, 0), Vector3(1, 0, 0), Vector3(0, 1, 0), Vector3(1, 1, 0) }));
	CHECK(indices == PackedInt32Array({ 0, 1, 2, 1, 3, 2 }));
}

TEST_CASE("[MeshTools] SurfaceTool orders its indices for the cache in place") {
	const Corpus corpus = make_scattered(make_shared_grid(8));
	Ref<SurfaceTool> tool;
	tool.instantiate();
	tool->begin(Mesh::PRIMITIVE_TRIANGLES);
	for (const Vector3 &position : get_position_array(corpus)) {
		tool->add_vertex(position);
	}
	for (const uint32_t index : corpus.indices) {
		tool->add_index(index);
	}
	tool->optimize_indices_for_cache();
	const PackedInt32Array ordered = tool->commit_to_arrays()[Mesh::ARRAY_INDEX];
	CHECK(Span<uint32_t>((const uint32_t *)ordered.ptr(), ordered.size()) == order_for_cache(corpus).span());
}

#ifndef SPATIAL_DISABLED
// Every corner position in sorted order, so two orders of one mesh compare equal.
LocalVector<Vector3> get_sorted_corners(const PackedVector3Array &in_vertices, const PackedInt32Array &in_indices_arg) {
	LocalVector<Vector3> corners;
	for (const int32_t index : in_indices_arg) {
		corners.push_back(in_vertices[index]);
	}
	corners.sort();
	return corners;
}

TEST_CASE("[MeshTools] ImporterMesh orders its indices and drops a vertex no index names") {
	const Corpus corpus = make_scattered(make_shared_grid(8));
	PackedVector3Array vertices = get_position_array(corpus);
	vertices.push_back(Vector3(9, 9, 9));
	PackedInt32Array indices;
	for (const uint32_t index : corpus.indices) {
		indices.push_back(index);
	}
	Array arrays;
	arrays.resize(Mesh::ARRAY_MAX);
	arrays[Mesh::ARRAY_VERTEX] = vertices;
	arrays[Mesh::ARRAY_INDEX] = indices;
	Ref<ImporterMesh> mesh;
	mesh.instantiate();
	mesh->add_surface(Mesh::PRIMITIVE_TRIANGLES, arrays);
	mesh->optimize_indices();

	const Array ordered = mesh->get_surface_arrays(0);
	const PackedVector3Array ordered_vertices = ordered[Mesh::ARRAY_VERTEX];
	const PackedInt32Array ordered_indices = ordered[Mesh::ARRAY_INDEX];
	CHECK(ordered_vertices.size() == vertices.size() - 1);
	CHECK(get_sorted_corners(ordered_vertices, ordered_indices).span() == get_sorted_corners(vertices, indices).span());
	// The vertices are numbered in the order the indices first name them.
	CHECK(ordered_indices.slice(0, 3) == PackedInt32Array({ 0, 1, 2 }));
}
#endif // SPATIAL_DISABLED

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

void bench_remap(const Corpus &in_corpus, uint32_t in_repeats) {
	const uint32_t vertex_count = in_corpus.get_vertex_count();
	LocalVector<uint32_t> remap;
	remap.resize(vertex_count);
	LocalVector<uint8_t> vertices;
	vertices.resize(in_corpus.vertices.size());
	LocalVector<uint32_t> indices;
	indices.resize(in_corpus.indices.size());

	uint32_t unique_count = 0;
	const uint64_t elapsed = time_fastest(in_repeats, [&]() {
		unique_count = MeshTools::generate_vertex_remap(remap.ptr(), in_corpus.indices, in_corpus.vertices, in_corpus.vertex_size);
		MeshTools::remap_vertices(vertices.ptr(), in_corpus.vertices, in_corpus.vertex_size, remap);
		MeshTools::remap_indices(indices.ptr(), in_corpus.indices, remap);
	});
	print_line(vformat("%s, %d vertices, %d unique, %d runs: %.2f ms", in_corpus.name, vertex_count, unique_count, in_repeats, elapsed / 1000.0));
}

void bench_cache_order(const Corpus &in_corpus, uint32_t in_repeats) {
	const uint32_t vertex_count = in_corpus.get_vertex_count();
	const uint32_t triangle_count = in_corpus.indices.size() / 3;
	LocalVector<uint32_t> ordered;
	ordered.resize(in_corpus.indices.size());
	const uint64_t elapsed = time_fastest(in_repeats, [&]() {
		MeshTools::optimize_vertex_cache(ordered.ptr(), in_corpus.indices, vertex_count);
	});
	print_line(vformat("%s, %d triangles, %d runs: %.2f ms, misses per triangle %.4f, input %.4f",
			in_corpus.name, triangle_count, in_repeats, elapsed / 1000.0,
			double(count_cache_misses(ordered, vertex_count)) / triangle_count, double(count_cache_misses(in_corpus.indices, vertex_count)) / triangle_count));
}

void bench_fetch_remap(const Corpus &in_corpus, uint32_t in_repeats) {
	const uint32_t vertex_count = in_corpus.get_vertex_count();
	LocalVector<uint32_t> remap;
	remap.resize(vertex_count);
	uint32_t used_count = 0;
	const uint64_t elapsed = time_fastest(in_repeats, [&]() {
		used_count = MeshTools::optimize_vertex_fetch_remap(remap.ptr(), in_corpus.indices, vertex_count);
	});
	print_line(vformat("%s, %d vertices, %d used, %d runs: fetch remap %.2f ms", in_corpus.name, vertex_count, used_count, in_repeats, elapsed / 1000.0));
}

TEST_CASE("[MeshTools][Bench] Cache and fetch order" * doctest::skip()) {
	const Corpus grid = make_shared_grid(512);
	bench_cache_order(grid, 3);
	bench_cache_order(make_scattered(grid), 3);
	bench_cache_order(make_mixed_grid(512, "mixed grid", is_flipped_in_pattern), 3);
	bench_cache_order(make_mixed_grid(512, "irregular grid", is_flipped_by_hash), 3);
	bench_cache_order(make_sphere(128, 256), 10);
	bench_cache_order(make_box(), 50000);
	bench_fetch_remap(grid, 50);
	bench_fetch_remap(make_scattered(grid), 50);
}

TEST_CASE("[MeshTools][Bench] Vertex remap" * doctest::skip()) {
	bench_remap(make_grid(700), 5);
	bench_remap(get_positions(make_sphere(8, 12)), 20000);
	bench_remap(make_sphere(8, 12), 20000);
	bench_remap(make_box(), 50000);
}

} // namespace TestMeshTools
