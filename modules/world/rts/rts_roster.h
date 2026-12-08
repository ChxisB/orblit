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
		Iterator(const ObjectID *in_at, const ObjectID *in_end_arg) :
				at(in_at), end(in_end_arg) {
			_skip_holes();
		}
		const ObjectID &operator*() const { return *at; }
		Iterator &operator++() {
			++at;
			_skip_holes();
			return *this;
		}
		bool operator!=(const Iterator &in_other) const { return at != in_other.at; }
	};

	[[nodiscard]] int size() const { return int(places.size()); }
	[[nodiscard]] bool has(const ObjectID &in_id_arg) const { return places.has(in_id_arg); }

	// False for an id that is null or already in the roster.
	bool add(const ObjectID &in_id_arg) {
		if (in_id_arg.is_null() || places.has(in_id_arg)) {
			return false;
		}
		places[in_id_arg] = order.size();
		order.push_back(in_id_arg);
		return true;
	}

	// False for an id that is not in the roster.
	bool remove(const ObjectID &in_id_arg) {
		const uint32_t *place = places.getptr(in_id_arg);
		if (place == nullptr) {
			return false;
		}
		order[*place] = ObjectID();
		places.erase(in_id_arg);
		if (order.size() > 2 * uint32_t(places.size()) + 16) {
			_pack();
		}
		return true;
	}

	[[nodiscard]] Iterator begin() const { return Iterator(order.ptr(), order.ptr() + order.size()); }
	[[nodiscard]] Iterator end() const { return Iterator(order.ptr() + order.size(), order.ptr() + order.size()); }
};
