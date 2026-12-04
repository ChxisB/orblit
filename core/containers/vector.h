/**************************************************************************/
/*  vector.h                                                              */

#pragma once

#include "core/containers/cowdata.h"
#include "core/containers/sort_array.h"
#include "core/error/error_macros.h"
#include "core/typedefs.h"

#include <initializer_list>

template <typename T>
class Vector;

template <typename T>
class VectorWriteProxy {
public:
	_FORCE_INLINE_ T &operator[](typename CowData<T>::Size in_index) {
		CRASH_IF_BAD_INDEX(in_index, ((Vector<T> *)(this))->_cowdata.size());

		return ((Vector<T> *)(this))->_cowdata.ptrw()[in_index];
	}
};

/**
 * Array-like container with copy-on-write semantics.
 *
 * Elements are relocated by naive memory moves; they must not store their own address (see GH-100509).
 */
template <typename T>
class _WARN_UNUSED_ Vector {
	friend class VectorWriteProxy<T>;

public:
	VectorWriteProxy<T> write;
	typedef typename CowData<T>::Size Size;
	typedef typename CowData<T>::USize USize;

private:
	CowData<T> _cowdata;

public:
	// Must take a copy instead of a reference (see GH-31736).
	_FORCE_INLINE_ bool push_back(T in_elem) { return _cowdata.push_back(std::move(in_elem)); }
	_FORCE_INLINE_ bool append(T in_elem) { return _cowdata.push_back(std::move(in_elem)); } //alias
	void fill(T in_elem);

	void remove_at(Size in_index) { _cowdata.remove_at(in_index); }
	_FORCE_INLINE_ bool erase(const T &in_val) {
		Size idx = find(in_val);
		if (idx >= 0) {
			remove_at(idx);
			return true;
		}
		return false;
	}

	void reverse();

	_FORCE_INLINE_ T *ptrw() _LIFETIME_BOUND_ { return _cowdata.ptrw(); }
	_FORCE_INLINE_ const T *ptr() const _LIFETIME_BOUND_ { return _cowdata.ptr(); }
	_FORCE_INLINE_ Size size() const { return _cowdata.size(); }
	_FORCE_INLINE_ USize capacity() const { return _cowdata.capacity(); }

	_FORCE_INLINE_ operator Span<T>() const _LIFETIME_BOUND_ { return _cowdata.span(); }
	_FORCE_INLINE_ Span<T> span() const _LIFETIME_BOUND_ { return _cowdata.span(); }

	_FORCE_INLINE_ void clear() { _cowdata.clear(); }
	_FORCE_INLINE_ bool is_empty() const { return _cowdata.is_empty(); }

	_FORCE_INLINE_ T get(Size in_index) _LIFETIME_BOUND_ { return _cowdata.get(in_index); }
	_FORCE_INLINE_ const T &get(Size in_index) const _LIFETIME_BOUND_ { return _cowdata.get(in_index); }
	_FORCE_INLINE_ void set(Size in_index, const T &in_elem) { _cowdata.set(in_index, in_elem); }

	/// Resize the vector.
	/// Elements are initialized (or not) depending on what the default C++ behavior for this type is.
	_FORCE_INLINE_ Error resize(Size in_size_arg) {
		return _cowdata.template resize<!std::is_trivially_constructible_v<T>>(in_size_arg);
	}

	/// Resize and set new values to 0 / false / nullptr.
	/// This is only available for zero constructible types.
	_FORCE_INLINE_ Error resize_initialized(Size in_size_arg) {
		return _cowdata.template resize<true>(in_size_arg);
	}

	/// Resize and keep memory uninitialized.
	/// This means that any newly added elements have an unknown value, and are expected to be set after the `resize_uninitialized` call.
	/// This is only available for trivially destructible types (otherwise, trivial resize might be UB).
	_FORCE_INLINE_ Error resize_uninitialized(Size in_size_arg) {
		// resize() statically asserts that T is compatible, no need to do it ourselves.
		return _cowdata.template resize<false>(in_size_arg);
	}

	/// Reserves capacity for at least in_size_arg total elements.
	/// You can use `reserve` before repeated insertions to improve performance.
	/// The capacity grows in 1.5x increments when possible, and uses `in_size_arg`
	/// exactly otherwise.
	Error reserve(Size in_size_arg) {
		RETURN_VALUE_IF(in_size_arg < 0, ERR_INVALID_PARAMETER);
		return _cowdata.reserve(in_size_arg);
	}

	/// Reserves capacity for exactly in_size_arg total elements.
	/// This can be useful to reduce RAM use of large vectors, but wastes CPU
	/// time if more than in_size_arg elements are added after the `reserve_exact` call.
	/// Prefer using `reserve`, unless the vector (or copies of it) will never
	/// grow again after in_size_arg elements are inserted.
	Error reserve_exact(Size in_size_arg) {
		RETURN_VALUE_IF(in_size_arg < 0, ERR_INVALID_PARAMETER);
		return _cowdata.reserve_exact(in_size_arg);
	}

	_FORCE_INLINE_ const T &operator[](Size in_index) const _LIFETIME_BOUND_ { return _cowdata.get(in_index); }
	// Must take a copy instead of a reference (see GH-31736).
	Error insert(Size in_pos_arg, T in_val) { return _cowdata.insert(in_pos_arg, std::move(in_val)); }
	Size find(const T &in_val, Size in_from = 0) const {
		if (in_from < 0) {
			in_from = size() + in_from;
		}
		if (in_from < 0 || in_from >= size()) {
			return -1;
		}
		return span().find(in_val, in_from);
	}
	Size rfind(const T &in_val, Size in_from = -1) const {
		if (in_from < 0) {
			in_from = size() + in_from;
		}
		if (in_from < 0 || in_from >= size()) {
			return -1;
		}
		return span().rfind(in_val, in_from);
	}
	Size count(const T &in_val) const { return span().count(in_val); }

	void append_array(const Vector<T> &in_other) { _cowdata.append(in_other._cowdata); }
	void append_array(Span<T> in_other) { _cowdata.append(in_other); }

	_FORCE_INLINE_ bool has(const T &in_val) const { return find(in_val) != -1; }

	void sort() {
		sort_custom<Comparator<T>>();
	}

	template <typename Comparator, bool Validate = SORT_ARRAY_VALIDATE_ENABLED, typename... Args>
	void sort_custom(Args &&...in_args) {
		Size len = _cowdata.size();
		if (len == 0) {
			return;
		}

		T *data = ptrw();
		SortArray<T, Comparator, Validate> sorter{ in_args... };
		sorter.sort(data, len);
	}

	Size bsearch(const T &in_value, bool in_before) const {
		return bsearch_custom<Comparator<T>>(in_value, in_before);
	}

	template <typename Comparator, typename Value, typename... Args>
	Size bsearch_custom(const Value &in_value, bool in_before, Args &&...in_args) const {
		return span().bisect(in_value, in_before, Comparator{ in_args... });
	}

	Vector<T> duplicate() const {
		return *this;
	}

	void ordered_insert(const T &in_val) {
		int idx = span().bisect(in_val, false);
		insert(idx, in_val);
	}

	void operator=(const Vector &in_from) { _cowdata = in_from._cowdata; }
	void operator=(Vector &&in_from) { _cowdata = std::move(in_from._cowdata); }

	Vector<uint8_t> to_byte_array() const {
		Vector<uint8_t> ret;
		if (is_empty()) {
			return ret;
		}
		size_t alloc_size = size() * sizeof(T);
		ret.resize(alloc_size);
		if (alloc_size) {
			memcpy(ret.ptrw(), ptr(), alloc_size);
		}
		return ret;
	}

	Vector<T> slice(Size in_begin, Size in_end_arg = CowData<T>::MAX_INT) const {
		Vector<T> result;

		const Size s = size();

		Size begin = CLAMP(in_begin, -s, s);
		if (begin < 0) {
			begin += s;
		}
		Size end = CLAMP(in_end_arg, -s, s);
		if (end < 0) {
			end += s;
		}

		RETURN_VALUE_IF(begin > end, result);

		Size result_size = end - begin;
		result.resize(result_size);

		const T *const r = ptr();
		T *const w = result.ptrw();
		for (Size i = 0; i < result_size; ++i) {
			w[i] = r[begin + i];
		}

		return result;
	}

	bool operator==(const Vector<T> &in_arr) const { return span() == in_arr.span(); }
	bool operator!=(const Vector<T> &in_arr) const { return span() != in_arr.span(); }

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
		return Iterator(ptrw());
	}
	_FORCE_INLINE_ Iterator end() _LIFETIME_BOUND_ {
		return Iterator(ptrw() + size());
	}

	_FORCE_INLINE_ ConstIterator begin() const _LIFETIME_BOUND_ {
		return ConstIterator(ptr());
	}
	_FORCE_INLINE_ ConstIterator end() const _LIFETIME_BOUND_ {
		return ConstIterator(ptr() + size());
	}

	_FORCE_INLINE_ Vector() {}
	_FORCE_INLINE_ Vector(std::initializer_list<T> in_init) :
			_cowdata(in_init) {}
	_FORCE_INLINE_ explicit Vector(Span<T> in_span) :
			_cowdata(in_span) {}
	_FORCE_INLINE_ Vector(const Vector &in_from) = default;
	_FORCE_INLINE_ Vector(Vector &&in_from) = default;
};

template <typename T>
void Vector<T>::reverse() {
	T *p = ptrw();
	for (Size i = 0; i < size() / 2; i++) {
		SWAP(p[i], p[size() - i - 1]);
	}
}

template <typename T>
void Vector<T>::fill(T in_elem) {
	T *p = ptrw();
	for (Size i = 0; i < size(); i++) {
		p[i] = in_elem;
	}
}

// Zero-constructing Vector initializes CowData.ptr() to nullptr and thus empty.
template <typename T>
struct is_zero_constructible<Vector<T>> : std::true_type {};
