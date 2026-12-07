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

	static bool is_group(int p_group) { return p_group >= 0 && p_group < GROUP_COUNT; }

public:
	// A null id is ignored. A repeat is ignored, so the set never holds an id twice.
	void add(ObjectID p_id) {
		if (p_id.is_valid() && !ids.has(p_id)) {
			ids.push_back(p_id);
		}
	}

	void replace(Span<ObjectID> p_ids) {
		ids.clear();
		for (const ObjectID &id : p_ids) {
			add(id);
		}
	}

	void remove(ObjectID p_id) { ids.erase(p_id); }

	// A held key adds a unit that is not picked and removes one that is.
	void toggle(ObjectID p_id) {
		if (has(p_id)) {
			remove(p_id);
		} else {
			add(p_id);
		}
	}

	void clear() { ids.clear(); }

	// Drops every id the caller says is gone, such as a unit that died or was freed.
	template <typename IsAlive>
	void prune(IsAlive &&p_is_alive) {
		for (uint32_t i = ids.size(); i > 0; i--) {
			if (!p_is_alive(ids[i - 1])) {
				ids.remove_at(i - 1);
			}
		}
	}

	// Keeps only the ids whose type name is the type of the first one picked. That is how a double click picks every
	// unit of a kind among the units on screen.
	template <typename GetType>
	void keep_first_type(GetType &&p_get_type) {
		if (ids.is_empty()) {
			return;
		}
		const StringName type = p_get_type(ids[0]);
		for (uint32_t i = ids.size(); i > 1; i--) {
			if (p_get_type(ids[i - 1]) != type) {
				ids.remove_at(i - 1);
			}
		}
	}

	bool has(ObjectID p_id) const { return ids.has(p_id); }
	bool is_empty() const { return ids.is_empty(); }
	int size() const { return ids.size(); }
	Span<ObjectID> get_ids() const { return ids.span(); }

	// A group is a copy. Picking other units later leaves it as it was.
	void assign_group(int p_group) {
		if (is_group(p_group)) {
			groups[p_group] = ids;
		}
	}

	bool has_group(int p_group) const { return is_group(p_group) && !groups[p_group].is_empty(); }

	// An empty or unknown group changes nothing.
	void recall_group(int p_group) {
		if (has_group(p_group)) {
			ids = groups[p_group];
		}
	}

	// Removes a unit from every group when it is gone, so recalling never brings back a dead id.
	void forget(ObjectID p_id) {
		remove(p_id);
		for (LocalVector<ObjectID> &group : groups) {
			group.erase(p_id);
		}
	}
};
