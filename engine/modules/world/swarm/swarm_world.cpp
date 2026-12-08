/**************************************************************************/
/*  swarm_world.cpp                                                       */

#include "swarm_world.h"

#include "core/object/class_registry.h"

SwarmWorld::SwarmWorld() {
	archetypes.push_back(Archetype(ComponentSet(), registry));
	archetype_by_set.insert(ComponentSet(), 0);
}

const SwarmComponent &SwarmWorld::get_component_info(ComponentId p_component) const {
	CRASH_BAD_UNSIGNED_INDEX(p_component, registry.get_count());
	return registry.get(p_component);
}

uint32_t SwarmWorld::_archetype_for(const ComponentSet &p_set) {
	const HashMap<ComponentSet, uint32_t>::Iterator found = archetype_by_set.find(p_set);
	if (found != archetype_by_set.end()) {
		return found->value;
	}
	for (uint32_t i = 0; i < p_set.size(); i++) {
		ERR_FAIL_COND_V_MSG(!registry.has(p_set.get(i)), NO_ARCHETYPE, "The set names a component that does not exist.");
	}
	const uint32_t index = archetypes.size();
	archetypes.push_back(Archetype(p_set, registry));
	archetype_by_set.insert(p_set, index);
	return index;
}

uint32_t SwarmWorld::_added_archetype(uint32_t p_from, ComponentId p_component) {
	const uint64_t key = _edge_key(p_from, p_component);
	const HashMap<uint64_t, uint32_t>::Iterator found = add_edges.find(key);
	if (found != add_edges.end()) {
		return found->value;
	}
	const ComponentSet next = archetypes[p_from].get_set().with(p_component);
	const uint32_t target = _archetype_for(next);
	add_edges.insert(key, target);
	return target;
}

uint32_t SwarmWorld::_removed_archetype(uint32_t p_from, ComponentId p_component) {
	const uint64_t key = _edge_key(p_from, p_component);
	const HashMap<uint64_t, uint32_t>::Iterator found = remove_edges.find(key);
	if (found != remove_edges.end()) {
		return found->value;
	}
	const ComponentSet next = archetypes[p_from].get_set().without(p_component);
	const uint32_t target = _archetype_for(next);
	remove_edges.insert(key, target);
	return target;
}

int64_t SwarmWorld::_find_slot(MoteId p_mote) const {
	const uint32_t index = p_mote.get_index();
	if (index >= slots.size()) {
		return -1;
	}
	const Slot &slot = slots[index];
	return slot.generation == p_mote.get_generation() && slot.archetype != NO_ARCHETYPE ? int64_t(index) : -1;
}

int64_t SwarmWorld::_find_slot_to_change(MoteId p_mote, ComponentId p_component) const {
	const int64_t slot = _find_slot(p_mote);
	ERR_FAIL_COND_V_MSG(slot < 0, -1, "The mote does not exist.");
	ERR_FAIL_COND_V_MSG(!registry.has(p_component), -1, "The component does not exist.");
	return slot;
}

uint32_t SwarmWorld::_take_slot() {
	if (!free_slots.is_empty()) {
		const uint32_t index = free_slots[free_slots.size() - 1];
		free_slots.resize(free_slots.size() - 1);
		return index;
	}
	CRASH_COND_MSG(slots.size() == UINT32_MAX, "A world is full of motes.");
	slots.push_back(Slot());
	return slots.size() - 1;
}

// A mote moved up from the last row keeps its place in its slot.
void SwarmWorld::_drop_row(uint32_t p_archetype, uint32_t p_row) {
	const MoteId moved = archetypes[p_archetype].remove_row(p_row);
	if (moved.is_valid()) {
		slots[moved.get_index()].row = p_row;
	}
}

void SwarmWorld::_move_to(uint32_t p_slot, uint32_t p_archetype) {
	Slot &slot = slots[p_slot];
	Archetype &target = archetypes[p_archetype];
	const uint32_t row = target.add_row(MoteId(p_slot, slot.generation));
	target.copy_shared_row(row, archetypes[slot.archetype], slot.row);
	_drop_row(slot.archetype, slot.row);
	slot.archetype = p_archetype;
	slot.row = row;
}

MoteId SwarmWorld::create_mote(const ComponentSet &p_set) {
	ERR_FAIL_COND_V_MSG(is_locked(), MoteId(), "The world is locked while a system runs. Record the change in a command buffer instead.");
	const uint32_t archetype = _archetype_for(p_set);
	ERR_FAIL_COND_V(archetype == NO_ARCHETYPE, MoteId());
	const uint32_t index = _take_slot();
	Slot &slot = slots[index];
	const MoteId mote(index, slot.generation);
	slot.archetype = archetype;
	slot.row = archetypes[archetype].add_row(mote);
	mote_count++;
	return mote;
}

bool SwarmWorld::destroy_mote(MoteId p_mote) {
	ERR_FAIL_COND_V_MSG(is_locked(), false, "The world is locked while a system runs. Record the change in a command buffer instead.");
	const int64_t index = _find_slot(p_mote);
	ERR_FAIL_COND_V_MSG(index < 0, false, "The mote does not exist.");
	Slot &slot = slots[index];
	_drop_row(slot.archetype, slot.row);
	slot.archetype = NO_ARCHETYPE;
	slot.generation = MoteId::next_generation(slot.generation);
	free_slots.push_back(uint32_t(index));
	mote_count--;
	return true;
}

bool SwarmWorld::add_component(MoteId p_mote, ComponentId p_component) {
	ERR_FAIL_COND_V_MSG(is_locked(), false, "The world is locked while a system runs. Record the change in a command buffer instead.");
	const int64_t index = _find_slot_to_change(p_mote, p_component);
	if (index < 0) {
		return false;
	}
	const uint32_t from = slots[index].archetype;
	if (!archetypes[from].get_set().has(p_component)) {
		_move_to(uint32_t(index), _added_archetype(from, p_component));
	}
	return true;
}

bool SwarmWorld::remove_component(MoteId p_mote, ComponentId p_component) {
	ERR_FAIL_COND_V_MSG(is_locked(), false, "The world is locked while a system runs. Record the change in a command buffer instead.");
	const int64_t index = _find_slot_to_change(p_mote, p_component);
	if (index < 0) {
		return false;
	}
	const uint32_t from = slots[index].archetype;
	if (archetypes[from].get_set().has(p_component)) {
		_move_to(uint32_t(index), _removed_archetype(from, p_component));
	}
	return true;
}

bool SwarmWorld::has_component(MoteId p_mote, ComponentId p_component) const {
	const int64_t index = _find_slot(p_mote);
	return index >= 0 && archetypes[slots[index].archetype].find_column(p_component) >= 0;
}

uint8_t *SwarmWorld::get_component_data(MoteId p_mote, ComponentId p_component) {
	return const_cast<uint8_t *>(std::as_const(*this).get_component_data(p_mote, p_component));
}

const uint8_t *SwarmWorld::get_component_data(MoteId p_mote, ComponentId p_component) const {
	const int64_t index = _find_slot(p_mote);
	ERR_FAIL_COND_V_MSG(index < 0, nullptr, "The mote does not exist.");
	const Slot &slot = slots[index];
	const Archetype &archetype = archetypes[slot.archetype];
	const int column = archetype.find_column(p_component);
	ERR_FAIL_COND_V_MSG(column < 0, nullptr, "The mote does not have the component.");
	return archetype.get_value(column, slot.row);
}

bool SwarmWorld::set_component_data(MoteId p_mote, ComponentId p_component, const void *p_data, uint32_t p_size) {
	const int64_t index = _find_slot_to_change(p_mote, p_component);
	if (index < 0) {
		return false;
	}
	ERR_FAIL_COND_V_MSG(registry.get(p_component).size != p_size, false, vformat("The component \"%s\" is not %d bytes.", registry.get(p_component).name, p_size));
	const Slot &slot = slots[index];
	Archetype &archetype = archetypes[slot.archetype];
	const int column = archetype.find_column(p_component);
	ERR_FAIL_COND_V_MSG(column < 0, false, "The mote does not have the component.");
	if (p_size > 0) {
		memcpy(archetype.get_value(column, slot.row), p_data, p_size);
	}
	return true;
}
