/**************************************************************************/
/*  command_buffer.cpp                                                    */

#include "command_buffer.h"

void CommandBuffer::_record_value(Kind in_kind, MoteId in_mote, ComponentId in_component, const void *in_value, uint32_t in_size_arg) {
	const uint32_t offset = data.size();
	data.resize(offset + in_size_arg);
	if (in_size_arg > 0) {
		memcpy(data.ptr() + offset, in_value, in_size_arg);
	}
	commands.push_back({ in_kind, in_mote, in_component, offset, in_size_arg });
}

void CommandBuffer::create(const ComponentSet &in_set_arg) {
	sets.push_back(in_set_arg);
	commands.push_back({ CREATE, MoteId(), INVALID_COMPONENT, sets.size() - 1, 0 });
}

void CommandBuffer::init(ComponentId in_component, const void *in_value, uint32_t in_size_arg) {
	_record_value(INIT, MoteId(), in_component, in_value, in_size_arg);
}

void CommandBuffer::destroy(MoteId in_mote) {
	commands.push_back({ DESTROY, in_mote, INVALID_COMPONENT, 0, 0 });
}

void CommandBuffer::add(MoteId in_mote, ComponentId in_component) {
	commands.push_back({ ADD, in_mote, in_component, 0, 0 });
}

void CommandBuffer::remove(MoteId in_mote, ComponentId in_component) {
	commands.push_back({ REMOVE, in_mote, in_component, 0, 0 });
}

void CommandBuffer::set(MoteId in_mote, ComponentId in_component, const void *in_value, uint32_t in_size_arg) {
	_record_value(SET, in_mote, in_component, in_value, in_size_arg);
}

void CommandBuffer::apply(SwarmWorld &in_world) {
	MoteId created;
	for (const Command &command : commands) {
		const MoteId target = command.kind == INIT ? created : command.mote;
		if (command.kind != CREATE && !in_world.is_alive(target)) {
			continue;
		}
		switch (command.kind) {
			case CREATE:
				created = in_world.create_mote(sets[command.offset]);
				break;
			case DESTROY:
				in_world.destroy_mote(target);
				break;
			case ADD:
				in_world.add_component(target, command.component);
				break;
			case REMOVE:
				in_world.remove_component(target, command.component);
				break;
			case INIT:
			case SET:
				in_world.set_component_data(target, command.component, data.ptr() + command.offset, command.size);
				break;
		}
	}
	commands.clear();
	sets.clear();
	data.clear();
}
