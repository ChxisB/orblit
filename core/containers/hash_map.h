/**************************************************************************/
/*  hash_map.h                                                            */

#pragma once

#include "core/containers/hashfuncs.h"
#include "core/containers/pair.h"
#include "core/containers/sort_list.h"
#include "core/os/memory.h"
#include "core/string/print_string.h" // IWYU pragma: keep. `PRINT_WARNING_VERBOSE` macro.

#include <initializer_list>

// One entry of a HashMap. Entries are chained in insertion order through `next` and `prev`. The slot table
// of the map points at them, so a lookup finds an entry by key and the chain gives the iteration order.
template <typename K, typename V>
struct HashMapElement {
	HashMapElement *next = nullptr;
	HashMapElement *prev = nullptr;
	KeyValue<K, V> data;

	HashMapElement() = default;
	HashMapElement(const K &in_key, const V &in_value) :
			data(in_key, in_value) {}
};

// Hands out entries from blocks that double in size, so a map pays for a few allocations instead of one per
// entry. Entries never move, which keeps the pointers a map gives out stable. The pool is one pointer wide
// because every Object and Entity embeds several maps. The list of freed cells lives in the newest block.
template <typename T>
class HashMapElementPool {
	struct FreeCell {
		FreeCell *next;
	};
	struct Block {
		Block *next;
		FreeCell *free_cells; // Read only on the newest block. A cell from any block may be on it.
		uint32_t cells;
		uint32_t used;
	};

	static constexpr uint32_t FIRST_BLOCK_CELLS = 1;
	static constexpr uint32_t MAX_BLOCK_CELLS = 4096;

	// Functions, not constants, so the pool can be a base of a map whose element type is still incomplete.
	static constexpr size_t _cells_offset() { return (sizeof(Block) + alignof(T) - 1) / alignof(T) * alignof(T); }

	Block *blocks = nullptr; // The newest block, where fresh cells are carved from.

	void _add_block() {
		static_assert(sizeof(T) >= sizeof(void *), "A freed element holds the link to the next free one.");
		const uint32_t cells = blocks ? MIN(blocks->cells * 2, MAX_BLOCK_CELLS) : FIRST_BLOCK_CELLS;
		Block *block = reinterpret_cast<Block *>(Memory::alloc_static(_cells_offset() + sizeof(T) * cells));
		block->next = blocks;
		block->free_cells = nullptr; // Only called when the freed list is empty.
		block->cells = cells;
		block->used = 0;
		blocks = block;
	}

public:
	template <typename... Args>
	T *new_allocation(Args &&...in_args) {
		void *cell;
		if (blocks && blocks->free_cells) {
			cell = blocks->free_cells;
			blocks->free_cells = blocks->free_cells->next;
		} else {
			if (unlikely(blocks == nullptr || blocks->used == blocks->cells)) {
				_add_block();
			}
			cell = reinterpret_cast<uint8_t *>(blocks) + _cells_offset() + sizeof(T) * blocks->used++;
		}
		return ::new (cell) T(std::forward<Args>(in_args)...);
	}

	void delete_allocation(T *in_element) {
		in_element->~T();
		FreeCell *cell = reinterpret_cast<FreeCell *>(in_element);
		cell->next = blocks->free_cells;
		blocks->free_cells = cell;
	}

	// The caller has already destroyed every element.
	void release_blocks() {
		while (blocks) {
			Block *next = blocks->next;
			Memory::free_static(blocks);
			blocks = next;
		}
	}

	HashMapElementPool() = default;
	HashMapElementPool(const HashMapElementPool &) = delete;
	HashMapElementPool &operator=(const HashMapElementPool &) = delete;
	HashMapElementPool(HashMapElementPool &&in_other) :
			blocks(in_other.blocks) {
		in_other.blocks = nullptr;
	}
	HashMapElementPool &operator=(HashMapElementPool &&in_other) {
		if (this != &in_other) {
			release_blocks();
			blocks = in_other.blocks;
			in_other.blocks = nullptr;
		}
		return *this;
	}
	~HashMapElementPool() { release_blocks(); }
};

// A hash table that remembers insertion order. Iteration follows the order of insertion, or the order
// of the last sort. A pointer to an entry stays valid until that entry is erased.
//
// Lookup uses open addressing with robin-hood probing. The slot table keeps one 16-byte slot per entry, with
// the hash and the probe distance next to the entry pointer. A hit costs one table cache line and one entry.
// The slot count is a power of two, so the home slot is a multiply and a shift. The table never fills past
// three quarters, which keeps probes short and leaves an empty slot to end every probe.
template <typename TKey, typename TValue,
		typename Hasher = HashMapHasherDefault,
		typename Comparator = HashMapComparatorDefault<TKey>,
		typename Allocator = HashMapElementPool<HashMapElement<TKey, TValue>>>
class _WARN_UNUSED_ HashMap : private Allocator {
public:
	using KV = KeyValue<TKey, TValue>;

private:
	using Element = HashMapElement<TKey, TValue>;

	static constexpr bool POOLED = std::is_same_v<Allocator, HashMapElementPool<Element>>;
	static constexpr uint32_t MIN_BITS = 3;
	static constexpr uint32_t MAX_BITS = 30;
	static constexpr uint32_t NOT_FOUND = UINT32_MAX;
	static constexpr uint32_t HOME_MULTIPLIER = 0x9E3779B1u; // 2^32 divided by the golden ratio.

	// `distance` is one more than how far the entry sits from its home slot. An empty slot has distance 0, so a
	// probe stops at the first slot whose distance is below its own.
	struct Slot {
		Element *element;
		uint32_t hash;
		uint32_t distance;
	};

	Slot *_slots = nullptr;
	Element *_head_element = nullptr;
	Element *_tail_element = nullptr;
	uint32_t _size = 0;
	uint8_t _bits = 0; // The slot count is 1 << _bits. Zero means no table. A reserve before the first insert only sets it.

	_FORCE_INLINE_ static uint32_t _hash_of(const TKey &in_key) {
		return Hasher::hash(in_key);
	}

	_FORCE_INLINE_ static constexpr uint32_t _max_size(const uint32_t in_capacity) {
		return in_capacity - (in_capacity >> 2);
	}

	_FORCE_INLINE_ uint32_t _slot_count() const { return _bits ? 1u << _bits : 0; }
	_FORCE_INLINE_ uint32_t _slot_mask() const { return (1u << _bits) - 1; }

	_FORCE_INLINE_ uint32_t _home_slot(const uint32_t in_hash) const {
		return (in_hash * HOME_MULTIPLIER) >> (32 - _bits);
	}

	// Returns the slot that holds the key. On a miss it returns NOT_FOUND and leaves the slot and distance
	// where the key would go in. Needs allocated slots.
	_FORCE_INLINE_ uint32_t _probe(const TKey &in_key, const uint32_t in_hash, uint32_t &out_idx_arg, uint32_t &out_distance) const {
		const uint32_t mask = _slot_mask();
		uint32_t idx = _home_slot(in_hash);
		uint32_t distance = 1;
		while (true) {
			const Slot &slot = _slots[idx];
			if (slot.distance < distance) {
				out_idx_arg = idx;
				out_distance = distance;
				return NOT_FOUND;
			}
			if (slot.hash == in_hash && Comparator::compare(slot.element->data.key, in_key)) {
				return idx;
			}
			idx = (idx + 1) & mask;
			distance++;
		}
	}

	// The result of looking a key up in a table that may not exist yet. On a miss, `idx` and `distance` say
	// where an insert would go.
	struct Lookup {
		Element *found = nullptr;
		uint32_t idx = 0;
		uint32_t distance = 1;
	};

	_FORCE_INLINE_ Lookup _lookup(const TKey &in_key, const uint32_t in_hash) const {
		Lookup result;
		if (_slots != nullptr) {
			const uint32_t slot = _probe(in_key, in_hash, result.idx, result.distance);
			if (slot != NOT_FOUND) {
				result.found = _slots[slot].element;
			}
		}
		return result;
	}

	_FORCE_INLINE_ Element *_find_element(const TKey &in_key) const {
		return _lookup(in_key, _hash_of(in_key)).found;
	}

	// Puts an entry into the table, starting at a slot. Walks on, swapping with every entry that sits closer
	// to its home than the one carried, until the carried entry lands in an empty slot.
	void _table_insert(const uint32_t in_idx_arg, const uint32_t in_distance, Element *in_element, const uint32_t in_hash) {
		const uint32_t mask = _slot_mask();
		Slot carried = { in_element, in_hash, in_distance };
		uint32_t idx = in_idx_arg;
		while (true) {
			Slot &slot = _slots[idx];
			if (slot.distance == 0) {
				slot = carried;
				return;
			}
			if (slot.distance < carried.distance) {
				std::swap(slot, carried);
			}
			idx = (idx + 1) & mask;
			carried.distance++;
		}
	}

	// Removes the entry in a slot. Each following entry moves one slot back, until one sits in its home slot, so
	// the table needs no tombstones.
	void _table_erase(const uint32_t in_idx_arg) {
		const uint32_t mask = _slot_mask();
		uint32_t idx = in_idx_arg;
		while (true) {
			const uint32_t next_idx = (idx + 1) & mask;
			const Slot &next = _slots[next_idx];
			if (next.distance <= 1) {
				_slots[idx] = { nullptr, 0, 0 };
				return;
			}
			_slots[idx] = { next.element, next.hash, next.distance - 1 };
			idx = next_idx;
		}
	}

	// Moves every entry into a new table. The stored hashes place them again, so no key is hashed twice.
	void _resize_table(const uint32_t in_bits_arg) {
		Slot *old_slots = _slots;
		const uint32_t old_capacity = old_slots ? _slot_count() : 0;

		_bits = in_bits_arg;
		_slots = reinterpret_cast<Slot *>(Memory::alloc_static_zeroed(sizeof(Slot) * _slot_count()));

		for (uint32_t i = 0; i < old_capacity; i++) {
			if (old_slots[i].distance != 0) {
				_table_insert(_home_slot(old_slots[i].hash), 1, old_slots[i].element, old_slots[i].hash);
			}
		}
		if (old_slots) {
			Memory::free_static(old_slots);
		}
	}

	void _chain_add(Element *in_element, const bool in_at_front) {
		if (_head_element == nullptr) {
			_head_element = _tail_element = in_element;
		} else if (in_at_front) {
			in_element->next = _head_element;
			_head_element->prev = in_element;
			_head_element = in_element;
		} else {
			in_element->prev = _tail_element;
			_tail_element->next = in_element;
			_tail_element = in_element;
		}
	}

	void _chain_remove(const Element *in_element) {
		Element *before = in_element->prev;
		Element *after = in_element->next;
		(before ? before->next : _head_element) = after;
		(after ? after->prev : _tail_element) = before;
	}

	// Adds an entry for a key that is not in the map. The lookup that missed it gives the slot to start from.
	Element *_insert_new(const TKey &in_key, const TValue &in_value, const uint32_t in_hash, Lookup in_miss, const bool in_at_front) {
		if (unlikely(_slots == nullptr || _size >= _max_size(_slot_count()))) {
			RETURN_VALUE_IF_MSG(_bits >= MAX_BITS, nullptr, "Hash table maximum capacity reached, aborting insertion.");
			_resize_table(_slots == nullptr ? MAX<uint32_t>(_bits, MIN_BITS) : _bits + 1);
			_probe(in_key, in_hash, in_miss.idx, in_miss.distance);
		}

		Element *element = Allocator::new_allocation(in_key, in_value);
		_chain_add(element, in_at_front);
		_table_insert(in_miss.idx, in_miss.distance, element, in_hash);
		_size++;
		return element;
	}

	// Destroys the entries from the last to the first.
	void _destroy_elements() {
		for (Element *element = _tail_element, *before; element != nullptr; element = before) {
			before = element->prev;
			Allocator::delete_allocation(element);
		}
	}

	void _free_everything() {
		if constexpr (POOLED) {
			// The pool drops its blocks as a whole, so only elements with a destructor need a visit.
			if constexpr (!std::is_trivially_destructible_v<Element>) {
				for (Element *element = _head_element, *after; element != nullptr; element = after) {
					after = element->next;
					element->~Element();
				}
			}
			Allocator::release_blocks();
		} else {
			_destroy_elements();
		}
		if (_slots != nullptr) {
			Memory::free_static(_slots);
		}
	}

	void _take_over(HashMap &in_other) {
		_slots = in_other._slots;
		_head_element = in_other._head_element;
		_tail_element = in_other._tail_element;
		_bits = in_other._bits;
		_size = in_other._size;
		if constexpr (POOLED) {
			Allocator::operator=(std::move(static_cast<Allocator &>(in_other)));
		}

		in_other._slots = nullptr;
		in_other._head_element = nullptr;
		in_other._tail_element = nullptr;
		in_other._bits = 0;
		in_other._size = 0;
	}

	// Inserts a copy of every entry of a range of key-value pairs, in the order of the range.
	template <typename Range>
	void _insert_all(const Range &in_entries) {
		reserve(in_entries.size());
		for (const KV &entry : in_entries) {
			insert(entry.key, entry.value);
		}
	}

	// Walks the insertion-order chain. One class serves both the const and the mutable iterator.
	template <typename ElementType, typename EntryType>
	class ChainIterator {
		template <typename, typename>
		friend class ChainIterator;

		ElementType *_current = nullptr;

	public:
		ChainIterator() = default;
		ChainIterator(ElementType *in_element) :
				_current(in_element) {}

		// A mutable iterator converts to a const one, never the other way round.
		template <typename MutableElement, typename MutableEntry,
				typename = std::enable_if_t<std::is_const_v<ElementType> && !std::is_const_v<MutableElement>>>
		ChainIterator(const ChainIterator<MutableElement, MutableEntry> &in_mutable) :
				_current(in_mutable._current) {}

		_FORCE_INLINE_ EntryType &operator*() const { return _current->data; }
		_FORCE_INLINE_ EntryType *operator->() const { return &_current->data; }

		// Stepping past either end of the chain stays at the end.
		_FORCE_INLINE_ ChainIterator &operator++() {
			_current = _current ? _current->next : nullptr;
			return *this;
		}
		_FORCE_INLINE_ ChainIterator &operator--() {
			_current = _current ? _current->prev : nullptr;
			return *this;
		}

		_FORCE_INLINE_ bool operator==(const ChainIterator &in_other) const { return _current == in_other._current; }
		_FORCE_INLINE_ bool operator!=(const ChainIterator &in_other) const { return _current != in_other._current; }
		_FORCE_INLINE_ explicit operator bool() const { return _current != nullptr; }
	};

public:
	using Iterator = ChainIterator<Element, KV>;
	using ConstIterator = ChainIterator<const Element, const KV>;

	[[nodiscard]] _FORCE_INLINE_ uint32_t get_capacity() const { return _slot_count(); }
	[[nodiscard]] _FORCE_INLINE_ uint32_t size() const { return _size; }
	[[nodiscard]] _FORCE_INLINE_ bool is_empty() const { return _size == 0; }

	// Removes every entry and keeps the table, so the map can be refilled without allocating.
	void clear() {
		if (_size == 0) {
			return;
		}
		_destroy_elements();
		memset(static_cast<void *>(_slots), 0, sizeof(Slot) * _slot_count());
		_head_element = _tail_element = nullptr;
		_size = 0;
	}

	// Orders the entries by key. A new entry still goes to the back.
	void sort() {
		sort_custom<KeyValueSort<TKey, TValue>>();
	}

	template <typename Compare>
	void sort_custom() {
		if (_size < 2) {
			return;
		}
		using ChainSorter = SortList<Element, KV, &Element::data, &Element::prev, &Element::next, Compare>;
		ChainSorter().sort(_head_element, _tail_element);
	}

	// Crashes when the key is missing. Use getptr() when it may be.
	TValue &get(const TKey &in_key) _LIFETIME_BOUND_ {
		Element *element = _find_element(in_key);
		CRASH_IF_MSG(element == nullptr, "HashMap key not found.");
		return element->data.value;
	}

	const TValue &get(const TKey &in_key) const _LIFETIME_BOUND_ {
		const Element *element = _find_element(in_key);
		CRASH_IF_MSG(element == nullptr, "HashMap key not found.");
		return element->data.value;
	}

	// Returns null when the key is missing.
	[[nodiscard]] TValue *getptr(const TKey &in_key) _LIFETIME_BOUND_ {
		Element *element = _find_element(in_key);
		return element ? &element->data.value : nullptr;
	}

	[[nodiscard]] const TValue *getptr(const TKey &in_key) const _LIFETIME_BOUND_ {
		const Element *element = _find_element(in_key);
		return element ? &element->data.value : nullptr;
	}

	[[nodiscard]] _FORCE_INLINE_ bool has(const TKey &in_key) const {
		return _find_element(in_key) != nullptr;
	}

	// Returns false when the key is missing.
	bool erase(const TKey &in_key) {
		if (_slots == nullptr) {
			return false;
		}
		const uint32_t hash = _hash_of(in_key);
		uint32_t idx, distance;
		const uint32_t slot = _probe(in_key, hash, idx, distance);
		if (slot == NOT_FOUND) {
			return false;
		}

		Element *element = _slots[slot].element;
		_table_erase(slot);
		_chain_remove(element);
		Allocator::delete_allocation(element);
		_size--;
		return true;
	}

	// Gives an entry another key without moving it in the iteration order or invalidating iterators.
	// The old key must be in the map. The new key must not be, unless it equals the old one.
	bool replace_key(const TKey &in_old_key, const TKey &in_new_key) {
		RETURN_VALUE_IF(_size == 0, false);
		if (Comparator::compare(in_old_key, in_new_key)) {
			return true;
		}
		const uint32_t new_hash = _hash_of(in_new_key);
		RETURN_VALUE_IF(_lookup(in_new_key, new_hash).found != nullptr, false);

		uint32_t idx, distance;
		const uint32_t slot = _probe(in_old_key, _hash_of(in_old_key), idx, distance);
		RETURN_VALUE_IF(slot == NOT_FOUND, false);

		Element *element = _slots[slot].element;
		_table_erase(slot);
		const_cast<TKey &>(element->data.key) = in_new_key;
		_table_insert(_home_slot(new_hash), 1, element, new_hash);
		return true;
	}

	// Makes room for in_elements entries now, so inserting them later does not resize the table.
	void reserve(uint32_t in_elements) {
		uint32_t bits = MIN_BITS;
		while (_max_size(1u << bits) < in_elements) {
			RETURN_IF_MSG(bits >= MAX_BITS, "Hash table maximum capacity reached.");
			bits++;
		}

		if (bits <= _bits) {
			if (in_elements < _size) {
				PRINT_WARNING_VERBOSE("reserve() called with a capacity smaller than the current size. This is likely a mistake.");
			}
			return;
		}

		if (_slots == nullptr) {
			_bits = bits; // Unallocated yet.
			return;
		}
		_resize_table(bits);
	}

	_FORCE_INLINE_ Iterator begin() _LIFETIME_BOUND_ { return Iterator(_head_element); }
	_FORCE_INLINE_ Iterator end() _LIFETIME_BOUND_ { return Iterator(nullptr); }
	_FORCE_INLINE_ Iterator last() _LIFETIME_BOUND_ { return Iterator(_tail_element); }
	[[nodiscard]] _FORCE_INLINE_ Iterator find(const TKey &in_key) _LIFETIME_BOUND_ { return Iterator(_find_element(in_key)); }

	_FORCE_INLINE_ ConstIterator begin() const _LIFETIME_BOUND_ { return ConstIterator(_head_element); }
	_FORCE_INLINE_ ConstIterator end() const _LIFETIME_BOUND_ { return ConstIterator(nullptr); }
	_FORCE_INLINE_ ConstIterator last() const _LIFETIME_BOUND_ { return ConstIterator(_tail_element); }
	[[nodiscard]] _FORCE_INLINE_ ConstIterator find(const TKey &in_key) const _LIFETIME_BOUND_ { return ConstIterator(_find_element(in_key)); }

	// Does nothing for an iterator that points at no entry.
	_FORCE_INLINE_ void remove(const Iterator &in_iter) {
		if (in_iter) {
			erase(in_iter->key);
		}
	}

	const TValue &operator[](const TKey &in_key) const _LIFETIME_BOUND_ {
		const Element *element = _find_element(in_key);
		CRASH_IF(element == nullptr);
		return element->data.value;
	}

	// Adds a default value for a missing key.
	TValue &operator[](const TKey &in_key) _LIFETIME_BOUND_ {
		const uint32_t hash = _hash_of(in_key);
		const Lookup lookup = _lookup(in_key, hash);
		if (lookup.found != nullptr) {
			return lookup.found->data.value;
		}
		return _insert_new(in_key, TValue(), hash, lookup, false)->data.value;
	}

	// Sets the value of a key. A new key goes to the back of the iteration order, or to the front when asked.
	// An existing key keeps its place.
	Iterator insert(const TKey &in_key, const TValue &in_value, bool in_front_insert = false) {
		const uint32_t hash = _hash_of(in_key);
		const Lookup lookup = _lookup(in_key, hash);
		if (lookup.found != nullptr) {
			lookup.found->data.value = in_value;
			return Iterator(lookup.found);
		}
		return Iterator(_insert_new(in_key, in_value, hash, lookup, in_front_insert));
	}

	HashMap() {}

	explicit HashMap(uint32_t in_initial_capacity) {
		reserve(in_initial_capacity);
	}

	HashMap(std::initializer_list<KV> in_entries) {
		_insert_all(in_entries);
	}

	explicit HashMap(const HashMap &in_other) :
			Allocator() {
		_insert_all(in_other);
	}

	HashMap(HashMap &&in_other) {
		_take_over(in_other);
	}

	void operator=(const HashMap &in_other) {
		if (this != &in_other) {
			clear();
			_insert_all(in_other);
		}
	}

	HashMap &operator=(HashMap &&in_other) {
		if (this != &in_other) {
			_free_everything();
			_take_over(in_other);
		}
		return *this;
	}

	~HashMap() {
		_free_everything();
	}
};
