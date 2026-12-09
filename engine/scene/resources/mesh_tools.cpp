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

// Runs p_work with the vertex size as a constant for the common sizes, so each memcpy and memcmp inlines.
// The constant is 0 for any other size, and the work reads the size it was given.
template <typename F>
void with_vertex_size(uint32_t p_vertex_size, F &&p_work) {
	switch (p_vertex_size) {
		case 4:
			p_work(std::integral_constant<uint32_t, 4>());
			break;
		case 8:
			p_work(std::integral_constant<uint32_t, 8>());
			break;
		case 12:
			p_work(std::integral_constant<uint32_t, 12>());
			break;
		case 16:
			p_work(std::integral_constant<uint32_t, 16>());
			break;
		case 24:
			p_work(std::integral_constant<uint32_t, 24>());
			break;
		case 32:
			p_work(std::integral_constant<uint32_t, 32>());
			break;
		default:
			p_work(std::integral_constant<uint32_t, 0>());
			break;
	}
}

// The table below holds a quarter more slots than vertices, rounded up to a power of two that must fit 32 bits.
constexpr uint64_t MAX_REMAP_VERTICES = uint64_t(1) << 30;

// Open addressing over vertex indices, keyed on each vertex's bytes.
template <uint32_t Size>
class VertexTable final {
	static constexpr uint32_t EMPTY = UINT32_MAX;

	LocalVector<uint32_t> slots;
	uint32_t mask = 0;
	const uint8_t *vertices = nullptr;
	uint32_t vertex_size = 0;

	uint32_t get_size() const { return Size == 0 ? vertex_size : Size; }
	const uint8_t *get_vertex(uint32_t p_index) const { return vertices + size_t(p_index) * get_size(); }

	uint32_t hash_vertex(const uint8_t *p_bytes) const {
		uint32_t hash = HASH_MURMUR3_SEED;
		uint32_t at = 0;
		for (; at + 4 <= get_size(); at += 4) {
			uint32_t word;
			memcpy(&word, p_bytes + at, 4);
			hash = hash_murmur3_one_32(word, hash);
		}
		for (; at < get_size(); at++) {
			hash = hash_murmur3_one_32(p_bytes[at], hash);
		}
		return hash_fmix32(hash);
	}

public:
	VertexTable(const uint8_t *p_vertices, uint32_t p_vertex_size, uint32_t p_vertex_count) :
			vertices(p_vertices), vertex_size(p_vertex_size) {
		// A quarter spare keeps probe runs short.
		const uint32_t capacity = Math::next_power_of_2(MAX(p_vertex_count + p_vertex_count / 4, 16u));
		slots.resize(capacity);
		memset(slots.ptr(), 0xff, capacity * sizeof(uint32_t));
		mask = capacity - 1;
	}

	// The slot that holds the first vertex with p_index's bytes, or the empty slot where it belongs.
	uint32_t &find_slot(uint32_t p_index) {
		const uint8_t *bytes = get_vertex(p_index);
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

	static bool is_empty(uint32_t p_slot) { return p_slot == EMPTY; }
};

template <uint32_t Size>
uint32_t build_remap(uint32_t *r_remap, Span<uint32_t> p_indices, Span<uint8_t> p_vertices, uint32_t p_vertex_size) {
	const uint32_t vertex_count = p_vertices.size() / p_vertex_size;
	VertexTable<Size> table(p_vertices.ptr(), p_vertex_size, vertex_count);
	uint32_t unique_count = 0;
	for (const uint32_t index : p_indices) {
		ERR_FAIL_UNSIGNED_INDEX_V(index, vertex_count, 0);
		if (r_remap[index] != UNUSED_VERTEX) {
			continue;
		}
		uint32_t &slot = table.find_slot(index);
		if (VertexTable<Size>::is_empty(slot)) {
			slot = index;
			r_remap[index] = unique_count++;
		} else {
			r_remap[index] = r_remap[slot];
		}
	}
	return unique_count;
}

template <uint32_t Size>
void copy_vertices(uint8_t *r_destination, const uint8_t *p_source, uint32_t p_vertex_size, Span<uint32_t> p_remap) {
	const uint32_t vertex_size = Size == 0 ? p_vertex_size : Size;
	const uint32_t vertex_count = p_remap.size();
	for (uint32_t i = 0; i < vertex_count; i++) {
		const uint32_t place = p_remap.ptr()[i];
		if (place >= vertex_count) {
			// One compare covers both an unused vertex and a broken remap.
			ERR_FAIL_COND(place != UNUSED_VERTEX);
			continue;
		}
		memcpy(r_destination + size_t(place) * vertex_size, p_source + size_t(i) * vertex_size, vertex_size);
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

float get_vertex_score(uint32_t p_position, uint32_t p_live) {
	return SCORE_BY_POSITION[p_position] + SCORE_BY_VALENCE[MIN(p_live, MAX_SCORED_VALENCE)];
}

struct VertexState final {
	// Every triangle at this vertex, a run in CacheOrder::triangles. Drawn triangles stay in the run.
	uint32_t count = 0;
	uint32_t start = 0;
	// How many of them are not yet drawn.
	uint32_t live = 0;
	uint32_t position = NOT_CACHED;
};

// A triangle with a corner in the modeled cache. The low two bits of key count its cached corners, the rest is the triangle.
// The corners are copied in and packed with the key into two words, so a scan reads one packed list.
struct Candidate final {
	// Corner 0 in the low half, corner 1 in the high half.
	uint64_t corners;
	// Corner 2 in the low half, the key in the high half.
	uint64_t corner_and_key;

	uint32_t get_key() const { return corner_and_key >> 32; }
};
constexpr uint64_t ONE_CACHED_CORNER = uint64_t(1) << 32;

// Picks triangles one at a time, each the best scored triangle with a corner in the modeled cache.
class CacheOrder final {
	// The cache is a ring of this many entries plus one. It holds the modeled cache and the three corners a draw adds.
	static constexpr uint32_t CACHE_MASK = 31;

	const uint32_t *indices = nullptr;
	uint32_t triangle_count = 0;
	// Every array below is part of one block that the caller owns, so a small mesh pays for one allocation.
	// A member that owned memory would have its address taken, and the compiler then keeps the whole order
	// in memory and reloads each pointer as it goes.
	VertexState *vertices = nullptr;
	float *scores = nullptr;
	uint32_t *triangles = nullptr;
	// Each triangle's place in candidates, or NO_SLOT, or DRAWN.
	uint32_t *slots = nullptr;
	// Room for every triangle and one entry more, so the list never grows. enter() writes each triangle past the end first.
	Candidate *candidates = nullptr;
	uint32_t candidate_count = 0;
	uint32_t first_undrawn = 0;
	// Vertices that fell off the cache with triangles left, the latest last. The top always has triangles left.
	// A vertex falls off at most once for each of its triangles, so there is room for every index.
	uint32_t *dropped = nullptr;
	uint32_t dropped_count = 0;
	// A miss moves no entry. Position p is at cache[(cache_head + p) & CACHE_MASK].
	uint32_t *cache = nullptr;
	uint32_t cache_head = 0;
	uint32_t cache_size = 0;

	Span<uint32_t> get_triangles(uint32_t p_vertex) const {
		const VertexState &vertex = vertices[p_vertex];
		return Span<uint32_t>(triangles + vertex.start, vertex.count);
	}

	float get_candidate_score(const Candidate &p_candidate) const {
		return scores[uint32_t(p_candidate.corners)] + scores[p_candidate.corners >> 32] + scores[uint32_t(p_candidate.corner_and_key)];
	}
	float get_triangle_score(const uint32_t *p_corners) const {
		return scores[p_corners[0]] + scores[p_corners[1]] + scores[p_corners[2]];
	}

	void rescore(uint32_t p_vertex) {
		const VertexState &vertex = vertices[p_vertex];
		scores[p_vertex] = get_vertex_score(vertex.position, vertex.live);
	}

	// Moves the last candidate into p_slot. The caller then sets the slot of the dropped triangle,
	// which also covers the case where the dropped candidate was the last.
	void drop_candidate(uint32_t p_slot) {
		const Candidate last = candidates[--candidate_count];
		candidates[p_slot] = last;
		slots[last.get_key() >> 2] = p_slot;
	}

	// p_vertex has just come into the cache, so each of its triangles not yet drawn gains a cached corner.
	void enter(uint32_t p_vertex) {
		uint32_t count = candidate_count;
		for (const uint32_t triangle : get_triangles(p_vertex)) {
			const uint32_t slot = slots[triangle];
			const uint32_t *corners = indices + triangle * 3;
			// Whether a triangle is listed, new or drawn is hard to predict, so no branch asks.
			// Each is written past the end of the list as a new candidate. Only a new one is then counted in.
			candidates[count] = { corners[0] | uint64_t(corners[1]) << 32, corners[2] | uint64_t(triangle) << 34 };
			candidates[slot < DRAWN ? slot : count].corner_and_key += ONE_CACHED_CORNER;
			slots[triangle] = slot == NO_SLOT ? count : slot;
			count += slot == NO_SLOT;
		}
		candidate_count = count;
	}
	// p_vertex has just fallen off the cache, so each of its triangles loses a cached corner.
	void leave(uint32_t p_vertex) {
		for (const uint32_t triangle : get_triangles(p_vertex)) {
			uint32_t &slot = slots[triangle];
			if (slot == DRAWN) {
				continue;
			}
			candidates[slot].corner_and_key -= ONE_CACHED_CORNER;
			if ((candidates[slot].get_key() & 3) == 0) {
				drop_candidate(slot);
				slot = NO_SLOT;
			}
		}
	}

	// Each corner not in the cache comes in ahead of the ring's front. As in FIFO hardware, a later corner ends up
	// nearer the front. A degenerate triangle names a vertex twice, and it comes in once.
	// Returns the count of corners that came in, as only the entering tells a vertex named twice from two misses.
	uint32_t enter_missed(const uint32_t *p_corners) {
		uint32_t missed = 0;
		for (uint32_t i = 0; i < 3; i++) {
			const uint32_t corner = p_corners[i];
			uint32_t &position = vertices[corner].position;
			if (position == NOT_CACHED) {
				position = 0;
				cache[(cache_head - 1 - missed) & CACHE_MASK] = corner;
				missed++;
				enter(corner);
			}
		}
		return missed;
	}

	// The missed corners become the front, which pushes the oldest entries off the end.
	void shift_cache(uint32_t p_missed) {
		cache_head -= p_missed;
		const uint32_t total = p_missed + cache_size;
		cache_size = MIN(total, MODELED_CACHE);
		for (uint32_t i = 0; i < cache_size; i++) {
			const uint32_t vertex = cache[(cache_head + i) & CACHE_MASK];
			VertexState &state = vertices[vertex];
			state.position = i;
			scores[vertex] = get_vertex_score(i, state.live);
		}
		for (uint32_t i = cache_size; i < total; i++) {
			const uint32_t vertex = cache[(cache_head + i) & CACHE_MASK];
			vertices[vertex].position = NOT_CACHED;
			rescore(vertex);
			// A vertex with no triangles left has no candidate to update.
			if (vertices[vertex].live > 0) {
				leave(vertex);
				dropped[dropped_count++] = vertex;
			}
		}
	}

	uint32_t find_best_candidate() const {
		uint32_t best = NO_TRIANGLE;
		float best_score = -FLT_MAX;
		// On an Apple M4 the whole order runs a quarter slower when this loop starts 16 bytes into a 64 byte line.
#if ORBLIT_HAS_CPP_ATTRIBUTE(clang::code_align)
		[[clang::code_align(64)]]
#endif
		for (const Candidate &candidate : Span<Candidate>(candidates, candidate_count)) {
			const float score = get_candidate_score(candidate) + SCORE_BY_CACHED_CORNERS[candidate.get_key() & 3];
			// Selects without a branch, as which candidate wins is hard to predict.
			const bool better = score > best_score;
			best = better ? candidate.get_key() >> 2 : best;
			best_score = better ? score : best_score;
		}
		return best;
	}

	uint32_t find_best_at(uint32_t p_vertex) const {
		uint32_t best = NO_TRIANGLE;
		float best_score = -FLT_MAX;
		for (const uint32_t triangle : get_triangles(p_vertex)) {
			const float score = get_triangle_score(indices + triangle * 3);
			if (slots[triangle] != DRAWN && score > best_score) {
				best = triangle;
				best_score = score;
			}
		}
		return best;
	}

public:
	// Pages of r_storage that a large mesh never touches cost nothing.
	CacheOrder(Span<uint32_t> p_indices, uint32_t p_vertex_count, LocalVector<uint32_t, uint64_t> &r_storage) :
			indices(p_indices.ptr()), triangle_count(p_indices.size() / 3) {
		constexpr uint64_t VERTEX_WORDS = (sizeof(VertexState) + sizeof(float)) / sizeof(uint32_t);
		constexpr uint64_t CANDIDATE_WORDS = sizeof(Candidate) / sizeof(uint32_t);
		constexpr uint64_t TRIANGLE_WORDS = 3 + 1 + 3 + CANDIDATE_WORDS;
		r_storage.resize_uninitialized(p_vertex_count * VERTEX_WORDS + triangle_count * TRIANGLE_WORDS + CANDIDATE_WORDS + CACHE_MASK + 1);
		// The candidates come first, as the block starts aligned for their 64 bit words.
		candidates = reinterpret_cast<Candidate *>(r_storage.ptr());
		vertices = reinterpret_cast<VertexState *>(candidates + triangle_count + 1);
		scores = reinterpret_cast<float *>(vertices + p_vertex_count);
		triangles = reinterpret_cast<uint32_t *>(scores + p_vertex_count);
		slots = triangles + p_indices.size();
		cache = slots + triangle_count;
		dropped = cache + CACHE_MASK + 1;
		for (uint32_t i = 0; i < p_vertex_count; i++) {
			vertices[i] = VertexState();
		}
		for (const uint32_t index : p_indices) {
			vertices[index].count++;
		}
		// Each start is first the end of its vertex's run, then counts down as the run fills.
		uint32_t end = 0;
		for (uint32_t i = 0; i < p_vertex_count; i++) {
			vertices[i].live = vertices[i].count;
			end += vertices[i].count;
			vertices[i].start = end;
			rescore(i);
		}
		for (uint32_t i = 0; i < p_indices.size(); i++) {
			triangles[--vertices[p_indices.ptr()[i]].start] = i / 3;
		}
		memset(slots, 0xff, triangle_count * sizeof(uint32_t));
	}

	void draw(uint32_t p_triangle) {
		uint32_t &slot = slots[p_triangle];
		if (slot != NO_SLOT) {
			drop_candidate(slot);
		}
		slot = DRAWN;
		while (first_undrawn < triangle_count && slots[first_undrawn] == DRAWN) {
			first_undrawn++;
		}
		const uint32_t *corners = indices + p_triangle * 3;
		for (uint32_t i = 0; i < 3; i++) {
			vertices[corners[i]].live--;
		}
		const uint32_t missed = enter_missed(corners);
		if (missed > 0) {
			shift_cache(missed);
		} else {
			// A hit moves no entry, so only the corners change score.
			for (uint32_t i = 0; i < 3; i++) {
				rescore(corners[i]);
			}
		}
		while (dropped_count > 0 && vertices[dropped[dropped_count - 1]].live == 0) {
			dropped_count--;
		}
	}

	// The best triangle with a corner in the cache. At a dead end, the best triangle of the vertex that fell off last.
	// With neither, the first triangle not yet drawn.
	uint32_t find_next() const {
		const uint32_t cached = find_best_candidate();
		if (cached != NO_TRIANGLE) {
			return cached;
		}
		if (dropped_count > 0) {
			return find_best_at(dropped[dropped_count - 1]);
		}
		return first_undrawn;
	}
};

// Marks every vertex unused. An empty remap has a null pointer, which memset must not be given.
void clear_remap(uint32_t *r_remap, uint64_t p_vertex_count) {
	if (p_vertex_count > 0) {
		memset(r_remap, 0xff, p_vertex_count * sizeof(uint32_t));
	}
}

// One pass with no branch vectorizes, so the loops that then use the indices need no check of their own.
bool are_indices_below(Span<uint32_t> p_indices, uint32_t p_limit) {
	uint32_t largest = 0;
	for (const uint32_t index : p_indices) {
		largest = MAX(largest, index);
	}
	return p_indices.is_empty() || largest < p_limit;
}

// Fetch remap checks this many indices, then numbers them while they are still in the L1 cache.
constexpr uint64_t FETCH_CHUNK = 4096;

// Fetch remap reads this many indices before it numbers any of them.
constexpr uint32_t FETCH_GROUP = 8;

// Gives p_vertex the next number if it has none.
_FORCE_INLINE_ void number_first_use(uint32_t *r_remap, uint32_t p_vertex, uint32_t &r_used_count) {
	// Most indices name a vertex already numbered. The hint keeps that path free of taken branches.
	if (unlikely(r_remap[p_vertex] == UNUSED_VERTEX)) {
		r_remap[p_vertex] = r_used_count++;
	}
}

// Numbers each vertex not yet numbered in the order of its first use, from p_used_count on.
// Inlined, the count is kept in memory, as the compiler takes the hinted branch to be colder than it is.
// Returns the new count. A count passed by reference could alias the remap, and would be read again after each store.
_NO_INLINE_ uint32_t number_first_uses(uint32_t *r_remap, Span<uint32_t> p_indices, uint32_t p_used_count) {
	uint32_t used_count = p_used_count;
	const uint32_t *index = p_indices.ptr();
	const uint32_t *const end = index + p_indices.size();
	// A store to the remap could change an index read after it, so the compiler reads each index late and alone.
	// Copied out first, the indices load in pairs. One loop branch serves the whole group.
	for (; size_t(end - index) >= FETCH_GROUP; index += FETCH_GROUP) {
		uint32_t group[FETCH_GROUP];
		memcpy(group, index, sizeof(group));
		// Written out, as not every compiler unrolls a loop over the group.
		number_first_use(r_remap, group[0], used_count);
		number_first_use(r_remap, group[1], used_count);
		number_first_use(r_remap, group[2], used_count);
		number_first_use(r_remap, group[3], used_count);
		number_first_use(r_remap, group[4], used_count);
		number_first_use(r_remap, group[5], used_count);
		number_first_use(r_remap, group[6], used_count);
		number_first_use(r_remap, group[7], used_count);
	}
	for (; index != end; index++) {
		number_first_use(r_remap, *index, used_count);
	}
	return used_count;
}

} // namespace

uint32_t generate_vertex_remap(uint32_t *r_remap, Span<uint32_t> p_indices, Span<uint8_t> p_vertices, uint32_t p_vertex_size) {
	ERR_FAIL_COND_V(p_vertex_size == 0 || p_vertices.size() % p_vertex_size != 0, 0);
	ERR_FAIL_COND_V(p_vertices.size() / p_vertex_size > MAX_REMAP_VERTICES, 0);
	clear_remap(r_remap, p_vertices.size() / p_vertex_size);
	uint32_t unique_count = 0;
	with_vertex_size(p_vertex_size, [&](auto p_size) {
		unique_count = build_remap<decltype(p_size)::value>(r_remap, p_indices, p_vertices, p_vertex_size);
	});
	return unique_count;
}

void remap_vertices(uint8_t *r_destination, Span<uint8_t> p_vertices, uint32_t p_vertex_size, Span<uint32_t> p_remap) {
	ERR_FAIL_COND(p_vertices.size() != size_t(p_remap.size()) * p_vertex_size);
	if (p_vertices.is_empty()) {
		return;
	}
	LocalVector<uint8_t, uint64_t> copy;
	const uint8_t *source = p_vertices.ptr();
	if (source == r_destination) {
		// A vertex can move to a place whose vertex is not yet read.
		copy.resize(p_vertices.size());
		memcpy(copy.ptr(), source, p_vertices.size());
		source = copy.ptr();
	}
	with_vertex_size(p_vertex_size, [&](auto p_size) {
		copy_vertices<decltype(p_size)::value>(r_destination, source, p_vertex_size, p_remap);
	});
}

void remap_indices(uint32_t *r_destination, Span<uint32_t> p_indices, Span<uint32_t> p_remap) {
	for (uint64_t i = 0; i < p_indices.size(); i++) {
		const uint32_t index = p_indices.ptr()[i];
		ERR_FAIL_UNSIGNED_INDEX(index, p_remap.size());
		r_destination[i] = p_remap.ptr()[index];
	}
}

void optimize_vertex_cache(uint32_t *r_destination, Span<uint32_t> p_indices, uint32_t p_vertex_count) {
	ERR_FAIL_COND(p_indices.size() % 3 != 0 || p_indices.size() / 3 > MAX_TRIANGLES);
	ERR_FAIL_COND(!are_indices_below(p_indices, p_vertex_count));
	if (p_indices.is_empty()) {
		return;
	}
	LocalVector<uint32_t> copy;
	if (p_indices.ptr() == r_destination) {
		// Triangles are read in the order they are picked, after earlier ones are written over them.
		copy.resize(p_indices.size());
		memcpy(copy.ptr(), p_indices.ptr(), p_indices.size() * sizeof(uint32_t));
		p_indices = copy;
	}
	LocalVector<uint32_t, uint64_t> storage;
	CacheOrder order(p_indices, p_vertex_count, storage);
	const uint32_t triangle_count = p_indices.size() / 3;
	uint32_t triangle = 0;
	for (uint32_t i = 0; i < triangle_count; i++) {
		memcpy(r_destination + i * 3, p_indices.ptr() + triangle * 3, 3 * sizeof(uint32_t));
		order.draw(triangle);
		triangle = order.find_next();
	}
}

uint32_t optimize_vertex_fetch_remap(uint32_t *r_remap, Span<uint32_t> p_indices, uint32_t p_vertex_count) {
	clear_remap(r_remap, p_vertex_count);
	uint32_t used_count = 0;
	for (uint64_t at = 0; at < p_indices.size(); at += FETCH_CHUNK) {
		const Span<uint32_t> chunk(p_indices.ptr() + at, MIN(FETCH_CHUNK, p_indices.size() - at));
		if (!are_indices_below(chunk, p_vertex_count)) {
			clear_remap(r_remap, p_vertex_count);
			ERR_FAIL_V_MSG(0, "An index names a vertex past the last.");
		}
		used_count = number_first_uses(r_remap, chunk, used_count);
	}
	return used_count;
}

} // namespace MeshTools
