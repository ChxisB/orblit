/**************************************************************************/
/*  nav_heap.h                                                            */

#pragma once

#include "core/containers/local_vector.h"

// This file contains Heap which is used by both 2D and 3D navigation.

template <typename T>
struct NoopIndexer {
	void operator()(const T &in_value, uint32_t in_index) {}
};

/**
 * A max-heap implementation that notifies of element index changes.
 */
template <typename T, typename LessThan = Comparator<T>, typename Indexer = NoopIndexer<T>>
class Heap {
	LocalVector<T> _buffer;

	LessThan _less_than;
	Indexer _indexer;

public:
	static constexpr uint32_t INVALID_INDEX = UINT32_MAX;
	void reserve(uint32_t in_size_arg) {
		_buffer.reserve(in_size_arg);
	}

	uint32_t size() const {
		return _buffer.size();
	}

	bool is_empty() const {
		return _buffer.is_empty();
	}

	void push(const T &in_element) {
		_buffer.push_back(in_element);
		_indexer(in_element, _buffer.size() - 1);
		_shift_up(_buffer.size() - 1);
	}

	T pop() {
		RETURN_VALUE_IF_MSG(_buffer.is_empty(), T(), "Can't pop an empty heap.");
		T value = _buffer[0];
		_indexer(value, INVALID_INDEX);
		if (_buffer.size() > 1) {
			_buffer[0] = _buffer[_buffer.size() - 1];
			_indexer(_buffer[0], 0);
			_buffer.remove_at(_buffer.size() - 1);
			_shift_down(0);
		} else {
			_buffer.remove_at(_buffer.size() - 1);
		}
		return value;
	}

	/**
	 * Update the position of the element in the heap if necessary.
	 */
	void shift(uint32_t in_index) {
		RETURN_IF_BAD_UNSIGNED_INDEX_MSG(in_index, _buffer.size(), "Heap element index is out of range.");
		if (!_shift_up(in_index)) {
			_shift_down(in_index);
		}
	}

	void clear() {
		for (const T &value : _buffer) {
			_indexer(value, INVALID_INDEX);
		}
		_buffer.clear();
	}

	Heap() {}

	Heap(const LessThan &in_less_than) :
			_less_than(in_less_than) {}

	Heap(const Indexer &in_indexer) :
			_indexer(in_indexer) {}

	Heap(const LessThan &in_less_than, const Indexer &in_indexer) :
			_less_than(in_less_than), _indexer(in_indexer) {}

private:
	bool _shift_up(uint32_t in_index) {
		T value = _buffer[in_index];
		uint32_t current_index = in_index;
		uint32_t parent_index = (current_index - 1) / 2;
		while (current_index > 0 && _less_than(_buffer[parent_index], value)) {
			_buffer[current_index] = _buffer[parent_index];
			_indexer(_buffer[current_index], current_index);
			current_index = parent_index;
			parent_index = (current_index - 1) / 2;
		}
		if (current_index != in_index) {
			_buffer[current_index] = value;
			_indexer(value, current_index);
			return true;
		} else {
			return false;
		}
	}

	bool _shift_down(uint32_t in_index) {
		T value = _buffer[in_index];
		uint32_t current_index = in_index;
		uint32_t child_index = 2 * current_index + 1;
		while (child_index < _buffer.size()) {
			if (child_index + 1 < _buffer.size() &&
					_less_than(_buffer[child_index], _buffer[child_index + 1])) {
				child_index++;
			}
			if (_less_than(_buffer[child_index], value)) {
				break;
			}
			_buffer[current_index] = _buffer[child_index];
			_indexer(_buffer[current_index], current_index);
			current_index = child_index;
			child_index = 2 * current_index + 1;
		}
		if (current_index != in_index) {
			_buffer[current_index] = value;
			_indexer(value, current_index);
			return true;
		} else {
			return false;
		}
	}
};
