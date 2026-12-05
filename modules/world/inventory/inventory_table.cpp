/**************************************************************************/
/*  inventory_table.cpp                                                   */

#include "inventory_table.h"

#include "core/math/math_funcs.h"

void InventoryTable::_queue_slot(int p_slot) {
	Change change;
	change.kind = CHANGE_SLOT;
	change.slot = p_slot;
	changes.push_back(change);
}

void InventoryTable::_queue(ChangeKind p_kind, const StringName &p_item, int p_count) {
	Change change;
	change.kind = p_kind;
	change.item = p_item;
	change.count = p_count;
	changes.push_back(change);
}

// Summed again after every change. The slot count is capped, and a sum cannot drift like a running total.
void InventoryTable::_recompute_weight() {
	weight = 0.0f;
	for (const Slot &slot : slots) {
		weight += float(slot.count) * slot.rules.unit_weight;
	}
}

void InventoryTable::resize(int p_size) {
	const int size = CLAMP(p_size, 1, MAX_SLOTS);
	for (int i = size; i < int(slots.size()); i++) {
		if (!slots[i].is_empty()) {
			_queue(CHANGE_REMOVED, slots[i].item, slots[i].count);
		}
	}
	slots.resize(size);
	_recompute_weight();
}

int InventoryTable::get_count(const StringName &p_item) const {
	int64_t total = 0;
	for (const Slot &slot : slots) {
		if (!slot.is_empty() && slot.item == p_item) {
			total += slot.count;
		}
	}
	return int(MIN(total, int64_t(INT32_MAX)));
}

int InventoryTable::get_room_for(const StringName &p_item, const ItemRules &p_rules) const {
	const int stack = MAX(p_rules.max_stack, 1);
	int64_t room = 0;
	for (const Slot &slot : slots) {
		if (slot.is_empty()) {
			room += stack;
		} else if (slot.item == p_item) {
			room += MAX(slot.rules.max_stack - slot.count, 0);
		}
	}
	if (max_weight > 0.0f && p_rules.unit_weight > 0.0f) {
		// The small bias keeps three 0.1 items inside a limit of 0.3, which a float sum would miss.
		const float units = MIN((max_weight - weight) / p_rules.unit_weight + 0.0001f, 2.0e9f);
		room = MIN(room, int64_t(MAX(Math::floor(units), 0.0f)));
	}
	return int(MIN(room, int64_t(INT32_MAX)));
}

void InventoryTable::add(const StringName &p_item, int p_count, const ItemRules &p_rules) {
	if (p_item.is_empty() || p_count <= 0) {
		return;
	}
	ItemRules rules;
	rules.max_stack = MAX(p_rules.max_stack, 1);
	rules.unit_weight = MAX(p_rules.unit_weight, 0.0f);

	const int added = MIN(p_count, get_room_for(p_item, rules));
	int left = added;
	for (int i = 0; i < int(slots.size()) && left > 0; i++) {
		Slot &slot = slots[i];
		if (!slot.is_empty() && slot.item == p_item) {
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
			slot.item = p_item;
			slot.count = MIN(left, rules.max_stack);
			slot.rules = rules;
			left -= slot.count;
			_queue_slot(i);
		}
	}
	_recompute_weight();
	if (added > 0) {
		_queue(CHANGE_ADDED, p_item, added);
	}
	if (added < p_count) {
		_queue(CHANGE_REJECTED, p_item, p_count - added);
	}
}

void InventoryTable::remove(const StringName &p_item, int p_count) {
	if (p_item.is_empty() || p_count <= 0) {
		return;
	}
	int left = p_count;
	for (int i = int(slots.size()) - 1; i >= 0 && left > 0; i--) {
		Slot &slot = slots[i];
		if (!slot.is_empty() && slot.item == p_item) {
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
	if (left < p_count) {
		_queue(CHANGE_REMOVED, p_item, p_count - left);
	}
}

void InventoryTable::move(int p_from, int p_to) {
	if (!_is_slot(p_from) || !_is_slot(p_to) || p_from == p_to || slots[p_from].is_empty()) {
		return;
	}
	Slot &from = slots[p_from];
	Slot &to = slots[p_to];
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
	_queue_slot(p_from);
	_queue_slot(p_to);
}

void InventoryTable::split(int p_from, int p_to, int p_count) {
	if (!_is_slot(p_from) || !_is_slot(p_to) || p_from == p_to) {
		return;
	}
	Slot &from = slots[p_from];
	Slot &to = slots[p_to];
	if (from.is_empty() || !to.is_empty() || p_count <= 0 || p_count >= from.count) {
		return;
	}
	to.item = from.item;
	to.rules = from.rules;
	to.count = p_count;
	from.count -= p_count;
	_queue_slot(p_from);
	_queue_slot(p_to);
}

void InventoryTable::place(int p_slot, const StringName &p_item, int p_count, const ItemRules &p_rules) {
	if (!_is_slot(p_slot)) {
		return;
	}
	Slot slot;
	if (!p_item.is_empty() && p_count > 0) {
		slot.item = p_item;
		slot.rules.max_stack = MAX(p_rules.max_stack, 1);
		slot.rules.unit_weight = MAX(p_rules.unit_weight, 0.0f);
		slot.count = MIN(p_count, slot.rules.max_stack);
	}
	slots[p_slot] = slot;
	_recompute_weight();
	_queue_slot(p_slot);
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
