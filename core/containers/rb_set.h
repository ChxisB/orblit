/**************************************************************************/
/*  rb_set.h                                                              */

#pragma once

#include "core/containers/rb_tree.h"
#include "core/os/memory.h"
#include "core/typedefs.h"

#include <initializer_list>

/**
 * Set container using a red-black tree for lookup.
 *
 * Elements are ordered (using the < comparison operator).
 * Key-Values are pointer-stable until removed.
 *
 * Implementation based on:
 * https://web.archive.org/web/20120507164830/https://web.mit.edu/~emin/www/source_code/red_black_tree/index.html
 */
template <typename T, typename C = Comparator<T>, typename A = DefaultAllocator>
class _WARN_UNUSED_ RBSet {
public:
	class Element : public RBTreeNode<Element> {
	private:
		friend class RBSet<T, C, A>;
		T value;

	public:
		T &get() {
			return value;
		}
		const T &get() const {
			return value;
		}
	};

	typedef T ValueType;

	struct Iterator {
		_FORCE_INLINE_ T &operator*() const {
			return E->get();
		}
		_FORCE_INLINE_ T *operator->() const { return &E->get(); }
		_FORCE_INLINE_ Iterator &operator++() {
			E = E->next();
			return *this;
		}
		_FORCE_INLINE_ Iterator &operator--() {
			E = E->prev();
			return *this;
		}

		_FORCE_INLINE_ bool operator==(const Iterator &in_other) const { return E == in_other.E; }
		_FORCE_INLINE_ bool operator!=(const Iterator &in_other) const { return E != in_other.E; }

		explicit operator bool() const { return E != nullptr; }
		Iterator(Element *in_element) { E = in_element; }
		Iterator() {}
		Iterator(const Iterator &in_it) { E = in_it.E; }

	private:
		Element *E = nullptr;
	};

	struct ConstIterator {
		_FORCE_INLINE_ const T &operator*() const {
			return E->get();
		}
		_FORCE_INLINE_ const T *operator->() const { return &E->get(); }
		_FORCE_INLINE_ ConstIterator &operator++() {
			E = E->next();
			return *this;
		}
		_FORCE_INLINE_ ConstIterator &operator--() {
			E = E->prev();
			return *this;
		}

		_FORCE_INLINE_ bool operator==(const ConstIterator &in_other) const { return E == in_other.E; }
		_FORCE_INLINE_ bool operator!=(const ConstIterator &in_other) const { return E != in_other.E; }

		_FORCE_INLINE_ ConstIterator(const Element *in_element) { E = in_element; }
		_FORCE_INLINE_ ConstIterator() {}
		_FORCE_INLINE_ ConstIterator(const ConstIterator &in_it) { E = in_it.E; }

		explicit operator bool() const { return E != nullptr; }

	private:
		const Element *E = nullptr;
	};

	_FORCE_INLINE_ Iterator begin() {
		return Iterator(front());
	}
	_FORCE_INLINE_ Iterator end() {
		return Iterator(nullptr);
	}

#if 0
	//to use when replacing find()
	_FORCE_INLINE_ Iterator find(const K &in_key) {
		return Iterator(find(in_key));
	}
#endif

	_FORCE_INLINE_ ConstIterator begin() const {
		return ConstIterator(front());
	}
	_FORCE_INLINE_ ConstIterator end() const {
		return ConstIterator(nullptr);
	}

#if 0
	//to use when replacing find()
	_FORCE_INLINE_ ConstIterator find(const K &in_key) const {
		return ConstIterator(find(in_key));
	}
#endif
private:
	RBTree<Element, A> _data;

	void _ensure_root() {
		if (!_data._root) {
			_data.create_root(heap_new_with_allocator(Element, A));
		}
	}

	Element *_find(const T &in_value) const {
		Element *node = _data._root->left;
		C less;

		while (node != _data._nil) {
			if (less(in_value, node->value)) {
				node = node->left;
			} else if (less(node->value, in_value)) {
				node = node->right;
			} else {
				return node; // found
			}
		}

		return nullptr;
	}

	Element *_lower_bound(const T &in_value) const {
		Element *node = _data._root->left;
		Element *prev = nullptr;
		C less;

		while (node != _data._nil) {
			prev = node;

			if (less(in_value, node->value)) {
				node = node->left;
			} else if (less(node->value, in_value)) {
				node = node->right;
			} else {
				return node; // found
			}
		}

		if (prev == nullptr) {
			return nullptr; // tree empty
		}

		if (less(prev->value, in_value)) {
			prev = prev->_next;
		}

		return prev;
	}

	Element *_insert(const T &in_value) {
		Element *new_parent = _data._root;
		Element *node = _data._root->left;
		C less;

		while (node != _data._nil) {
			new_parent = node;

			if (less(in_value, node->value)) {
				node = node->left;
			} else if (less(node->value, in_value)) {
				node = node->right;
			} else {
				return node; // Return existing node
			}
		}

		Element *new_node = heap_new_with_allocator(Element, A);
		new_node->value = in_value;
		_data.attach(new_node, new_parent, new_parent == _data._root || less(in_value, new_parent->value));
		return new_node;
	}

	void _copy_from(const RBSet &in_set_arg) {
		clear();
		// not the fastest way, but safeset to write.
		for (Element *I = in_set_arg.front(); I; I = I->next()) {
			insert(I->get());
		}
	}

public:
	const Element *find(const T &in_value) const {
		if (!_data._root) {
			return nullptr;
		}

		const Element *res = _find(in_value);
		return res;
	}

	Element *find(const T &in_value) {
		if (!_data._root) {
			return nullptr;
		}

		Element *res = _find(in_value);
		return res;
	}

	Element *lower_bound(const T &in_value) const {
		if (!_data._root) {
			return nullptr;
		}
		return _lower_bound(in_value);
	}

	bool has(const T &in_value) const {
		return find(in_value) != nullptr;
	}

	Element *insert(const T &in_value) {
		_ensure_root();
		return _insert(in_value);
	}

	void erase(Element *in_element) {
		_data.erase(in_element);
	}

	bool erase(const T &in_value) {
		Element *e = find(in_value);
		if (!e) {
			return false;
		}

		_data.erase(e);
		return true;
	}

	Element *front() const {
		return _data.front();
	}

	Element *back() const {
		return _data.back();
	}

	inline bool is_empty() const {
		return _data.size_cache == 0;
	}
	inline int size() const {
		return _data.size_cache;
	}

	int calculate_depth() const {
		return _data.calculate_depth();
	}

	void clear() {
		_data.clear();
	}

	void operator=(const RBSet &in_set_arg) {
		if (this == &in_set_arg) {
			return;
		}

		_copy_from(in_set_arg);
	}

	void operator=(RBSet &&in_set_arg) {
		if (this == &in_set_arg) {
			return;
		}

		_data.swap(in_set_arg._data);
	}

	explicit RBSet(const RBSet &in_set_arg) {
		_copy_from(in_set_arg);
	}

	RBSet(RBSet &&in_set_arg) {
		_data.swap(in_set_arg._data);
	}

	RBSet(std::initializer_list<T> in_init) {
		for (const T &E : in_init) {
			insert(E);
		}
	}

	_FORCE_INLINE_ RBSet() {}

	~RBSet() {
		clear();
	}
};
