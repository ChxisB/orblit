/**************************************************************************/
/*  webgpu_state_cache.h                                                  */

#pragma once

#include "backends/webgpu/webgpu_binding.h"

#include <cstring>
#include <iterator>
#include <unordered_map>
#include <vector>

namespace WebGPU {

// A cache keyed by a list of words, for objects the browser makes immutable, such as bind groups.
// The words carry handle ids. An id has a generation (library_webgpu.js), so an entry made from a
// resource that was freed can never match a new resource, and sweeping only has to bound memory.
template <class V>
class KeyCache final {
	struct WordsHash {
		size_t operator()(const std::vector<uint32_t> &in_key) const {
			uint64_t h = 1469598103934665603ULL;
			for (const uint32_t word : in_key) {
				h = (h ^ word) * 1099511628211ULL;
			}
			return static_cast<size_t>(h ^ (h >> 32));
		}
	};

	struct Entry {
		V value;
		uint32_t last_used = 0;
	};

	static constexpr uint32_t SWEEP_INTERVAL = 32;

	std::unordered_map<std::vector<uint32_t>, Entry, WordsHash> entries;
	uint32_t frame = 0;
	uint32_t hits = 0;
	uint32_t misses = 0;

public:
	// Returns the cached value, or makes one with in_create. The reference holds until the next begin_frame.
	template <class Create>
	const V &acquire(const std::vector<uint32_t> &in_key, Create in_create) {
		const auto found = entries.find(in_key);
		if (found != entries.end()) {
			hits++;
			found->second.last_used = frame;
			return found->second.value;
		}
		misses++;
		Entry entry;
		entry.value = in_create();
		entry.last_used = frame;
		return entries.emplace(in_key, static_cast<Entry &&>(entry)).first->second.value;
	}

	// Drops the entries nothing asked for in the last in_max_age frames, checked every SWEEP_INTERVAL frames.
	void begin_frame(uint32_t in_max_age) {
		frame++;
		if (frame % SWEEP_INTERVAL != 0) {
			return;
		}
		for (auto it = entries.begin(); it != entries.end();) {
			it = frame - it->second.last_used > in_max_age ? entries.erase(it) : std::next(it);
		}
	}

	[[nodiscard]] uint32_t hit_count() const { return hits; }
	[[nodiscard]] uint32_t miss_count() const { return misses; }
	[[nodiscard]] size_t size() const { return entries.size(); }
};

// Fills out_key from a layout and the entries of its group. Pass the same vector each call so it keeps its memory.
inline void bind_group_key(const BindGroupLayout &in_layout, const BindGroupEntry *in_entries, int in_count, std::vector<uint32_t> &out_key) {
	out_key.clear();
	out_key.push_back(static_cast<uint32_t>(in_layout.get()));
	for (int i = 0; i < in_count; i++) {
		const BindGroupEntry &e = in_entries[i];
		out_key.push_back(e.binding);
		out_key.push_back(e.kind);
		out_key.push_back(static_cast<uint32_t>(e.handle));
		out_key.push_back(e.offset);
		out_key.push_back(e.size);
	}
}

// Stands in for push constants, which WebGPU lacks. Each draw writes its small block into a CPU copy and
// binds a window of one uniform buffer at a dynamic offset. flush sends the whole frame in one call.
// The queue runs a write and a submit in call order, so one frame can reuse the space of the last one.
class UniformRing final {
	Buffer buffer;
	std::vector<uint8_t> staging;
	uint32_t cursor = 0;
	uint32_t overflows = 0;

public:
	// A dynamic uniform offset must be a multiple of 256 on every adapter.
	static constexpr uint32_t ALIGNMENT = 256;
	static constexpr uint32_t FULL = UINT32_MAX;

	// in_capacity is rounded up to the alignment. The translator writes a push constant block as a read only
	// storage buffer, so the ring is one.
	explicit UniformRing(uint32_t in_capacity) :
			buffer(buffer_create(align_up(in_capacity), BufferUsage::STORAGE | BufferUsage::COPY_DST)),
			staging(align_up(in_capacity)) {}

	[[nodiscard]] static constexpr uint32_t align_up(uint32_t in_size_arg) { return (in_size_arg + ALIGNMENT - 1) / ALIGNMENT * ALIGNMENT; }

	void begin_frame() { cursor = 0; }

	// Returns the offset of a copy of the data, or FULL when the frame used the whole ring.
	[[nodiscard]] uint32_t push(const void *in_data_arg, uint32_t in_size_arg) {
		const uint32_t slot = align_up(in_size_arg);
		if (slot == 0 || slot > staging.size() - cursor) {
			overflows++;
			return FULL;
		}
		const uint32_t offset = cursor;
		std::memcpy(staging.data() + offset, in_data_arg, in_size_arg);
		cursor += slot;
		return offset;
	}

	// Call before the submit that draws with the offsets.
	void flush() const {
		if (cursor != 0) {
			buffer_write(buffer, 0, staging.data(), cursor);
		}
	}

	[[nodiscard]] const Buffer &get_buffer() const { return buffer; }
	[[nodiscard]] uint32_t get_capacity() const { return static_cast<uint32_t>(staging.size()); }
	[[nodiscard]] uint32_t get_used() const { return cursor; }
	[[nodiscard]] uint32_t get_overflow_count() const { return overflows; }
};

} //namespace WebGPU
