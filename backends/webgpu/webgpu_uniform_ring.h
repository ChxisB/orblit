/**************************************************************************/
/*  webgpu_uniform_ring.h                                                 */

#pragma once

#include "backends/webgpu/webgpu_binding.h"

#include <cstring>
#include <vector>

namespace WebGPU {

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
