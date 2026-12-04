/**************************************************************************/
/*  sort_array.h                                                          */

#pragma once

#include "core/error/error_macros.h"
#include "core/typedefs.h"

#define ERR_BAD_COMPARE(cond) \
	if (unlikely(cond)) { \
		PRINT_ERROR("bad comparison function; sorting will be broken"); \
		break; \
	}

#ifdef DEBUG_ENABLED
#define SORT_ARRAY_VALIDATE_ENABLED true
#else
#define SORT_ARRAY_VALIDATE_ENABLED false
#endif

template <typename T, typename Comparator = Comparator<T>, bool Validate = SORT_ARRAY_VALIDATE_ENABLED>
class SortArray {
	enum {
		INTROSORT_THRESHOLD = 16
	};

public:
	Comparator compare;

	inline int64_t median_of_3_index(const T *in_ptr_arg, int64_t in_a_index, int64_t in_b_index, int64_t in_c_index) const {
		const T &a = in_ptr_arg[in_a_index];
		const T &b = in_ptr_arg[in_b_index];
		const T &c = in_ptr_arg[in_c_index];
		if (compare(a, b)) {
			if (compare(b, c)) {
				return in_b_index;
			} else if (compare(a, c)) {
				return in_c_index;
			} else {
				return in_a_index;
			}
		} else if (compare(a, c)) {
			return in_a_index;
		} else if (compare(b, c)) {
			return in_c_index;
		} else {
			return in_b_index;
		}
	}

	inline int64_t bitlog(int64_t in_n) const {
		int64_t k;
		for (k = 0; in_n != 1; in_n >>= 1) {
			++k;
		}
		return k;
	}

	/* Heap / Heapsort functions */

	inline void push_heap(int64_t in_first, int64_t in_hole_idx, int64_t in_top_index, T in_value, T *in_array) const {
		int64_t parent = (in_hole_idx - 1) / 2;
		while (in_hole_idx > in_top_index && compare(in_array[in_first + parent], in_value)) {
			in_array[in_first + in_hole_idx] = in_array[in_first + parent];
			in_hole_idx = parent;
			parent = (in_hole_idx - 1) / 2;
		}
		in_array[in_first + in_hole_idx] = in_value;
	}

	inline void pop_heap(int64_t in_first, int64_t in_last, int64_t in_result, T in_value, T *in_array) const {
		in_array[in_result] = in_array[in_first];
		adjust_heap(in_first, 0, in_last - in_first, in_value, in_array);
	}
	inline void pop_heap(int64_t in_first, int64_t in_last, T *in_array) const {
		pop_heap(in_first, in_last - 1, in_last - 1, in_array[in_last - 1], in_array);
	}

	inline void adjust_heap(int64_t in_first, int64_t in_hole_idx, int64_t in_len_arg, T in_value, T *in_array) const {
		int64_t top_index = in_hole_idx;
		int64_t second_child = 2 * in_hole_idx + 2;

		while (second_child < in_len_arg) {
			if (compare(in_array[in_first + second_child], in_array[in_first + (second_child - 1)])) {
				second_child--;
			}

			in_array[in_first + in_hole_idx] = in_array[in_first + second_child];
			in_hole_idx = second_child;
			second_child = 2 * (second_child + 1);
		}

		if (second_child == in_len_arg) {
			in_array[in_first + in_hole_idx] = in_array[in_first + (second_child - 1)];
			in_hole_idx = second_child - 1;
		}
		push_heap(in_first, in_hole_idx, top_index, in_value, in_array);
	}

	inline void sort_heap(int64_t in_first, int64_t in_last, T *in_array) const {
		while (in_last - in_first > 1) {
			pop_heap(in_first, in_last--, in_array);
		}
	}

	inline void make_heap(int64_t in_first, int64_t in_last, T *in_array) const {
		if (in_last - in_first < 2) {
			return;
		}
		int64_t len = in_last - in_first;
		int64_t parent = (len - 2) / 2;

		while (true) {
			adjust_heap(in_first, parent, len, in_array[in_first + parent], in_array);
			if (parent == 0) {
				return;
			}
			parent--;
		}
	}

	inline void partial_sort(int64_t in_first, int64_t in_last, int64_t in_middle, T *in_array) const {
		make_heap(in_first, in_middle, in_array);
		for (int64_t i = in_middle; i < in_last; i++) {
			if (compare(in_array[i], in_array[in_first])) {
				pop_heap(in_first, in_middle, i, in_array[i], in_array);
			}
		}
		sort_heap(in_first, in_middle, in_array);
	}

	inline void partial_select(int64_t in_first, int64_t in_last, int64_t in_middle, T *in_array) const {
		make_heap(in_first, in_middle, in_array);
		for (int64_t i = in_middle; i < in_last; i++) {
			if (compare(in_array[i], in_array[in_first])) {
				pop_heap(in_first, in_middle, i, in_array[i], in_array);
			}
		}
	}

	inline int64_t partitioner(int64_t in_first, int64_t in_last, int64_t in_pivot, T *in_array) const {
		const int64_t unmodified_first = in_first;
		const int64_t unmodified_last = in_last;
		const T *pivot_element_location = &in_array[in_pivot];

		while (true) {
			while (in_first != in_pivot && compare(in_array[in_first], *pivot_element_location)) {
				if constexpr (Validate) {
					ERR_BAD_COMPARE(in_first == unmodified_last - 1);
				}
				in_first++;
			}
			in_last--;
			while (in_last != in_pivot && compare(*pivot_element_location, in_array[in_last])) {
				if constexpr (Validate) {
					ERR_BAD_COMPARE(in_last == unmodified_first);
				}
				in_last--;
			}

			if (in_first >= in_last) {
				return in_first;
			}

			if (pivot_element_location == &in_array[in_first]) {
				pivot_element_location = &in_array[in_last];
			} else if (pivot_element_location == &in_array[in_last]) {
				pivot_element_location = &in_array[in_first];
			}
			SWAP(in_array[in_first], in_array[in_last]);
			in_first++;
		}
	}

	inline void introsort(int64_t in_first, int64_t in_last, T *in_array, int64_t in_max_depth) const {
		while (in_last - in_first > INTROSORT_THRESHOLD) {
			if (in_max_depth == 0) {
				partial_sort(in_first, in_last, in_last, in_array);
				return;
			}

			in_max_depth--;

			int64_t cut = partitioner(
					in_first,
					in_last,
					median_of_3_index(in_array, in_first, in_first + (in_last - in_first) / 2, in_last - 1),
					in_array);

			introsort(cut, in_last, in_array, in_max_depth);
			in_last = cut;
		}
	}

	inline void introselect(int64_t in_first, int64_t in_nth, int64_t in_last, T *in_array, int64_t in_max_depth) const {
		while (in_last - in_first > 3) {
			if (in_max_depth == 0) {
				partial_select(in_first, in_nth + 1, in_last, in_array);
				SWAP(in_first, in_nth);
				return;
			}

			in_max_depth--;

			int64_t cut = partitioner(
					in_first,
					in_last,
					median_of_3_index(in_array, in_first, in_first + (in_last - in_first) / 2, in_last - 1),
					in_array);

			if (cut <= in_nth) {
				in_first = cut;
			} else {
				in_last = cut;
			}
		}

		insertion_sort(in_first, in_last, in_array);
	}

	inline void unguarded_linear_insert(int64_t in_last, T in_value, T *in_array) const {
		int64_t next = in_last - 1;
		while (compare(in_value, in_array[next])) {
			if constexpr (Validate) {
				ERR_BAD_COMPARE(next == 0);
			}
			in_array[in_last] = in_array[next];
			in_last = next;
			next--;
		}
		in_array[in_last] = in_value;
	}

	inline void linear_insert(int64_t in_first, int64_t in_last, T *in_array) const {
		T val = in_array[in_last];
		if (compare(val, in_array[in_first])) {
			for (int64_t i = in_last; i > in_first; i--) {
				in_array[i] = in_array[i - 1];
			}

			in_array[in_first] = val;
		} else {
			unguarded_linear_insert(in_last, val, in_array);
		}
	}

	inline void insertion_sort(int64_t in_first, int64_t in_last, T *in_array) const {
		if (in_first == in_last) {
			return;
		}
		for (int64_t i = in_first + 1; i != in_last; i++) {
			linear_insert(in_first, i, in_array);
		}
	}

	inline void unguarded_insertion_sort(int64_t in_first, int64_t in_last, T *in_array) const {
		for (int64_t i = in_first; i != in_last; i++) {
			unguarded_linear_insert(i, in_array[i], in_array);
		}
	}

	inline void final_insertion_sort(int64_t in_first, int64_t in_last, T *in_array) const {
		if (in_last - in_first > INTROSORT_THRESHOLD) {
			insertion_sort(in_first, in_first + INTROSORT_THRESHOLD, in_array);
			unguarded_insertion_sort(in_first + INTROSORT_THRESHOLD, in_last, in_array);
		} else {
			insertion_sort(in_first, in_last, in_array);
		}
	}

	inline void sort_range(int64_t in_first, int64_t in_last, T *in_array) const {
		if (in_first != in_last) {
			introsort(in_first, in_last, in_array, bitlog(in_last - in_first) * 2);
			final_insertion_sort(in_first, in_last, in_array);
		}
	}

	inline void sort(T *in_array, int64_t in_len_arg) const {
		sort_range(0, in_len_arg, in_array);
	}

	inline void nth_element(int64_t in_first, int64_t in_last, int64_t in_nth, T *in_array) const {
		if (in_first == in_last || in_nth == in_last) {
			return;
		}
		introselect(in_first, in_nth, in_last, in_array, bitlog(in_last - in_first) * 2);
	}
};
