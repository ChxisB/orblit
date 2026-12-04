/**************************************************************************/
/*  hash_set.h                                                            */

#pragma once

#include "core/containers/hashfuncs.h"
#include "core/os/memory.h"
#include "core/string/print_string.h" // IWYU pragma: keep. `PRINT_WARNING_VERBOSE` macro.

// An unordered set. Keys sit side by side in one array, so iterating is a plain
// array walk. A hash table with robin hood probing finds a key without
// scanning.
//
// A "slot" is a place in the hash table. An "entry" is a place in the key array.
//   slot_hashes[slot]      the stored hash, or EMPTY_HASH for a free slot
//   slot_to_entry[slot]    the entry that a slot points to
//   entry_to_slot[entry]   the slot that points back to an entry
//
// Keys are moved with raw memory moves when the table grows. A key must not
// store a pointer to itself. Keys are not pointer stable and their order is
// arbitrary.
template <typename TKey,
		typename Hasher = HashMapHasherDefault,
		typename Comparator = HashMapComparatorDefault<TKey>>
class _WARN_UNUSED_ HashSet {
public:
	static constexpr uint32_t MIN_CAPACITY_INDEX = 2; // Index into the prime table.
	static constexpr float MAX_OCCUPANCY = 0.75;
	static constexpr uint32_t EMPTY_HASH = 0;

private:
	// The prime size of the table and the constant that makes `hash % size` cheap.
	struct SlotMath {
		uint32_t capacity;
		uint64_t capacity_inverse;

		_FORCE_INLINE_ uint32_t home_slot(uint32_t in_hash) const {
			return fastmod(in_hash, capacity_inverse, capacity);
		}

		// A compare and a reset beat both a modulo and fastmod here.
		_FORCE_INLINE_ uint32_t next_slot(uint32_t in_slot) const {
			in_slot++;
			return unlikely(in_slot == capacity) ? 0 : in_slot;
		}

		// How many slots a hash sits away from its home slot.
		_FORCE_INLINE_ uint32_t displacement(uint32_t in_slot, uint32_t in_hash) const {
			const uint32_t raw_distance = in_slot - home_slot(in_hash) + capacity;
			// The distance is below twice the capacity, so one compare replaces a modulo.
			return raw_distance >= capacity ? raw_distance - capacity : raw_distance;
		}
	};

	TKey *_entries = nullptr;
	uint32_t *_slot_to_entry = nullptr;
	uint32_t *_entry_to_slot = nullptr;
	uint32_t *_slot_hashes = nullptr;

	uint32_t _size_class = 0; // Index into the prime table.
	uint32_t _count = 0;

	_FORCE_INLINE_ SlotMath slot_math() const {
		return SlotMath{ hash_table_size_primes[_size_class], hash_table_size_primes_inv[_size_class] };
	}

	// A real hash is never EMPTY_HASH, so a free slot is told apart by its hash alone.
	_FORCE_INLINE_ uint32_t hash_of(const TKey &in_key) const {
		const uint32_t hash = Hasher::hash(in_key);
		return unlikely(hash == EMPTY_HASH) ? EMPTY_HASH + 1 : hash;
	}

	bool find_entry(const TKey &in_key, uint32_t &out_entry) const {
		if (_count == 0) {
			return false;
		}

		const SlotMath math = slot_math();
		const uint32_t hash = hash_of(in_key);
		uint32_t slot = math.home_slot(hash);

		for (uint32_t distance = 0;; distance++) {
			const uint32_t stored_hash = _slot_hashes[slot];
			if (stored_hash == EMPTY_HASH) {
				return false;
			}
			if (stored_hash == hash && Comparator::compare(_entries[_slot_to_entry[slot]], in_key)) {
				out_entry = _slot_to_entry[slot];
				return true;
			}
			// A resident closer to its home than we are proves the key is absent.
			if (distance > math.displacement(slot, stored_hash)) {
				return false;
			}
			slot = math.next_slot(slot);
		}
	}

	// Puts an entry in the table. A resident that sits closer to its home than the
	// newcomer gives up its slot and goes on probing instead, which keeps the
	// longest probe short.
	void place_in_table(uint32_t in_hash, uint32_t in_entry) {
		const SlotMath math = slot_math();
		uint32_t hash = in_hash;
		uint32_t entry = in_entry;
		uint32_t slot = math.home_slot(hash);
		uint32_t distance = 0;

		while (_slot_hashes[slot] != EMPTY_HASH) {
			const uint32_t resident_distance = math.displacement(slot, _slot_hashes[slot]);
			if (resident_distance < distance) {
				_entry_to_slot[entry] = slot;
				SWAP(hash, _slot_hashes[slot]);
				SWAP(entry, _slot_to_entry[slot]);
				distance = resident_distance;
			}
			slot = math.next_slot(slot);
			distance++;
		}

		_slot_hashes[slot] = hash;
		_entry_to_slot[entry] = slot;
		_slot_to_entry[slot] = entry;
	}

	// Sizes all four arrays for the current size class. The key array and the slot
	// to entry array are resized in place, so their old content survives. The hash
	// array starts empty. The entry to slot array starts undefined.
	void allocate_tables() {
		const uint32_t capacity = hash_table_size_primes[_size_class];
		static_assert(EMPTY_HASH == 0, "The zeroed allocation below relies on EMPTY_HASH being 0.");
		_slot_hashes = reinterpret_cast<uint32_t *>(heap_alloc_zeroed(sizeof(uint32_t) * capacity));
		_entries = reinterpret_cast<TKey *>(heap_realloc(_entries, sizeof(TKey) * capacity));
		_entry_to_slot = reinterpret_cast<uint32_t *>(heap_alloc(sizeof(uint32_t) * capacity));
		_slot_to_entry = reinterpret_cast<uint32_t *>(heap_realloc(_slot_to_entry, sizeof(uint32_t) * capacity));
	}

	void release_tables() {
		clear();
		if (_entries) {
			heap_free(_entries);
			heap_free(_entry_to_slot);
			heap_free(_slot_to_entry);
			heap_free(_slot_hashes);
			_entries = nullptr;
			_slot_to_entry = nullptr;
			_entry_to_slot = nullptr;
			_slot_hashes = nullptr;
		}
	}

	// Moves to a new table size and re-places every entry. Needs allocated tables.
	void resize_table(uint32_t in_size_class) {
		_size_class = MAX(MIN_CAPACITY_INDEX, in_size_class);

		uint32_t *old_slot_hashes = _slot_hashes;
		uint32_t *old_entry_to_slot = _entry_to_slot;
		allocate_tables();

		for (uint32_t entry = 0; entry < _count; entry++) {
			place_in_table(old_slot_hashes[old_entry_to_slot[entry]], entry);
		}

		heap_free(old_slot_hashes);
		heap_free(old_entry_to_slot);
	}

	// Adds the key when it is new. Returns its entry, or -1 when the table is at its largest size.
	int32_t find_or_add_entry(const TKey &in_key) {
		if (unlikely(_entries == nullptr)) {
			// Memory is taken on the first insert, so an empty set costs nothing.
			allocate_tables();
		}

		uint32_t entry = 0;
		if (find_entry(in_key, entry)) {
			return entry;
		}

		if (_count + 1 > MAX_OCCUPANCY * hash_table_size_primes[_size_class]) {
			RETURN_VALUE_IF_MSG(_size_class + 1 == HASH_TABLE_SIZE_MAX, -1, "Hash table maximum capacity reached, aborting insertion.");
			resize_table(_size_class + 1);
		}

		heap_new_in_place(&_entries[_count], TKey(in_key));
		place_in_table(hash_of(in_key), _count);
		return _count++;
	}

	void copy_from(const HashSet &in_other) {
		_size_class = in_other._size_class;
		_count = in_other._count;
		if (_count == 0) {
			return;
		}

		allocate_tables();
		for (uint32_t entry = 0; entry < _count; entry++) {
			heap_new_in_place(&_entries[entry], TKey(in_other._entries[entry]));
		}
		memcpy(_entry_to_slot, in_other._entry_to_slot, sizeof(uint32_t) * _count);
		memcpy(_slot_hashes, in_other._slot_hashes, sizeof(uint32_t) * get_capacity());
		memcpy(_slot_to_entry, in_other._slot_to_entry, sizeof(uint32_t) * get_capacity());
	}

public:
	_FORCE_INLINE_ uint32_t get_capacity() const { return hash_table_size_primes[_size_class]; }
	_FORCE_INLINE_ uint32_t size() const { return _count; }

	bool is_empty() const {
		return _count == 0;
	}

	// Removes every key but keeps the memory for reuse.
	void clear() {
		if (_count == 0) {
			return;
		}

		memset(_slot_hashes, EMPTY_HASH, sizeof(uint32_t) * get_capacity());

		if constexpr (!std::is_trivially_destructible_v<TKey>) {
			for (uint32_t entry = 0; entry < _count; entry++) {
				_entries[entry].~TKey();
			}
		}
		_count = 0;
	}

	_FORCE_INLINE_ bool has(const TKey &in_key) const {
		uint32_t unused_entry = 0;
		return find_entry(in_key, unused_entry);
	}

	bool erase(const TKey &in_key) {
		uint32_t entry = 0;
		if (!find_entry(in_key, entry)) {
			return false;
		}

		// Backward shift deletion: every follower that is not at its home slot moves
		// one slot back, so the table needs no tombstones.
		const SlotMath math = slot_math();
		uint32_t slot = _entry_to_slot[entry];
		uint32_t follower = math.next_slot(slot);
		while (_slot_hashes[follower] != EMPTY_HASH && math.displacement(follower, _slot_hashes[follower]) != 0) {
			SWAP(_entry_to_slot[_slot_to_entry[slot]], _entry_to_slot[_slot_to_entry[follower]]);
			SWAP(_slot_hashes[follower], _slot_hashes[slot]);
			SWAP(_slot_to_entry[follower], _slot_to_entry[slot]);
			slot = follower;
			follower = math.next_slot(follower);
		}
		_slot_hashes[slot] = EMPTY_HASH;

		_entries[entry].~TKey();
		_count--;
		if (entry < _count) {
			// The last key fills the gap, which keeps the keys contiguous.
			heap_new_in_place(&_entries[entry], TKey(_entries[_count]));
			_entries[_count].~TKey();
			_entry_to_slot[entry] = _entry_to_slot[_count];
			_slot_to_entry[_entry_to_slot[_count]] = entry;
		}
		return true;
	}

	// Makes room for at least this many keys in one step. Call it before adding a
	// known, large number of keys to avoid repeated regrowth.
	void reserve(uint32_t in_capacity) {
		uint32_t wanted_class = _size_class;
		while (hash_table_size_primes[wanted_class] < in_capacity) {
			RETURN_IF_MSG(wanted_class + 1 == (uint32_t)HASH_TABLE_SIZE_MAX, "Hash table maximum capacity reached, reserve ignored.");
			wanted_class++;
		}

		if (wanted_class == _size_class) {
			if (in_capacity < _count) {
				PRINT_WARNING_VERBOSE("reserve() called with a capacity smaller than the current size. This is likely a mistake.");
			}
			return;
		}

		if (_entries == nullptr) {
			_size_class = wanted_class; // Nothing is allocated yet. The first insert uses the new size.
			return;
		}
		resize_table(wanted_class);
	}

	// Walks the keys in entry order. An iterator past either end is the same as end().
	struct Iterator {
		_FORCE_INLINE_ const TKey &operator*() const { return _keys[_index]; }
		_FORCE_INLINE_ const TKey *operator->() const { return &_keys[_index]; }

		_FORCE_INLINE_ Iterator &operator++() {
			_index++;
			if (_index >= (int32_t)_key_count) {
				become_end();
			}
			return *this;
		}
		_FORCE_INLINE_ Iterator &operator--() {
			_index--;
			if (_index < 0) {
				become_end();
			}
			return *this;
		}

		_FORCE_INLINE_ bool operator==(const Iterator &in_other) const { return _keys == in_other._keys && _index == in_other._index; }
		_FORCE_INLINE_ bool operator!=(const Iterator &in_other) const { return !(*this == in_other); }

		_FORCE_INLINE_ explicit operator bool() const { return _keys != nullptr; }

		_FORCE_INLINE_ Iterator(const TKey *in_keys, uint32_t in_key_count, int32_t in_index = -1) :
				_keys(in_keys), _key_count(in_key_count), _index(in_index) {}
		_FORCE_INLINE_ Iterator() {}

	private:
		const TKey *_keys = nullptr;
		uint32_t _key_count = 0;
		int32_t _index = -1;

		_FORCE_INLINE_ void become_end() {
			_index = -1;
			_keys = nullptr;
			_key_count = 0;
		}
	};

	_FORCE_INLINE_ Iterator begin() const _LIFETIME_BOUND_ {
		return _count ? Iterator(_entries, _count, 0) : Iterator();
	}
	_FORCE_INLINE_ Iterator end() const _LIFETIME_BOUND_ {
		return Iterator();
	}
	_FORCE_INLINE_ Iterator last() const _LIFETIME_BOUND_ {
		return _count ? Iterator(_entries, _count, _count - 1) : Iterator();
	}

	_FORCE_INLINE_ Iterator find(const TKey &in_key) const _LIFETIME_BOUND_ {
		uint32_t entry = 0;
		return find_entry(in_key, entry) ? Iterator(_entries, _count, entry) : end();
	}

	_FORCE_INLINE_ void remove(const Iterator &in_iterator) {
		if (in_iterator) {
			erase(*in_iterator);
		}
	}

	// Returns an iterator at the key. It is end() when the set could not grow.
	Iterator insert(const TKey &in_key) _LIFETIME_BOUND_ {
		const int32_t entry = find_or_add_entry(in_key);
		return entry < 0 ? end() : Iterator(_entries, _count, entry);
	}

	explicit HashSet(const HashSet &in_other) {
		copy_from(in_other);
	}

	HashSet(HashSet &&in_other) {
		swap_tables(in_other);
	}

	void operator=(const HashSet &in_other) {
		if (this == &in_other) {
			return;
		}
		release_tables();
		copy_from(in_other);
	}

	void operator=(HashSet &&in_other) {
		if (this != &in_other) {
			swap_tables(in_other);
		}
	}

	bool operator==(const HashSet &in_other) const {
		if (_count != in_other._count) {
			return false;
		}
		for (uint32_t entry = 0; entry < _count; entry++) {
			if (!in_other.has(_entries[entry])) {
				return false;
			}
		}
		return true;
	}
	bool operator!=(const HashSet &in_other) const {
		return !(*this == in_other);
	}

	explicit HashSet(uint32_t in_initial_capacity) {
		reserve(in_initial_capacity);
	}
	HashSet() {
		_size_class = MIN_CAPACITY_INDEX;
	}
	HashSet(std::initializer_list<TKey> in_keys) {
		reserve(in_keys.size());
		for (const TKey &key : in_keys) {
			insert(key);
		}
	}

	// Removes every key and gives the memory back.
	void reset() {
		release_tables();
		_size_class = MIN_CAPACITY_INDEX;
	}

	~HashSet() {
		release_tables();
	}

private:
	// Exchanges all state with another set. A moved-from set has no tables, which is a valid empty set.
	void swap_tables(HashSet &io_other) {
		SWAP(_entries, io_other._entries);
		SWAP(_slot_to_entry, io_other._slot_to_entry);
		SWAP(_entry_to_slot, io_other._entry_to_slot);
		SWAP(_slot_hashes, io_other._slot_hashes);
		SWAP(_size_class, io_other._size_class);
		SWAP(_count, io_other._count);
	}
};
