/**************************************************************************/
/*  paged_array.h                                                         */

#pragma once

#include "core/math/math_funcs_binary.h"
#include "core/os/memory.h"
#include "core/os/spin_lock.h"
#include "core/typedefs.h"

#include <type_traits>

// PagedArray fills a very large array from several threads without heap
// fragmentation. It grows by whole pages, and a page is handed back to a shared
// pool when it empties. The pool keeps pages for reuse, so an array that is
// filled and cleared every frame stops allocating after the first few frames.

// Lends fixed size pages to any number of PagedArrays. Every call is thread safe.
template <typename T>
class PagedArrayPool {
	T **pages = nullptr; // Every page ever allocated, by page id.
	uint32_t pages_allocated = 0;

	uint32_t *free_page_ids = nullptr; // A stack of the ids that are not lent out.
	uint32_t free_page_count = 0;

	uint32_t page_size = 0; // In elements. A power of 2.
	SpinLock spin_lock;

	// Allocates one more page and makes it the only free one. The caller holds the lock.
	void add_page() {
		const uint32_t new_page_id = pages_allocated++;
		pages = (T **)heap_realloc(pages, sizeof(T *) * pages_allocated);
		free_page_ids = (uint32_t *)heap_realloc(free_page_ids, sizeof(uint32_t) * pages_allocated);

		pages[new_page_id] = (T *)heap_alloc(sizeof(T) * page_size);
		free_page_ids[0] = new_page_id;
		free_page_count = 1;
	}

public:
	struct PageInfo {
		T *page = nullptr;
		uint32_t page_id = 0;
	};

	PageInfo alloc_page() {
		spin_lock.lock();
		if (unlikely(free_page_count == 0)) {
			add_page();
		}
		const uint32_t page_id = free_page_ids[--free_page_count];
		T *page = pages[page_id];
		spin_lock.unlock();

		return PageInfo{ page, page_id };
	}

	void free_page(uint32_t in_page_id) {
		spin_lock.lock();
		free_page_ids[free_page_count++] = in_page_id;
		spin_lock.unlock();
	}

	// Shift and mask that turn an element index into a page number and an offset.
	uint32_t get_page_size_shift() const {
		return Math::get_shift_from_power_of_2(page_size);
	}

	uint32_t get_page_size_mask() const {
		return page_size - 1;
	}

	// Frees every page. Does nothing while an array still holds one.
	void reset() {
		RETURN_IF(free_page_count < pages_allocated);
		if (pages_allocated == 0) {
			return;
		}
		for (uint32_t i = 0; i < pages_allocated; i++) {
			heap_free(pages[i]);
		}
		heap_free(pages);
		heap_free(free_page_ids);
		pages = nullptr;
		free_page_ids = nullptr;
		pages_allocated = 0;
		free_page_count = 0;
	}

	bool is_configured() const {
		return page_size > 0;
	}

	void configure(uint32_t in_page_size) {
		RETURN_IF(pages != nullptr); // The size is fixed once pages exist.
		RETURN_IF(in_page_size == 0);
		page_size = Math::nearest_power_of_2_templated(in_page_size);
	}

	// A power of 2 lines pages up with the OS page size.
	PagedArrayPool(uint32_t in_page_size = 4096) {
		configure(in_page_size);
	}

	~PagedArrayPool() {
		RETURN_IF_MSG(free_page_count < pages_allocated, "Pages in use exist at exit in PagedArrayPool");
		reset();
	}
};

// An array that grows page by page, in place. Pages come from a PagedArrayPool.
// Several arrays on different threads can share one pool.
template <typename T>
class _WARN_UNUSED_ PagedArray {
	PagedArrayPool<T> *pool = nullptr;

	// Entry i describes the i-th page of this array.
	T **page_table = nullptr;
	uint32_t *page_id_table = nullptr; // The pool id of each page.
	uint32_t table_capacity = 0;

	uint32_t page_shift = 0;
	uint32_t page_mask = 0;
	uint64_t count = 0;

	_FORCE_INLINE_ uint32_t pages_in_use() const {
		return count == 0 ? 0 : ((count - 1) >> page_shift) + 1;
	}

	_FORCE_INLINE_ T *slot_address(uint64_t in_index) const {
		return &page_table[in_index >> page_shift][in_index & page_mask];
	}

	static _FORCE_INLINE_ void construct_copy(T *in_slot, const T &in_value) {
		if constexpr (!std::is_trivially_constructible_v<T>) {
			heap_new_in_place(in_slot, T(in_value));
		} else {
			*in_slot = in_value;
		}
	}

	static _FORCE_INLINE_ void destroy(T *in_slot) {
		if constexpr (!std::is_trivially_destructible_v<T>) {
			in_slot->~T();
		}
	}

	// Adds a page behind the last one in use. The table doubles when it is full.
	void append_page(T *in_page, uint32_t in_page_id) {
		const uint32_t index = pages_in_use();
		if (unlikely(index + 1 > table_capacity)) {
			table_capacity = table_capacity == 0 ? 1 : table_capacity * 2;
			page_table = (T **)heap_realloc(page_table, sizeof(T *) * table_capacity);
			page_id_table = (uint32_t *)heap_realloc(page_id_table, sizeof(uint32_t) * table_capacity);
		}
		page_table[index] = in_page;
		page_id_table[index] = in_page_id;
	}

public:
	_FORCE_INLINE_ const T &operator[](uint64_t in_index) const {
		CRASH_IF_BAD_UNSIGNED_INDEX(in_index, count);
		return *slot_address(in_index);
	}
	_FORCE_INLINE_ T &operator[](uint64_t in_index) {
		CRASH_IF_BAD_UNSIGNED_INDEX(in_index, count);
		return *slot_address(in_index);
	}

	_FORCE_INLINE_ void push_back(const T &in_value) {
		if (unlikely((count & page_mask) == 0)) {
			// The last page is full, or there is no page yet.
			RETURN_IF_NULL(pool);
			const typename PagedArrayPool<T>::PageInfo page_info = pool->alloc_page();
			append_page(page_info.page, page_info.page_id);
		}

		construct_copy(slot_address(count), in_value);
		count++;
	}

	_FORCE_INLINE_ void pop_back() {
		RETURN_IF(count == 0);

		destroy(slot_address(count - 1));
		if (unlikely((count & page_mask) == 1)) {
			// The last page is empty now, so it goes back to the pool.
			pool->free_page(page_id_table[pages_in_use() - 1]);
		}
		count--;
	}

	// Overwrites the element with the last one. The order changes.
	void remove_at_unordered(uint64_t in_index) {
		RETURN_IF_BAD_UNSIGNED_INDEX(in_index, count);
		(*this)[in_index] = (*this)[count - 1];
		pop_back();
	}

	// Destroys every element and returns the pages. The page table stays for the
	// next fill. Call reset() to free it too.
	void clear() {
		if constexpr (!std::is_trivially_destructible_v<T>) {
			for (uint64_t i = 0; i < count; i++) {
				destroy(slot_address(i));
			}
		}

		const uint32_t used = pages_in_use();
		for (uint32_t i = 0; i < used; i++) {
			pool->free_page(page_id_table[i]);
		}
		count = 0;
	}

	void reset() {
		clear();
		if (page_table) {
			heap_free(page_table);
			heap_free(page_id_table);
			page_table = nullptr;
			page_id_table = nullptr;
			table_capacity = 0;
		}
	}

	// Takes all pages of another array that uses the same pool. The other array is
	// empty afterwards. The element order is undefined, but no element is copied
	// except the few that close the gap in a partly filled page. That makes it cheap
	// to fill arrays on several threads and join them later.
	void merge_unordered(PagedArray<T> &io_source) {
		RETURN_IF(pool != io_source.pool);

		const uint32_t page_size = page_mask + 1;

		// Set the partly filled last page aside. It is dealt with after the whole pages are in.
		uint32_t tail_count = count & page_mask;
		T *tail_page = nullptr;
		uint32_t tail_page_id = 0;
		if (tail_count > 0) {
			const uint32_t last_page = pages_in_use() - 1;
			tail_page = page_table[last_page];
			tail_page_id = page_id_table[last_page];
		}
		count -= tail_count;

		for (uint32_t source_page = 0; io_source.count > 0; source_page++) {
			append_page(io_source.page_table[source_page], io_source.page_id_table[source_page]);
			const uint32_t taken = MIN(io_source.count, page_size);
			io_source.count -= taken;
			count += taken;
		}

		if (!tail_page) {
			return;
		}

		// The last adopted page may have room. Fill it from the end of the tail page.
		const uint32_t filled = count & page_mask;
		if (filled > 0) {
			T *target_page = page_table[pages_in_use() - 1];
			const uint32_t moved = MIN(page_size - filled, tail_count);
			const uint32_t first_moved = tail_count - moved;
			for (uint32_t i = 0; i < moved; i++) {
				construct_copy(&target_page[filled + i], tail_page[first_moved + i]);
				destroy(&tail_page[first_moved + i]);
			}
			tail_count -= moved;
			count += moved;

			if (tail_count == 0) {
				pool->free_page(tail_page_id);
				return;
			}
		}

		append_page(tail_page, tail_page_id);
		count += tail_count;
	}

	_FORCE_INLINE_ uint64_t size() const {
		return count;
	}

	void set_page_pool(PagedArrayPool<T> *in_pool) {
		RETURN_IF(table_capacity > 0); // The pool cannot change once pages are lent out.

		pool = in_pool;
		page_mask = pool->get_page_size_mask();
		page_shift = pool->get_page_size_shift();
	}

	~PagedArray() {
		reset();
	}
};
