/**************************************************************************/
/*  memory.h                                                              */

#pragma once

#include "core/error/error_macros.h"

#include <new> // IWYU pragma: keep // `new` operators.
#include <type_traits>

namespace Memory {
constexpr size_t get_aligned_address(size_t in_address, size_t in_alignment) {
	const size_t n_bytes_unaligned = in_address % in_alignment;
	return (n_bytes_unaligned == 0) ? in_address : (in_address + in_alignment - n_bytes_unaligned);
}

#if defined(__MINGW32__) && !defined(__MINGW64__)
// Note: Using hardcoded value, since the value can end up different in different compile units on 32-bit windows
// due to a compiler bug (see GH-113145)
static constexpr size_t MAX_ALIGN = 16;
static_assert(MAX_ALIGN % alignof(max_align_t) == 0);
#else
static constexpr size_t MAX_ALIGN = alignof(max_align_t);
#endif

// Alignment:  ↓ max_align_t        ↓ uint64_t          ↓ MAX_ALIGN
//             ┌─────────────────┬──┬────────────────┬──┬───────────...
//             │ uint64_t        │░░│ uint64_t       │░░│ T[]
//             │ alloc size      │░░│ element count  │░░│ data
//             └─────────────────┴──┴────────────────┴──┴───────────...
// Offset:     ↑ SIZE_OFFSET        ↑ ELEMENT_OFFSET    ↑ DATA_OFFSET

inline constexpr size_t SIZE_OFFSET = 0;
inline constexpr size_t ELEMENT_OFFSET = get_aligned_address(SIZE_OFFSET + sizeof(uint64_t), alignof(uint64_t));
inline constexpr size_t DATA_OFFSET = get_aligned_address(ELEMENT_OFFSET + sizeof(uint64_t), MAX_ALIGN);

template <bool in_ensure_zero = false>
void *alloc_static(size_t in_bytes_arg, bool in_pad_align = false);
_FORCE_INLINE_ static void *alloc_static_zeroed(size_t in_bytes_arg, bool in_pad_align = false) {
	return alloc_static<true>(in_bytes_arg, in_pad_align);
}
void *realloc_static(void *in_memory_arg, size_t in_bytes_arg, bool in_pad_align = false);
void free_static(void *in_ptr_arg, bool in_pad_align = false);

//	                            ↓ return value of alloc_aligned_static
//	┌─────────────────┬─────────┬─────────┬──────────────────┐
//	│ padding (up to  │ uint32_t│ void*   │ padding (up to   │
//	│ in_alignment - 1)│ offset  │ in_bytes_arg │ in_alignment - 1) │
//	└─────────────────┴─────────┴─────────┴──────────────────┘
//
// alloc_aligned_static will allocate in_bytes_arg + in_alignment - 1 + sizeof(uint32_t) and
// then offset the pointer until alignment is satisfied.
//
// This offset is stored before the start of the returned ptr so we can retrieve the original/real
// start of the ptr in order to free it.
//
// The rest is wasted as padding in the beginning and end of the ptr. The sum of padding at
// both start and end of the block must add exactly to in_alignment - 1.
//
// in_alignment MUST be a power of 2.
void *alloc_aligned_static(size_t in_bytes_arg, size_t in_alignment);
void *realloc_aligned_static(void *in_memory_arg, size_t in_bytes_arg, size_t in_prev_bytes, size_t in_alignment);
// Pass the ptr returned by alloc_aligned_static to free it.
// e.g.
//	void *data = realloc_aligned_static( bytes, 16 );
//  free_aligned_static( data );
void free_aligned_static(void *in_memory_arg);

uint64_t get_mem_available();
uint64_t get_mem_usage();
uint64_t get_mem_max_usage();
}; //namespace Memory

class DefaultAllocator {
public:
	_FORCE_INLINE_ static void *alloc(size_t in_memory_arg) { return Memory::alloc_static(in_memory_arg, false); }
	_FORCE_INLINE_ static void free(void *in_ptr_arg) { Memory::free_static(in_ptr_arg, false); }
};

// Overload of `new` operator to use the `Memory::alloc_static()` function.
// The `DefaultAllocator` parameter is just a tag to select this overload.
// NOTE: do not inline `new` operators due to GCC+LTO compiler bug (see GH-119752).
void *operator new(size_t in_size_arg, DefaultAllocator in_allocator);

// Overload of `new` operator to use a custom allocation function.
void *operator new(size_t in_size_arg, void *(*in_allocfunc)(size_t in_size_arg));

#if defined(_MSC_VER) && !defined(__clang__)
// When compiling with VC++ 2017, the above declarations of placement new generate many irrelevant warnings (C4291).
// The purpose of the following definitions is to muffle these warnings, not to provide a usable implementation of placement delete.
inline void operator delete(void *in_mem, DefaultAllocator in_allocator) {
	CRASH_ALWAYS_MSG("Call to placement delete should not happen.");
}
inline void operator delete(void *in_mem, void *(*in_allocfunc)(size_t in_size_arg)) {
	CRASH_ALWAYS_MSG("Call to placement delete should not happen.");
}
#endif // defined(_MSC_VER) && !defined(__clang__)

#define heap_alloc(m_size) Memory::alloc_static(m_size)
#define heap_alloc_zeroed(m_size) Memory::alloc_static_zeroed(m_size)
#define heap_realloc(m_mem, m_size) Memory::realloc_static(m_mem, m_size)
#define heap_free(m_mem) Memory::free_static(m_mem)

template <typename T, typename Enable = void>
struct memnew_result {
	using class_name = T *;
};

template <typename T>
using memnew_result_t = typename memnew_result<T>::class_name;

_ALWAYS_INLINE_ void postinitialize_handler(void *) {}

template <typename T>
_ALWAYS_INLINE_ memnew_result_t<T> _post_initialize(T *in_obj) {
	memnew_result_t<T> result{ in_obj };
	postinitialize_handler(result);
	return result;
}

#define heap_new(m_class) _post_initialize(::new (DefaultAllocator{}) m_class)

#define heap_new_with_allocator(m_class, m_allocator) _post_initialize(::new (m_allocator::alloc) m_class)
#define heap_new_in_place(m_placement, m_class) _post_initialize(::new (m_placement) m_class)

_ALWAYS_INLINE_ bool predelete_handler(void *) {
	return true;
}

template <typename T>
void heap_delete(T *in_class) {
	if (unlikely(in_class == nullptr)) {
		return;
	}
	if (!predelete_handler(in_class)) {
		return; // doesn't want to be deleted
	}
	if constexpr (!std::is_trivially_destructible_v<T>) {
		in_class->~T();
	}

	Memory::free_static(in_class, false);
}

template <typename T, typename A>
void heap_delete_with_allocator(T *in_class) {
	if (unlikely(in_class == nullptr)) {
		return;
	}
	if (!predelete_handler(in_class)) {
		return; // doesn't want to be deleted
	}
	if constexpr (!std::is_trivially_destructible_v<T>) {
		in_class->~T();
	}

	A::free(in_class);
}

#define heap_new_array(m_class, m_count) heap_new_array_of<m_class>(m_count)

_FORCE_INLINE_ uint64_t *_get_element_count_ptr(uint8_t *in_ptr_arg) {
	return (uint64_t *)(in_ptr_arg - Memory::DATA_OFFSET + Memory::ELEMENT_OFFSET);
}

template <typename T>
T *heap_new_array_of(size_t in_elements) {
	if (in_elements == 0) {
		return nullptr;
	}
	/** overloading operator new[] cannot be done , because it may not return the real allocated address (it may pad the 'element count' before the actual array). Because of that, it must be done by hand. This is the
	same strategy used by std::vector, and the Vector class, so it should be safe.*/

	size_t len = sizeof(T) * in_elements;
	uint8_t *mem = (uint8_t *)Memory::alloc_static(len, true);
	T *failptr = nullptr; //get rid of a warning
	RETURN_VALUE_IF_NULL(mem, failptr);

	uint64_t *_elem_count_ptr = _get_element_count_ptr(mem);
	*(_elem_count_ptr) = in_elements;

	if constexpr (!std::is_trivially_constructible_v<T>) {
		T *elems = (T *)mem;

		/* call operator new */
		for (size_t i = 0; i < in_elements; i++) {
			::new (&elems[i]) T;
		}
	}

	return (T *)mem;
}

// Fast alternative to a loop constructor pattern.
template <typename T>
_FORCE_INLINE_ void heap_new_array_in_place(T *in_start, size_t in_num) {
	if constexpr (is_zero_constructible_v<T>) {
		// Can optimize with memset.
		memset(static_cast<void *>(in_start), 0, in_num * sizeof(T));
	} else {
		// Need to use a for loop.
		for (size_t i = 0; i < in_num; i++) {
			heap_new_in_place(in_start + i, T());
		}
	}
}

// Convenient alternative to a loop copy pattern.
template <typename T>
_FORCE_INLINE_ void copy_arr_placement(T *in_dst, const T *in_src, size_t in_num) {
	if constexpr (std::is_trivially_copyable_v<T>) {
		memcpy((uint8_t *)in_dst, (uint8_t *)in_src, in_num * sizeof(T));
	} else {
		for (size_t i = 0; i < in_num; i++) {
			heap_new_in_place(in_dst + i, T(in_src[i]));
		}
	}
}

// Convenient alternative to a loop destructor pattern.
template <typename T>
_FORCE_INLINE_ void destruct_arr_placement(T *in_dst, size_t in_num) {
	if constexpr (!std::is_trivially_destructible_v<T>) {
		for (size_t i = 0; i < in_num; i++) {
			in_dst[i].~T();
		}
	}
}

/**
 * Wonders of having own array functions, you can actually check the length of
 * an allocated-with heap_new_array() array
 */

template <typename T>
size_t memarr_len(const T *in_class) {
	uint8_t *ptr = (uint8_t *)in_class;
	uint64_t *_elem_count_ptr = _get_element_count_ptr(ptr);
	return *(_elem_count_ptr);
}

template <typename T>
void heap_delete_array(T *in_class) {
	uint8_t *ptr = (uint8_t *)in_class;

	if constexpr (!std::is_trivially_destructible_v<T>) {
		uint64_t *_elem_count_ptr = _get_element_count_ptr(ptr);
		uint64_t elem_count = *(_elem_count_ptr);

		for (uint64_t i = 0; i < elem_count; i++) {
			in_class[i].~T();
		}
	}

	Memory::free_static(ptr, true);
}

struct _GlobalNil {
	int color = 1;
	_GlobalNil *right = nullptr;
	_GlobalNil *left = nullptr;
	_GlobalNil *parent = nullptr;

	_GlobalNil();
};

struct _GlobalNilClass {
	static _GlobalNil _nil;
};

template <typename T>
class DefaultTypedAllocator {
public:
	template <typename... Args>
	_FORCE_INLINE_ T *new_allocation(const Args &&...in_args) { return heap_new(T(in_args...)); }
	_FORCE_INLINE_ void delete_allocation(T *in_allocation) { heap_delete(in_allocation); }
};
