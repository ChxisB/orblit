/**************************************************************************/
/*  attribute_table.cpp                                                   */

#include "attribute_table.h"

float AttributeTable::_compute_value(const Slot &in_slot) {
	float flat = 0.0f;
	float percent = 0.0f;
	const Modifier *forced = nullptr;
	for (const Modifier &modifier : in_slot.modifiers) {
		switch (modifier.kind) {
			case MODIFIER_FLAT: {
				flat += modifier.amount;
			} break;
			case MODIFIER_PERCENT: {
				percent += modifier.amount;
			} break;
			case MODIFIER_SET: {
				// The newest set modifier wins, because modifiers keep the order they were added in.
				forced = &modifier;
			} break;
		}
	}
	const float raw = forced != nullptr ? forced->amount : (in_slot.spec.base + flat) * MAX(1.0f + percent, 0.0f);
	return CLAMP(raw, in_slot.spec.minimum, in_slot.spec.maximum);
}

int AttributeTable::add(const Spec &in_spec) {
	if (in_spec.name == StringName() || index.has(in_spec.name) || in_spec.minimum > in_spec.maximum) {
		return -1;
	}
	Slot slot;
	slot.spec = in_spec;
	slot.spec.base = CLAMP(in_spec.base, in_spec.minimum, in_spec.maximum);
	slot.value = slot.spec.base;
	slot.current = slot.value;
	const int attribute = int(slots.size());
	index.insert(in_spec.name, attribute);
	slots.push_back(std::move(slot));
	return attribute;
}

void AttributeTable::clear() {
	slots.clear();
	index.clear();
	changes.clear();
}

int AttributeTable::find(const StringName &in_name_arg) const {
	const HashMap<StringName, int>::ConstIterator found = index.find(in_name_arg);
	return found ? found->value : -1;
}

float AttributeTable::get_current(int in_attribute) const {
	const Slot &slot = slots[in_attribute];
	return slot.spec.is_pool ? slot.current : slot.value;
}

bool AttributeTable::has_modifier(int in_attribute, const StringName &in_source, ModifierKind in_kind) const {
	for (const Modifier &modifier : slots[in_attribute].modifiers) {
		if (modifier.source == in_source && modifier.kind == in_kind) {
			return true;
		}
	}
	return false;
}

bool AttributeTable::needs_tick() const {
	for (const Slot &slot : slots) {
		if (slot.spec.is_pool) {
			const bool filling = slot.spec.regeneration > 0.0f && slot.current < slot.value;
			const bool draining = slot.spec.regeneration < 0.0f && slot.current > slot.spec.minimum;
			if (filling || draining) {
				return true;
			}
		}
		for (const Modifier &modifier : slot.modifiers) {
			if (modifier.timed) {
				return true;
			}
		}
	}
	return false;
}

void AttributeTable::_move_current(int in_attribute, float in_target) {
	Slot &slot = slots[in_attribute];
	const float next = CLAMP(in_target, slot.spec.minimum, slot.value);
	if (next == slot.current) {
		return;
	}
	const float previous = slot.current;
	slot.current = next;
	changes.push_back({ CHANGE_CURRENT, in_attribute, previous, next });
	if (next <= slot.spec.minimum && previous > slot.spec.minimum) {
		changes.push_back({ CHANGE_DEPLETED, in_attribute, previous, next });
	}
}

void AttributeTable::_recompute(int in_attribute) {
	Slot &slot = slots[in_attribute];
	const float previous = slot.value;
	slot.value = _compute_value(slot);
	if (slot.value != previous) {
		changes.push_back({ CHANGE_VALUE, in_attribute, previous, slot.value });
	}
	if (slot.spec.is_pool) {
		_move_current(in_attribute, slot.current);
	}
}

void AttributeTable::set_base(int in_attribute, float in_base) {
	Slot &slot = slots[in_attribute];
	slot.spec.base = CLAMP(in_base, slot.spec.minimum, slot.spec.maximum);
	_recompute(in_attribute);
}

void AttributeTable::set_current(int in_attribute, float in_current) {
	if (slots[in_attribute].spec.is_pool) {
		_move_current(in_attribute, in_current);
	}
}

void AttributeTable::add_modifier(int in_attribute, const Modifier &in_modifier) {
	LocalVector<Modifier> &modifiers = slots[in_attribute].modifiers;
	for (Modifier &modifier : modifiers) {
		if (modifier.source == in_modifier.source && modifier.kind == in_modifier.kind) {
			modifier = in_modifier;
			_recompute(in_attribute);
			return;
		}
	}
	modifiers.push_back(in_modifier);
	_recompute(in_attribute);
}

void AttributeTable::remove_source(const StringName &in_source) {
	for (int attribute = 0; attribute < int(slots.size()); attribute++) {
		LocalVector<Modifier> &modifiers = slots[attribute].modifiers;
		const uint32_t before = modifiers.size();
		// Erasing keeps the order, which the newest-set-wins rule relies on.
		for (uint32_t i = modifiers.size(); i > 0; i--) {
			if (modifiers[i - 1].source == in_source) {
				modifiers.remove_at(i - 1);
			}
		}
		if (modifiers.size() != before) {
			_recompute(attribute);
		}
	}
}

void AttributeTable::_expire(Slot &in_slot, double in_delta_arg) {
	for (uint32_t i = in_slot.modifiers.size(); i > 0; i--) {
		Modifier &modifier = in_slot.modifiers[i - 1];
		if (!modifier.timed) {
			continue;
		}
		modifier.remaining -= float(in_delta_arg);
		if (modifier.remaining <= 0.0f) {
			in_slot.modifiers.remove_at(i - 1);
		}
	}
}

void AttributeTable::tick(double in_delta_arg) {
	for (int attribute = 0; attribute < int(slots.size()); attribute++) {
		Slot &slot = slots[attribute];
		const uint32_t before = slot.modifiers.size();
		_expire(slot, in_delta_arg);
		if (slot.modifiers.size() != before) {
			_recompute(attribute);
		}
		if (slot.spec.is_pool && slot.spec.regeneration != 0.0f) {
			_move_current(attribute, slot.current + slot.spec.regeneration * float(in_delta_arg));
		}
	}
}
