/**************************************************************************/
/*  mesh_tools.cpp                                                        */

#include "mesh_tools.h"

#include "core/containers/hashfuncs.h"
#include "core/containers/local_vector.h"
#include "core/error/error_macros.h"
#include "core/math/math_funcs.h"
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

	Span<uint32_t> get_triangles(uint32_t in_vertex) const {
		const VertexState &vertex = vertices[in_vertex];
		return Span<uint32_t>(triangles + vertex.start, vertex.count);
	}

	float get_candidate_score(const Candidate &in_candidate) const {
		return scores[uint32_t(in_candidate.corners)] + scores[in_candidate.corners >> 32] + scores[uint32_t(in_candidate.corner_and_key)];
	}
	float get_triangle_score(const uint32_t *in_corners) const {
		return scores[in_corners[0]] + scores[in_corners[1]] + scores[in_corners[2]];
	}

	void rescore(uint32_t in_vertex) {
		const VertexState &vertex = vertices[in_vertex];
		scores[in_vertex] = get_vertex_score(vertex.position, vertex.live);
	}

	// Moves the last candidate into in_slot. The caller then sets the slot of the dropped triangle,
	// which also covers the case where the dropped candidate was the last.
	void drop_candidate(uint32_t in_slot) {
		const Candidate last = candidates[--candidate_count];
		candidates[in_slot] = last;
		slots[last.get_key() >> 2] = in_slot;
	}

	// in_vertex has just come into the cache, so each of its triangles not yet drawn gains a cached corner.
	void enter(uint32_t in_vertex) {
		uint32_t count = candidate_count;
		for (const uint32_t triangle : get_triangles(in_vertex)) {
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
	// in_vertex has just fallen off the cache, so each of its triangles loses a cached corner.
	void leave(uint32_t in_vertex) {
		for (const uint32_t triangle : get_triangles(in_vertex)) {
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
	uint32_t enter_missed(const uint32_t *in_corners) {
		uint32_t missed = 0;
		for (uint32_t i = 0; i < 3; i++) {
			const uint32_t corner = in_corners[i];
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
	void shift_cache(uint32_t in_missed) {
		cache_head -= in_missed;
		const uint32_t total = in_missed + cache_size;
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

	uint32_t find_best_at(uint32_t in_vertex) const {
		uint32_t best = NO_TRIANGLE;
		float best_score = -FLT_MAX;
		for (const uint32_t triangle : get_triangles(in_vertex)) {
			const float score = get_triangle_score(indices + triangle * 3);
			if (slots[triangle] != DRAWN && score > best_score) {
				best = triangle;
				best_score = score;
			}
		}
		return best;
	}

public:
	// Pages of out_storage that a large mesh never touches cost nothing.
	CacheOrder(Span<uint32_t> in_indices_arg, uint32_t in_vertex_count, LocalVector<uint32_t, uint64_t> &out_storage) :
			indices(in_indices_arg.ptr()), triangle_count(in_indices_arg.size() / 3) {
		constexpr uint64_t VERTEX_WORDS = (sizeof(VertexState) + sizeof(float)) / sizeof(uint32_t);
		constexpr uint64_t CANDIDATE_WORDS = sizeof(Candidate) / sizeof(uint32_t);
		constexpr uint64_t TRIANGLE_WORDS = 3 + 1 + 3 + CANDIDATE_WORDS;
		out_storage.resize_uninitialized(in_vertex_count * VERTEX_WORDS + triangle_count * TRIANGLE_WORDS + CANDIDATE_WORDS + CACHE_MASK + 1);
		// The candidates come first, as the block starts aligned for their 64 bit words.
		candidates = reinterpret_cast<Candidate *>(out_storage.ptr());
		vertices = reinterpret_cast<VertexState *>(candidates + triangle_count + 1);
		scores = reinterpret_cast<float *>(vertices + in_vertex_count);
		triangles = reinterpret_cast<uint32_t *>(scores + in_vertex_count);
		slots = triangles + in_indices_arg.size();
		cache = slots + triangle_count;
		dropped = cache + CACHE_MASK + 1;
		for (uint32_t i = 0; i < in_vertex_count; i++) {
			vertices[i] = VertexState();
		}
		for (const uint32_t index : in_indices_arg) {
			vertices[index].count++;
		}
		// Each start is first the end of its vertex's run, then counts down as the run fills.
		uint32_t end = 0;
		for (uint32_t i = 0; i < in_vertex_count; i++) {
			vertices[i].live = vertices[i].count;
			end += vertices[i].count;
			vertices[i].start = end;
			rescore(i);
		}
		for (uint32_t i = 0; i < in_indices_arg.size(); i++) {
			triangles[--vertices[in_indices_arg.ptr()[i]].start] = i / 3;
		}
		memset(slots, 0xff, triangle_count * sizeof(uint32_t));
	}

	void draw(uint32_t in_triangle) {
		uint32_t &slot = slots[in_triangle];
		if (slot != NO_SLOT) {
			drop_candidate(slot);
		}
		slot = DRAWN;
		while (first_undrawn < triangle_count && slots[first_undrawn] == DRAWN) {
			first_undrawn++;
		}
		const uint32_t *corners = indices + in_triangle * 3;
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
void clear_remap(uint32_t *out_remap, uint64_t in_vertex_count) {
	if (in_vertex_count > 0) {
		memset(out_remap, 0xff, in_vertex_count * sizeof(uint32_t));
	}
}

// One pass with no branch vectorizes, so the loops that then use the indices need no check of their own.
bool are_indices_below(Span<uint32_t> in_indices_arg, uint32_t in_limit) {
	uint32_t largest = 0;
	for (const uint32_t index : in_indices_arg) {
		largest = MAX(largest, index);
	}
	return in_indices_arg.is_empty() || largest < in_limit;
}

// Fetch remap checks this many indices, then numbers them while they are still in the L1 cache.
constexpr uint64_t FETCH_CHUNK = 4096;

// Fetch remap reads this many indices before it numbers any of them.
constexpr uint32_t FETCH_GROUP = 8;

// Gives in_vertex the next number if it has none.
_FORCE_INLINE_ void number_first_use(uint32_t *out_remap, uint32_t in_vertex, uint32_t &out_used_count) {
	// Most indices name a vertex already numbered. The hint keeps that path free of taken branches.
	if (unlikely(out_remap[in_vertex] == UNUSED_VERTEX)) {
		out_remap[in_vertex] = out_used_count++;
	}
}

// Numbers each vertex not yet numbered in the order of its first use, from in_used_count on.
// Inlined, the count is kept in memory, as the compiler takes the hinted branch to be colder than it is.
// Returns the new count. A count passed by reference could alias the remap, and would be read again after each store.
_NO_INLINE_ uint32_t number_first_uses(uint32_t *out_remap, Span<uint32_t> in_indices_arg, uint32_t in_used_count) {
	uint32_t used_count = in_used_count;
	const uint32_t *index = in_indices_arg.ptr();
	const uint32_t *const end = index + in_indices_arg.size();
	// A store to the remap could change an index read after it, so the compiler reads each index late and alone.
	// Copied out first, the indices load in pairs. One loop branch serves the whole group.
	for (; size_t(end - index) >= FETCH_GROUP; index += FETCH_GROUP) {
		uint32_t group[FETCH_GROUP];
		memcpy(group, index, sizeof(group));
		// Written out, as not every compiler unrolls a loop over the group.
		number_first_use(out_remap, group[0], used_count);
		number_first_use(out_remap, group[1], used_count);
		number_first_use(out_remap, group[2], used_count);
		number_first_use(out_remap, group[3], used_count);
		number_first_use(out_remap, group[4], used_count);
		number_first_use(out_remap, group[5], used_count);
		number_first_use(out_remap, group[6], used_count);
		number_first_use(out_remap, group[7], used_count);
	}
	for (; index != end; index++) {
		number_first_use(out_remap, *index, used_count);
	}
	return used_count;
}

// The tangent code works in float in every build, as the vertices do.
struct Float3 final {
	float x = 0.0f;
	float y = 0.0f;
	float z = 0.0f;
};

_FORCE_INLINE_ Float3 operator-(const Float3 &in_a_arg, const Float3 &in_b_arg) {
	return { in_a_arg.x - in_b_arg.x, in_a_arg.y - in_b_arg.y, in_a_arg.z - in_b_arg.z };
}
_FORCE_INLINE_ Float3 operator*(const Float3 &in_a_arg, float in_scale) {
	return { in_a_arg.x * in_scale, in_a_arg.y * in_scale, in_a_arg.z * in_scale };
}
_FORCE_INLINE_ float dot(const Float3 &in_a_arg, const Float3 &in_b_arg) {
	return in_a_arg.x * in_b_arg.x + in_a_arg.y * in_b_arg.y + in_a_arg.z * in_b_arg.z;
}
_FORCE_INLINE_ Float3 cross(const Float3 &in_a_arg, const Float3 &in_b_arg) {
	return { in_a_arg.y * in_b_arg.z - in_a_arg.z * in_b_arg.y, in_a_arg.z * in_b_arg.x - in_a_arg.x * in_b_arg.z, in_a_arg.x * in_b_arg.y - in_a_arg.y * in_b_arg.x };
}
_FORCE_INLINE_ Float3 load_float3(const float *in_values_arg) {
	return { in_values_arg[0], in_values_arg[1], in_values_arg[2] };
}

// The vector at unit length, or zero for a vector too short to have a direction.
_FORCE_INLINE_ Float3 normalized(const Float3 &in_vector) {
	const float length_squared = dot(in_vector, in_vector);
	return length_squared > FLT_MIN ? in_vector * (1.0f / Math::sqrt(length_squared)) : Float3();
}

// The part of in_vector across the unit in_normal, at unit length. A vector along the normal, or zero, gives zero.
_FORCE_INLINE_ Float3 flatten(const Float3 &in_vector, const Float3 &in_normal) {
	return normalized(in_vector - in_normal * dot(in_normal, in_vector));
}

// Any unit vector across in_normal, for a vertex that no face gives a tangent.
Float3 get_any_tangent(const Float3 &in_normal) {
	const Float3 axis = Math::abs(in_normal.x) < 0.9f ? Float3{ 1.0f, 0.0f, 0.0f } : Float3{ 0.0f, 1.0f, 0.0f };
	return flatten(axis, in_normal);
}

// The unit direction in which U grows across a face. It is zero when the UVs enclose no area.
struct FaceFrame final {
	Float3 tangent;
	// False where the UVs turn the face over, so its bitangent runs the other way.
	bool keeps_winding = false;
};

FaceFrame get_face_frame(const TangentVertex &in_a_arg, const TangentVertex &in_b_arg, const TangentVertex &in_c) {
	const Float3 edge1 = load_float3(in_b_arg.position) - load_float3(in_a_arg.position);
	const Float3 edge2 = load_float3(in_c.position) - load_float3(in_a_arg.position);
	const float du1 = in_b_arg.uv[0] - in_a_arg.uv[0];
	const float dv1 = in_b_arg.uv[1] - in_a_arg.uv[1];
	const float du2 = in_c.uv[0] - in_a_arg.uv[0];
	const float dv2 = in_c.uv[1] - in_a_arg.uv[1];
	// Twice the signed area of the face in UV space. The vector below is that area times the position's change along U.
	const float area = du1 * dv2 - du2 * dv1;
	const Float3 along_u = edge1 * dv2 - edge2 * dv1;
	const float length_squared = dot(along_u, along_u);
	FaceFrame frame;
	frame.keeps_winding = area > 0.0f;
	// A face with two corners at one place, or in a line, has no plane to take a tangent from.
	const Float3 normal = cross(edge1, edge2);
	const bool is_flat = dot(normal, normal) <= FLT_EPSILON * FLT_EPSILON * dot(edge1, edge1) * dot(edge2, edge2);
	if (!is_flat && Math::abs(area) > FLT_MIN && length_squared > FLT_MIN) {
		frame.tangent = along_u * ((area > 0.0f ? 1.0f : -1.0f) / Math::sqrt(length_squared));
	}
	return frame;
}

// acos for a cosine from -1 to 1, as a seventh degree fit (Abramowitz and Stegun 4.4.46) with an error under 1e-7.
// No branch depends on the value, as libm's acos takes a different path for each range of its input.
_FORCE_INLINE_ float get_arc_cosine(float in_cosine) {
	const float x = MIN(Math::abs(in_cosine), 1.0f);
	float poly = -0.0012624911f;
	poly = poly * x + 0.0066700901f;
	poly = poly * x - 0.0170881256f;
	poly = poly * x + 0.0308918810f;
	poly = poly * x - 0.0501743046f;
	poly = poly * x + 0.0889789874f;
	poly = poly * x - 0.2145988016f;
	poly = poly * x + 1.5707963050f;
	const float angle = poly * Math::sqrt(1.0f - x);
	return in_cosine < 0.0f ? float(Math::PI) - angle : angle;
}

// The angle of the face at a corner, measured across the vertex's normal.
// An edge along the normal has no direction across it, and counts as a right angle.
_FORCE_INLINE_ float get_corner_angle(const Float3 &in_corner, const Float3 &in_previous, const Float3 &in_next, const Float3 &in_normal) {
	const Float3 previous_edge = in_previous - in_corner;
	const Float3 next_edge = in_next - in_corner;
	const Float3 previous = previous_edge - in_normal * dot(in_normal, previous_edge);
	const Float3 next = next_edge - in_normal * dot(in_normal, next_edge);
	const float lengths_squared = dot(previous, previous) * dot(next, next);
	return get_arc_cosine(lengths_squared > FLT_MIN ? dot(previous, next) / Math::sqrt(lengths_squared) : 0.0f);
}

// The sums of the corner tangents, two for each distinct vertex of the remap, one for each winding. A sum is three floats.
struct TangentSums final {
	const TangentVertex *vertices = nullptr;
	const uint32_t *indices = nullptr;
	const uint32_t *remap = nullptr;
	float *sums = nullptr;

	// Adds a face's tangent to the sum of each corner's group, weighted by the angle at the corner.
	// Leaves each corner's group, then its w, in the first and last of its four floats in out_tangents_arg.
	void add_face(uint32_t in_face, float *out_tangents_arg) const {
		const uint32_t *corners = indices + size_t(in_face) * 3;
		const TangentVertex *vertices_of_face[3] = { vertices + corners[0], vertices + corners[1], vertices + corners[2] };
		const FaceFrame frame = get_face_frame(*vertices_of_face[0], *vertices_of_face[1], *vertices_of_face[2]);
		for (uint32_t c = 0; c < 3; c++) {
			const TangentVertex &vertex = *vertices_of_face[c];
			const Float3 normal = load_float3(vertex.normal);
			const float angle = get_corner_angle(load_float3(vertex.position),
					load_float3(vertices_of_face[(c + 2) % 3]->position), load_float3(vertices_of_face[(c + 1) % 3]->position), normal);
			const Float3 share = flatten(frame.tangent, normal) * angle;
			const uint32_t group = remap[corners[c]] * 2 + (frame.keeps_winding ? 1 : 0);
			float *sum = sums + size_t(group) * 3;
			sum[0] += share.x;
			sum[1] += share.y;
			sum[2] += share.z;
			float *tangent = out_tangents_arg + (size_t(in_face) * 3 + c) * 4;
			memcpy(tangent, &group, sizeof(group));
			tangent[3] = frame.keeps_winding ? 1.0f : -1.0f;
		}
	}
};

void normalize_sums(float *out_sums, size_t in_count) {
	for (size_t i = 0; i < in_count; i++) {
		float *sum = out_sums + i * 3;
		const Float3 unit = normalized(load_float3(sum));
		sum[0] = unit.x;
		sum[1] = unit.y;
		sum[2] = unit.z;
	}
}

_FORCE_INLINE_ bool has_direction(const Float3 &in_vector) {
	return dot(in_vector, in_vector) != 0.0f;
}

void write_corner_tangents(float *out_tangents_arg, const TangentSums &in_sums, Span<uint32_t> in_indices_arg) {
	for (size_t corner = 0; corner < in_indices_arg.size(); corner++) {
		float *tangent = out_tangents_arg + corner * 4;
		uint32_t group;
		memcpy(&group, tangent, sizeof(group));
		Float3 result = load_float3(in_sums.sums + size_t(group) * 3);
		const Float3 other_way = load_float3(in_sums.sums + size_t(group ^ 1) * 3);
		if (!has_direction(result) && has_direction(other_way)) {
			// A face that gives no tangent of its own takes the vertex's from the faces that turn the other way.
			result = other_way;
			tangent[3] = -tangent[3];
		}
		if (!has_direction(result)) {
			result = get_any_tangent(load_float3(in_sums.vertices[in_indices_arg.ptr()[corner]].normal));
		}
		tangent[0] = result.x;
		tangent[1] = result.y;
		tangent[2] = result.z;
	}
}

} // namespace

uint32_t generate_vertex_remap(uint32_t *out_remap, Span<uint32_t> in_indices_arg, Span<uint8_t> in_vertices, uint32_t in_vertex_size) {
	RETURN_VALUE_IF(in_vertex_size == 0 || in_vertices.size() % in_vertex_size != 0, 0);
	RETURN_VALUE_IF(in_vertices.size() / in_vertex_size > MAX_REMAP_VERTICES, 0);
	clear_remap(out_remap, in_vertices.size() / in_vertex_size);
	uint32_t unique_count = 0;
	with_vertex_size(in_vertex_size, [&](auto in_size_arg) {
		unique_count = build_remap<decltype(in_size_arg)::value>(out_remap, in_indices_arg, in_vertices, in_vertex_size);
	});
	return unique_count;
}

void remap_vertices(uint8_t *out_destination, Span<uint8_t> in_vertices, uint32_t in_vertex_size, Span<uint32_t> in_remap) {
	RETURN_IF(in_vertices.size() != size_t(in_remap.size()) * in_vertex_size);
	if (in_vertices.is_empty()) {
		return;
	}
	LocalVector<uint8_t, uint64_t> copy;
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
	if (in_indices_arg.is_empty()) {
		return;
	}
	LocalVector<uint32_t> copy;
	if (in_indices_arg.ptr() == out_destination) {
		// Triangles are read in the order they are picked, after earlier ones are written over them.
		copy.resize(in_indices_arg.size());
		memcpy(copy.ptr(), in_indices_arg.ptr(), in_indices_arg.size() * sizeof(uint32_t));
		in_indices_arg = copy;
	}
	LocalVector<uint32_t, uint64_t> storage;
	CacheOrder order(in_indices_arg, in_vertex_count, storage);
	const uint32_t triangle_count = in_indices_arg.size() / 3;
	uint32_t triangle = 0;
	for (uint32_t i = 0; i < triangle_count; i++) {
		memcpy(out_destination + i * 3, in_indices_arg.ptr() + triangle * 3, 3 * sizeof(uint32_t));
		order.draw(triangle);
		triangle = order.find_next();
	}
}

uint32_t optimize_vertex_fetch_remap(uint32_t *out_remap, Span<uint32_t> in_indices_arg, uint32_t in_vertex_count) {
	clear_remap(out_remap, in_vertex_count);
	uint32_t used_count = 0;
	for (uint64_t at = 0; at < in_indices_arg.size(); at += FETCH_CHUNK) {
		const Span<uint32_t> chunk(in_indices_arg.ptr() + at, MIN(FETCH_CHUNK, in_indices_arg.size() - at));
		if (!are_indices_below(chunk, in_vertex_count)) {
			clear_remap(out_remap, in_vertex_count);
			RETURN_VALUE_AFTER_ERROR_MSG(0, "An index names a vertex past the last.");
		}
		used_count = number_first_uses(out_remap, chunk, used_count);
	}
	return used_count;
}

void generate_tangents(float *out_tangents_arg, Span<uint32_t> in_indices_arg, Span<TangentVertex> in_vertices) {
	RETURN_IF(in_indices_arg.size() % 3 != 0);
	RETURN_IF(!are_indices_below(in_indices_arg, in_vertices.size()));
	if (in_indices_arg.is_empty()) {
		return;
	}
	LocalVector<uint32_t> remap;
	remap.resize(in_vertices.size());
	const Span<uint8_t> bytes(reinterpret_cast<const uint8_t *>(in_vertices.ptr()), in_vertices.size() * sizeof(TangentVertex));
	const uint32_t distinct_count = generate_vertex_remap(remap.ptr(), in_indices_arg, bytes, sizeof(TangentVertex));
	RETURN_IF(distinct_count == 0);
	// Two sums for each distinct vertex, one for each winding.
	const size_t sum_count = size_t(distinct_count) * 2;
	LocalVector<float> sums;
	sums.resize(sum_count * 3);
	memset(sums.ptr(), 0, sums.size() * sizeof(float));
	TangentSums state;
	state.vertices = in_vertices.ptr();
	state.indices = in_indices_arg.ptr();
	state.remap = remap.ptr();
	state.sums = sums.ptr();
	for (uint32_t face = 0; face < in_indices_arg.size() / 3; face++) {
		state.add_face(face, out_tangents_arg);
	}
	normalize_sums(sums.ptr(), sum_count);
	write_corner_tangents(out_tangents_arg, state, in_indices_arg);
}

void generate_tangents(float *out_tangents_arg, Span<TangentVertex> in_vertices) {
	LocalVector<uint32_t> indices;
	indices.resize(in_vertices.size());
	for (uint32_t i = 0; i < indices.size(); i++) {
		indices[i] = i;
	}
	generate_tangents(out_tangents_arg, indices, in_vertices);
}

} // namespace MeshTools
