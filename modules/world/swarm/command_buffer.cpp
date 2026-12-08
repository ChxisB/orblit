/**************************************************************************/
/*  command_buffer.cpp                                                    */

#include "command_buffer.h"

void CommandBuffer::_record_value(Kind p_kind, MoteId p_mote, ComponentId p_component, const void *p_value, uint32_t p_size) {
	const uint32_t offset = data.size();
	data.resize(offset + p_size);
	if (p_size > 0) {
		memcpy(data.ptr() + offset, p_value, p_size);
	}
	commands.push_back({ p_kind, p_mote, p_component, offset, p_size });
}

void CommandBuffer::create(const ComponentSet &p_set) {
	sets.push_back(p_set);
	commands.push_back({ CREATE, MoteId(), INVALID_COMPONENT, sets.size() - 1, 0 });
}

void CommandBuffer::init(ComponentId p_component, const void *p_value, uint32_t p_size) {
	_record_value(INIT, MoteId(), p_component, p_value, p_size);
}

void CommandBuffer::destroy(MoteId p_mote) {
	commands.push_back({ DESTROY, p_mote, INVALID_COMPONENT, 0, 0 });
}

void CommandBuffer::add(MoteId p_mote, ComponentId p_component) {
	commands.push_back({ ADD, p_mote, p_component, 0, 0 });
}

void CommandBuffer::remove(MoteId p_mote, ComponentId p_component) {
	commands.push_back({ REMOVE, p_mote, p_component, 0, 0 });
}

void CommandBuffer::set(MoteId p_mote, ComponentId p_component, const void *p_value, uint32_t p_size) {
	_record_value(SET, p_mote, p_component, p_value, p_size);
}

void CommandBuffer::apply(SwarmWorld &p_world) {
	MoteId created;
	for (const Command &command : commands) {
		const MoteId target = command.kind == INIT ? created : command.mote;
		if (command.kind != CREATE && !p_world.is_alive(target)) {
			continue;
		}
		switch (command.kind) {
			case CREATE:
				created = p_world.create_mote(sets[command.offset]);
				break;
			case DESTROY:
				p_world.destroy_mote(target);
				break;
			case ADD:
				p_world.add_component(target, command.component);
				break;
			case REMOVE:
				p_world.remove_component(target, command.component);
				break;
			case INIT:
			case SET:
				p_world.set_component_data(target, command.component, data.ptr() + command.offset, command.size);
				break;
		}
	}
	commands.clear();
	sets.clear();
	data.clear();
}
