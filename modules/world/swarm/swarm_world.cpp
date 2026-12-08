/**************************************************************************/
/*  swarm_world.cpp                                                       */

#include "swarm_world.h"

#include "core/object/class_registry.h"

SwarmWorld::SwarmWorld() {
	archetypes.push_back(Archetype(ComponentSet(), registry));
	archetype_by_set.insert(ComponentSet(), 0);
}

const SwarmComponent &SwarmWorld::get_component_info(ComponentId in_component) const {
	CRASH_IF_BAD_UNSIGNED_INDEX(in_component, registry.get_count());
	return registry.get(in_component);
}

uint32_t SwarmWorld::_archetype_for(const ComponentSet &in_set_arg) {
	const HashMap<ComponentSet, uint32_t>::Iterator found = archetype_by_set.find(in_set_arg);
	if (found != archetype_by_set.end()) {
		return found->value;
	}
	for (uint32_t i = 0; i < in_set_arg.size(); i++) {
		RETURN_VALUE_IF_MSG(!registry.has(in_set_arg.get(i)), NO_ARCHETYPE, "The set names a component that does not exist.");
	}
	const uint32_t index = archetypes.size();
	archetypes.push_back(Archetype(in_set_arg, registry));
	archetype_by_set.insert(in_set_arg, index);
	return index;
}

uint32_t SwarmWorld::_added_archetype(uint32_t in_from, ComponentId in_component) {
	const uint64_t key = _edge_key(in_from, in_component);
	const HashMap<uint64_t, uint32_t>::Iterator found = add_edges.find(key);
	if (found != add_edges.end()) {
		return found->value;
	}
	const ComponentSet next = archetypes[in_from].get_set().with(in_component);
	const uint32_t target = _archetype_for(next);
	add_edges.insert(key, target);
	return target;
}

uint32_t SwarmWorld::_removed_archetype(uint32_t in_from, ComponentId in_component) {
	const uint64_t key = _edge_key(in_from, in_component);
	const HashMap<uint64_t, uint32_t>::Iterator found = remove_edges.find(key);
	if (found != remove_edges.end()) {
		return found->value;
	}
	const ComponentSet next = archetypes[in_from].get_set().without(in_component);
	const uint32_t target = _archetype_for(next);
	remove_edges.insert(key, target);
	return target;
}

int64_t SwarmWorld::_find_slot(MoteId in_mote) const {
	const uint32_t index = in_mote.get_index();
	if (index >= slots.size()) {
		return -1;
	}
	const Slot &slot = slots[index];
	return slot.generation == in_mote.get_generation() && slot.archetype != NO_ARCHETYPE ? int64_t(index) : -1;
}

int64_t SwarmWorld::_find_slot_to_change(MoteId in_mote, ComponentId in_component) const {
	const int64_t slot = _find_slot(in_mote);
	RETURN_VALUE_IF_MSG(slot < 0, -1, "The mote does not exist.");
	RETURN_VALUE_IF_MSG(!registry.has(in_component), -1, "The component does not exist.");
	return slot;
}

uint32_t SwarmWorld::_take_slot() {
	if (!free_slots.is_empty()) {
		const uint32_t index = free_slots[free_slots.size() - 1];
		free_slots.resize(free_slots.size() - 1);
		return index;
	}
	CRASH_IF_MSG(slots.size() == UINT32_MAX, "A world is full of motes.");
	slots.push_back(Slot());
	return slots.size() - 1;
}

// A mote moved up from the last row keeps its place in its slot.
void SwarmWorld::_drop_row(uint32_t in_archetype, uint32_t in_row_arg) {
	const MoteId moved = archetypes[in_archetype].remove_row(in_row_arg);
	if (moved.is_valid()) {
		slots[moved.get_index()].row = in_row_arg;
	}
}

void SwarmWorld::_move_to(uint32_t in_slot, uint32_t in_archetype) {
	Slot &slot = slots[in_slot];
	Archetype &target = archetypes[in_archetype];
	const uint32_t row = target.add_row(MoteId(in_slot, slot.generation));
	target.copy_shared_row(row, archetypes[slot.archetype], slot.row);
	_drop_row(slot.archetype, slot.row);
	slot.archetype = in_archetype;
	slot.row = row;
}

MoteId SwarmWorld::create_mote(const ComponentSet &in_set_arg) {
	RETURN_VALUE_IF_MSG(is_locked(), MoteId(), "The world is locked while a system runs. Record the change in a command buffer instead.");
	const uint32_t archetype = _archetype_for(in_set_arg);
	RETURN_VALUE_IF(archetype == NO_ARCHETYPE, MoteId());
	const uint32_t index = _take_slot();
	Slot &slot = slots[index];
	const MoteId mote(index, slot.generation);
	slot.archetype = archetype;
	slot.row = archetypes[archetype].add_row(mote);
	mote_count++;
	return mote;
}

bool SwarmWorld::destroy_mote(MoteId in_mote) {
	RETURN_VALUE_IF_MSG(is_locked(), false, "The world is locked while a system runs. Record the change in a command buffer instead.");
	const int64_t index = _find_slot(in_mote);
	RETURN_VALUE_IF_MSG(index < 0, false, "The mote does not exist.");
	Slot &slot = slots[index];
	_drop_row(slot.archetype, slot.row);
	slot.archetype = NO_ARCHETYPE;
	slot.generation = MoteId::next_generation(slot.generation);
	free_slots.push_back(uint32_t(index));
	mote_count--;
	return true;
}

bool SwarmWorld::add_component(MoteId in_mote, ComponentId in_component) {
	RETURN_VALUE_IF_MSG(is_locked(), false, "The world is locked while a system runs. Record the change in a command buffer instead.");
	const int64_t index = _find_slot_to_change(in_mote, in_component);
	if (index < 0) {
		return false;
	}
	const uint32_t from = slots[index].archetype;
	if (!archetypes[from].get_set().has(in_component)) {
		_move_to(uint32_t(index), _added_archetype(from, in_component));
	}
	return true;
}

bool SwarmWorld::remove_component(MoteId in_mote, ComponentId in_component) {
	RETURN_VALUE_IF_MSG(is_locked(), false, "The world is locked while a system runs. Record the change in a command buffer instead.");
	const int64_t index = _find_slot_to_change(in_mote, in_component);
	if (index < 0) {
		return false;
	}
	const uint32_t from = slots[index].archetype;
	if (archetypes[from].get_set().has(in_component)) {
		_move_to(uint32_t(index), _removed_archetype(from, in_component));
	}
	return true;
}

bool SwarmWorld::has_component(MoteId in_mote, ComponentId in_component) const {
	const int64_t index = _find_slot(in_mote);
	return index >= 0 && archetypes[slots[index].archetype].find_column(in_component) >= 0;
}

uint8_t *SwarmWorld::get_component_data(MoteId in_mote, ComponentId in_component) {
	return const_cast<uint8_t *>(std::as_const(*this).get_component_data(in_mote, in_component));
}

const uint8_t *SwarmWorld::get_component_data(MoteId in_mote, ComponentId in_component) const {
	const int64_t index = _find_slot(in_mote);
	RETURN_VALUE_IF_MSG(index < 0, nullptr, "The mote does not exist.");
	const Slot &slot = slots[index];
	const Archetype &archetype = archetypes[slot.archetype];
	const int column = archetype.find_column(in_component);
	RETURN_VALUE_IF_MSG(column < 0, nullptr, "The mote does not have the component.");
	return archetype.get_value(column, slot.row);
}

bool SwarmWorld::set_component_data(MoteId in_mote, ComponentId in_component, const void *in_data_arg, uint32_t in_size_arg) {
	const int64_t index = _find_slot_to_change(in_mote, in_component);
	if (index < 0) {
		return false;
	}
	RETURN_VALUE_IF_MSG(registry.get(in_component).size != in_size_arg, false, vformat("The component \"%s\" is not %d bytes.", registry.get(in_component).name, in_size_arg));
	const Slot &slot = slots[index];
	Archetype &archetype = archetypes[slot.archetype];
	const int column = archetype.find_column(in_component);
	RETURN_VALUE_IF_MSG(column < 0, false, "The mote does not have the component.");
	if (in_size_arg > 0) {
		memcpy(archetype.get_value(column, slot.row), in_data_arg, in_size_arg);
	}
	return true;
}
