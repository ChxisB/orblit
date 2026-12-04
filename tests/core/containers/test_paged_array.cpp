/**************************************************************************/
/*  test_paged_array.cpp                                                  */
/**************************************************************************/

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_paged_array)

#include "core/containers/paged_array.h"

namespace TestPagedArray {

constexpr uint32_t kManyElements = 123456;
constexpr uint32_t kFewElements = 999;

void push_counting_numbers(PagedArray<uint32_t> &io_array, uint32_t in_count) {
	for (uint32_t i = 0; i < in_count; i++) {
		io_array.push_back(i);
	}
}

// True when every element holds its own index.
bool holds_counting_numbers(const PagedArray<uint32_t> &in_array) {
	for (uint64_t i = 0; i < in_array.size(); i++) {
		if (in_array[i] != i) {
			return false;
		}
	}
	return true;
}

// The sum wraps around, which is fine because only equality is checked.
uint32_t total_of(const PagedArray<uint32_t> &in_array) {
	uint32_t total = 0;
	for (uint64_t i = 0; i < in_array.size(); i++) {
		total += in_array[i];
	}
	return total;
}

// Pushes one mixed value for each number in [in_first, in_last) and returns their total.
// Hashing makes it very unlikely that a changed element still adds up to the same total.
uint32_t push_mixed_values(PagedArray<uint32_t> &io_array, uint32_t in_first, uint32_t in_last) {
	uint32_t total = 0;
	for (uint32_t i = in_first; i < in_last; i++) {
		const uint32_t value = hash_murmur3_one_32(i) + i;
		io_array.push_back(value);
		total += value;
	}
	return total;
}

void expect_elements(const PagedArray<uint32_t> &in_actual, std::initializer_list<uint32_t> in_expected) {
	REQUIRE_MESSAGE(in_actual.size() == in_expected.size(), vformat("Holds %d elements, expected %d.", int64_t(in_actual.size()), int64_t(in_expected.size())));
	uint64_t index = 0;
	for (const uint32_t expected : in_expected) {
		CHECK_MESSAGE(in_actual[index] == expected, vformat("Element %d is %d, expected %d.", int64_t(index), int64_t(in_actual[index]), int64_t(expected)));
		index++;
	}
}

TEST_CASE("[PagedArray] Fill, clear and refill") {
	PagedArrayPool<uint32_t> pool;
	PagedArray<uint32_t> array;
	array.set_page_pool(&pool);

	push_counting_numbers(array, kManyElements);
	CHECK(array.size() == kManyElements);
	CHECK(holds_counting_numbers(array));

	array.clear();
	CHECK(array.size() == 0);

	push_counting_numbers(array, kFewElements);
	CHECK(array.size() == kFewElements);
	CHECK(holds_counting_numbers(array));

	// Reset also frees the page table. The pool can then free its pages, and the array still works.
	array.reset();
	pool.reset();
	CHECK(array.size() == 0);
	push_counting_numbers(array, 10);
	CHECK(holds_counting_numbers(array));
}

TEST_CASE("[PagedArray] Pop back drops the last element across page borders") {
	PagedArrayPool<uint32_t> pool(4);
	PagedArray<uint32_t> array;
	array.set_page_pool(&pool);
	// Nine elements fill two pages and start a third.
	push_counting_numbers(array, 9);

	for (uint64_t remaining = 9; remaining > 0; remaining--) {
		array.pop_back();
		CHECK(array.size() == remaining - 1);
		CHECK(holds_counting_numbers(array));
	}

	// Pages given back by pop_back are reused.
	push_counting_numbers(array, 6);
	CHECK(holds_counting_numbers(array));
}

TEST_CASE("[PagedArray] Remove at unordered fills the gap with the last element") {
	PagedArrayPool<uint32_t> pool(4);
	PagedArray<uint32_t> array;
	array.set_page_pool(&pool);
	push_counting_numbers(array, 6);

	array.remove_at_unordered(1);
	expect_elements(array, { 0, 5, 2, 3, 4 });
	// The last element has nothing to move.
	array.remove_at_unordered(4);
	expect_elements(array, { 0, 5, 2, 3 });
	array.remove_at_unordered(0);
	expect_elements(array, { 3, 5, 2 });
}

TEST_CASE("[PagedArray] Arrays that share a pool can merge") {
	PagedArrayPool<uint32_t> pool;
	PagedArray<uint32_t> first;
	PagedArray<uint32_t> second;
	first.set_page_pool(&pool);
	second.set_page_pool(&pool);

	push_counting_numbers(first, kManyElements);
	push_counting_numbers(second, kFewElements);
	CHECK(first.size() == kManyElements);
	CHECK(second.size() == kFewElements);
	const uint32_t expected_total = total_of(first) + total_of(second);

	first.merge_unordered(second);

	CHECK(first.size() == kManyElements + kFewElements);
	CHECK(second.size() == 0);
	CHECK_MESSAGE(total_of(first) == expected_total, "Merging changed an element.");
}

TEST_CASE("[PagedArray] Merging keeps every element for any page size and split point") {
	const uint32_t element_count = 123;

	for (uint32_t page_size = 1; page_size <= 128; page_size *= 2) {
		PagedArrayPool<uint32_t> pool(page_size);
		PagedArray<uint32_t> first;
		PagedArray<uint32_t> second;
		first.set_page_pool(&pool);
		second.set_page_pool(&pool);

		// The two arrays hold 0 and 123 elements, then 1 and 122, up to 123 and 0.
		for (uint32_t split = 0; split <= element_count; split++) {
			CHECK(first.size() == 0);
			CHECK(second.size() == 0);

			const uint32_t expected_total = push_mixed_values(first, 0, split) + push_mixed_values(second, split, element_count);
			CHECK(first.size() == split);
			CHECK(second.size() == element_count - split);

			first.merge_unordered(second);

			CHECK_MESSAGE(first.size() == element_count, "Merging added or dropped elements.");
			CHECK(second.size() == 0);
			CHECK_MESSAGE(total_of(first) == expected_total, "Merging changed an element.");

			first.clear();
		}
	}
}

} // namespace TestPagedArray
