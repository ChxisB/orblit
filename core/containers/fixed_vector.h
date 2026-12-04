/**************************************************************************/
/*  fixed_vector.h                                                        */

#pragma once

#include "core/containers/span.h"
#include "core/os/memory.h"

ORBLIT_GCC_WARNING_PUSH_AND_IGNORE("-Warray-bounds")

/**
 * Array-like storage that's local (no allocations).
 *
 * Elements are relocated by naive memory moves; they must not store their own address (see GH-100509).
 *
 * @tparam CAPACITY Must be enough for all elements that could be added through all code branches.
 */
template <class T, uint32_t CAPACITY>
class _WARN_UNUSED_ FixedVector {
	// This declaration allows us to access other FixedVector's private members.
	template <class T_, uint32_t CAPACITY_>
	friend class FixedVector;

	uint32_t _size = 0;
	alignas(T) uint8_t _data[CAPACITY * sizeof(T)];

	constexpr static uint32_t DATA_PADDING = MAX(alignof(T), alignof(uint32_t)) - alignof(uint32_t);

public:
	_FORCE_INLINE_ constexpr FixedVector() = default;

	constexpr FixedVector(std::initializer_list<T> in_init) {
		RETURN_IF(in_init.size() > CAPACITY);
		for (const T &element : in_init) {
			heap_new_in_place(ptr() + _size++, T(element));
		}
	}

	constexpr FixedVector(const FixedVector &in_from) {
		if constexpr (std::is_trivially_copyable_v<T>) {
			// Copy size and all provided elements at once.
			memcpy((void *)&_size, (void *)&in_from._size, sizeof(_size) + DATA_PADDING + in_from.size() * sizeof(T));
		} else {
			for (const T &element : in_from) {
				heap_new_in_place(ptr() + _size++, T(element));
			}
		}
	}

	constexpr FixedVector(FixedVector &&in_from) {
		// Copy size and all provided elements at once.
		// Note: Assumes trivial relocatability.
		memcpy((void *)&_size, (void *)&in_from._size, sizeof(_size) + DATA_PADDING + in_from.size() * sizeof(T));
		in_from._size = 0;
	}

	constexpr FixedVector &operator=(const FixedVector &in_from) {
		if constexpr (std::is_trivially_copyable_v<T>) {
			// Copy size and all provided elements at once.
			memcpy((void *)&_size, (void *)&in_from._size, sizeof(_size) + DATA_PADDING + in_from.size() * sizeof(T));
		} else {
			// Destruct extraneous elements.
			if constexpr (!std::is_trivially_destructible_v<T>) {
				for (uint32_t i = in_from.size(); i < _size; i++) {
					ptr()[i].~T();
				}
			}

			_size = 0; // Loop-assign the rest.
			for (const T &element : in_from) {
				ptr()[_size++] = element;
			}
		}
		return *this;
	}

	constexpr FixedVector &operator=(FixedVector &&in_from) {
		// Destruct extraneous elements.
		if constexpr (!std::is_trivially_destructible_v<T>) {
			for (uint32_t i = in_from.size(); i < _size; i++) {
				ptr()[i].~T();
			}
		}

		// Relocate elements (and size) into our buffer.
		// Assumes trivial relocatability (see GH-100509).
		memcpy((void *)&_size, (void *)&in_from._size, sizeof(_size) + DATA_PADDING + in_from.size() * sizeof(T));
		in_from._size = 0;

		return *this;
	}

	~FixedVector() {
		if constexpr (!std::is_trivially_destructible_v<T>) {
			for (uint32_t i = 0; i < _size; i++) {
				ptr()[i].~T();
			}
		}
	}

	_FORCE_INLINE_ constexpr T *ptr() _LIFETIME_BOUND_ { return (T *)(_data); }
	_FORCE_INLINE_ constexpr const T *ptr() const _LIFETIME_BOUND_ { return (const T *)(_data); }

	_FORCE_INLINE_ constexpr operator Span<T>() const _LIFETIME_BOUND_ { return Span<T>(ptr(), size()); }
	_FORCE_INLINE_ constexpr Span<T> span() const _LIFETIME_BOUND_ { return operator Span<T>(); }

	_FORCE_INLINE_ constexpr uint32_t size() const { return _size; }
	_FORCE_INLINE_ constexpr bool is_empty() const { return !_size; }
	_FORCE_INLINE_ constexpr bool is_full() const { return _size == CAPACITY; }
	_FORCE_INLINE_ constexpr uint32_t capacity() const { return CAPACITY; }

	_FORCE_INLINE_ constexpr void clear() { resize_initialized(0); }

	/// Changes the size of the vector.
	/// If in_size_arg > size(), constructs new elements.
	/// If in_size_arg < size(), destructs new elements.
	constexpr Error resize_initialized(uint32_t in_size_arg) {
		if (in_size_arg > _size) {
			RETURN_VALUE_IF(in_size_arg > CAPACITY, ERR_OUT_OF_MEMORY);
			heap_new_array_in_place(ptr() + _size, in_size_arg - _size);
		} else if (in_size_arg < _size) {
			if constexpr (!std::is_trivially_destructible_v<T>) {
				for (uint32_t i = in_size_arg; i < _size; i++) {
					ptr()[i].~T();
				}
			}
		}

		_size = in_size_arg;
		return OK;
	}

	/// Changes the size of the vector.
	/// The initializer of new elements is skipped, making this function faster than resize_initialized.
	/// The caller is required to initialize the new values.
	constexpr Error resize_uninitialized(uint32_t in_size_arg) {
		static_assert(std::is_trivially_destructible_v<T>, "resize_uninitialized is unsafe to call if T is not trivially destructible.");
		RETURN_VALUE_IF(in_size_arg > CAPACITY, ERR_OUT_OF_MEMORY);
		_size = in_size_arg;
		return OK;
	}

	constexpr void push_back(const T &in_val) {
		RETURN_IF(_size >= CAPACITY);
		heap_new_in_place(ptr() + _size, T(in_val));
		_size++;
	}

	constexpr void push_back(T &&in_val) {
		RETURN_IF(_size >= CAPACITY);
		heap_new_in_place(ptr() + _size, T(std::move(in_val)));
		_size++;
	}

	constexpr void pop_back() {
		RETURN_IF(_size == 0);
		_size--;
		ptr()[_size].~T();
	}

	// NOTE: Subscripts sanity check the bounds to avoid undefined behavior.
	//       This is slower than direct buffer access and can prevent autovectorization.
	//       If the bounds are known, use ptr() subscript instead.
	constexpr const T &operator[](uint32_t in_index) const _LIFETIME_BOUND_ {
		CRASH_IF(in_index >= _size);
		return ptr()[in_index];
	}

	constexpr T &operator[](uint32_t in_index) _LIFETIME_BOUND_ {
		CRASH_IF(in_index >= _size);
		return ptr()[in_index];
	}

	_FORCE_INLINE_ constexpr T *begin() _LIFETIME_BOUND_ { return ptr(); }
	_FORCE_INLINE_ constexpr T *end() _LIFETIME_BOUND_ { return ptr() + _size; }

	_FORCE_INLINE_ constexpr const T *begin() const _LIFETIME_BOUND_ { return ptr(); }
	_FORCE_INLINE_ constexpr const T *end() const _LIFETIME_BOUND_ { return ptr() + _size; }
};

ORBLIT_GCC_WARNING_POP
