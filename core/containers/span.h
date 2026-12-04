/**************************************************************************/
/*  span.h                                                                */

#pragma once

#include "core/error/error_macros.h"
#include "core/typedefs.h"

template <typename LHS, typename RHS>
bool are_spans_equal(const LHS *in_lhs, const RHS *in_rhs, size_t in_size_arg) {
	if constexpr (std::is_same_v<LHS, RHS> && std::is_fundamental_v<LHS>) {
		// Optimize trivial type comparison.
		// is_trivially_equality_comparable would help, but it doesn't exist.
		// memcmp requires pointer argument to be valid even on size = 0 (C11 §7.24.1(2)).
		// Span allows ptr arguments to be invalid as long as size = 0, so only call when in_size_arg > 0.
		return in_size_arg == 0 || memcmp(in_lhs, in_rhs, in_size_arg * sizeof(LHS)) == 0;
	} else {
		// Normal case: Need to iterate the array manually.
		for (size_t j = 0; j < in_size_arg; j++) {
			if (in_lhs[j] != in_rhs[j]) {
				return false;
			}
		}

		return true;
	}
}

// Equivalent of std::span.
// Represents a view into a contiguous memory space.
// DISCLAIMER: This data type does not own the underlying buffer. DO NOT STORE IT.
//  Additionally, for the lifetime of the Span, do not resize the buffer, and do not insert or remove elements from it.
//  Failure to respect this may lead to crashes or undefined behavior.
template <typename T>
class Span {
	const T *_ptr = nullptr;
	uint64_t _len = 0;

public:
	static constexpr bool is_string = std::disjunction_v<
			std::is_same<T, char>,
			std::is_same<T, char16_t>,
			std::is_same<T, char32_t>,
			std::is_same<T, wchar_t>>;

	_FORCE_INLINE_ constexpr Span() = default;

	_FORCE_INLINE_ Span(const T *in_ptr_arg, uint64_t in_len_arg) :
			_ptr(in_ptr_arg), _len(in_len_arg) {
#ifdef DEBUG_ENABLED
		// TODO In c++20, make this check run only in non-consteval, and make this constructor constexpr.
		if (_ptr == nullptr && _len > 0) {
			PRINT_ERROR("Internal bug, please report: Span was created from nullptr with size > 0. Recovering by using size = 0.");
			_len = 0;
		}
#endif
	}

	// Allows creating Span directly from C arrays and string literals.
	template <size_t N>
	_FORCE_INLINE_ constexpr Span(const T (&in_array)[N]) :
			_ptr(in_array), _len(N) {
		if constexpr (is_string) {
			// Cut off the \0 terminator implicitly added to string literals.
			if (N > 0 && in_array[N - 1] == '\0') {
				_len--;
			}
		}
	}

	_FORCE_INLINE_ constexpr uint64_t size() const { return _len; }
	_FORCE_INLINE_ constexpr bool is_empty() const { return _len == 0; }

	_FORCE_INLINE_ constexpr const T *ptr() const { return _ptr; }

	// NOTE: Span subscripts sanity check the bounds to avoid undefined behavior.
	//       This is slower than direct buffer access and can prevent autovectorization.
	//       If the bounds are known, use ptr() subscript instead.
	_FORCE_INLINE_ constexpr const T &operator[](uint64_t in_idx_arg) const {
		CRASH_IF(in_idx_arg >= _len);
		return _ptr[in_idx_arg];
	}

	_FORCE_INLINE_ constexpr const T *begin() const { return _ptr; }
	_FORCE_INLINE_ constexpr const T *end() const { return _ptr + _len; }

	template <typename T1>
	_FORCE_INLINE_ constexpr Span<T1> reinterpret() const {
		return Span<T1>(reinterpret_cast<const T1 *>(_ptr), _len * sizeof(T) / sizeof(T1));
	}

	// Algorithms.
	constexpr int64_t find(const T &in_val, uint64_t in_from = 0) const;
	template <typename T1 = T>
	constexpr int64_t find_sequence(const Span<T1> &in_span, uint64_t in_from = 0) const;
	constexpr int64_t rfind(const T &in_val, uint64_t in_from) const;
	_FORCE_INLINE_ constexpr int64_t rfind(const T &in_val) const { return rfind(in_val, size() - 1); }
	template <typename T1 = T>
	constexpr int64_t rfind_sequence(const Span<T1> &in_span, uint64_t in_from) const;
	template <typename T1 = T>
	_FORCE_INLINE_ constexpr int64_t rfind_sequence(const Span<T1> &in_span) const { return rfind_sequence(in_span, size() - in_span.size()); }
	constexpr uint64_t count(const T &in_val) const;
	/// Find the index of the given value using binary search.
	/// Note: Assumes that elements in the span are sorted. Otherwise, use find() instead.
	template <typename Comparator = Comparator<T>>
	constexpr uint64_t bisect(const T &in_value, bool in_before, Comparator in_compare = Comparator()) const;

	/// The caller is responsible to ensure size() > 0.
	constexpr T max() const;
};

template <typename T>
constexpr int64_t Span<T>::find(const T &in_val, uint64_t in_from) const {
	for (uint64_t i = in_from; i < size(); i++) {
		if (ptr()[i] == in_val) {
			return i;
		}
	}
	return -1;
}

template <typename T>
template <typename T1>
constexpr int64_t Span<T>::find_sequence(const Span<T1> &in_span, uint64_t in_from) const {
	for (uint64_t i = in_from; i <= size() - in_span.size(); i++) {
		if (are_spans_equal(ptr() + i, in_span.ptr(), in_span.size())) {
			return i;
		}
	}

	return -1;
}

template <typename T>
constexpr int64_t Span<T>::rfind(const T &in_val, uint64_t in_from) const {
	ASSERT_IN_DEV_BUILD(in_from < size());
	for (int64_t i = in_from; i >= 0; i--) {
		if (ptr()[i] == in_val) {
			return i;
		}
	}
	return -1;
}

template <typename T>
template <typename T1>
constexpr int64_t Span<T>::rfind_sequence(const Span<T1> &in_span, uint64_t in_from) const {
	ASSERT_IN_DEV_BUILD(in_from + in_span.size() <= size());
	for (int64_t i = in_from; i >= 0; i--) {
		if (are_spans_equal(ptr() + i, in_span.ptr(), in_span.size())) {
			return i;
		}
	}

	return -1;
}

template <typename T>
constexpr uint64_t Span<T>::count(const T &in_val) const {
	uint64_t amount = 0;
	for (uint64_t i = 0; i < size(); i++) {
		if (ptr()[i] == in_val) {
			amount++;
		}
	}
	return amount;
}

template <typename T>
template <typename Comparator>
constexpr uint64_t Span<T>::bisect(const T &in_value, bool in_before, Comparator in_compare) const {
	uint64_t lo = 0;
	uint64_t hi = size();
	if (in_before) {
		while (lo < hi) {
			const uint64_t mid = (lo + hi) / 2;
			if (in_compare(ptr()[mid], in_value)) {
				lo = mid + 1;
			} else {
				hi = mid;
			}
		}
	} else {
		while (lo < hi) {
			const uint64_t mid = (lo + hi) / 2;
			if (in_compare(in_value, ptr()[mid])) {
				hi = mid;
			} else {
				lo = mid + 1;
			}
		}
	}
	return lo;
}

template <typename T>
constexpr T Span<T>::max() const {
	ASSERT_IN_DEV_BUILD(size() > 0);
	T max_val = _ptr[0];
	for (size_t i = 1; i < _len; ++i) {
		if (_ptr[i] > max_val) {
			max_val = _ptr[i];
		}
	}
	return max_val;
}

template <typename LHS, typename RHS>
bool operator==(const Span<LHS> &in_lhs, const Span<RHS> &in_rhs) {
	return in_lhs.size() == in_rhs.size() && are_spans_equal(in_lhs.ptr(), in_rhs.ptr(), in_lhs.size());
}

template <typename LHS, typename RHS>
_FORCE_INLINE_ bool operator!=(const Span<LHS> &in_lhs, const Span<RHS> &in_rhs) {
	return !(in_lhs == in_rhs);
}

// Zero-constructing Span initializes _ptr and _len to 0 (and thus empty).
template <typename T>
struct is_zero_constructible<Span<T>> : std::true_type {};
