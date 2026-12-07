/**************************************************************************/
/*  rts_selection_set.h                                                   */

#pragma once

#include "core/containers/local_vector.h"
#include "core/containers/span.h"
#include "core/object/object_id.h"
#include "core/string/string_name.h"

// The units the player has picked, in the order they were picked, plus ten control groups. It holds ids and never the
// units, so a freed unit is dropped by prune() and nothing here points at freed memory.
class RtsSelectionSet {
public:
	static constexpr int GROUP_COUNT = 10;

private:
	LocalVector<ObjectID> ids;
	LocalVector<ObjectID> groups[GROUP_COUNT];

	static bool is_group(int in_group_arg) { return in_group_arg >= 0 && in_group_arg < GROUP_COUNT; }

public:
	// A null id is ignored. A repeat is ignored, so the set never holds an id twice.
	void add(ObjectID in_id_arg) {
		if (in_id_arg.is_valid() && !ids.has(in_id_arg)) {
			ids.push_back(in_id_arg);
		}
	}

	void replace(Span<ObjectID> in_ids) {
		ids.clear();
		for (const ObjectID &id : in_ids) {
			add(id);
		}
	}

	void remove(ObjectID in_id_arg) { ids.erase(in_id_arg); }

	// A held key adds a unit that is not picked and removes one that is.
	void toggle(ObjectID in_id_arg) {
		if (has(in_id_arg)) {
			remove(in_id_arg);
		} else {
			add(in_id_arg);
		}
	}

	void clear() { ids.clear(); }

	// Drops every id the caller says is gone, such as a unit that died or was freed.
	template <typename IsAlive>
	void prune(IsAlive &&in_is_alive) {
		for (uint32_t i = ids.size(); i > 0; i--) {
			if (!in_is_alive(ids[i - 1])) {
				ids.remove_at(i - 1);
			}
		}
	}

	// Keeps only the ids whose type name is the type of the first one picked. That is how a double click picks every
	// unit of a kind among the units on screen.
	template <typename GetType>
	void keep_first_type(GetType &&in_get_type) {
		if (ids.is_empty()) {
			return;
		}
		const StringName type = in_get_type(ids[0]);
		for (uint32_t i = ids.size(); i > 1; i--) {
			if (in_get_type(ids[i - 1]) != type) {
				ids.remove_at(i - 1);
			}
		}
	}

	bool has(ObjectID in_id_arg) const { return ids.has(in_id_arg); }
	bool is_empty() const { return ids.is_empty(); }
	int size() const { return ids.size(); }
	Span<ObjectID> get_ids() const { return ids.span(); }

	// A group is a copy. Picking other units later leaves it as it was.
	void assign_group(int in_group_arg) {
		if (is_group(in_group_arg)) {
			groups[in_group_arg] = ids;
		}
	}

	bool has_group(int in_group_arg) const { return is_group(in_group_arg) && !groups[in_group_arg].is_empty(); }

	// An empty or unknown group changes nothing.
	void recall_group(int in_group_arg) {
		if (has_group(in_group_arg)) {
			ids = groups[in_group_arg];
		}
	}

	// Removes a unit from every group when it is gone, so recalling never brings back a dead id.
	void forget(ObjectID in_id_arg) {
		remove(in_id_arg);
		for (LocalVector<ObjectID> &group : groups) {
			group.erase(in_id_arg);
		}
	}
};
