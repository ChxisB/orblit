/**************************************************************************/
/*  cowdata.h                                                             */

#pragma once

#include "core/containers/safe_refcount.h"
#include "core/containers/span.h"
#include "core/error/error_macros.h"
#include "core/os/memory.h"
#include "core/string/print_string.h" // IWYU pragma: keep. `PRINT_WARNING_VERBOSE` macro.

#include <initializer_list>
#include <type_traits>

#ifdef ASAN_ENABLED
#include <sanitizer/asan_interface.h>
#endif

// The buffer is freed without running a destructor for the header, so the owner count must not need one.
static_assert(std::is_trivially_destructible_v<std::atomic<uint64_t>>);

// These warnings fire on the placement new and memmove calls below, which are correct.
ORBLIT_GCC_WARNING_PUSH
ORBLIT_GCC_WARNING_IGNORE("-Wplacement-new")
ORBLIT_GCC_WARNING_IGNORE("-Wmaybe-uninitialized")
ORBLIT_GCC_WARNING_IGNORE("-Warray-bounds")
ORBLIT_GCC_WARNING_IGNORE("-Wrestrict")
ORBLIT_GCC_PRAGMA(GCC diagnostic warning "-Wstringop-overflow=0") // Can't "ignore" this for some reason.
#ifdef WINDOWS_ENABLED
ORBLIT_GCC_PRAGMA(GCC diagnostic warning "-Wdangling-pointer=0") // Can't "ignore" this for some reason.
#endif

// A resizable array that copies its buffer only when a shared copy is written to.
// Vector and String are built on it, so use those instead of using it directly.
//
// One buffer holds a small header followed by the elements. The container itself is one
// pointer, aimed at the first element, so an empty container costs nothing.
//
//   header_of(elements)           elements
//   v                             v
//   +--------+----------+------+-----+-------------------
//   | owners | capacity | size | pad | T T T ...
//   +--------+----------+------+-----+-------------------
//
// Elements are moved around with memmove, so a type must not keep a pointer to itself.
template <typename T>
class CowData {
public:
	typedef int64_t Size;
	typedef uint64_t USize;
	static constexpr USize MAX_INT = INT64_MAX;

private:
	// Shared by every copy of the container. A const container may still change it, because
	// the owner count is bookkeeping and not part of the value.
	struct Header {
		SafeNumeric<USize> owners;
		USize capacity;
		USize size;
	};

	static constexpr size_t DATA_OFFSET = Memory::get_aligned_address(sizeof(Header), Memory::MAX_ALIGN);

	T *elements = nullptr;

	// Growth is 1.5 times the old capacity, at least 2. That is close to the golden ratio,
	// which lets freed blocks be reused for later growth.
	static constexpr _FORCE_INLINE_ USize capacity_after_growth(USize in_old_capacity) {
		return MAX((USize)2, in_old_capacity + ((1 + in_old_capacity) >> 1));
	}

	static constexpr _FORCE_INLINE_ USize capacity_to_hold(USize in_old_capacity, USize in_wanted_size) {
		if (in_old_capacity >= in_wanted_size) {
			return in_old_capacity;
		}
		return MAX(capacity_after_growth(in_old_capacity), in_wanted_size);
	}

	// A buffer shrinks only when under a quarter is used, so a push right after a
	// remove does not allocate again.
	static constexpr _FORCE_INLINE_ USize capacity_to_keep(USize in_old_capacity, USize in_new_size) {
		if (in_new_size < (in_old_capacity >> 2)) {
			return capacity_after_growth(in_new_size);
		}
		return in_old_capacity;
	}

	static _FORCE_INLINE_ T *elements_of(uint8_t *in_buffer) {
		return reinterpret_cast<T *>(in_buffer + DATA_OFFSET);
	}

	// Only valid while there is a buffer.
	_FORCE_INLINE_ Header *header() const {
		return reinterpret_cast<Header *>(reinterpret_cast<uint8_t *>(elements) - DATA_OFFSET);
	}

	_FORCE_INLINE_ bool is_shared() const {
		return elements && header()->owners.get() != 1;
	}

	// Drops this container's claim on the buffer and frees it when nobody else holds it.
	// The container is empty afterwards.
	void release_buffer();

	// Takes a claim on the buffer of another container. If that buffer is being freed at the
	// same moment, this container ends up empty.
	void share_buffer_of(const CowData &in_other);

	// Allocates a buffer with an owner count of 1 and size 0. Needs an empty container.
	Error allocate_buffer(USize in_capacity);

	// Resizes the buffer in place. Needs a sole owner. The size is kept.
	Error reallocate_buffer(USize in_capacity);

	// Copies the elements into a new buffer of their own, skipping the slots that an edit
	// removes and leaving room where it adds. The size afterwards is the old size minus the
	// removed count. This container then points at the new buffer.
	Error fork_buffer(USize in_capacity, USize in_index, USize in_removed, USize in_added);

	// Opens in_count uninitialized slots at in_index and leaves the size alone. The caller
	// constructs the elements and then raises the size. This container is the sole owner after.
	[[nodiscard]] Error open_gap(USize in_index, USize in_count, USize in_capacity);
	[[nodiscard]] Error open_gap(USize in_index, USize in_count) {
		return open_gap(in_index, in_count, capacity_to_hold(capacity(), size() + in_count));
	}

	// Destroys the elements at in_index and moves the ones behind them down. This container
	// is the sole owner after.
	[[nodiscard]] Error close_gap(USize in_index, USize in_count);

	// Makes this container the sole owner of its buffer. The check is inline because writes
	// to an unshared buffer are the common case.
	[[nodiscard]] _FORCE_INLINE_ Error detach_if_shared() {
		return is_shared() ? fork_buffer(capacity(), size(), 0, 0) : OK;
	}

	// Fills a fresh container from in_count elements.
	void copy_in(const T *in_source, USize in_count);

public:
	void operator=(const CowData<T> &in_from) { share_buffer_of(in_from); }
	void operator=(CowData<T> &&in_from) {
		if (elements == in_from.elements) {
			return;
		}

		release_buffer();
		elements = in_from.elements;
		in_from.elements = nullptr;
	}

	// Writable access. A shared buffer is copied first. When that copy fails the only safe
	// move is to stop, because the caller would write into a buffer others can see.
	_FORCE_INLINE_ T *ptrw() _LIFETIME_BOUND_ {
		CRASH_IF(detach_if_shared());
		return elements;
	}

	_FORCE_INLINE_ const T *ptr() const _LIFETIME_BOUND_ {
		return elements;
	}

	_FORCE_INLINE_ Size size() const { return elements ? header()->size : 0; }
	_FORCE_INLINE_ USize capacity() const { return elements ? header()->capacity : 0; }
	_FORCE_INLINE_ USize refcount() const { return elements ? header()->owners.get() : 0; }

	_FORCE_INLINE_ void clear() { release_buffer(); }
	_FORCE_INLINE_ bool is_empty() const { return size() == 0; }

	_FORCE_INLINE_ void set(Size in_index, const T &in_element) {
		RETURN_IF_BAD_INDEX(in_index, size());
		CRASH_IF(detach_if_shared());
		elements[in_index] = in_element;
	}

	_FORCE_INLINE_ T &get_m(Size in_index) _LIFETIME_BOUND_ {
		CRASH_IF_BAD_INDEX(in_index, size());
		CRASH_IF(detach_if_shared());
		return elements[in_index];
	}

	_FORCE_INLINE_ const T &get(Size in_index) const _LIFETIME_BOUND_ {
		CRASH_IF_BAD_INDEX(in_index, size());
		return elements[in_index];
	}

	// New elements are constructed only when INITIALIZE is true. Otherwise the caller must
	// construct them, which suits trivial types that are filled right away.
	template <bool INITIALIZE = false>
	Error resize(Size in_new_size);

	template <bool EXACT = false>
	Error reserve(USize in_min_capacity);
	_FORCE_INLINE_ Error reserve_exact(USize in_capacity) {
		return reserve<true>(in_capacity);
	}

	_FORCE_INLINE_ void remove_at(Size in_index);

	Error insert(Size in_index, T &&in_element);
	// The element must not live inside this container's own buffer, because growing moves it.
	Error push_back(T &&in_element);
	Error append(const CowData<T> &in_other);
	Error append(Span<T> in_span);

	_FORCE_INLINE_ operator Span<T>() const _LIFETIME_BOUND_ { return Span<T>(ptr(), size()); }
	_FORCE_INLINE_ Span<T> span() const _LIFETIME_BOUND_ { return operator Span<T>(); }

	_FORCE_INLINE_ constexpr CowData() {}
	_FORCE_INLINE_ ~CowData() { release_buffer(); }
	_FORCE_INLINE_ CowData(std::initializer_list<T> in_elements) { copy_in(in_elements.begin(), in_elements.size()); }
	_FORCE_INLINE_ explicit CowData(Span<T> in_span) { copy_in(in_span.begin(), in_span.size()); }
	_FORCE_INLINE_ CowData(const CowData<T> &in_from) { share_buffer_of(in_from); }
	_FORCE_INLINE_ CowData(CowData<T> &&in_from) {
		elements = in_from.elements;
		in_from.elements = nullptr;
	}
};

template <typename T>
void CowData<T>::release_buffer() {
	if (!elements) {
		return;
	}

	if (header()->owners.decrement() > 0) {
		elements = nullptr;
		return;
	}

	// This was the last owner. The container is emptied before any element is destroyed.
	// A destructor that looks back at this container would otherwise read a buffer that is
	// half destroyed.
	const USize old_size = size();
	T *old_elements = elements;
	elements = nullptr;

#ifdef ASAN_ENABLED
	// Poisoning the container makes such a look back fail loudly under ASAN.
	__asan_poison_memory_region(this, sizeof(CowData));
#endif

	destruct_arr_placement(old_elements, old_size);
	Memory::free_static(reinterpret_cast<uint8_t *>(old_elements) - DATA_OFFSET, false);

#ifdef ASAN_ENABLED
	__asan_unpoison_memory_region(this, sizeof(CowData));
#elif defined(DEBUG_ENABLED)
	// Without ASAN the best check left is whether a destructor added elements.
	RETURN_IF_MSG(elements != nullptr, "Internal bug, please report: CowData was modified during destruction.");
#endif
}

template <typename T>
void CowData<T>::share_buffer_of(const CowData &in_other) {
	if (elements == in_other.elements) {
		return;
	}

	// The old buffer is released when this guard leaves scope. Until then this container
	// still points at a valid buffer, which keeps a racing reader from seeing a torn state.
	CowData old_buffer;
	old_buffer.elements = elements;

	// A count of 0 means the other buffer is already being freed and must not be joined.
	if (in_other.elements && in_other.header()->owners.conditional_increment() > 0) {
		elements = in_other.elements;
	} else {
		elements = nullptr;
	}
}

template <typename T>
Error CowData<T>::allocate_buffer(USize in_capacity) {
	ASSERT_IN_DEV_BUILD(!elements);

	uint8_t *buffer = static_cast<uint8_t *>(Memory::alloc_static(in_capacity * sizeof(T) + DATA_OFFSET, false));
	RETURN_VALUE_IF_NULL(buffer, ERR_OUT_OF_MEMORY);

	elements = elements_of(buffer);
	::new (static_cast<void *>(buffer)) Header{ SafeNumeric<USize>(1), in_capacity, 0 };
	return OK;
}

template <typename T>
Error CowData<T>::reallocate_buffer(USize in_capacity) {
	ASSERT_IN_DEV_BUILD(elements);
	ASSERT_IN_DEV_BUILD(header()->owners.get() == 1);

	uint8_t *buffer = static_cast<uint8_t *>(Memory::realloc_static(reinterpret_cast<uint8_t *>(elements) - DATA_OFFSET, in_capacity * sizeof(T) + DATA_OFFSET, false));
	RETURN_VALUE_IF_NULL(buffer, ERR_OUT_OF_MEMORY);

	// The header, with its owner count and size, travels with the block.
	elements = elements_of(buffer);
	header()->capacity = in_capacity;
	return OK;
}

template <typename T>
Error CowData<T>::fork_buffer(USize in_capacity, USize in_index, USize in_removed, USize in_added) {
	// The copy is built apart and swapped in last, so a failed allocation changes nothing.
	CowData copy;
	RETURN_IF_ERROR(copy.allocate_buffer(in_capacity));

	const USize old_size = size();
	const USize tail_start = in_index + in_removed;
	copy_arr_placement(copy.elements, elements, in_index);
	copy_arr_placement(copy.elements + in_index + in_added, elements + tail_start, old_size - tail_start);
	copy.header()->size = old_size - in_removed;

	// The copy now holds the old buffer and drops its claim on it as it leaves scope.
	SWAP(elements, copy.elements);
	return OK;
}

template <typename T>
Error CowData<T>::open_gap(USize in_index, USize in_count, USize in_capacity) {
	ASSERT_IN_DEV_BUILD(in_capacity >= (USize)size() + in_count);

	if (!elements) {
		return allocate_buffer(in_capacity);
	}
	if (is_shared()) {
		return fork_buffer(in_capacity, in_index, 0, in_count);
	}

	if (capacity() < in_capacity) {
		RETURN_IF_ERROR(reallocate_buffer(in_capacity));
	}
	if (in_index != (USize)size()) {
		memmove((void *)(elements + in_index + in_count), (void *)(elements + in_index), (size() - in_index) * sizeof(T));
	}
	return OK;
}

template <typename T>
Error CowData<T>::close_gap(USize in_index, USize in_count) {
	ASSERT_IN_DEV_BUILD(elements);
	ASSERT_IN_DEV_BUILD(in_index + in_count <= (USize)size());

	const USize old_size = size();
	if (old_size == in_count) {
		release_buffer();
		return OK;
	}

	const USize new_size = old_size - in_count;
	const USize new_capacity = capacity_to_keep(capacity(), new_size);

	if (is_shared()) {
		return fork_buffer(new_capacity, in_index, in_count, 0);
	}

	destruct_arr_placement(elements + in_index, in_count);
	if (in_index != new_size) {
		memmove((void *)(elements + in_index), (void *)(elements + in_index + in_count), (new_size - in_index) * sizeof(T));
	}
	header()->size = new_size;

	if (new_capacity < capacity()) {
		// Shrinking a block should not fail. If it does, the elements are already moved and
		// the container cannot be left half edited.
		CRASH_IF(reallocate_buffer(new_capacity));
	}
	return OK;
}

template <typename T>
void CowData<T>::copy_in(const T *in_source, USize in_count) {
	if (in_count == 0) {
		return;
	}
	CRASH_IF(allocate_buffer(in_count));

	copy_arr_placement(elements, in_source, in_count);
	header()->size = in_count;
}

template <typename T>
void CowData<T>::remove_at(Size in_index) {
	RETURN_IF_BAD_INDEX(in_index, size());
	CRASH_IF(close_gap(in_index, 1));
}

template <typename T>
Error CowData<T>::insert(Size in_index, T &&in_element) {
	const Size new_size = size() + 1;
	RETURN_VALUE_IF_BAD_INDEX(in_index, new_size, ERR_INVALID_PARAMETER);

	RETURN_IF_ERROR(open_gap(in_index, 1));

	heap_new_in_place(elements + in_index, T(std::move(in_element)));
	header()->size = new_size;
	return OK;
}

template <typename T>
Error CowData<T>::push_back(T &&in_element) {
	RETURN_IF_ERROR(open_gap(size(), 1));

	heap_new_in_place(elements + size(), T(std::move(in_element)));
	header()->size = size() + 1;
	return OK;
}

template <typename T>
Error CowData<T>::append(const CowData<T> &in_other) {
	if (!elements) {
		// Nothing to merge with, so sharing the other buffer is the cheapest copy.
		*this = in_other;
		return OK;
	}
	return append(in_other.span());
}

template <typename T>
Error CowData<T>::append(Span<T> in_span) {
	if (in_span.is_empty()) {
		return OK;
	}

	// A span into this buffer is turned into an index first, because growing moves the buffer.
	const bool span_in_self = elements && in_span.ptr() >= elements && in_span.ptr() < elements + size();
	const Size index_in_self = span_in_self ? (in_span.ptr() - elements) : -1;

	RETURN_IF_ERROR(open_gap(size(), in_span.size()));

	const T *source = span_in_self ? (elements + index_in_self) : in_span.ptr();
	copy_arr_placement(elements + size(), source, in_span.size());
	header()->size = size() + in_span.size();
	return OK;
}

template <typename T>
template <bool EXACT>
Error CowData<T>::reserve(USize in_min_capacity) {
	if (in_min_capacity <= capacity()) {
		if (in_min_capacity < (USize)size()) {
			PRINT_WARNING_VERBOSE("reserve() called with a capacity smaller than the current size. This is likely a mistake.");
		}
		return OK;
	}

	const USize new_capacity = EXACT ? in_min_capacity : capacity_to_hold(capacity(), in_min_capacity);
	return open_gap(size(), 0, new_capacity);
}

template <typename T>
template <bool INITIALIZE>
Error CowData<T>::resize(Size in_new_size) {
	RETURN_VALUE_IF(in_new_size < 0, ERR_INVALID_PARAMETER);

	const Size old_size = size();
	if (in_new_size == old_size) {
		return OK;
	}
	if (in_new_size < old_size) {
		return close_gap(in_new_size, old_size - in_new_size);
	}

	RETURN_IF_ERROR(open_gap(old_size, in_new_size - old_size));
	if constexpr (INITIALIZE) {
		heap_new_array_in_place(elements + old_size, in_new_size - old_size);
	}
	header()->size = in_new_size;
	return OK;
}

ORBLIT_GCC_WARNING_POP

// An all-zero CowData has no buffer, so it is a valid empty container.
template <typename T>
struct is_zero_constructible<CowData<T>> : std::true_type {};
