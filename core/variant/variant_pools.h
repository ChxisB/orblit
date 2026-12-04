/**************************************************************************/
/*  variant_pools.h                                                       */

#pragma once

#include "core/math/math_defs.h"
#include "core/os/memory.h"

namespace VariantPools {
inline constexpr size_t BUCKET_SMALL = 2 * 3 * sizeof(real_t);
inline constexpr size_t BUCKET_MEDIUM = 4 * 3 * sizeof(real_t);
inline constexpr size_t BUCKET_LARGE = 4 * 4 * sizeof(real_t);

void *alloc_small();
void *alloc_medium();
void *alloc_large();

template <typename T>
_FORCE_INLINE_ T *alloc() {
	if constexpr (sizeof(T) <= BUCKET_SMALL && alignof(real_t) % alignof(T) == 0) {
		return static_cast<T *>(alloc_small());
	} else if constexpr (sizeof(T) <= BUCKET_MEDIUM && alignof(real_t) % alignof(T) == 0) {
		return static_cast<T *>(alloc_medium());
	} else if constexpr (sizeof(T) <= BUCKET_LARGE && alignof(real_t) % alignof(T) == 0) {
		return static_cast<T *>(alloc_large());
	} else {
		return heap_new(T);
	}
}

void free_small(void *in_ptr_arg);
void free_medium(void *in_ptr_arg);
void free_large(void *in_ptr_arg);

template <typename T>
_FORCE_INLINE_ void free(T *in_ptr_arg) {
	if constexpr (sizeof(T) <= BUCKET_SMALL && alignof(real_t) % alignof(T) == 0) {
		free_small(in_ptr_arg);
	} else if constexpr (sizeof(T) <= BUCKET_MEDIUM && alignof(real_t) % alignof(T) == 0) {
		free_medium(in_ptr_arg);
	} else if constexpr (sizeof(T) <= BUCKET_LARGE && alignof(real_t) % alignof(T) == 0) {
		free_large(in_ptr_arg);
	} else {
		heap_delete(in_ptr_arg);
	}
}
}; //namespace VariantPools
