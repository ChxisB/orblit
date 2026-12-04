/**************************************************************************/
/*  rb_map.h                                                              */

#pragma once

#include "core/containers/pair.h"
#include "core/containers/rb_tree.h"
#include "core/error/error_macros.h"
#include "core/os/memory.h"

#include <initializer_list>

/**
 * Key-value container (aka dictionary) using a red-black tree for lookup.
 *
 * Elements are ordered by key (using the < comparison operator).
 * Key-Values are pointer-stable until removed.
 *
 * Implementation based on:
 * https://web.archive.org/web/20120507164830/https://web.mit.edu/~emin/www/source_code/red_black_tree/index.html
 */
template <typename K, typename V, typename C = Comparator<K>, typename A = DefaultAllocator>
class _WARN_UNUSED_ RBMap {
public:
	class Element : public RBTreeNode<Element> {
	private:
		friend class RBMap<K, V, C, A>;
		KeyValue<K, V> _data;

	public:
		KeyValue<K, V> &key_value() { return _data; }
		const KeyValue<K, V> &key_value() const { return _data; }

		const K &key() const {
			return _data.key;
		}
		V &value() {
			return _data.value;
		}
		const V &value() const {
			return _data.value;
		}
		V &get() {
			return _data.value;
		}
		const V &get() const {
			return _data.value;
		}
		Element(const KeyValue<K, V> &in_data_arg) :
				_data(in_data_arg) {}
	};

	typedef KeyValue<K, V> ValueType;

	struct Iterator {
		friend class RBMap<K, V, C, A>;

		_FORCE_INLINE_ KeyValue<K, V> &operator*() const {
			return E->key_value();
		}
		_FORCE_INLINE_ KeyValue<K, V> *operator->() const { return &E->key_value(); }
		_FORCE_INLINE_ Iterator &operator++() {
			E = E->next();
			return *this;
		}
		_FORCE_INLINE_ Iterator &operator--() {
			E = E->prev();
			return *this;
		}

		_FORCE_INLINE_ bool operator==(const Iterator &in_it) const { return E == in_it.E; }
		_FORCE_INLINE_ bool operator!=(const Iterator &in_it) const { return E != in_it.E; }
		explicit operator bool() const {
			return E != nullptr;
		}

		Iterator &operator=(const Iterator &in_it) {
			E = in_it.E;
			return *this;
		}
		Iterator(Element *in_element) { E = in_element; }
		Iterator() {}
		Iterator(const Iterator &in_it) { E = in_it.E; }

	private:
		Element *E = nullptr;
	};

	struct ConstIterator {
		_FORCE_INLINE_ const KeyValue<K, V> &operator*() const {
			return E->key_value();
		}
		_FORCE_INLINE_ const KeyValue<K, V> *operator->() const { return &E->key_value(); }
		_FORCE_INLINE_ ConstIterator &operator++() {
			E = E->next();
			return *this;
		}
		_FORCE_INLINE_ ConstIterator &operator--() {
			E = E->prev();
			return *this;
		}

		_FORCE_INLINE_ bool operator==(const ConstIterator &in_it) const { return E == in_it.E; }
		_FORCE_INLINE_ bool operator!=(const ConstIterator &in_it) const { return E != in_it.E; }
		explicit operator bool() const {
			return E != nullptr;
		}

		ConstIterator &operator=(const ConstIterator &in_it) {
			E = in_it.E;
			return *this;
		}
		ConstIterator(const Element *in_element) { E = in_element; }
		ConstIterator() {}
		ConstIterator(const ConstIterator &in_it) { E = in_it.E; }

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
	_FORCE_INLINE_ void remove(const Iterator &in_iter) {
		return erase(in_iter.E);
	}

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
			_data.create_root(heap_new_with_allocator(Element(KeyValue<K, V>(K(), V())), A));
		}
	}

	Element *_find(const K &in_key) const {
		Element *node = _data._root->left;
		C less;

		while (node != _data._nil) {
			if (less(in_key, node->_data.key)) {
				node = node->left;
			} else if (less(node->_data.key, in_key)) {
				node = node->right;
			} else {
				return node; // found
			}
		}

		return nullptr;
	}

	Element *_find_closest(const K &in_key) const {
		Element *node = _data._root->left;
		Element *prev = nullptr;
		C less;

		while (node != _data._nil) {
			prev = node;

			if (less(in_key, node->_data.key)) {
				node = node->left;
			} else if (less(node->_data.key, in_key)) {
				node = node->right;
			} else {
				return node; // found
			}
		}

		if (prev == nullptr) {
			return nullptr; // tree empty
		}

		if (less(in_key, prev->_data.key)) {
			prev = prev->_prev;
		}

		return prev;
	}

	Element *_lower_bound(const K &in_key) const {
		Element *node = _data._root->left;
		Element *result = nullptr;
		C less;

		while (node != _data._nil) {
			if (!less(node->_data.key, in_key)) {
				result = node;
				node = node->left;
			} else {
				node = node->right;
			}
		}

		return result;
	}

	Element *_insert(const K &in_key, const V &in_value) {
		Element *new_parent = _data._root;
		Element *node = _data._root->left;
		C less;

		while (node != _data._nil) {
			new_parent = node;

			if (less(in_key, node->_data.key)) {
				node = node->left;
			} else if (less(node->_data.key, in_key)) {
				node = node->right;
			} else {
				node->_data.value = in_value;
				return node; // Return existing node with new value
			}
		}

		typedef KeyValue<K, V> KV;
		Element *new_node = heap_new_with_allocator(Element(KV(in_key, in_value)), A);
		_data.attach(new_node, new_parent, new_parent == _data._root || less(in_key, new_parent->_data.key));
		return new_node;
	}

	void _copy_from(const RBMap &in_map) {
		clear();
		// not the fastest way, but safeset to write.
		for (Element *I = in_map.front(); I; I = I->next()) {
			insert(I->key(), I->value());
		}
	}

public:
	const Element *find(const K &in_key) const {
		if (!_data._root) {
			return nullptr;
		}

		const Element *res = _find(in_key);
		return res;
	}

	Element *find(const K &in_key) {
		if (!_data._root) {
			return nullptr;
		}

		Element *res = _find(in_key);
		return res;
	}

	const Element *find_closest(const K &in_key) const {
		if (!_data._root) {
			return nullptr;
		}

		const Element *res = _find_closest(in_key);
		return res;
	}

	Element *find_closest(const K &in_key) {
		if (!_data._root) {
			return nullptr;
		}

		Element *res = _find_closest(in_key);
		return res;
	}

	Element *lower_bound(const K &in_key) {
		if (!_data._root) {
			return nullptr;
		}
		return _lower_bound(in_key);
	}

	const Element *lower_bound(const K &in_key) const {
		if (!_data._root) {
			return nullptr;
		}
		return _lower_bound(in_key);
	}

	bool has(const K &in_key) const {
		return find(in_key) != nullptr;
	}

	Element *insert(const K &in_key, const V &in_value) {
		_ensure_root();
		return _insert(in_key, in_value);
	}

	void erase(Element *in_element) {
		_data.erase(in_element);
	}

	bool erase(const K &in_key) {
		Element *e = find(in_key);
		if (!e) {
			return false;
		}

		_data.erase(e);
		return true;
	}

	const V &operator[](const K &in_key) const {
		CRASH_IF(!_data._root);
		const Element *e = find(in_key);
		CRASH_IF(!e);
		return e->_data.value;
	}

	V &operator[](const K &in_key) {
		_ensure_root();

		Element *e = find(in_key);
		if (!e) {
			e = insert(in_key, V());
		}

		return e->_data.value;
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

	void operator=(const RBMap &in_map) {
		if (this == &in_map) {
			return;
		}

		_copy_from(in_map);
	}

	void operator=(RBMap &&in_map) {
		if (this == &in_map) {
			return;
		}

		_data.swap(in_map._data);
	}

	explicit RBMap(const RBMap &in_map) {
		_copy_from(in_map);
	}

	RBMap(RBMap &&in_map) {
		_data.swap(in_map._data);
	}

	RBMap(std::initializer_list<KeyValue<K, V>> in_init) {
		for (const KeyValue<K, V> &E : in_init) {
			insert(E.key, E.value);
		}
	}

	_FORCE_INLINE_ RBMap() {}

	~RBMap() {
		clear();
	}
};
