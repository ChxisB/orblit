/**************************************************************************/
/*  range_allocator.h                                                     */

#pragma once

#include "core/containers/local_vector.h"

/**
 * Hands out ranges of a space it never touches, such as a GPU heap.
 *
 * Free ranges are filed by size class, which is the power of two split into 16
 * steps. Two levels of bit masks find the first class that fits, so both
 * allocating and freeing take constant time.
 */
class RangeAllocator final {
public:
	static constexpr uint32_t NONE = UINT32_MAX;

	struct Range {
		uint32_t offset = NONE;
		uint32_t node = NONE;

		[[nodiscard]] bool is_valid() const { return offset != NONE; }
	};

	explicit RangeAllocator(uint32_t in_size);

	/// Returns an invalid range when no free range is long enough.
	[[nodiscard]] Range allocate(uint32_t in_size);
	void free(const Range &in_range);
	[[nodiscard]] uint32_t get_size(const Range &in_range) const;

private:
	static constexpr uint32_t STEP_BITS = 4;
	static constexpr uint32_t STEPS = 1 << STEP_BITS;
	// Sizes below STEPS get a class each, then one row per power of two.
	static constexpr uint32_t ROWS = 32 - STEP_BITS + 1;

	struct Node {
		uint32_t offset = 0;
		uint32_t size = 0;
		// Neighbors in the space, so a freed range can join them.
		uint32_t before = NONE;
		uint32_t after = NONE;
		// Links in the list of one size class, or in the list of spare nodes.
		uint32_t previous_free = NONE;
		uint32_t next_free = NONE;
		// The class the node is listed under while it is free.
		uint16_t size_class = 0;
		bool used = false;
	};

	LocalVector<Node> nodes;
	uint32_t spare = NONE;
	uint32_t heads[ROWS * STEPS];
	uint32_t row_mask = 0;
	uint16_t step_masks[ROWS] = {};

	static uint32_t _class_of(uint32_t in_size);
	[[nodiscard]] uint32_t _find_fit(uint32_t in_size) const;
	uint32_t _add_node(const Node &in_node);
	void _retire_node(uint32_t in_node);
	void _file(uint32_t in_node);
	void _unfile(uint32_t in_node);
	void _split(uint32_t in_node, uint32_t in_size);
	void _absorb_after(uint32_t in_node);
};
