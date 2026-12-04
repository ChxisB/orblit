/**************************************************************************/
/*  local_vector.h                                                        */

#pragma once

#include "core/containers/sort_array.h"
#include "core/containers/vector.h"
#include "core/error/error_macros.h"
#include "core/os/memory.h"
#include "core/string/print_string.h" // IWYU pragma: keep. `PRINT_WARNING_VERBOSE` macro.

#include <initializer_list>
#include <type_traits>

/**
 * Array-like container with unique ownership.
 *
 * Elements are relocated by naive memory moves; they must not store their own address (see GH-100509).
 *
 * @tparam tight Disable exponential growth (reallocate element-by-element instead).
 */
template <typename T, typename U = uint32_t, bool force_trivial = false, bool tight = false>
class _WARN_UNUSED_ LocalVector {
	static_assert(!force_trivial, "force_trivial is no longer supported. Use resize_uninitialized instead.");

private:
	U count = 0;
	U capacity = 0;
	T *data = nullptr;

	template <bool in_init>
	void _resize(U in_size_arg) {
		if (in_size_arg < count) {
			if constexpr (!std::is_trivially_destructible_v<T>) {
				for (U i = in_size_arg; i < count; i++) {
					data[i].~T();
				}
			}
			count = in_size_arg;
		} else if (in_size_arg > count) {
			reserve(in_size_arg);
			if constexpr (in_init) {
				heap_new_array_in_place(data + count, in_size_arg - count);
			} else {
				static_assert(std::is_trivially_destructible_v<T>, "T must be trivially destructible to resize uninitialized");
			}
			count = in_size_arg;
		}
	}

	// Can't use `_resize(0)`, since it requires a no-arg-constructor even if it wouldn't be called.
	void _clear() {
		if constexpr (!std::is_trivially_destructible_v<T>) {
			for (U i = 0; i < count; i++) {
				data[i].~T();
			}
		}
		count = 0;
	}

public:
	_FORCE_INLINE_ T *ptr() _LIFETIME_BOUND_ { return data; }
	_FORCE_INLINE_ const T *ptr() const _LIFETIME_BOUND_ { return data; }
	_FORCE_INLINE_ U size() const { return count; }

	_FORCE_INLINE_ Span<T> span() const _LIFETIME_BOUND_ { return Span(data, count); }
	_FORCE_INLINE_ operator Span<T>() const _LIFETIME_BOUND_ { return span(); }

	// Overload for lvalues (copies).
	_FORCE_INLINE_ void push_back(const T &in_elem) {
		if (unlikely(count == capacity)) {
			// Must take a copy instead of a reference (see GH-31736).
			T local_copy(in_elem);
			reserve(count + 1);
			heap_new_in_place(&data[count++], T(std::move(local_copy)));
		} else {
			heap_new_in_place(&data[count++], T(in_elem));
		}
	}

	// Overload for rvalues (moves).
	_FORCE_INLINE_ void push_back(T &&in_elem) {
		if (unlikely(count == capacity)) {
			// STL states that in_elem should never be a self-insertion:
			// i.e. vec.push_back(std::move(vec[0]));
			// However for safety, and compatibility we can choose to make a copy
			// here too.
			T local_copy(std::move(in_elem));
			reserve(count + 1);
			heap_new_in_place(&data[count++], T(std::move(local_copy)));
		} else {
			heap_new_in_place(&data[count++], T(std::move(in_elem)));
		}
	}

	void remove_at(U in_index) {
		RETURN_IF_BAD_UNSIGNED_INDEX(in_index, count);
		count--;
		for (U i = in_index; i < count; i++) {
			data[i] = std::move(data[i + 1]);
		}
		data[count].~T();
	}

	/// Removes the item copying the last value into the position of the one to
	/// remove. It's generally faster than `remove_at`.
	void remove_at_unordered(U in_index) {
		RETURN_IF_BAD_UNSIGNED_INDEX(in_index, count);
		count--;
		if (count > in_index) {
			data[in_index] = std::move(data[count]);
		}
		data[count].~T();
	}

	_FORCE_INLINE_ bool erase(const T &in_val) {
		int64_t idx = find(in_val);
		if (idx >= 0) {
			remove_at(idx);
			return true;
		}
		return false;
	}

	bool erase_unordered(const T &in_val) {
		int64_t idx = find(in_val);
		if (idx >= 0) {
			remove_at_unordered(idx);
			return true;
		}
		return false;
	}

	U erase_multiple_unordered(const T &in_val) {
		U from = 0;
		U occurrences = 0;
		while (true) {
			int64_t idx = find(in_val, from);

			if (idx == -1) {
				break;
			}
			remove_at_unordered(idx);
			from = idx;
			occurrences++;
		}
		return occurrences;
	}

	void reverse() {
		for (U i = 0; i < count / 2; i++) {
			SWAP(data[i], data[count - i - 1]);
		}
	}

	_FORCE_INLINE_ void clear() { _clear(); }
	_FORCE_INLINE_ void reset() {
		clear();
		if (data) {
			heap_free(data);
			data = nullptr;
			capacity = 0;
		}
	}
	_FORCE_INLINE_ bool is_empty() const { return count == 0; }
	_FORCE_INLINE_ U get_capacity() const { return capacity; }
	void reserve(U in_size_arg) {
		if (in_size_arg > capacity) {
			if (tight) {
				capacity = in_size_arg;
			} else {
				// Try 1.5x the current capacity.
				// This ratio was chosen because it is close to the ideal growth rate of the golden ratio.
				// See https://archive.ph/Z2R8w for details.
				capacity = MAX((U)2, capacity + ((1 + capacity) >> 1));
				// If 1.5x growth isn't enough, just use the needed size exactly.
				if (in_size_arg > capacity) {
					capacity = in_size_arg;
				}
			}
			data = (T *)heap_realloc(data, capacity * sizeof(T));
			CRASH_IF_MSG(!data, "Out of memory");
		} else if (in_size_arg < count) {
			PRINT_WARNING_VERBOSE("reserve() called with a capacity smaller than the current size. This is likely a mistake.");
		}
	}

	/// Resize the vector.
	/// Elements are initialized (or not) depending on what the default C++ behavior for T is.
	/// Note: If force_trivial is set, this will behave like resize_uninitialized instead.
	void resize(U in_size_arg) {
		// Don't init when trivially constructible.
		_resize<!std::is_trivially_constructible_v<T>>(in_size_arg);
	}

	/// Resize and set new values to 0 / false / nullptr.
	_FORCE_INLINE_ void resize_initialized(U in_size_arg) { _resize<true>(in_size_arg); }

	/// Resize and keep memory uninitialized.
	/// This means that any newly added elements have an unknown value, and are expected to be set after the `resize_uninitialized` call.
	/// This is only available for trivially destructible types (otherwise, trivial resize might be UB).
	_FORCE_INLINE_ void resize_uninitialized(U in_size_arg) { _resize<false>(in_size_arg); }

	_FORCE_INLINE_ const T &operator[](U in_index) const _LIFETIME_BOUND_ {
		CRASH_IF_BAD_UNSIGNED_INDEX(in_index, count);
		return data[in_index];
	}
	_FORCE_INLINE_ T &operator[](U in_index) _LIFETIME_BOUND_ {
		CRASH_IF_BAD_UNSIGNED_INDEX(in_index, count);
		return data[in_index];
	}

	struct Iterator {
		_FORCE_INLINE_ T &operator*() const {
			return *elem_ptr;
		}
		_FORCE_INLINE_ T *operator->() const { return elem_ptr; }
		_FORCE_INLINE_ Iterator &operator++() {
			elem_ptr++;
			return *this;
		}
		_FORCE_INLINE_ Iterator &operator--() {
			elem_ptr--;
			return *this;
		}

		_FORCE_INLINE_ bool operator==(const Iterator &in_other) const { return elem_ptr == in_other.elem_ptr; }
		_FORCE_INLINE_ bool operator!=(const Iterator &in_other) const { return elem_ptr != in_other.elem_ptr; }

		Iterator(T *in_ptr_arg) { elem_ptr = in_ptr_arg; }
		Iterator() {}
		Iterator(const Iterator &in_it) { elem_ptr = in_it.elem_ptr; }

	private:
		T *elem_ptr = nullptr;
	};

	struct ConstIterator {
		_FORCE_INLINE_ const T &operator*() const {
			return *elem_ptr;
		}
		_FORCE_INLINE_ const T *operator->() const { return elem_ptr; }
		_FORCE_INLINE_ ConstIterator &operator++() {
			elem_ptr++;
			return *this;
		}
		_FORCE_INLINE_ ConstIterator &operator--() {
			elem_ptr--;
			return *this;
		}

		_FORCE_INLINE_ bool operator==(const ConstIterator &in_other) const { return elem_ptr == in_other.elem_ptr; }
		_FORCE_INLINE_ bool operator!=(const ConstIterator &in_other) const { return elem_ptr != in_other.elem_ptr; }

		ConstIterator(const T *in_ptr_arg) { elem_ptr = in_ptr_arg; }
		ConstIterator() {}
		ConstIterator(const ConstIterator &in_it) { elem_ptr = in_it.elem_ptr; }

	private:
		const T *elem_ptr = nullptr;
	};

	_FORCE_INLINE_ Iterator begin() _LIFETIME_BOUND_ {
		return Iterator(data);
	}
	_FORCE_INLINE_ Iterator end() _LIFETIME_BOUND_ {
		return Iterator(data + size());
	}

	_FORCE_INLINE_ ConstIterator begin() const _LIFETIME_BOUND_ {
		return ConstIterator(ptr());
	}
	_FORCE_INLINE_ ConstIterator end() const _LIFETIME_BOUND_ {
		return ConstIterator(ptr() + size());
	}

	void insert(U in_pos_arg, T in_val) {
		RETURN_IF_BAD_UNSIGNED_INDEX(in_pos_arg, count + 1);
		if (in_pos_arg == count) {
			push_back(std::move(in_val));
		} else {
			resize(count + 1);
			for (U i = count - 1; i > in_pos_arg; i--) {
				data[i] = std::move(data[i - 1]);
			}
			data[in_pos_arg] = std::move(in_val);
		}
	}

	int64_t find(const T &in_val, int64_t in_from = 0) const {
		if (in_from < 0) {
			in_from = size() + in_from;
		}
		if (in_from < 0 || in_from >= size()) {
			return -1;
		}
		return span().find(in_val, in_from);
	}

	bool has(const T &in_val) const {
		return find(in_val) != -1;
	}

	template <typename C>
	void sort_custom() {
		U len = count;
		if (len == 0) {
			return;
		}

		SortArray<T, C> sorter;
		sorter.sort(data, len);
	}

	void sort() {
		sort_custom<Comparator<T>>();
	}

	void ordered_insert(T in_val) {
		U idx = span().bisect(in_val, false);
		insert(idx, std::move(in_val));
	}

	Vector<uint8_t> to_byte_array() const { //useful to pass stuff to gpu or variant
		Vector<uint8_t> ret;
		ret.resize(count * sizeof(T));
		uint8_t *w = ret.ptrw();
		if (w) {
			memcpy(w, data, sizeof(T) * count);
		}
		return ret;
	}

	LocalVector() = default;
	LocalVector(std::initializer_list<T> in_init) {
		reserve(in_init.size());
		size_t i = 0;
		for (const T &value : in_init) {
			heap_new_in_place(&data[i], T(value));
			i++;
		}
		count = in_init.size();
	}
	explicit LocalVector(Span<T> in_span) {
		reserve(in_span.size());
		for (size_t i = 0; i < in_span.size(); i++) {
			heap_new_in_place(&data[i], T(in_span.ptr()[i]));
		}
		count = in_span.size();
	}
	explicit LocalVector(const LocalVector &in_vector) :
			LocalVector(in_vector.span()) {}
	LocalVector(LocalVector &&in_from) {
		data = in_from.data;
		count = in_from.count;
		capacity = in_from.capacity;

		in_from.data = nullptr;
		in_from.count = 0;
		in_from.capacity = 0;
	}

	void operator=(Span<T> in_from) {
		resize(in_from.size());
		for (size_t i = 0; i < in_from.size(); i++) {
			data[i] = in_from[i];
		}
	}
	void operator=(const LocalVector &in_vector) { operator=(in_vector.span()); }
	void operator=(LocalVector &&in_from) {
		if (unlikely(this == &in_from)) {
			return;
		}
		reset();

		data = in_from.data;
		count = in_from.count;
		capacity = in_from.capacity;

		in_from.data = nullptr;
		in_from.count = 0;
		in_from.capacity = 0;
	}
	void operator=(Vector<T> &&in_from) {
		resize(in_from.size());
		for (U i = 0; i < count; i++) {
			data[i] = std::move(in_from[i]);
		}
	}

	~LocalVector() {
		if (data) {
			reset();
		}
	}
};

template <typename T, typename U = uint32_t>
using TightLocalVector = LocalVector<T, U, false, true>;

// Zero-constructing LocalVector initializes count, capacity and data to 0 and thus empty.
template <typename T, typename U, bool force_trivial, bool tight>
struct is_zero_constructible<LocalVector<T, U, force_trivial, tight>> : std::true_type {};
