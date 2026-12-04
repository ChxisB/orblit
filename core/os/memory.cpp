/**************************************************************************/
/*  memory.cpp                                                            */

#include "memory.h"

#include "core/containers/safe_refcount.h"
#include "core/profiling/profiling.h"

#ifdef DEV_ENABLED
#include "core/math/math_funcs_binary.h"
#endif

#include <cstdlib>

#ifdef DEBUG_ENABLED
static SafeNumeric<uint64_t> _current_mem_usage;
static SafeNumeric<uint64_t> _max_mem_usage;
#endif

void *operator new(size_t in_size_arg, DefaultAllocator in_allocator) {
	return Memory::alloc_static(in_size_arg);
}

void *operator new(size_t in_size_arg, void *(*in_allocfunc)(size_t in_size_arg)) {
	return in_allocfunc(in_size_arg);
}

void *Memory::alloc_aligned_static(size_t in_bytes_arg, size_t in_alignment) {
	ASSERT_IN_DEV_BUILD(Math::is_power_of_2(in_alignment));

	void *p1, *p2;
	if ((p1 = (void *)malloc(in_bytes_arg + in_alignment - 1 + sizeof(uint32_t))) == nullptr) {
		return nullptr;
	}
	OrblitProfileAlloc(p1, in_bytes_arg + in_alignment - 1 + sizeof(uint32_t));

	p2 = (void *)(((uintptr_t)p1 + sizeof(uint32_t) + in_alignment - 1) & ~((in_alignment)-1));
	*((uint32_t *)p2 - 1) = (uint32_t)((uintptr_t)p2 - (uintptr_t)p1);
	return p2;
}

void *Memory::realloc_aligned_static(void *in_memory_arg, size_t in_bytes_arg, size_t in_prev_bytes, size_t in_alignment) {
	if (in_memory_arg == nullptr) {
		return alloc_aligned_static(in_bytes_arg, in_alignment);
	}

	void *ret = alloc_aligned_static(in_bytes_arg, in_alignment);
	if (ret) {
		memcpy(ret, in_memory_arg, in_prev_bytes);
	}
	free_aligned_static(in_memory_arg);
	return ret;
}

void Memory::free_aligned_static(void *in_memory_arg) {
	uint32_t offset = *((uint32_t *)in_memory_arg - 1);
	void *p = (void *)((uint8_t *)in_memory_arg - offset);
	OrblitProfileFree(p);
	free(p);
}

template <bool in_ensure_zero>
void *Memory::alloc_static(size_t in_bytes_arg, bool in_pad_align) {
#ifdef DEBUG_ENABLED
	bool prepad = true;
#else
	bool prepad = in_pad_align;
#endif

	void *mem;
	if constexpr (in_ensure_zero) {
		mem = calloc(1, in_bytes_arg + (prepad ? DATA_OFFSET : 0));
	} else {
		mem = malloc(in_bytes_arg + (prepad ? DATA_OFFSET : 0));
	}

	RETURN_VALUE_IF_NULL(mem, nullptr);
	OrblitProfileAlloc(mem, in_bytes_arg + (prepad ? DATA_OFFSET : 0));

	if (prepad) {
		uint8_t *s8 = (uint8_t *)mem;

		uint64_t *s = (uint64_t *)(s8 + SIZE_OFFSET);
		*s = in_bytes_arg;

#ifdef DEBUG_ENABLED
		uint64_t new_mem_usage = _current_mem_usage.add(in_bytes_arg);
		_max_mem_usage.exchange_if_greater(new_mem_usage);
#endif
		return s8 + DATA_OFFSET;
	} else {
		return mem;
	}
}

template void *Memory::alloc_static<true>(size_t in_bytes_arg, bool in_pad_align);
template void *Memory::alloc_static<false>(size_t in_bytes_arg, bool in_pad_align);

void *Memory::realloc_static(void *in_memory_arg, size_t in_bytes_arg, bool in_pad_align) {
	if (in_memory_arg == nullptr) {
		return alloc_static(in_bytes_arg, in_pad_align);
	}

	uint8_t *mem = (uint8_t *)in_memory_arg;

#ifdef DEBUG_ENABLED
	bool prepad = true;
#else
	bool prepad = in_pad_align;
#endif

	if (prepad) {
		mem -= DATA_OFFSET;
		uint64_t *s = (uint64_t *)(mem + SIZE_OFFSET);

#ifdef DEBUG_ENABLED
		if (in_bytes_arg > *s) {
			uint64_t new_mem_usage = _current_mem_usage.add(in_bytes_arg - *s);
			_max_mem_usage.exchange_if_greater(new_mem_usage);
		} else {
			_current_mem_usage.sub(*s - in_bytes_arg);
		}
#endif

		if (in_bytes_arg == 0) {
			OrblitProfileFree(mem);
			free(mem);
			return nullptr;
		} else {
			*s = in_bytes_arg;

			OrblitProfileFree(mem);
			mem = (uint8_t *)realloc(mem, in_bytes_arg + DATA_OFFSET);
			RETURN_VALUE_IF_NULL(mem, nullptr);
			OrblitProfileAlloc(mem, in_bytes_arg + DATA_OFFSET);

			s = (uint64_t *)(mem + SIZE_OFFSET);

			*s = in_bytes_arg;

			return mem + DATA_OFFSET;
		}
	} else {
		OrblitProfileFree(mem);
		mem = (uint8_t *)realloc(mem, in_bytes_arg);

		RETURN_VALUE_IF(mem == nullptr && in_bytes_arg > 0, nullptr);
		OrblitProfileAlloc(mem, in_bytes_arg);

		return mem;
	}
}

void Memory::free_static(void *in_ptr_arg, bool in_pad_align) {
	RETURN_IF_NULL(in_ptr_arg);

	uint8_t *mem = (uint8_t *)in_ptr_arg;

#ifdef DEBUG_ENABLED
	bool prepad = true;
#else
	bool prepad = in_pad_align;
#endif

	if (prepad) {
		mem -= DATA_OFFSET;

#ifdef DEBUG_ENABLED
		uint64_t *s = (uint64_t *)(mem + SIZE_OFFSET);
		_current_mem_usage.sub(*s);
#endif

		OrblitProfileFree(mem);
		free(mem);
	} else {
		OrblitProfileFree(mem);
		free(mem);
	}
}

uint64_t Memory::get_mem_available() {
	return -1; // 0xFFFF...
}

uint64_t Memory::get_mem_usage() {
#ifdef DEBUG_ENABLED
	return _current_mem_usage.get();
#else
	return 0;
#endif
}

uint64_t Memory::get_mem_max_usage() {
#ifdef DEBUG_ENABLED
	return _max_mem_usage.get();
#else
	return 0;
#endif
}

_GlobalNil::_GlobalNil() {
	left = this;
	right = this;
	parent = this;
}

_GlobalNil _GlobalNilClass::_nil;
