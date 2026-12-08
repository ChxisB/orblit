/**************************************************************************/
/*  rts_roster.h                                                          */

#pragma once

#include "core/containers/hash_map.h"
#include "core/containers/local_vector.h"
#include "core/object/object_id.h"

// The units of one team, in the order they joined. Adding, removing and asking are constant time, so a crowd of
// thousands can come and go without a scan. A removal leaves a hole that iteration skips, and the holes are packed
// out once they are half of the list. Do not add or remove while walking the roster.
class RtsRoster final {
	LocalVector<ObjectID> order;
	HashMap<ObjectID, uint32_t> places;

	void _pack() {
		LocalVector<ObjectID> packed;
		packed.reserve(places.size());
		for (const ObjectID &id : order) {
			if (id.is_valid()) {
				places[id] = packed.size();
				packed.push_back(id);
			}
		}
		order = std::move(packed);
	}

public:
	class Iterator {
		const ObjectID *at;
		const ObjectID *end;

		void _skip_holes() {
			while (at != end && at->is_null()) {
				++at;
			}
		}

	public:
		Iterator(const ObjectID *p_at, const ObjectID *p_end) :
				at(p_at), end(p_end) {
			_skip_holes();
		}
		const ObjectID &operator*() const { return *at; }
		Iterator &operator++() {
			++at;
			_skip_holes();
			return *this;
		}
		bool operator!=(const Iterator &p_other) const { return at != p_other.at; }
	};

	[[nodiscard]] int size() const { return int(places.size()); }
	[[nodiscard]] bool has(const ObjectID &p_id) const { return places.has(p_id); }

	// False for an id that is null or already in the roster.
	bool add(const ObjectID &p_id) {
		if (p_id.is_null() || places.has(p_id)) {
			return false;
		}
		places[p_id] = order.size();
		order.push_back(p_id);
		return true;
	}

	// False for an id that is not in the roster.
	bool remove(const ObjectID &p_id) {
		const uint32_t *place = places.getptr(p_id);
		if (place == nullptr) {
			return false;
		}
		order[*place] = ObjectID();
		places.erase(p_id);
		if (order.size() > 2 * uint32_t(places.size()) + 16) {
			_pack();
		}
		return true;
	}

	[[nodiscard]] Iterator begin() const { return Iterator(order.ptr(), order.ptr() + order.size()); }
	[[nodiscard]] Iterator end() const { return Iterator(order.ptr() + order.size(), order.ptr() + order.size()); }
};
