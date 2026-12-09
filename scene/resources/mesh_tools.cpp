/**************************************************************************/
/*  mesh_tools.cpp                                                        */

#include "mesh_tools.h"

#include "core/containers/hashfuncs.h"
#include "core/containers/local_vector.h"
#include "core/error/error_macros.h"
#include "core/math/math_funcs_binary.h"

#include <cfloat>
#include <type_traits>

namespace MeshTools {

namespace {

// Runs in_work with the vertex size as a constant for the common sizes, so each memcpy and memcmp inlines.
// The constant is 0 for any other size, and the work reads the size it was given.
template <typename F>
void with_vertex_size(uint32_t in_vertex_size, F &&in_work) {
	switch (in_vertex_size) {
		case 4:
			in_work(std::integral_constant<uint32_t, 4>());
			break;
		case 8:
			in_work(std::integral_constant<uint32_t, 8>());
			break;
		case 12:
			in_work(std::integral_constant<uint32_t, 12>());
			break;
		case 16:
			in_work(std::integral_constant<uint32_t, 16>());
			break;
		case 24:
			in_work(std::integral_constant<uint32_t, 24>());
			break;
		case 32:
			in_work(std::integral_constant<uint32_t, 32>());
			break;
		default:
			in_work(std::integral_constant<uint32_t, 0>());
			break;
	}
}

// Open addressing over vertex indices, keyed on each vertex's bytes.
template <uint32_t Size>
class VertexTable final {
	static constexpr uint32_t EMPTY = UINT32_MAX;

	LocalVector<uint32_t> slots;
	uint32_t mask = 0;
	const uint8_t *vertices = nullptr;
	uint32_t vertex_size = 0;

	uint32_t get_size() const { return Size == 0 ? vertex_size : Size; }
	const uint8_t *get_vertex(uint32_t in_index) const { return vertices + size_t(in_index) * get_size(); }

	uint32_t hash_vertex(const uint8_t *in_bytes_arg) const {
		uint32_t hash = HASH_MURMUR3_SEED;
		uint32_t at = 0;
		for (; at + 4 <= get_size(); at += 4) {
			uint32_t word;
			memcpy(&word, in_bytes_arg + at, 4);
			hash = hash_murmur3_one_32(word, hash);
		}
		for (; at < get_size(); at++) {
			hash = hash_murmur3_one_32(in_bytes_arg[at], hash);
		}
		return hash_fmix32(hash);
	}

public:
	VertexTable(const uint8_t *in_vertices, uint32_t in_vertex_size, uint32_t in_vertex_count) :
			vertices(in_vertices), vertex_size(in_vertex_size) {
		// A quarter spare keeps probe runs short.
		const uint32_t capacity = Math::next_power_of_2(MAX(in_vertex_count + in_vertex_count / 4, 16u));
		slots.resize(capacity);
		memset(slots.ptr(), 0xff, capacity * sizeof(uint32_t));
		mask = capacity - 1;
	}

	// The slot that holds the first vertex with in_index's bytes, or the empty slot where it belongs.
	uint32_t &find_slot(uint32_t in_index) {
		const uint8_t *bytes = get_vertex(in_index);
		uint32_t bucket = hash_vertex(bytes) & mask;
		for (uint32_t probe = 1;; probe++) {
			uint32_t &slot = slots.ptr()[bucket];
			if (slot == EMPTY || memcmp(get_vertex(slot), bytes, get_size()) == 0) {
				return slot;
			}
			// Triangular steps visit every slot of a power of two table.
			bucket = (bucket + probe) & mask;
		}
	}

	static bool is_empty(uint32_t in_slot) { return in_slot == EMPTY; }
};

template <uint32_t Size>
uint32_t build_remap(uint32_t *out_remap, Span<uint32_t> in_indices_arg, Span<uint8_t> in_vertices, uint32_t in_vertex_size) {
	const uint32_t vertex_count = in_vertices.size() / in_vertex_size;
	VertexTable<Size> table(in_vertices.ptr(), in_vertex_size, vertex_count);
	uint32_t unique_count = 0;
	for (const uint32_t index : in_indices_arg) {
		RETURN_VALUE_IF_BAD_UNSIGNED_INDEX(index, vertex_count, 0);
		if (out_remap[index] != UNUSED_VERTEX) {
			continue;
		}
		uint32_t &slot = table.find_slot(index);
		if (VertexTable<Size>::is_empty(slot)) {
			slot = index;
			out_remap[index] = unique_count++;
		} else {
			out_remap[index] = out_remap[slot];
		}
	}
	return unique_count;
}

template <uint32_t Size>
void copy_vertices(uint8_t *out_destination, const uint8_t *in_source, uint32_t in_vertex_size, Span<uint32_t> in_remap) {
	const uint32_t vertex_size = Size == 0 ? in_vertex_size : Size;
	const uint32_t vertex_count = in_remap.size();
	for (uint32_t i = 0; i < vertex_count; i++) {
		const uint32_t place = in_remap.ptr()[i];
		if (place >= vertex_count) {
			// One compare covers both an unused vertex and a broken remap.
			RETURN_IF(place != UNUSED_VERTEX);
			continue;
		}
		memcpy(out_destination + size_t(place) * vertex_size, in_source + size_t(i) * vertex_size, vertex_size);
	}
}

// The order models a FIFO post transform cache of this many vertices.
// A model two under the 16 that GPUs hold keeps the order good for every cache from 16 to 32.
constexpr uint32_t MODELED_CACHE = 14;
constexpr uint32_t NOT_CACHED = MODELED_CACHE;
// Past this many triangles left, a vertex scores as if it had this many.
constexpr uint32_t MAX_SCORED_VALENCE = 12;
constexpr uint32_t NO_TRIANGLE = UINT32_MAX;
constexpr uint32_t NO_SLOT = UINT32_MAX;
constexpr uint32_t DRAWN = UINT32_MAX - 1;
// The candidates of a regular mesh fit in this many.
constexpr uint32_t MAX_RESERVED_CANDIDATES = 256;
// A candidate packs its triangle above two bits of cached corner count.
constexpr uint64_t MAX_TRIANGLES = UINT32_MAX >> 2;

// The tables are tuned, not derived. They come from a search over grids, spheres, irregular grids and scanned meshes,
// scored against FIFO caches of 16 to 32.
// Older entries fall off sooner, so their triangles mostly score higher. The entry past the cache scores nothing.
constexpr float SCORE_BY_POSITION[MODELED_CACHE + 1] = {
	1.280f, 1.378f, 1.463f, 1.535f, 1.598f, 1.655f, 1.707f, 1.756f, 1.802f, 1.845f, 1.886f, 1.926f, 1.964f, 1.700f, 0.0f
};
// A vertex with few triangles left scores high, so its last triangles are not stranded.
constexpr float SCORE_BY_VALENCE[MAX_SCORED_VALENCE + 1] = {
	0.0f, 3.760f, 3.364f, 3.039f, 2.828f, 2.568f, 2.530f, 2.090f, 2.355f, 2.169f, 2.249f, 1.748f, 2.794f
};
// Indexed by how many corners of a triangle are cached. One cached corner costs two misses, so such a triangle waits.
constexpr float SCORE_BY_CACHED_CORNERS[4] = { 0.0f, -0.8f, 0.52f, 0.2f };

float get_vertex_score(uint32_t in_position, uint32_t in_live) {
	return SCORE_BY_POSITION[in_position] + SCORE_BY_VALENCE[MIN(in_live, MAX_SCORED_VALENCE)];
}

struct VertexState {
	// The triangles not yet drawn at this vertex, a run in CacheOrder::triangles.
	uint32_t live = 0;
	uint32_t start = 0;
	uint32_t position = NOT_CACHED;
};

// A triangle with a corner in the modeled cache. The low two bits of key count its cached corners, the rest is the triangle.
// The corners are copied in so a scan reads one packed list.
struct Candidate {
	uint32_t corners[3];
	uint32_t key;
};

// Picks triangles one at a time, each the best scored triangle with a corner in the modeled cache.
class CacheOrder final {
	const uint32_t *indices = nullptr;
	uint32_t triangle_count = 0;
	LocalVector<VertexState> vertices;
	LocalVector<float> scores;
	LocalVector<uint32_t> triangles;
	// Each triangle's place in candidates, or NO_SLOT, or DRAWN.
	LocalVector<uint32_t> slots;
	LocalVector<Candidate> candidates;
	uint32_t first_undrawn = 0;
	// Vertices that fell off the cache with triangles left, the latest last. The top always has triangles left.
	LocalVector<uint32_t> dropped;
	uint32_t cache[MODELED_CACHE] = {};
	uint32_t cache_size = 0;

	Span<uint32_t> get_live(uint32_t in_vertex) const {
		const VertexState &vertex = vertices.ptr()[in_vertex];
		return Span<uint32_t>(triangles.ptr() + vertex.start, vertex.live);
	}

	float get_triangle_score(const uint32_t *in_corners) const {
		const float *score = scores.ptr();
		return score[in_corners[0]] + score[in_corners[1]] + score[in_corners[2]];
	}

	void remove_live(uint32_t in_vertex, uint32_t in_triangle) {
		VertexState &vertex = vertices.ptr()[in_vertex];
		uint32_t *live = triangles.ptr() + vertex.start;
		for (uint32_t i = 0; i < vertex.live; i++) {
			if (live[i] == in_triangle) {
				live[i] = live[--vertex.live];
				return;
			}
		}
	}

	void rescore(uint32_t in_vertex) {
		const VertexState &vertex = vertices.ptr()[in_vertex];
		scores.ptr()[in_vertex] = get_vertex_score(vertex.position, vertex.live);
	}

	// Moves the last candidate into in_slot. The caller then sets the slot of the dropped triangle,
	// which also covers the case where the dropped candidate was the last.
	void drop_candidate(uint32_t in_slot) {
		const Candidate last = candidates.ptr()[candidates.size() - 1];
		candidates.ptr()[in_slot] = last;
		slots.ptr()[last.key >> 2] = in_slot;
		candidates.resize(candidates.size() - 1);
	}

	// in_vertex has just come into the cache, so each of its triangles gains a cached corner.
	void enter(uint32_t in_vertex) {
		for (const uint32_t triangle : get_live(in_vertex)) {
			uint32_t &slot = slots.ptr()[triangle];
			if (slot != NO_SLOT) {
				candidates.ptr()[slot].key++;
				continue;
			}
			slot = candidates.size();
			const uint32_t *corners = indices + triangle * 3;
			candidates.push_back({ { corners[0], corners[1], corners[2] }, (triangle << 2) | 1 });
		}
	}

	// in_vertex has just fallen off the cache, so each of its triangles loses a cached corner.
	void leave(uint32_t in_vertex) {
		for (const uint32_t triangle : get_live(in_vertex)) {
			uint32_t &slot = slots.ptr()[triangle];
			if ((--candidates.ptr()[slot].key & 3) == 0) {
				drop_candidate(slot);
				slot = NO_SLOT;
			}
		}
	}

	// Each corner not in the cache comes in. A degenerate triangle names a vertex twice, and it comes in once.
	uint32_t enter_missed(const uint32_t *in_corners, uint32_t *out_next) {
		uint32_t missed = 0;
		for (uint32_t i = 0; i < 3; i++) {
			const uint32_t corner = in_corners[i];
			uint32_t &position = vertices.ptr()[corner].position;
			if (position == NOT_CACHED) {
				position = 0;
				out_next[missed++] = corner;
				enter(corner);
			}
		}
		return missed;
	}

	// As in FIFO hardware, missed corners go in at the front and push the oldest entries off the end.
	void shift_cache(uint32_t *in_next, uint32_t in_missed) {
		memcpy(in_next + in_missed, cache, cache_size * sizeof(uint32_t));
		const uint32_t total = in_missed + cache_size;
		cache_size = MIN(total, MODELED_CACHE);
		for (uint32_t i = 0; i < cache_size; i++) {
			vertices.ptr()[in_next[i]].position = i;
			rescore(in_next[i]);
		}
		for (uint32_t i = cache_size; i < total; i++) {
			const uint32_t vertex = in_next[i];
			vertices.ptr()[vertex].position = NOT_CACHED;
			rescore(vertex);
			leave(vertex);
			if (vertices.ptr()[vertex].live > 0) {
				dropped.push_back(vertex);
			}
		}
		memcpy(cache, in_next, cache_size * sizeof(uint32_t));
	}

	uint32_t find_best_candidate() const {
		uint32_t best = NO_TRIANGLE;
		float best_score = -FLT_MAX;
		for (const Candidate &candidate : candidates) {
			const float score = get_triangle_score(candidate.corners) + SCORE_BY_CACHED_CORNERS[candidate.key & 3];
			// Selects without a branch, as which candidate wins is hard to predict.
			const bool better = score > best_score;
			best = better ? candidate.key >> 2 : best;
			best_score = better ? score : best_score;
		}
		return best;
	}

	uint32_t find_best_at(uint32_t in_vertex) const {
		uint32_t best = NO_TRIANGLE;
		float best_score = -FLT_MAX;
		for (const uint32_t triangle : get_live(in_vertex)) {
			const float score = get_triangle_score(indices + triangle * 3);
			if (score > best_score) {
				best = triangle;
				best_score = score;
			}
		}
		return best;
	}

public:
	CacheOrder(Span<uint32_t> in_indices_arg, uint32_t in_vertex_count) :
			indices(in_indices_arg.ptr()), triangle_count(in_indices_arg.size() / 3) {
		vertices.resize(in_vertex_count);
		for (const uint32_t index : in_indices_arg) {
			vertices.ptr()[index].live++;
		}
		// Each start is first the end of its vertex's run, then counts down as the run fills.
		uint32_t end = 0;
		for (VertexState &vertex : vertices) {
			end += vertex.live;
			vertex.start = end;
		}
		triangles.resize(in_indices_arg.size());
		for (uint32_t i = 0; i < in_indices_arg.size(); i++) {
			triangles.ptr()[--vertices.ptr()[in_indices_arg.ptr()[i]].start] = i / 3;
		}
		scores.resize(in_vertex_count);
		for (uint32_t i = 0; i < in_vertex_count; i++) {
			rescore(i);
		}
		slots.resize(triangle_count);
		memset(slots.ptr(), 0xff, triangle_count * sizeof(uint32_t));
		// Growing the list from empty costs more than the order itself on a small mesh.
		candidates.reserve(MIN(triangle_count, MAX_RESERVED_CANDIDATES));
	}

	void draw(uint32_t in_triangle) {
		uint32_t &slot = slots.ptr()[in_triangle];
		if (slot != NO_SLOT) {
			drop_candidate(slot);
		}
		slot = DRAWN;
		while (first_undrawn < triangle_count && slots.ptr()[first_undrawn] == DRAWN) {
			first_undrawn++;
		}
		const uint32_t *corners = indices + in_triangle * 3;
		for (uint32_t i = 0; i < 3; i++) {
			remove_live(corners[i], in_triangle);
		}
		uint32_t next[MODELED_CACHE + 3];
		const uint32_t missed = enter_missed(corners, next);
		if (missed > 0) {
			shift_cache(next, missed);
		} else {
			// A hit moves no entry, so only the corners change score.
			for (uint32_t i = 0; i < 3; i++) {
				rescore(corners[i]);
			}
		}
		while (!dropped.is_empty() && vertices.ptr()[dropped.ptr()[dropped.size() - 1]].live == 0) {
			dropped.resize(dropped.size() - 1);
		}
	}

	// The best triangle with a corner in the cache. At a dead end, the best triangle of the vertex that fell off last.
	// With neither, the first triangle not yet drawn.
	uint32_t find_next() const {
		const uint32_t cached = find_best_candidate();
		if (cached != NO_TRIANGLE) {
			return cached;
		}
		if (!dropped.is_empty()) {
			return find_best_at(dropped.ptr()[dropped.size() - 1]);
		}
		return first_undrawn;
	}
};

// One pass with no branch vectorizes, so the loops that then use the indices need no check of their own.
bool are_indices_below(Span<uint32_t> in_indices_arg, uint32_t in_limit) {
	uint32_t largest = 0;
	for (const uint32_t index : in_indices_arg) {
		largest = MAX(largest, index);
	}
	return in_indices_arg.is_empty() || largest < in_limit;
}

} // namespace

uint32_t generate_vertex_remap(uint32_t *out_remap, Span<uint32_t> in_indices_arg, Span<uint8_t> in_vertices, uint32_t in_vertex_size) {
	RETURN_VALUE_IF(in_vertex_size == 0 || in_vertices.size() % in_vertex_size != 0, 0);
	memset(out_remap, 0xff, in_vertices.size() / in_vertex_size * sizeof(uint32_t));
	uint32_t unique_count = 0;
	with_vertex_size(in_vertex_size, [&](auto in_size_arg) {
		unique_count = build_remap<decltype(in_size_arg)::value>(out_remap, in_indices_arg, in_vertices, in_vertex_size);
	});
	return unique_count;
}

void remap_vertices(uint8_t *out_destination, Span<uint8_t> in_vertices, uint32_t in_vertex_size, Span<uint32_t> in_remap) {
	RETURN_IF(in_vertices.size() != size_t(in_remap.size()) * in_vertex_size);
	LocalVector<uint8_t> copy;
	const uint8_t *source = in_vertices.ptr();
	if (source == out_destination) {
		// A vertex can move to a place whose vertex is not yet read.
		copy.resize(in_vertices.size());
		memcpy(copy.ptr(), source, in_vertices.size());
		source = copy.ptr();
	}
	with_vertex_size(in_vertex_size, [&](auto in_size_arg) {
		copy_vertices<decltype(in_size_arg)::value>(out_destination, source, in_vertex_size, in_remap);
	});
}

void remap_indices(uint32_t *out_destination, Span<uint32_t> in_indices_arg, Span<uint32_t> in_remap) {
	for (uint64_t i = 0; i < in_indices_arg.size(); i++) {
		const uint32_t index = in_indices_arg.ptr()[i];
		RETURN_IF_BAD_UNSIGNED_INDEX(index, in_remap.size());
		out_destination[i] = in_remap.ptr()[index];
	}
}

void optimize_vertex_cache(uint32_t *out_destination, Span<uint32_t> in_indices_arg, uint32_t in_vertex_count) {
	RETURN_IF(in_indices_arg.size() % 3 != 0 || in_indices_arg.size() / 3 > MAX_TRIANGLES);
	RETURN_IF(!are_indices_below(in_indices_arg, in_vertex_count));
	LocalVector<uint32_t> copy;
	if (in_indices_arg.ptr() == out_destination) {
		// Triangles are read in the order they are picked, after earlier ones are written over them.
		copy.resize(in_indices_arg.size());
		memcpy(copy.ptr(), in_indices_arg.ptr(), in_indices_arg.size() * sizeof(uint32_t));
		in_indices_arg = copy;
	}
	CacheOrder order(in_indices_arg, in_vertex_count);
	const uint32_t triangle_count = in_indices_arg.size() / 3;
	uint32_t triangle = 0;
	for (uint32_t i = 0; i < triangle_count; i++) {
		memcpy(out_destination + i * 3, in_indices_arg.ptr() + triangle * 3, 3 * sizeof(uint32_t));
		order.draw(triangle);
		triangle = order.find_next();
	}
}

uint32_t optimize_vertex_fetch_remap(uint32_t *out_remap, Span<uint32_t> in_indices_arg, uint32_t in_vertex_count) {
	memset(out_remap, 0xff, in_vertex_count * sizeof(uint32_t));
	RETURN_VALUE_IF(!are_indices_below(in_indices_arg, in_vertex_count), 0);
	uint32_t used_count = 0;
	for (const uint32_t index : in_indices_arg) {
		if (out_remap[index] == UNUSED_VERTEX) {
			out_remap[index] = used_count++;
		}
	}
	return used_count;
}

} // namespace MeshTools
