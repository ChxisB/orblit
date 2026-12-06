/**************************************************************************/
/*  attribute_table.cpp                                                   */

#include "attribute_table.h"

float AttributeTable::_compute_value(const Slot &p_slot) {
	float flat = 0.0f;
	float percent = 0.0f;
	const Modifier *forced = nullptr;
	for (const Modifier &modifier : p_slot.modifiers) {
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
	const float raw = forced != nullptr ? forced->amount : (p_slot.spec.base + flat) * MAX(1.0f + percent, 0.0f);
	return CLAMP(raw, p_slot.spec.minimum, p_slot.spec.maximum);
}

int AttributeTable::add(const Spec &p_spec) {
	if (p_spec.name == StringName() || index.has(p_spec.name) || p_spec.minimum > p_spec.maximum) {
		return -1;
	}
	Slot slot;
	slot.spec = p_spec;
	slot.spec.base = CLAMP(p_spec.base, p_spec.minimum, p_spec.maximum);
	slot.value = slot.spec.base;
	slot.current = slot.value;
	const int attribute = int(slots.size());
	index.insert(p_spec.name, attribute);
	slots.push_back(std::move(slot));
	return attribute;
}

void AttributeTable::clear() {
	slots.clear();
	index.clear();
	changes.clear();
}

int AttributeTable::find(const StringName &p_name) const {
	const HashMap<StringName, int>::ConstIterator found = index.find(p_name);
	return found ? found->value : -1;
}

float AttributeTable::get_current(int p_attribute) const {
	const Slot &slot = slots[p_attribute];
	return slot.spec.is_pool ? slot.current : slot.value;
}

bool AttributeTable::has_modifier(int p_attribute, const StringName &p_source, ModifierKind p_kind) const {
	for (const Modifier &modifier : slots[p_attribute].modifiers) {
		if (modifier.source == p_source && modifier.kind == p_kind) {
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

void AttributeTable::_move_current(int p_attribute, float p_target) {
	Slot &slot = slots[p_attribute];
	const float next = CLAMP(p_target, slot.spec.minimum, slot.value);
	if (next == slot.current) {
		return;
	}
	const float previous = slot.current;
	slot.current = next;
	changes.push_back({ CHANGE_CURRENT, p_attribute, previous, next });
	if (next <= slot.spec.minimum && previous > slot.spec.minimum) {
		changes.push_back({ CHANGE_DEPLETED, p_attribute, previous, next });
	}
}

void AttributeTable::_recompute(int p_attribute) {
	Slot &slot = slots[p_attribute];
	const float previous = slot.value;
	slot.value = _compute_value(slot);
	if (slot.value != previous) {
		changes.push_back({ CHANGE_VALUE, p_attribute, previous, slot.value });
	}
	if (slot.spec.is_pool) {
		_move_current(p_attribute, slot.current);
	}
}

void AttributeTable::set_base(int p_attribute, float p_base) {
	Slot &slot = slots[p_attribute];
	slot.spec.base = CLAMP(p_base, slot.spec.minimum, slot.spec.maximum);
	_recompute(p_attribute);
}

void AttributeTable::set_current(int p_attribute, float p_current) {
	if (slots[p_attribute].spec.is_pool) {
		_move_current(p_attribute, p_current);
	}
}

void AttributeTable::add_modifier(int p_attribute, const Modifier &p_modifier) {
	LocalVector<Modifier> &modifiers = slots[p_attribute].modifiers;
	for (Modifier &modifier : modifiers) {
		if (modifier.source == p_modifier.source && modifier.kind == p_modifier.kind) {
			modifier = p_modifier;
			_recompute(p_attribute);
			return;
		}
	}
	modifiers.push_back(p_modifier);
	_recompute(p_attribute);
}

void AttributeTable::remove_source(const StringName &p_source) {
	for (int attribute = 0; attribute < int(slots.size()); attribute++) {
		LocalVector<Modifier> &modifiers = slots[attribute].modifiers;
		const uint32_t before = modifiers.size();
		// Erasing keeps the order, which the newest-set-wins rule relies on.
		for (uint32_t i = modifiers.size(); i > 0; i--) {
			if (modifiers[i - 1].source == p_source) {
				modifiers.remove_at(i - 1);
			}
		}
		if (modifiers.size() != before) {
			_recompute(attribute);
		}
	}
}

void AttributeTable::_expire(Slot &p_slot, double p_delta) {
	for (uint32_t i = p_slot.modifiers.size(); i > 0; i--) {
		Modifier &modifier = p_slot.modifiers[i - 1];
		if (!modifier.timed) {
			continue;
		}
		modifier.remaining -= float(p_delta);
		if (modifier.remaining <= 0.0f) {
			p_slot.modifiers.remove_at(i - 1);
		}
	}
}

void AttributeTable::tick(double p_delta) {
	for (int attribute = 0; attribute < int(slots.size()); attribute++) {
		Slot &slot = slots[attribute];
		const uint32_t before = slot.modifiers.size();
		_expire(slot, p_delta);
		if (slot.modifiers.size() != before) {
			_recompute(attribute);
		}
		if (slot.spec.is_pool && slot.spec.regeneration != 0.0f) {
			_move_current(attribute, slot.current + slot.spec.regeneration * float(p_delta));
		}
	}
}
