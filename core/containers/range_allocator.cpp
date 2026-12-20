/**************************************************************************/
/*  range_allocator.cpp                                                   */

#include "range_allocator.h"

#ifdef _MSC_VER
#include <intrin.h>
#endif

namespace {

uint32_t highest_bit(uint32_t in_mask) {
#ifdef _MSC_VER
	unsigned long index;
	_BitScanReverse(&index, in_mask);
	return index;
#else
	return 31 - __builtin_clz(in_mask);
#endif
}

uint32_t lowest_bit(uint32_t in_mask) {
#ifdef _MSC_VER
	unsigned long index;
	_BitScanForward(&index, in_mask);
	return index;
#else
	return __builtin_ctz(in_mask);
#endif
}

} // namespace

RangeAllocator::RangeAllocator(uint32_t in_size) {
	for (uint32_t &head : heads) {
		head = NONE;
	}
	if (in_size > 0) {
		Node whole;
		whole.size = in_size;
		_file(_add_node(whole));
	}
}

uint32_t RangeAllocator::_class_of(uint32_t in_size) {
	if (in_size < STEPS) {
		return in_size;
	}
	const uint32_t top = highest_bit(in_size);
	return (top - STEP_BITS + 1) * STEPS + (in_size >> (top - STEP_BITS)) - STEPS;
}

uint32_t RangeAllocator::_find_fit(uint32_t in_size) const {
	// Rounding up to the next class start makes every range filed there fit.
	uint64_t rounded = in_size;
	if (in_size >= STEPS) {
		rounded += (uint64_t(1) << (highest_bit(in_size) - STEP_BITS)) - 1;
	}
	if (rounded <= UINT32_MAX) {
		const uint32_t first = _class_of((uint32_t)rounded);
		uint32_t row = first / STEPS;
		uint32_t steps = step_masks[row] & (~0u << (first % STEPS));
		const uint32_t higher_rows = row_mask & (~0u << (row + 1));
		if (steps == 0 && higher_rows != 0) {
			row = lowest_bit(higher_rows);
			steps = step_masks[row];
		}
		if (steps != 0) {
			return heads[row * STEPS + lowest_bit(steps)];
		}
	}
	// The class of the request itself can still hold a range that is long
	// enough, such as the whole of an untouched space.
	const uint32_t head = heads[_class_of(in_size)];
	return head != NONE && nodes[head].size >= in_size ? head : NONE;
}

uint32_t RangeAllocator::_add_node(const Node &in_node) {
	if (spare == NONE) {
		nodes.push_back(in_node);
		return nodes.size() - 1;
	}
	const uint32_t index = spare;
	spare = nodes[index].next_free;
	nodes[index] = in_node;
	return index;
}

void RangeAllocator::_retire_node(uint32_t in_node) {
	nodes[in_node] = Node();
	nodes[in_node].next_free = spare;
	spare = in_node;
}

void RangeAllocator::_file(uint32_t in_node) {
	const uint32_t size_class = _class_of(nodes[in_node].size);
	nodes[in_node].size_class = size_class;
	const uint32_t head = heads[size_class];
	nodes[in_node].previous_free = NONE;
	nodes[in_node].next_free = head;
	if (head != NONE) {
		nodes[head].previous_free = in_node;
	}
	heads[size_class] = in_node;
	step_masks[size_class / STEPS] |= 1u << (size_class % STEPS);
	row_mask |= 1u << (size_class / STEPS);
}

void RangeAllocator::_unfile(uint32_t in_node) {
	const uint32_t size_class = nodes[in_node].size_class;
	const uint32_t previous = nodes[in_node].previous_free;
	const uint32_t next = nodes[in_node].next_free;
	if (next != NONE) {
		nodes[next].previous_free = previous;
	}
	if (previous != NONE) {
		nodes[previous].next_free = next;
		return;
	}
	heads[size_class] = next;
	if (next != NONE) {
		return;
	}
	const uint32_t row = size_class / STEPS;
	step_masks[row] &= ~(1u << (size_class % STEPS));
	if (step_masks[row] == 0) {
		row_mask &= ~(1u << row);
	}
}

// Cuts a range down to in_size and files what is left as its free neighbor.
void RangeAllocator::_split(uint32_t in_node, uint32_t in_size) {
	if (nodes[in_node].size == in_size) {
		return;
	}
	Node rest;
	rest.offset = nodes[in_node].offset + in_size;
	rest.size = nodes[in_node].size - in_size;
	rest.before = in_node;
	rest.after = nodes[in_node].after;
	const uint32_t index = _add_node(rest);
	if (rest.after != NONE) {
		nodes[rest.after].before = index;
	}
	nodes[in_node].after = index;
	nodes[in_node].size = in_size;
	_file(index);
}

void RangeAllocator::_absorb_after(uint32_t in_node) {
	const uint32_t gone = nodes[in_node].after;
	const uint32_t after = nodes[gone].after;
	nodes[in_node].size += nodes[gone].size;
	nodes[in_node].after = after;
	if (after != NONE) {
		nodes[after].before = in_node;
	}
	_retire_node(gone);
}

RangeAllocator::Range RangeAllocator::allocate(uint32_t in_size) {
	const uint32_t wanted = MAX(in_size, 1u);
	const uint32_t index = _find_fit(wanted);
	if (index == NONE) {
		return Range();
	}
	_unfile(index);
	_split(index, wanted);
	nodes[index].used = true;
	return { nodes[index].offset, index };
}

void RangeAllocator::free(const Range &in_range) {
	RETURN_IF(in_range.node >= nodes.size() || !nodes[in_range.node].used || nodes[in_range.node].offset != in_range.offset);
	uint32_t index = in_range.node;
	nodes[index].used = false;

	const uint32_t after = nodes[index].after;
	if (after != NONE && !nodes[after].used) {
		_unfile(after);
		_absorb_after(index);
	}
	const uint32_t before = nodes[index].before;
	if (before != NONE && !nodes[before].used) {
		_unfile(before);
		_absorb_after(before);
		index = before;
	}
	_file(index);
}

uint32_t RangeAllocator::get_size(const Range &in_range) const {
	RETURN_VALUE_IF(in_range.node >= nodes.size() || !nodes[in_range.node].used, 0);
	return nodes[in_range.node].size;
}
