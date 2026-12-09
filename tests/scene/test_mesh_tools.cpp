/**************************************************************************/
/*  test_mesh_tools.cpp                                                   */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_mesh_tools)

#include "core/math/math_funcs.h"
#include "core/os/os.h"
#include "scene/resources/mesh_tools.h"
#include "scene/resources/surface_tool.h"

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
Corpus make_sphere() {
	const uint32_t rings = 8;
	const uint32_t segments = 12;
	Corpus corpus;
	corpus.name = "sphere";
	corpus.vertex_size = sizeof(Vector3) + sizeof(Vector2);
	for (uint32_t ring = 0; ring <= rings; ring++) {
		for (uint32_t segment = 0; segment <= segments; segment++) {
			const double theta = Math::PI * ring / rings;
			const double phi = Math::TAU * (segment % segments) / segments;
			Vector3 position(Math::sin(theta) * Math::cos(phi), Math::cos(theta), Math::sin(theta) * Math::sin(phi));
			if (ring == 0 || ring == rings) {
				position = Vector3(0, ring == 0 ? 1 : -1, 0);
			}
			push_bytes(corpus.vertices, position);
			push_bytes(corpus.vertices, Vector2(float(segment) / segments, float(ring) / rings));
		}
	}
	for (uint32_t ring = 0; ring < rings; ring++) {
		for (uint32_t segment = 0; segment < segments; segment++) {
			push_quad(corpus.indices, ring * (segments + 1) + segment, segments + 1);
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
	corpus.push_back(make_sphere());
	corpus.push_back(get_positions(corpus[0]));
	corpus.push_back(make_box());
	corpus.push_back(make_grid(8));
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
		INFO(corpus.name);
		LocalVector<uint32_t> expected;
		const uint32_t expected_count = remap_by_search(corpus, expected);
		LocalVector<uint32_t> remap;
		CHECK(remap_by_hash(corpus, remap) == expected_count);
		CHECK(remap.span() == expected.span());
	}
}

TEST_CASE("[MeshTools] Vertex remap counts the unique vertices") {
	LocalVector<uint32_t> remap;
	CHECK(remap_by_hash(make_sphere(), remap) == 9 * 13);
	CHECK(remap_by_hash(get_positions(make_sphere()), remap) == 2 + 7 * 12);
	CHECK(remap_by_hash(make_box(), remap) == 24);
	CHECK(remap_by_hash(make_grid(8), remap) == 9 * 9);
	CHECK(remap_by_hash(make_degenerate_strip(), remap) == 5);
	CHECK(remap[10] == UNUSED_VERTEX);
}

TEST_CASE("[MeshTools] Remapped indices name the same vertex bytes") {
	for (const Corpus &corpus : make_corpus()) {
		INFO(corpus.name);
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
	LocalVector<uint32_t> remap;
	MUTE_ERROR_PRINTING;
	CHECK(remap_by_hash(corpus, remap) == 0);
	UNMUTE_ERROR_PRINTING;
}

TEST_CASE("[MeshTools] Vertex remap matches the library") {
	REQUIRE(SurfaceTool::generate_remap_func != nullptr);
	for (const Corpus &corpus : make_corpus()) {
		INFO(corpus.name);
		LocalVector<uint32_t> ours;
		const uint32_t count = remap_by_hash(corpus, ours);
		LocalVector<uint32_t> theirs;
		theirs.resize(corpus.get_vertex_count());
		CHECK(SurfaceTool::generate_remap_func(theirs.ptr(), corpus.indices.ptr(), corpus.indices.size(), corpus.vertices.ptr(), corpus.get_vertex_count(), corpus.vertex_size) == count);
		CHECK(ours.span() == theirs.span());

		LocalVector<uint8_t> our_vertices;
		our_vertices.resize(corpus.vertices.size());
		MeshTools::remap_vertices(our_vertices.ptr(), corpus.vertices, corpus.vertex_size, ours);
		LocalVector<uint8_t> their_vertices;
		their_vertices.resize(corpus.vertices.size());
		SurfaceTool::remap_vertex_func(their_vertices.ptr(), corpus.vertices.ptr(), corpus.get_vertex_count(), corpus.vertex_size, theirs.ptr());
		CHECK(memcmp(our_vertices.ptr(), their_vertices.ptr(), count * corpus.vertex_size) == 0);

		LocalVector<uint32_t> our_indices;
		our_indices.resize(corpus.indices.size());
		MeshTools::remap_indices(our_indices.ptr(), corpus.indices, ours);
		LocalVector<uint32_t> their_indices;
		their_indices.resize(corpus.indices.size());
		SurfaceTool::remap_index_func(their_indices.ptr(), corpus.indices.ptr(), corpus.indices.size(), theirs.ptr());
		CHECK(our_indices.span() == their_indices.span());
	}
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

void bench_remap(const Corpus &in_corpus, uint32_t in_repeats) {
	const uint32_t vertex_count = in_corpus.get_vertex_count();
	LocalVector<uint32_t> remap;
	remap.resize(vertex_count);
	LocalVector<uint8_t> vertices;
	vertices.resize(in_corpus.vertices.size());
	LocalVector<uint32_t> indices;
	indices.resize(in_corpus.indices.size());

	uint64_t our_count = 0;
	const uint64_t ours = time_fastest(in_repeats, [&]() {
		our_count += MeshTools::generate_vertex_remap(remap.ptr(), in_corpus.indices, in_corpus.vertices, in_corpus.vertex_size);
		MeshTools::remap_vertices(vertices.ptr(), in_corpus.vertices, in_corpus.vertex_size, remap);
		MeshTools::remap_indices(indices.ptr(), in_corpus.indices, remap);
	});
	uint64_t their_count = 0;
	const uint64_t theirs = time_fastest(in_repeats, [&]() {
		their_count += SurfaceTool::generate_remap_func(remap.ptr(), in_corpus.indices.ptr(), in_corpus.indices.size(), in_corpus.vertices.ptr(), vertex_count, in_corpus.vertex_size);
		SurfaceTool::remap_vertex_func(vertices.ptr(), in_corpus.vertices.ptr(), vertex_count, in_corpus.vertex_size, remap.ptr());
		SurfaceTool::remap_index_func(indices.ptr(), in_corpus.indices.ptr(), in_corpus.indices.size(), remap.ptr());
	});
	CHECK(our_count == their_count);
	print_line(vformat("%s, %d vertices, %d runs: ours %.2f ms, library %.2f ms", in_corpus.name, vertex_count, in_repeats, ours / 1000.0, theirs / 1000.0));
}

TEST_CASE("[MeshTools][Bench] Vertex remap against the library" * doctest::skip()) {
	REQUIRE(SurfaceTool::generate_remap_func != nullptr);
	bench_remap(make_grid(700), 5);
	bench_remap(get_positions(make_sphere()), 20000);
	bench_remap(make_sphere(), 20000);
	bench_remap(make_box(), 50000);
}

} // namespace TestMeshTools
