/**************************************************************************/
/*  hash_map.h                                                            */

#pragma once

#include "core/containers/hashfuncs.h"
#include "core/containers/pair.h"
#include "core/containers/sort_list.h"
#include "core/os/memory.h"
#include "core/string/print_string.h" // IWYU pragma: keep. `PRINT_WARNING_VERBOSE` macro.

#include <initializer_list>

template <typename TKey, typename TValue>
struct HashMapElement {
	HashMapElement *next = nullptr;
	HashMapElement *prev = nullptr;
	KeyValue<TKey, TValue> data;
	HashMapElement() {}
	HashMapElement(const TKey &in_key, const TValue &in_value) :
			data(in_key, in_value) {}
};

/**
 * Key-value container (aka hash table or dictionary) using robin-hood hashing.
 *
 * Key-values are pointer-stable across HashMap mutations.
 * Remembers insertion order and iterates by it.
 */
template <typename TKey, typename TValue,
		typename Hasher = HashMapHasherDefault,
		typename Comparator = HashMapComparatorDefault<TKey>,
		typename Allocator = DefaultTypedAllocator<HashMapElement<TKey, TValue>>>
class _WARN_UNUSED_ HashMap : private Allocator {
public:
	static constexpr uint32_t MIN_CAPACITY_INDEX = 2; // Use a prime.
	static constexpr float MAX_OCCUPANCY = 0.75;
	static constexpr uint32_t EMPTY_HASH = 0;
	using KV = KeyValue<TKey, TValue>; // Type alias for easier access to KeyValue.

private:
	HashMapElement<TKey, TValue> **_elements = nullptr;
	uint32_t *_hashes = nullptr;
	HashMapElement<TKey, TValue> *_head_element = nullptr;
	HashMapElement<TKey, TValue> *_tail_element = nullptr;

	uint32_t _capacity_idx = 0;
	uint32_t _size = 0;

	_FORCE_INLINE_ static uint32_t _hash(const TKey &in_key) {
		uint32_t hash = Hasher::hash(in_key);

		if (unlikely(hash == EMPTY_HASH)) {
			hash = EMPTY_HASH + 1;
		}

		return hash;
	}

	_FORCE_INLINE_ static constexpr void _increment_mod(uint32_t &out_idx_arg, const uint32_t in_capacity) {
		out_idx_arg++;
		// `if` is faster than both fastmod and mod.
		if (unlikely(out_idx_arg == in_capacity)) {
			out_idx_arg = 0;
		}
	}

	// Returns true when the probe length from `a` to `idx` is LESS THAN the probe length from `b` to `idx`.
	_FORCE_INLINE_ static constexpr bool _probe_length_cmp(const uint32_t in_a_arg, const uint32_t in_b_arg, const uint32_t in_idx_arg) {
		if (unlikely(in_idx_arg < in_b_arg)) {
			return likely(in_idx_arg >= in_a_arg) || in_b_arg < in_a_arg;
		}
		return in_b_arg < in_a_arg && likely(in_idx_arg >= in_a_arg);
	}

	bool _lookup_idx(const TKey &in_key, uint32_t &out_idx_arg) const {
		return _elements != nullptr && _size > 0 && _lookup_idx_unchecked(in_key, _hash(in_key), out_idx_arg);
	}

	/// Note: Assumes that _elements != nullptr
	bool _lookup_idx_unchecked(const TKey &in_key, uint32_t in_hash, uint32_t &out_idx_arg) const {
		const uint32_t capacity = hash_table_size_primes[_capacity_idx];
		const uint64_t capacity_inv = hash_table_size_primes_inv[_capacity_idx];
		const uint32_t start_idx = fastmod(in_hash, capacity_inv, capacity);
		uint32_t idx = start_idx;

		if (_hashes[idx] == EMPTY_HASH) {
			return false;
		}
		if (_hashes[idx] == in_hash && Comparator::compare(_elements[idx]->data.key, in_key)) {
			out_idx_arg = idx;
			return true;
		}
		while (true) {
			_increment_mod(idx, capacity);
			if (_hashes[idx] == EMPTY_HASH) {
				return false;
			}
			if (_hashes[idx] != in_hash) {
				// Stop search if we probed further than this element.
				if (_probe_length_cmp(fastmod(_hashes[idx], capacity_inv, capacity), start_idx, idx)) {
					return false;
				}
			} else if (Comparator::compare(_elements[idx]->data.key, in_key)) {
				out_idx_arg = idx;
				return true;
			}
		}
	}

	// Small helper for _insert_element
	_FORCE_INLINE_ void _insert_empty_at(const uint32_t in_idx_arg, const uint32_t in_hash, HashMapElement<TKey, TValue> *in_value) {
		_elements[in_idx_arg] = in_value;
		_hashes[in_idx_arg] = in_hash;

		_size++;
	}

	void _insert_element(uint32_t in_hash, HashMapElement<TKey, TValue> *in_value) {
		const uint32_t capacity = hash_table_size_primes[_capacity_idx];
		const uint64_t capacity_inv = hash_table_size_primes_inv[_capacity_idx];
		uint32_t hash = in_hash;
		HashMapElement<TKey, TValue> *value = in_value;

		uint32_t start_idx = fastmod(hash, capacity_inv, capacity);
		uint32_t idx = start_idx;

		if (_hashes[idx] == EMPTY_HASH) {
			_insert_empty_at(idx, hash, value);
			return;
		}

		// Keep going until empty slot found.
		while (true) {
			_increment_mod(idx, capacity);
			if (_hashes[idx] == EMPTY_HASH) {
				_insert_empty_at(idx, hash, value);
				return;
			}

			// Not an empty slot, let's check the probing length of the existing one.
			uint32_t new_start_idx = fastmod(_hashes[idx], capacity_inv, capacity);
			if (_probe_length_cmp(new_start_idx, start_idx, idx)) {
				SWAP(hash, _hashes[idx]);
				SWAP(value, _elements[idx]);
				start_idx = new_start_idx;
			}
		}
	}

	void _resize_and_rehash(uint32_t in_new_capacity_idx) {
		uint32_t old_capacity = hash_table_size_primes[_capacity_idx];

		// Capacity can't be 0.
		_capacity_idx = MAX((uint32_t)MIN_CAPACITY_INDEX, in_new_capacity_idx);

		uint32_t capacity = hash_table_size_primes[_capacity_idx];

		HashMapElement<TKey, TValue> **old_elements = _elements;
		uint32_t *old_hashes = _hashes;

		_size = 0;
		static_assert(EMPTY_HASH == 0, "Assuming EMPTY_HASH = 0 for alloc_static_zeroed call");

		_hashes = reinterpret_cast<uint32_t *>(Memory::alloc_static_zeroed(sizeof(uint32_t) * capacity));
		_elements = reinterpret_cast<HashMapElement<TKey, TValue> **>(Memory::alloc_static(sizeof(HashMapElement<TKey, TValue> *) * capacity));

		if (old_capacity == 0) {
			// Nothing to do.
			return;
		}

		for (uint32_t i = 0; i < old_capacity; i++) {
			if (old_hashes[i] == EMPTY_HASH) {
				continue;
			}

			_insert_element(old_hashes[i], old_elements[i]);
		}

		Memory::free_static(old_elements);
		Memory::free_static(old_hashes);
	}

	_FORCE_INLINE_ HashMapElement<TKey, TValue> *_insert(const TKey &in_key, const TValue &in_value, uint32_t in_hash, bool in_front_insert = false) {
		uint32_t capacity = hash_table_size_primes[_capacity_idx];
		if (unlikely(_elements == nullptr)) {
			// Allocate on demand to save memory.

			static_assert(EMPTY_HASH == 0, "Assuming EMPTY_HASH = 0 for alloc_static_zeroed call");
			_hashes = reinterpret_cast<uint32_t *>(Memory::alloc_static_zeroed(sizeof(uint32_t) * capacity));
			_elements = reinterpret_cast<HashMapElement<TKey, TValue> **>(Memory::alloc_static(sizeof(HashMapElement<TKey, TValue> *) * capacity));
		}

		if (_size + 1 > MAX_OCCUPANCY * capacity) {
			RETURN_VALUE_IF_MSG(_capacity_idx + 1 == HASH_TABLE_SIZE_MAX, nullptr, "Hash table maximum capacity reached, aborting insertion.");
			_resize_and_rehash(_capacity_idx + 1);
		}

		HashMapElement<TKey, TValue> *elem = Allocator::new_allocation(HashMapElement<TKey, TValue>(in_key, in_value));

		if (_tail_element == nullptr) {
			_head_element = elem;
			_tail_element = elem;
		} else if (in_front_insert) {
			_head_element->prev = elem;
			elem->next = _head_element;
			_head_element = elem;
		} else {
			_tail_element->next = elem;
			elem->prev = _tail_element;
			_tail_element = elem;
		}

		_insert_element(in_hash, elem);
		return elem;
	}

	void _clear_data() {
		HashMapElement<TKey, TValue> *current = _tail_element;
		while (current != nullptr) {
			HashMapElement<TKey, TValue> *prev = current->prev;
			Allocator::delete_allocation(current);
			current = prev;
		}
	}

public:
	_FORCE_INLINE_ uint32_t get_capacity() const { return hash_table_size_primes[_capacity_idx]; }
	_FORCE_INLINE_ uint32_t size() const { return _size; }

	/* Standard Orblit Container API */

	bool is_empty() const {
		return _size == 0;
	}

	void clear() {
		if (_elements == nullptr || _size == 0) {
			return;
		}

		_clear_data();
		memset(_hashes, EMPTY_HASH, get_capacity() * sizeof(uint32_t));

		_tail_element = nullptr;
		_head_element = nullptr;
		_size = 0;
	}

	void sort() {
		sort_custom<KeyValueSort<TKey, TValue>>();
	}

	template <typename C>
	void sort_custom() {
		if (size() < 2) {
			return;
		}

		using E = HashMapElement<TKey, TValue>;
		SortList<E, KeyValue<TKey, TValue>, &E::data, &E::prev, &E::next, C> sorter;
		sorter.sort(_head_element, _tail_element);
	}

	TValue &get(const TKey &in_key) _LIFETIME_BOUND_ {
		uint32_t idx = 0;
		bool exists = _lookup_idx(in_key, idx);
		CRASH_IF_MSG(!exists, "HashMap key not found.");
		return _elements[idx]->data.value;
	}

	const TValue &get(const TKey &in_key) const _LIFETIME_BOUND_ {
		uint32_t idx = 0;
		bool exists = _lookup_idx(in_key, idx);
		CRASH_IF_MSG(!exists, "HashMap key not found.");
		return _elements[idx]->data.value;
	}

	const TValue *getptr(const TKey &in_key) const _LIFETIME_BOUND_ {
		uint32_t idx = 0;
		bool exists = _lookup_idx(in_key, idx);

		if (exists) {
			return &_elements[idx]->data.value;
		}
		return nullptr;
	}

	TValue *getptr(const TKey &in_key) _LIFETIME_BOUND_ {
		uint32_t idx = 0;
		bool exists = _lookup_idx(in_key, idx);

		if (exists) {
			return &_elements[idx]->data.value;
		}
		return nullptr;
	}

	_FORCE_INLINE_ bool has(const TKey &in_key) const {
		uint32_t _idx = 0;
		return _lookup_idx(in_key, _idx);
	}

	bool erase(const TKey &in_key) {
		uint32_t idx = 0;
		bool exists = _lookup_idx(in_key, idx);

		if (!exists) {
			return false;
		}

		const uint32_t capacity = hash_table_size_primes[_capacity_idx];
		const uint64_t capacity_inv = hash_table_size_primes_inv[_capacity_idx];

		uint32_t next_idx = idx;
		_increment_mod(next_idx, capacity);
		while (_hashes[next_idx] != EMPTY_HASH && next_idx != fastmod(_hashes[next_idx], capacity_inv, capacity)) {
			SWAP(_hashes[next_idx], _hashes[idx]);
			SWAP(_elements[next_idx], _elements[idx]);
			idx = next_idx;
			_increment_mod(next_idx, capacity);
		}

		_hashes[idx] = EMPTY_HASH;

		if (_head_element == _elements[idx]) {
			_head_element = _elements[idx]->next;
		}

		if (_tail_element == _elements[idx]) {
			_tail_element = _elements[idx]->prev;
		}

		if (_elements[idx]->prev) {
			_elements[idx]->prev->next = _elements[idx]->next;
		}

		if (_elements[idx]->next) {
			_elements[idx]->next->prev = _elements[idx]->prev;
		}

		Allocator::delete_allocation(_elements[idx]);

		_size--;
		return true;
	}

	// Replace the key of an entry in-place, without invalidating iterators or changing the entries position during iteration.
	// in_old_key must exist in the map and in_new_key must not, unless it is equal to in_old_key.
	bool replace_key(const TKey &in_old_key, const TKey &in_new_key) {
		RETURN_VALUE_IF(_elements == nullptr || _size == 0, false);
		if (Comparator::compare(in_old_key, in_new_key)) {
			return true;
		}
		const uint32_t new_hash = _hash(in_new_key);
		uint32_t idx = 0;
		RETURN_VALUE_IF(_lookup_idx_unchecked(in_new_key, new_hash, idx), false);
		RETURN_VALUE_IF(!_lookup_idx(in_old_key, idx), false);
		HashMapElement<TKey, TValue> *element = _elements[idx];

		// Delete the old entries in _hashes and _elements.
		const uint32_t capacity = hash_table_size_primes[_capacity_idx];
		const uint64_t capacity_inv = hash_table_size_primes_inv[_capacity_idx];

		uint32_t next_idx = idx;
		_increment_mod(next_idx, capacity);
		while (_hashes[next_idx] != EMPTY_HASH && next_idx != fastmod(_hashes[next_idx], capacity_inv, capacity)) {
			SWAP(_hashes[next_idx], _hashes[idx]);
			SWAP(_elements[next_idx], _elements[idx]);
			idx = next_idx;
			_increment_mod(next_idx, capacity);
		}

		_hashes[idx] = EMPTY_HASH;

		// _insert_element will increment this again.
		_size--;

		// Update the HashMapElement with the new key and reinsert it.
		const_cast<TKey &>(element->data.key) = in_new_key;
		_insert_element(new_hash, element);

		return true;
	}

	// Reserves space for a number of elements, useful to avoid many resizes and rehashes.
	// If adding a known (possibly large) number of elements at once, must be larger than old capacity.
	void reserve(uint32_t in_new_capacity) {
		uint32_t new_idx = _capacity_idx;

		while (hash_table_size_primes[new_idx] < in_new_capacity) {
			RETURN_IF_MSG(new_idx + 1 == (uint32_t)HASH_TABLE_SIZE_MAX, nullptr);
			new_idx++;
		}

		if (new_idx == _capacity_idx) {
			if (in_new_capacity < _size) {
				PRINT_WARNING_VERBOSE("reserve() called with a capacity smaller than the current size. This is likely a mistake.");
			}
			return;
		}

		if (_elements == nullptr) {
			_capacity_idx = new_idx;
			return; // Unallocated yet.
		}
		_resize_and_rehash(new_idx);
	}

	/** Iterator API **/

	struct ConstIterator {
		_FORCE_INLINE_ const KeyValue<TKey, TValue> &operator*() const {
			return E->data;
		}
		_FORCE_INLINE_ const KeyValue<TKey, TValue> *operator->() const { return &E->data; }
		_FORCE_INLINE_ ConstIterator &operator++() {
			if (E) {
				E = E->next;
			}
			return *this;
		}
		_FORCE_INLINE_ ConstIterator &operator--() {
			if (E) {
				E = E->prev;
			}
			return *this;
		}

		_FORCE_INLINE_ bool operator==(const ConstIterator &in_other) const { return E == in_other.E; }
		_FORCE_INLINE_ bool operator!=(const ConstIterator &in_other) const { return E != in_other.E; }

		_FORCE_INLINE_ explicit operator bool() const {
			return E != nullptr;
		}

		_FORCE_INLINE_ ConstIterator(const HashMapElement<TKey, TValue> *in_element) { E = in_element; }
		_FORCE_INLINE_ ConstIterator() {}
		_FORCE_INLINE_ ConstIterator(const ConstIterator &in_it) { E = in_it.E; }
		_FORCE_INLINE_ void operator=(const ConstIterator &in_it) {
			E = in_it.E;
		}

	private:
		const HashMapElement<TKey, TValue> *E = nullptr;
	};

	struct Iterator {
		_FORCE_INLINE_ KeyValue<TKey, TValue> &operator*() const {
			return E->data;
		}
		_FORCE_INLINE_ KeyValue<TKey, TValue> *operator->() const { return &E->data; }
		_FORCE_INLINE_ Iterator &operator++() {
			if (E) {
				E = E->next;
			}
			return *this;
		}
		_FORCE_INLINE_ Iterator &operator--() {
			if (E) {
				E = E->prev;
			}
			return *this;
		}

		_FORCE_INLINE_ bool operator==(const Iterator &in_other) const { return E == in_other.E; }
		_FORCE_INLINE_ bool operator!=(const Iterator &in_other) const { return E != in_other.E; }

		_FORCE_INLINE_ explicit operator bool() const {
			return E != nullptr;
		}

		_FORCE_INLINE_ Iterator(HashMapElement<TKey, TValue> *in_element) { E = in_element; }
		_FORCE_INLINE_ Iterator() {}
		_FORCE_INLINE_ Iterator(const Iterator &in_it) { E = in_it.E; }
		_FORCE_INLINE_ void operator=(const Iterator &in_it) {
			E = in_it.E;
		}

		operator ConstIterator() const {
			return ConstIterator(E);
		}

	private:
		HashMapElement<TKey, TValue> *E = nullptr;
	};

	_FORCE_INLINE_ Iterator begin() _LIFETIME_BOUND_ {
		return Iterator(_head_element);
	}
	_FORCE_INLINE_ Iterator end() _LIFETIME_BOUND_ {
		return Iterator(nullptr);
	}
	_FORCE_INLINE_ Iterator last() _LIFETIME_BOUND_ {
		return Iterator(_tail_element);
	}

	_FORCE_INLINE_ Iterator find(const TKey &in_key) _LIFETIME_BOUND_ {
		uint32_t idx = 0;
		bool exists = _lookup_idx(in_key, idx);
		if (!exists) {
			return end();
		}
		return Iterator(_elements[idx]);
	}

	_FORCE_INLINE_ void remove(const Iterator &in_iter) {
		if (in_iter) {
			erase(in_iter->key);
		}
	}

	_FORCE_INLINE_ ConstIterator begin() const _LIFETIME_BOUND_ {
		return ConstIterator(_head_element);
	}
	_FORCE_INLINE_ ConstIterator end() const _LIFETIME_BOUND_ {
		return ConstIterator(nullptr);
	}
	_FORCE_INLINE_ ConstIterator last() const _LIFETIME_BOUND_ {
		return ConstIterator(_tail_element);
	}

	_FORCE_INLINE_ ConstIterator find(const TKey &in_key) const _LIFETIME_BOUND_ {
		uint32_t idx = 0;
		bool exists = _lookup_idx(in_key, idx);
		if (!exists) {
			return end();
		}
		return ConstIterator(_elements[idx]);
	}

	/* Indexing */

	const TValue &operator[](const TKey &in_key) const _LIFETIME_BOUND_ {
		uint32_t idx = 0;
		bool exists = _lookup_idx(in_key, idx);
		CRASH_IF(!exists);
		return _elements[idx]->data.value;
	}

	TValue &operator[](const TKey &in_key) _LIFETIME_BOUND_ {
		const uint32_t hash = _hash(in_key);
		uint32_t idx = 0;
		bool exists = _elements && _size > 0 && _lookup_idx_unchecked(in_key, hash, idx);
		if (!exists) {
			return _insert(in_key, TValue(), hash)->data.value;
		} else {
			return _elements[idx]->data.value;
		}
	}

	/* Insert */

	Iterator insert(const TKey &in_key, const TValue &in_value, bool in_front_insert = false) {
		const uint32_t hash = _hash(in_key);
		uint32_t idx = 0;
		bool exists = _elements && _size > 0 && _lookup_idx_unchecked(in_key, hash, idx);
		if (!exists) {
			return Iterator(_insert(in_key, in_value, hash, in_front_insert));
		} else {
			_elements[idx]->data.value = in_value;
			return Iterator(_elements[idx]);
		}
	}

	/* Constructors */

	explicit HashMap(const HashMap &in_other) {
		reserve(hash_table_size_primes[in_other._capacity_idx]);

		if (in_other._size == 0) {
			return;
		}

		for (const KeyValue<TKey, TValue> &E : in_other) {
			insert(E.key, E.value);
		}
	}

	HashMap(HashMap &&in_other) {
		_elements = in_other._elements;
		_hashes = in_other._hashes;
		_head_element = in_other._head_element;
		_tail_element = in_other._tail_element;
		_capacity_idx = in_other._capacity_idx;
		_size = in_other._size;

		in_other._elements = nullptr;
		in_other._hashes = nullptr;
		in_other._head_element = nullptr;
		in_other._tail_element = nullptr;
		in_other._capacity_idx = MIN_CAPACITY_INDEX;
		in_other._size = 0;
	}

	void operator=(const HashMap &in_other) {
		if (this == &in_other) {
			return; // Ignore self assignment.
		}
		if (_size != 0) {
			clear();
		}

		reserve(hash_table_size_primes[in_other._capacity_idx]);

		if (in_other._elements == nullptr) {
			return; // Nothing to copy.
		}

		for (const KeyValue<TKey, TValue> &E : in_other) {
			insert(E.key, E.value);
		}
	}

	HashMap &operator=(HashMap &&in_other) {
		if (this == &in_other) {
			return *this;
		}

		if (_size != 0) {
			clear();
		}
		if (_elements != nullptr) {
			Memory::free_static(_elements);
			Memory::free_static(_hashes);
		}

		_elements = in_other._elements;
		_hashes = in_other._hashes;
		_head_element = in_other._head_element;
		_tail_element = in_other._tail_element;
		_capacity_idx = in_other._capacity_idx;
		_size = in_other._size;

		in_other._elements = nullptr;
		in_other._hashes = nullptr;
		in_other._head_element = nullptr;
		in_other._tail_element = nullptr;
		in_other._capacity_idx = MIN_CAPACITY_INDEX;
		in_other._size = 0;

		return *this;
	}

	explicit HashMap(uint32_t in_initial_capacity) {
		// Capacity can't be 0.
		_capacity_idx = 0;
		reserve(in_initial_capacity);
	}
	HashMap() {
		_capacity_idx = MIN_CAPACITY_INDEX;
	}

	HashMap(std::initializer_list<KeyValue<TKey, TValue>> in_init) {
		reserve(in_init.size());
		for (const KeyValue<TKey, TValue> &E : in_init) {
			insert(E.key, E.value);
		}
	}

	uint32_t debug_get_hash(uint32_t in_idx_arg) {
		if (_size == 0) {
			return 0;
		}
		RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, get_capacity(), 0);
		return _hashes[in_idx_arg];
	}
	Iterator debug_get_element(uint32_t in_idx_arg) {
		if (_size == 0) {
			return Iterator();
		}
		RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, get_capacity(), Iterator());
		return Iterator(_elements[in_idx_arg]);
	}

	~HashMap() {
		_clear_data();

		if (_elements != nullptr) {
			Memory::free_static(_elements);
			Memory::free_static(_hashes);
		}
	}
};
