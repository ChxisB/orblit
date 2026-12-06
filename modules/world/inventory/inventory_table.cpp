/**************************************************************************/
/*  inventory_table.cpp                                                   */

#include "inventory_table.h"

#include "core/math/math_funcs.h"

void InventoryTable::_queue_slot(int in_slot) {
	Change change;
	change.kind = CHANGE_SLOT;
	change.slot = in_slot;
	changes.push_back(change);
}

void InventoryTable::_queue(ChangeKind in_kind, const StringName &in_item, int in_count) {
	Change change;
	change.kind = in_kind;
	change.item = in_item;
	change.count = in_count;
	changes.push_back(change);
}

// Summed again after every change. The slot count is capped, and a sum cannot drift like a running total.
void InventoryTable::_recompute_weight() {
	weight = 0.0f;
	for (const Slot &slot : slots) {
		weight += float(slot.count) * slot.rules.unit_weight;
	}
}

void InventoryTable::resize(int in_size_arg) {
	const int size = CLAMP(in_size_arg, 1, MAX_SLOTS);
	for (int i = size; i < int(slots.size()); i++) {
		if (!slots[i].is_empty()) {
			_queue(CHANGE_REMOVED, slots[i].item, slots[i].count);
		}
	}
	slots.resize(size);
	_recompute_weight();
}

int InventoryTable::get_count(const StringName &in_item) const {
	int64_t total = 0;
	for (const Slot &slot : slots) {
		if (!slot.is_empty() && slot.item == in_item) {
			total += slot.count;
		}
	}
	return int(MIN(total, int64_t(INT32_MAX)));
}

int InventoryTable::get_room_for(const StringName &in_item, const ItemRules &in_rules) const {
	const int stack = MAX(in_rules.max_stack, 1);
	int64_t room = 0;
	for (const Slot &slot : slots) {
		if (slot.is_empty()) {
			room += stack;
		} else if (slot.item == in_item) {
			room += MAX(slot.rules.max_stack - slot.count, 0);
		}
	}
	if (max_weight > 0.0f && in_rules.unit_weight > 0.0f) {
		// The small bias keeps three 0.1 items inside a limit of 0.3, which a float sum would miss.
		const float units = MIN((max_weight - weight) / in_rules.unit_weight + 0.0001f, 2.0e9f);
		room = MIN(room, int64_t(MAX(Math::floor(units), 0.0f)));
	}
	return int(MIN(room, int64_t(INT32_MAX)));
}

void InventoryTable::add(const StringName &in_item, int in_count, const ItemRules &in_rules) {
	if (in_item.is_empty() || in_count <= 0) {
		return;
	}
	ItemRules rules;
	rules.max_stack = MAX(in_rules.max_stack, 1);
	rules.unit_weight = MAX(in_rules.unit_weight, 0.0f);

	const int added = MIN(in_count, get_room_for(in_item, rules));
	int left = added;
	for (int i = 0; i < int(slots.size()) && left > 0; i++) {
		Slot &slot = slots[i];
		if (!slot.is_empty() && slot.item == in_item) {
			const int take = MIN(left, slot.rules.max_stack - slot.count);
			if (take > 0) {
				slot.count += take;
				left -= take;
				_queue_slot(i);
			}
		}
	}
	for (int i = 0; i < int(slots.size()) && left > 0; i++) {
		Slot &slot = slots[i];
		if (slot.is_empty()) {
			slot.item = in_item;
			slot.count = MIN(left, rules.max_stack);
			slot.rules = rules;
			left -= slot.count;
			_queue_slot(i);
		}
	}
	_recompute_weight();
	if (added > 0) {
		_queue(CHANGE_ADDED, in_item, added);
	}
	if (added < in_count) {
		_queue(CHANGE_REJECTED, in_item, in_count - added);
	}
}

void InventoryTable::remove(const StringName &in_item, int in_count) {
	if (in_item.is_empty() || in_count <= 0) {
		return;
	}
	int left = in_count;
	for (int i = int(slots.size()) - 1; i >= 0 && left > 0; i--) {
		Slot &slot = slots[i];
		if (!slot.is_empty() && slot.item == in_item) {
			const int take = MIN(left, slot.count);
			slot.count -= take;
			left -= take;
			if (slot.is_empty()) {
				slot = Slot();
			}
			_queue_slot(i);
		}
	}
	_recompute_weight();
	if (left < in_count) {
		_queue(CHANGE_REMOVED, in_item, in_count - left);
	}
}

void InventoryTable::move(int in_from, int in_to) {
	if (!_is_slot(in_from) || !_is_slot(in_to) || in_from == in_to || slots[in_from].is_empty()) {
		return;
	}
	Slot &from = slots[in_from];
	Slot &to = slots[in_to];
	if (!to.is_empty() && to.item == from.item) {
		const int take = MIN(from.count, to.rules.max_stack - to.count);
		if (take <= 0) {
			return;
		}
		to.count += take;
		from.count -= take;
		if (from.is_empty()) {
			from = Slot();
		}
	} else {
		SWAP(from, to);
	}
	_queue_slot(in_from);
	_queue_slot(in_to);
}

void InventoryTable::split(int in_from, int in_to, int in_count) {
	if (!_is_slot(in_from) || !_is_slot(in_to) || in_from == in_to) {
		return;
	}
	Slot &from = slots[in_from];
	Slot &to = slots[in_to];
	if (from.is_empty() || !to.is_empty() || in_count <= 0 || in_count >= from.count) {
		return;
	}
	to.item = from.item;
	to.rules = from.rules;
	to.count = in_count;
	from.count -= in_count;
	_queue_slot(in_from);
	_queue_slot(in_to);
}

void InventoryTable::place(int in_slot, const StringName &in_item, int in_count, const ItemRules &in_rules) {
	if (!_is_slot(in_slot)) {
		return;
	}
	Slot slot;
	if (!in_item.is_empty() && in_count > 0) {
		slot.item = in_item;
		slot.rules.max_stack = MAX(in_rules.max_stack, 1);
		slot.rules.unit_weight = MAX(in_rules.unit_weight, 0.0f);
		slot.count = MIN(in_count, slot.rules.max_stack);
	}
	slots[in_slot] = slot;
	_recompute_weight();
	_queue_slot(in_slot);
}

void InventoryTable::clear() {
	for (int i = 0; i < int(slots.size()); i++) {
		if (!slots[i].is_empty()) {
			slots[i] = Slot();
			_queue_slot(i);
		}
	}
	weight = 0.0f;
}
