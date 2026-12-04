/**************************************************************************/
/*  vset.h                                                                */

#pragma once

#include "core/containers/vector.h"
#include "core/typedefs.h"

/**
 * Ordered set container with copy-on-write semantics.
 */
template <typename T>
class _WARN_UNUSED_ VSet {
	Vector<T> _data;

protected:
	_FORCE_INLINE_ int _find(const T &in_val, bool &out_exact) const {
		out_exact = false;
		if (_data.is_empty()) {
			return 0;
		}

		int64_t pos = _data.span().bisect(in_val, true);

		if (pos < _data.size() && !(in_val < _data[pos]) && !(_data[pos] < in_val)) {
			out_exact = true;
		}
		return pos;
	}

	_FORCE_INLINE_ int _find_exact(const T &in_val) const {
		if (_data.is_empty()) {
			return -1;
		}

		int64_t pos = _data.span().bisect(in_val, true);

		if (pos < _data.size() && !(in_val < _data[pos]) && !(_data[pos] < in_val)) {
			return pos;
		}
		return -1;
	}

public:
	void insert(const T &in_val) {
		bool exact;
		int pos = _find(in_val, exact);
		if (exact) {
			return;
		}
		_data.insert(pos, in_val);
	}

	bool has(const T &in_val) const {
		return _find_exact(in_val) != -1;
	}

	void erase(const T &in_val) {
		int pos = _find_exact(in_val);
		if (pos < 0) {
			return;
		}
		_data.remove_at(pos);
	}

	int find(const T &in_val) const {
		return _find_exact(in_val);
	}

	_FORCE_INLINE_ bool is_empty() const { return _data.is_empty(); }

	_FORCE_INLINE_ int size() const { return _data.size(); }

	inline T &operator[](int in_index) {
		return _data.write[in_index];
	}

	inline const T &operator[](int in_index) const {
		return _data[in_index];
	}

	_FORCE_INLINE_ VSet() {}
	_FORCE_INLINE_ VSet(std::initializer_list<T> in_init) :
			_data(in_init) {}
};
