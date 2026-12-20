/**************************************************************************/
/*  test_range_allocator.cpp                                              */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_range_allocator)

#include "core/containers/range_allocator.h"
#include "core/math/random_pcg.h"

namespace TestRangeAllocator {

TEST_CASE("[RangeAllocator] Ranges follow one another and join again when freed") {
	RangeAllocator space(1000);
	const RangeAllocator::Range first = space.allocate(100);
	const RangeAllocator::Range second = space.allocate(200);
	const RangeAllocator::Range third = space.allocate(300);
	CHECK(first.offset == 0);
	CHECK(second.offset == 100);
	CHECK(third.offset == 300);
	CHECK(space.get_size(second) == 200);

	space.free(second);
	const RangeAllocator::Range again = space.allocate(200);
	CHECK(again.offset == 100);

	space.free(first);
	space.free(third);
	space.free(again);
	CHECK(space.allocate(1000).offset == 0);
}

TEST_CASE("[RangeAllocator] A request fails only when no free range is long enough") {
	// 1000 is inside a size class, not at the start of one.
	RangeAllocator space(1000);
	CHECK_FALSE(space.allocate(1001).is_valid());
	CHECK(space.allocate(1000).is_valid());
	CHECK_FALSE(space.allocate(1).is_valid());

	RangeAllocator largest(UINT32_MAX);
	CHECK(largest.allocate(UINT32_MAX).offset == 0);
}

TEST_CASE("[RangeAllocator] A range that was already freed is refused") {
	RangeAllocator space(64);
	const RangeAllocator::Range range = space.allocate(16);
	space.free(range);

	MUTE_ERROR_PRINTING;
	space.free(range);
	space.free(RangeAllocator::Range());
	CHECK(space.get_size(range) == 0);
	UNMUTE_ERROR_PRINTING;

	CHECK(space.allocate(64).offset == 0);
}

// Marks every unit of a range, so two live ranges that overlap are caught.
struct Ledger {
	LocalVector<bool> taken;

	bool mark(const RangeAllocator::Range &in_range, uint32_t in_size, bool in_taken) {
		bool clean = true;
		for (uint32_t i = in_range.offset; i < in_range.offset + in_size; i++) {
			clean = clean && taken[i] != in_taken;
			taken[i] = in_taken;
		}
		return clean;
	}
};

struct Held {
	RangeAllocator::Range range;
	uint32_t size = 0;
};

TEST_CASE("[RangeAllocator] Live ranges never overlap over a long random run") {
	const uint32_t size = 1 << 16;
	RangeAllocator space(size);
	Ledger ledger;
	ledger.taken.resize_initialized(size);
	LocalVector<Held> held;
	RandomPCG random(7);
	bool clean = true;

	for (int step = 0; step < 20000; step++) {
		if (held.is_empty() || random.rand(100) < 55) {
			Held next;
			next.size = 1 + random.rand(random.rand(8) == 0 ? 4000 : 200);
			next.range = space.allocate(next.size);
			if (next.range.is_valid()) {
				clean = clean && next.range.offset + next.size <= size && ledger.mark(next.range, next.size, true);
				held.push_back(next);
			}
		} else {
			const uint32_t pick = random.rand(held.size());
			clean = clean && ledger.mark(held[pick].range, held[pick].size, false);
			space.free(held[pick].range);
			held.remove_at_unordered(pick);
		}
	}
	CHECK(clean);

	for (const Held &next : held) {
		space.free(next.range);
	}
	CHECK(space.allocate(size).offset == 0);
}

} // namespace TestRangeAllocator
