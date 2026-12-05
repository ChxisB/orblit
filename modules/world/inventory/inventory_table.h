/**************************************************************************/
/*  inventory_table.h                                                     */

#pragma once

#include "core/containers/local_vector.h"
#include "core/string/string_name.h"

// What a slot needs to know about an item, copied in when the item is placed: how many fit in one stack and
// how much one weighs. A slot keeps its copy, so removing and moving need no lookup.
struct ItemRules {
	int max_stack = 1;
	float unit_weight = 0.0f;
};

// The slots of one inventory and the rules for filling them. It knows nothing about resources or signals.
// Changes are queued, and the owner turns them into signals.
class InventoryTable {
public:
	static constexpr int MAX_SLOTS = 4096;

	struct Slot {
		StringName item;
		int count = 0;
		ItemRules rules;

		[[nodiscard]] bool is_empty() const { return count <= 0; }
	};

	enum ChangeKind {
		CHANGE_SLOT,
		CHANGE_ADDED,
		CHANGE_REMOVED,
		CHANGE_REJECTED,
	};

	// CHANGE_SLOT names the slot. The other kinds name the item and how many.
	struct Change {
		ChangeKind kind = CHANGE_SLOT;
		int slot = -1;
		StringName item;
		int count = 0;
	};

private:
	LocalVector<Slot> slots;
	LocalVector<Change> changes;
	float max_weight = 0.0f;
	float weight = 0.0f;

	void _queue_slot(int in_slot);
	void _queue(ChangeKind in_kind, const StringName &in_item, int in_count);
	void _recompute_weight();
	[[nodiscard]] bool _is_slot(int in_slot) const { return in_slot >= 0 && in_slot < int(slots.size()); }

public:
	// Shrinking drops the slots past the new size and queues CHANGE_REMOVED for what they held.
	void resize(int in_size_arg);
	[[nodiscard]] int get_size() const { return slots.size(); }
	[[nodiscard]] const Slot &get_slot(int in_slot) const { return slots[in_slot]; }

	// Zero means no limit. Lowering it never takes items away.
	void set_max_weight(float in_max_weight) { max_weight = MAX(in_max_weight, 0.0f); }
	[[nodiscard]] float get_max_weight() const { return max_weight; }
	[[nodiscard]] float get_weight() const { return weight; }

	[[nodiscard]] int get_count(const StringName &in_item) const;
	// How many of the item fit now, counting free stack space, empty slots and the weight limit.
	[[nodiscard]] int get_room_for(const StringName &in_item, const ItemRules &in_rules) const;

	// Adds what fits and queues CHANGE_REJECTED for the rest.
	void add(const StringName &in_item, int in_count, const ItemRules &in_rules);
	// Takes from the last stack first. Taking more than is held takes all of it.
	void remove(const StringName &in_item, int in_count);
	// Merges into a stack of the same item, or swaps. A full stack of the same item stays as it is.
	void move(int in_from, int in_to);
	// Puts in_count of a stack into an empty slot.
	void split(int in_from, int in_to, int in_count);
	// Writes a slot as it is, for loading. It ignores the weight limit and cuts the count to the stack size.
	void place(int in_slot, const StringName &in_item, int in_count, const ItemRules &in_rules);
	void clear();

	[[nodiscard]] const LocalVector<Change> &get_changes() const { return changes; }
	void clear_changes() { changes.clear(); }
};
