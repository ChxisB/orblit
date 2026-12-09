/**************************************************************************/
/*  mesh_tools.cpp                                                        */

#include "mesh_tools.h"

#include "core/containers/hashfuncs.h"
#include "core/containers/local_vector.h"
#include "core/error/error_macros.h"
#include "core/math/math_funcs_binary.h"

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

} // namespace

uint32_t generate_vertex_remap(uint32_t *r_remap, Span<uint32_t> p_indices, Span<uint8_t> p_vertices, uint32_t p_vertex_size) {
	ERR_FAIL_COND_V(p_vertex_size == 0 || p_vertices.size() % p_vertex_size != 0, 0);
	memset(r_remap, 0xff, p_vertices.size() / p_vertex_size * sizeof(uint32_t));
	uint32_t unique_count = 0;
	with_vertex_size(p_vertex_size, [&](auto p_size) {
		unique_count = build_remap<decltype(p_size)::value>(r_remap, p_indices, p_vertices, p_vertex_size);
	});
	return unique_count;
}

void remap_vertices(uint8_t *r_destination, Span<uint8_t> p_vertices, uint32_t p_vertex_size, Span<uint32_t> p_remap) {
	ERR_FAIL_COND(p_vertices.size() != size_t(p_remap.size()) * p_vertex_size);
	LocalVector<uint8_t> copy;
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

} // namespace MeshTools
