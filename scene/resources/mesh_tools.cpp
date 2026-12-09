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

} // namespace MeshTools
