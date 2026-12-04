/**************************************************************************/
/*  a_hash_map.h                                                          */

#pragma once

#include "core/containers/hashfuncs.h"
#include "core/containers/pair.h"
#include "core/math/math_funcs_binary.h"
#include "core/os/memory.h"
#include "core/string/print_string.h"

#include <initializer_list>

class String;
class StringName;
class Variant;

/**
 * Key-value container that resolves collisions with Robin Hood hashing.
 *
 * Entries sit in one dense array in insertion order. A separate table of slots
 * maps a hash to the index of its entry. Erasing moves the last entry into the
 * hole, so entry indices stay put until something is erased.
 *
 * Entries are not pointer-stable. They are moved with plain memory copies, so a
 * key or value must not store its own address.
 */
template <typename TKey, typename TValue,
		typename Hasher = HashMapHasherDefault,
		typename Comparator = HashMapComparatorDefault<TKey>>
class _WARN_UNUSED_ AHashMap {
public:
	// Must be a power of two.
	static constexpr uint32_t INITIAL_CAPACITY = 16;
	static constexpr uint32_t EMPTY_HASH = 0;
	static_assert(EMPTY_HASH == 0, "EMPTY_HASH must always be 0 so a zeroed slot table reads as empty.");

private:
	// One cell of the probe table.
	struct Slot {
		uint32_t hash;
		uint32_t entry_index;
	};
	static_assert(sizeof(Slot) == 8);

	using Entry = KeyValue<TKey, TValue>;

public:
	// Walks the entry array. One template serves mutable and const access.
	template <typename Element>
	struct Cursor {
		_FORCE_INLINE_ Element &operator*() const {
			return *pair;
		}
		_FORCE_INLINE_ Element *operator->() const {
			return pair;
		}
		_FORCE_INLINE_ Cursor &operator++() {
			pair++;
			return *this;
		}
		// Stepping back from the first entry lands on the end.
		_FORCE_INLINE_ Cursor &operator--() {
			pair--;
			if (pair < begin) {
				pair = end;
			}
			return *this;
		}

		_FORCE_INLINE_ bool operator==(const Cursor &in_other) const { return pair == in_other.pair; }
		_FORCE_INLINE_ bool operator!=(const Cursor &in_other) const { return pair != in_other.pair; }

		_FORCE_INLINE_ explicit operator bool() const {
			return pair != end;
		}

		Cursor() = default;
		_FORCE_INLINE_ Cursor(Element *in_pair, Element *in_begin, Element *in_end) :
				pair(in_pair), begin(in_begin), end(in_end) {}

		// A mutable cursor converts to a const one.
		template <typename Other, typename = std::enable_if_t<std::is_same_v<const Other, Element> && !std::is_same_v<Other, Element>>>
		_FORCE_INLINE_ Cursor(const Cursor<Other> &in_other) :
				pair(in_other.pair), begin(in_other.begin), end(in_other.end) {}

	private:
		template <typename>
		friend struct Cursor;

		Element *pair = nullptr;
		Element *begin = nullptr;
		Element *end = nullptr;
	};

	using Iterator = Cursor<Entry>;
	using ConstIterator = Cursor<const Entry>;

private:
	static constexpr uint32_t NOT_FOUND = 0xFFFFFFFF;

	Entry *_entries = nullptr;
	Slot *_slots = nullptr;

	// The slot count minus one. Every probe masks with it, so it is stored instead of the count.
	uint32_t _capacity_mask = 0;
	uint32_t _size = 0;

	// A real hash never equals EMPTY_HASH, because that value marks a free slot.
	uint32_t hash_of(const TKey &in_key) const {
		const uint32_t hash = Hasher::hash(in_key);
		return unlikely(hash == EMPTY_HASH) ? EMPTY_HASH + 1 : hash;
	}

	// The table is grown when it is 75 percent full. This is that many entries.
	static _FORCE_INLINE_ uint32_t entry_capacity(uint32_t in_capacity_mask) {
		return (in_capacity_mask ^ ((in_capacity_mask + 1) >> 2)) + 1;
	}

	// The slot count is a power of two of at least 4. The mask is that count minus one.
	static uint32_t mask_for_capacity(uint32_t in_capacity) {
		return Math::next_power_of_2(MAX(4u, in_capacity)) - 1;
	}

	// How many steps the hash in a slot sits from the slot it maps to.
	static _FORCE_INLINE_ uint32_t probe_distance(uint32_t in_slot, uint32_t in_hash, uint32_t in_capacity_mask) {
		return (in_slot - (in_hash & in_capacity_mask)) & in_capacity_mask;
	}

	_FORCE_INLINE_ uint32_t next_slot(uint32_t in_slot) const {
		return (in_slot + 1) & _capacity_mask;
	}

	_FORCE_INLINE_ Iterator iterator_at(uint32_t in_entry_index) {
		return Iterator(_entries + in_entry_index, _entries, _entries + _size);
	}

	_FORCE_INLINE_ ConstIterator iterator_at(uint32_t in_entry_index) const {
		return ConstIterator(_entries + in_entry_index, _entries, _entries + _size);
	}

	// Returns the slot that holds the key, or NOT_FOUND. A probe is over once it has gone
	// farther than the entry it is looking at, because Robin Hood hashing would have put
	// the key before that entry.
	uint32_t find_slot(const TKey &in_key, uint32_t in_hash) const {
		if (unlikely(_size == 0)) {
			return NOT_FOUND; // The tables may not exist yet.
		}

		uint32_t slot = in_hash & _capacity_mask;
		for (uint32_t distance = 0;; distance++) {
			const Slot occupant = _slots[slot];
			if (occupant.hash == in_hash && Comparator::compare(_entries[occupant.entry_index].key, in_key)) {
				return slot;
			}
			if (occupant.hash == EMPTY_HASH || distance > probe_distance(slot, occupant.hash, _capacity_mask)) {
				return NOT_FOUND;
			}
			slot = next_slot(slot);
		}
	}

	uint32_t find_slot(const TKey &in_key) const {
		if (unlikely(_size == 0)) {
			return NOT_FOUND; // Skip hashing the key.
		}
		return find_slot(in_key, hash_of(in_key));
	}

	// Returns the entry for the key, or nullptr.
	Entry *find_entry(const TKey &in_key) const {
		const uint32_t slot = find_slot(in_key);
		return slot == NOT_FOUND ? nullptr : &_entries[_slots[slot].entry_index];
	}

	// Puts a hash into the table. A slot that is farther from its home than the one it
	// meets takes that slot, and the entry it pushed out keeps probing.
	void place_slot(uint32_t in_hash, uint32_t in_entry_index) {
		Slot moving{ in_hash, in_entry_index };
		uint32_t slot = in_hash & _capacity_mask;
		uint32_t distance = 0;

		while (_slots[slot].hash != EMPTY_HASH) {
			const uint32_t occupant_distance = probe_distance(slot, _slots[slot].hash, _capacity_mask);
			if (occupant_distance < distance) {
				SWAP(moving, _slots[slot]);
				distance = occupant_distance;
			}
			slot = next_slot(slot);
			distance++;
		}

#ifdef DEV_ENABLED
		if (unlikely(distance > 12)) {
			PRINT_WARNING("Excessive collision count, is the right hash function being used?");
		}
#endif
		_slots[slot] = moving;
	}

	// Empties a slot and shifts the run behind it back by one. Without the shift, a probe
	// for a key further along the run would stop at the gap.
	void remove_slot(uint32_t in_slot) {
		uint32_t slot = in_slot;
		uint32_t following = next_slot(slot);
		while (_slots[following].hash != EMPTY_HASH && probe_distance(following, _slots[following].hash, _capacity_mask) != 0) {
			SWAP(_slots[following], _slots[slot]);
			slot = following;
			following = next_slot(following);
		}
		_slots[slot].hash = EMPTY_HASH;
	}

	// Moves the last entry into a hole left by an erase and points its slot at the new place.
	void fill_hole(uint32_t in_hole) {
		memcpy((void *)&_entries[in_hole], (const void *)&_entries[_size], sizeof(Entry));
		const uint32_t slot = find_slot(_entries[_size].key);
		_slots[slot].entry_index = in_hole;
	}

	void allocate_tables() {
		_slots = reinterpret_cast<Slot *>(Memory::alloc_static_zeroed(sizeof(Slot) * get_capacity()));
		_entries = reinterpret_cast<Entry *>(Memory::alloc_static(sizeof(Entry) * entry_capacity(_capacity_mask)));
	}

	// Changes the slot count and re-places every hash. Entries do not move.
	void rehash(uint32_t in_new_capacity) {
		const uint32_t old_capacity = get_capacity();
		Slot *old_slots = _slots;

		_capacity_mask = mask_for_capacity(in_new_capacity);
		_slots = reinterpret_cast<Slot *>(Memory::alloc_static_zeroed(sizeof(Slot) * get_capacity()));
		_entries = reinterpret_cast<Entry *>(Memory::realloc_static(_entries, sizeof(Entry) * entry_capacity(_capacity_mask)));

		if (_size != 0) {
			for (uint32_t i = 0; i < old_capacity; i++) {
				if (old_slots[i].hash != EMPTY_HASH) {
					place_slot(old_slots[i].hash, old_slots[i].entry_index);
				}
			}
		}

		Memory::free_static(old_slots);
	}

	// Appends an entry that is known to be new and returns its index.
	uint32_t add_entry(const TKey &in_key, const TValue &in_value, uint32_t in_hash) {
		if (unlikely(_entries == nullptr)) {
			allocate_tables(); // Allocated on first use so an empty map costs no memory.
		}
		if (unlikely(_size >= entry_capacity(_capacity_mask))) {
			rehash(get_capacity() * 2);
		}

		heap_new_in_place(&_entries[_size], Entry(in_key, in_value));
		place_slot(in_hash, _size);
		return _size++;
	}

	void destroy_entries() {
		if constexpr (!(std::is_trivially_destructible_v<TKey> && std::is_trivially_destructible_v<TValue>)) {
			for (uint32_t i = 0; i < _size; i++) {
				_entries[i].key.~TKey();
				_entries[i].value.~TValue();
			}
		}
	}

	void copy_from(const AHashMap &in_other) {
		_capacity_mask = in_other._capacity_mask;
		_size = in_other._size;
		if (_size == 0) {
			return;
		}

		_slots = reinterpret_cast<Slot *>(Memory::alloc_static(sizeof(Slot) * get_capacity()));
		_entries = reinterpret_cast<Entry *>(Memory::alloc_static(sizeof(Entry) * entry_capacity(_capacity_mask)));
		memcpy(_slots, in_other._slots, sizeof(Slot) * get_capacity());

		if constexpr (std::is_trivially_copyable_v<TKey> && std::is_trivially_copyable_v<TValue>) {
			memcpy((void *)_entries, (const void *)in_other._entries, sizeof(Entry) * _size);
		} else {
			for (uint32_t i = 0; i < _size; i++) {
				heap_new_in_place(&_entries[i], Entry(in_other._entries[i]));
			}
		}
	}

public:
	/* Standard Orblit Container API */

	_FORCE_INLINE_ uint32_t get_capacity() const { return _capacity_mask + 1; }
	_FORCE_INLINE_ uint32_t size() const { return _size; }

	_FORCE_INLINE_ bool is_empty() const {
		return _size == 0;
	}

	void clear() {
		if (_entries == nullptr || _size == 0) {
			return;
		}

		memset(_slots, EMPTY_HASH, get_capacity() * sizeof(Slot));
		destroy_entries();
		_size = 0;
	}

	TValue &get(const TKey &in_key) _LIFETIME_BOUND_ {
		Entry *entry = find_entry(in_key);
		CRASH_IF_MSG(entry == nullptr, "AHashMap key not found.");
		return entry->value;
	}

	const TValue &get(const TKey &in_key) const _LIFETIME_BOUND_ {
		const Entry *entry = find_entry(in_key);
		CRASH_IF_MSG(entry == nullptr, "AHashMap key not found.");
		return entry->value;
	}

	const TValue *getptr(const TKey &in_key) const _LIFETIME_BOUND_ {
		const Entry *entry = find_entry(in_key);
		return entry == nullptr ? nullptr : &entry->value;
	}

	TValue *getptr(const TKey &in_key) _LIFETIME_BOUND_ {
		Entry *entry = find_entry(in_key);
		return entry == nullptr ? nullptr : &entry->value;
	}

	bool has(const TKey &in_key) const {
		return find_slot(in_key) != NOT_FOUND;
	}

	bool erase(const TKey &in_key) {
		const uint32_t slot = find_slot(in_key);
		if (slot == NOT_FOUND) {
			return false;
		}

		const uint32_t entry_index = _slots[slot].entry_index;
		remove_slot(slot);
		_entries[entry_index].key.~TKey();
		_entries[entry_index].value.~TValue();
		_size--;

		if (entry_index < _size) {
			fill_hole(entry_index);
		}
		return true;
	}

	// Replaces the key of an entry in place. Iterators stay valid and the entry keeps its position.
	// The old key must be in the map. The new key must not be, unless it equals the old key.
	bool replace_key(const TKey &in_old_key, const TKey &in_new_key) {
		if (Comparator::compare(in_old_key, in_new_key)) {
			return true;
		}
		RETURN_VALUE_IF(find_slot(in_new_key) != NOT_FOUND, false);
		const uint32_t old_slot = find_slot(in_old_key);
		RETURN_VALUE_IF(old_slot == NOT_FOUND, false);

		const uint32_t entry_index = _slots[old_slot].entry_index;
		const_cast<TKey &>(_entries[entry_index].key) = in_new_key;

		remove_slot(old_slot);
		place_slot(hash_of(in_new_key), entry_index);
		return true;
	}

	// Makes room for a number of entries up front, to avoid repeated rehashing.
	// To add many entries at once, ask for more than the current capacity.
	void reserve(uint32_t in_new_capacity) {
		if (_entries == nullptr) {
			_capacity_mask = mask_for_capacity(in_new_capacity);
			return; // The tables are allocated on first use.
		}
		if (in_new_capacity <= get_capacity()) {
			if (in_new_capacity < size()) {
				PRINT_WARNING_VERBOSE("reserve() called with a capacity smaller than the current size. This is likely a mistake.");
			}
			return;
		}
		rehash(in_new_capacity);
	}

	_FORCE_INLINE_ Iterator begin() _LIFETIME_BOUND_ {
		return Iterator(_entries, _entries, _entries + _size);
	}
	_FORCE_INLINE_ Iterator end() _LIFETIME_BOUND_ {
		return Iterator(_entries + _size, _entries, _entries + _size);
	}
	_FORCE_INLINE_ Iterator last() _LIFETIME_BOUND_ {
		if (unlikely(_size == 0)) {
			return Iterator(nullptr, nullptr, nullptr);
		}
		return iterator_at(_size - 1);
	}

	Iterator find(const TKey &in_key) _LIFETIME_BOUND_ {
		const uint32_t slot = find_slot(in_key);
		return slot == NOT_FOUND ? end() : iterator_at(_slots[slot].entry_index);
	}

	void remove(const Iterator &in_iter) {
		if (in_iter) {
			erase(in_iter->key);
		}
	}

	_FORCE_INLINE_ ConstIterator begin() const _LIFETIME_BOUND_ {
		return ConstIterator(_entries, _entries, _entries + _size);
	}
	_FORCE_INLINE_ ConstIterator end() const _LIFETIME_BOUND_ {
		return ConstIterator(_entries + _size, _entries, _entries + _size);
	}
	_FORCE_INLINE_ ConstIterator last() const _LIFETIME_BOUND_ {
		if (unlikely(_size == 0)) {
			return ConstIterator(nullptr, nullptr, nullptr);
		}
		return iterator_at(_size - 1);
	}

	ConstIterator find(const TKey &in_key) const _LIFETIME_BOUND_ {
		const uint32_t slot = find_slot(in_key);
		return slot == NOT_FOUND ? end() : iterator_at(_slots[slot].entry_index);
	}

	/* Indexing */

	const TValue &operator[](const TKey &in_key) const _LIFETIME_BOUND_ {
		return get(in_key);
	}

	// Adds a default value when the key is missing.
	TValue &operator[](const TKey &in_key) _LIFETIME_BOUND_ {
		const uint32_t hash = hash_of(in_key);
		const uint32_t slot = find_slot(in_key, hash);
		const uint32_t entry_index = slot == NOT_FOUND ? add_entry(in_key, TValue(), hash) : _slots[slot].entry_index;
		return _entries[entry_index].value;
	}

	/* Insert */

	// Sets the value of the key, adding the entry when it is missing.
	Iterator insert(const TKey &in_key, const TValue &in_value) _LIFETIME_BOUND_ {
		const uint32_t hash = hash_of(in_key);
		const uint32_t slot = find_slot(in_key, hash);
		if (slot == NOT_FOUND) {
			return iterator_at(add_entry(in_key, in_value, hash));
		}

		const uint32_t entry_index = _slots[slot].entry_index;
		_entries[entry_index].value = in_value;
		return iterator_at(entry_index);
	}

	// Adds an entry without checking whether the key exists.
	Iterator insert_new(const TKey &in_key, const TValue &in_value) _LIFETIME_BOUND_ {
		ASSERT_IN_DEV_BUILD(!has(in_key));
		return iterator_at(add_entry(in_key, in_value, hash_of(in_key)));
	}

	/* Array methods. */

	// Unsafe. Changing keys or going past the end of the array leads to undefined behavior.
	KeyValue<TKey, TValue> *get_elements_ptr() _LIFETIME_BOUND_ {
		return _entries;
	}

	// Returns the entry index of the key, or -1 when the key is missing.
	int get_index(const TKey &in_key) {
		const Entry *entry = find_entry(in_key);
		return entry == nullptr ? -1 : int(entry - _entries);
	}

	KeyValue<TKey, TValue> &get_by_index(uint32_t in_index) _LIFETIME_BOUND_ {
		CRASH_IF_BAD_UNSIGNED_INDEX(in_index, _size);
		return _entries[in_index];
	}

	bool erase_by_index(uint32_t in_index) {
		if (in_index >= size()) {
			return false;
		}
		return erase(_entries[in_index].key);
	}

	/* Constructors */

	AHashMap(AHashMap &&in_other) :
			_entries(in_other._entries),
			_slots(in_other._slots),
			_capacity_mask(in_other._capacity_mask),
			_size(in_other._size) {
		in_other._entries = nullptr;
		in_other._slots = nullptr;
		in_other._capacity_mask = 0;
		in_other._size = 0;
	}

	explicit AHashMap(const AHashMap &in_other) {
		copy_from(in_other);
	}

	void operator=(const AHashMap &in_other) {
		if (this == &in_other) {
			return;
		}

		reset();
		copy_from(in_other);
	}

	explicit AHashMap(uint32_t in_initial_capacity) :
			_capacity_mask(mask_for_capacity(in_initial_capacity)) {}

	AHashMap() :
			_capacity_mask(INITIAL_CAPACITY - 1) {}

	AHashMap(std::initializer_list<KeyValue<TKey, TValue>> in_init) {
		reserve(in_init.size());
		for (const KeyValue<TKey, TValue> &E : in_init) {
			insert(E.key, E.value);
		}
	}

	void reset() {
		if (_entries != nullptr) {
			destroy_entries();
			Memory::free_static(_entries);
			Memory::free_static(_slots);
			_entries = nullptr;
			_slots = nullptr;
		}
		_capacity_mask = INITIAL_CAPACITY - 1;
		_size = 0;
	}

	~AHashMap() {
		reset();
	}
};

extern template class AHashMap<int, int>;
extern template class AHashMap<String, int>;
extern template class AHashMap<StringName, StringName>;
extern template class AHashMap<StringName, Variant>;
extern template class AHashMap<StringName, int>;
