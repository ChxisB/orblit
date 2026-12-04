/**************************************************************************/
/*  bin_sorted_array.h                                                    */

#pragma once

#include "core/containers/local_vector.h"
#include "core/containers/paged_array.h"

template <typename T>
class _WARN_UNUSED_ BinSortedArray {
	PagedArray<T> array;
	LocalVector<uint64_t> bin_limits;

	// Implement if elements need to keep track of their own index in the array.
	_FORCE_INLINE_ virtual void _update_idx(T &out_element_arg, uint64_t in_idx_arg) {}

	_FORCE_INLINE_ void _swap(uint64_t in_a_arg, uint64_t in_b_arg) {
		SWAP(array[in_a_arg], array[in_b_arg]);
		_update_idx(array[in_a_arg], in_a_arg);
		_update_idx(array[in_b_arg], in_b_arg);
	}

public:
	uint64_t insert(T &in_element, uint64_t in_bin) {
		array.push_back(in_element);
		uint64_t new_idx = array.size() - 1;
		_update_idx(in_element, new_idx);
		bin_limits[0] = new_idx;
		if (in_bin != 0) {
			new_idx = move(new_idx, in_bin);
		}
		return new_idx;
	}

	uint64_t move(uint64_t in_idx_arg, uint64_t in_bin) {
		RETURN_VALUE_IF_BAD_UNSIGNED_INDEX(in_idx_arg, array.size(), -1);

		uint64_t current_bin = bin_limits.size() - 1;
		while (in_idx_arg > bin_limits[current_bin]) {
			current_bin--;
		}

		if (in_bin == current_bin) {
			return in_idx_arg;
		}

		uint64_t current_idx = in_idx_arg;
		if (in_bin > current_bin) {
			while (in_bin > current_bin) {
				uint64_t swap_idx = 0;

				if (current_bin == bin_limits.size() - 1) {
					bin_limits.push_back(0);
				} else {
					bin_limits[current_bin + 1]++;
					swap_idx = bin_limits[current_bin + 1];
				}

				if (current_idx != swap_idx) {
					_swap(current_idx, swap_idx);
					current_idx = swap_idx;
				}

				current_bin++;
			}
		} else {
			while (in_bin < current_bin) {
				uint64_t swap_idx = bin_limits[current_bin];

				if (current_idx != swap_idx) {
					_swap(current_idx, swap_idx);
				}

				if (current_bin == bin_limits.size() - 1 && bin_limits[current_bin] == 0) {
					bin_limits.resize(bin_limits.size() - 1);
				} else {
					bin_limits[current_bin]--;
				}
				current_idx = swap_idx;
				current_bin--;
			}
		}

		return current_idx;
	}

	void remove_at(uint64_t in_idx_arg) {
		RETURN_IF_BAD_UNSIGNED_INDEX(in_idx_arg, array.size());
		uint64_t new_idx = move(in_idx_arg, 0);
		uint64_t swap_idx = array.size() - 1;

		if (new_idx != swap_idx) {
			_swap(new_idx, swap_idx);
		}

		if (bin_limits[0] > 0) {
			bin_limits[0]--;
		}

		array.pop_back();
	}

	void set_page_pool(PagedArrayPool<T> *in_page_pool) {
		array.set_page_pool(in_page_pool);
	}

	_FORCE_INLINE_ const T &operator[](uint64_t in_index) const {
		return array[in_index];
	}

	_FORCE_INLINE_ T &operator[](uint64_t in_index) {
		return array[in_index];
	}

	int get_bin_count() {
		if (array.size() == 0) {
			return 0;
		}
		return bin_limits.size();
	}

	int get_bin_start(int in_bin) {
		RETURN_VALUE_IF(in_bin >= get_bin_count(), ~0U);
		if ((unsigned int)in_bin == bin_limits.size() - 1) {
			return 0;
		}
		return bin_limits[in_bin + 1] + 1;
	}

	int get_bin_size(int in_bin) {
		RETURN_VALUE_IF(in_bin >= get_bin_count(), 0);
		if ((unsigned int)in_bin == bin_limits.size() - 1) {
			return bin_limits[in_bin] + 1;
		}
		return bin_limits[in_bin] - bin_limits[in_bin + 1];
	}

	void reset() {
		array.reset();
		bin_limits.clear();
		bin_limits.push_back(0);
	}

	BinSortedArray() {
		bin_limits.push_back(0);
	}

	virtual ~BinSortedArray() {
		reset();
	}
};
