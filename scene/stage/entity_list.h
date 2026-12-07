/**************************************************************************/
/*  entity_list.h                                                         */

#pragma once

#include "core/containers/a_hash_map.h"
#include "core/containers/sort_array.h"
#include "core/containers/vector.h"

class Entity;

// The entities of one group or one process list. Adding, removing and asking take constant time, so a stage can hold
// millions of entities without a scan. A removal leaves a null hole in its slot, and the holes are packed out once
// they outnumber the members. Order is made on demand. Entities that joined since the last sort are sorted alone and
// then merged into the sorted head, so a spawn costs a merge and not a full sort. A snapshot of the slots is a cheap
// copy that later changes do not disturb.
class EntityList final {
	Vector<Entity *> slots;
	AHashMap<Entity *, uint32_t> places;
	// Slots before this index are in order. The rest joined after the last sort.
	uint32_t sorted_end = 0;

	void _index_from(uint32_t in_from) {
		for (uint32_t i = in_from; i < slots.size(); i++) {
			places[slots[i]] = i;
		}
	}

	// Moves the live slots from in_from on to the front of that range and cuts the holes off the end. The places of
	// the moved slots are stale until _index_from covers them.
	void _pack_from(uint32_t in_from) {
		Entity **write = slots.ptrw();
		uint32_t kept = in_from;
		for (uint32_t i = in_from; i < slots.size(); i++) {
			if (write[i] != nullptr) {
				write[kept++] = write[i];
			}
		}
		slots.resize(kept);
	}

	// Packs out every hole, keeping the order. Places are stale afterwards.
	void _pack() {
		uint32_t live_head = 0;
		for (uint32_t i = 0; i < sorted_end; i++) {
			live_head += slots[i] != nullptr ? 1 : 0;
		}
		_pack_from(0);
		sorted_end = live_head;
	}

	void _compact() {
		_pack();
		_index_from(0);
	}

	// True when the first of the tail does not come before the last live entity of the head.
	template <typename Compare>
	bool _tail_follows_head(uint32_t in_head_end) const {
		for (uint32_t i = in_head_end; i > 0; i--) {
			if (slots[i - 1] != nullptr) {
				return !Compare()(slots[in_head_end], slots[i - 1]);
			}
		}
		return true;
	}

	// Merges the sorted ranges [0, in_middle) and [in_middle, size) into one. No hole may be left in either.
	template <typename Compare>
	void _merge(uint32_t in_middle) {
		Vector<Entity *> merged;
		merged.resize(slots.size());
		Entity **out = merged.ptrw();
		Entity *const *in = slots.ptr();
		const Compare less;
		uint32_t left = 0;
		uint32_t right = in_middle;
		uint32_t at = 0;
		while (left < in_middle && right < slots.size()) {
			out[at++] = less(in[right], in[left]) ? in[right++] : in[left++];
		}
		while (left < in_middle) {
			out[at++] = in[left++];
		}
		while (right < slots.size()) {
			out[at++] = in[right++];
		}
		slots = merged;
	}

public:
	[[nodiscard]] int size() const { return int(places.size()); }
	[[nodiscard]] bool is_empty() const { return places.is_empty(); }
	[[nodiscard]] bool has(Entity *in_entity) const { return places.has(in_entity); }

	// False for an entity that is already in the list.
	bool add(Entity *in_entity) {
		if (places.has(in_entity)) {
			return false;
		}
		places[in_entity] = slots.size();
		slots.push_back(in_entity);
		return true;
	}

	// False for an entity that is not in the list.
	bool remove(Entity *in_entity) {
		const uint32_t *place = places.getptr(in_entity);
		if (place == nullptr) {
			return false;
		}
		slots.write[*place] = nullptr;
		places.erase(in_entity);
		while (!slots.is_empty() && slots[slots.size() - 1] == nullptr) {
			slots.resize(slots.size() - 1);
		}
		sorted_end = MIN(sorted_end, uint32_t(slots.size()));
		if (uint32_t(slots.size()) > 2 * places.size() + 16) {
			_compact();
		}
		return true;
	}

	// Makes the next sort start from scratch, for when members moved in the tree.
	void set_unsorted() { sorted_end = 0; }

	// Puts the slots in the order of the comparator. Holes stay where they are, so read the slots with get_slots
	// and skip the nulls.
	template <typename Compare>
	void sort() {
		const uint32_t head_end = sorted_end;
		if (head_end == slots.size()) {
			return;
		}
		_pack_from(head_end);
		SortArray<Entity *, Compare> sorter;
		sorter.sort(slots.ptrw() + head_end, int64_t(slots.size()) - head_end);
		if (head_end > 0 && uint32_t(slots.size()) > head_end && !_tail_follows_head<Compare>(head_end)) {
			_pack();
			_merge<Compare>(sorted_end);
			_index_from(0);
		} else {
			_index_from(head_end);
		}
		sorted_end = slots.size();
	}

	// The slots as they stand, with a null for each hole. Call sort first for the order.
	[[nodiscard]] const Vector<Entity *> &get_slots() const { return slots; }

	// The members in order with no holes, as a list that later changes do not disturb.
	template <typename Compare>
	[[nodiscard]] const Vector<Entity *> &get_ordered() {
		sort<Compare>();
		if (uint32_t(slots.size()) != places.size()) {
			_compact();
		}
		return slots;
	}
};
