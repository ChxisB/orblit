/**************************************************************************/
/*  command_buffer.h                                                      */

#pragma once

#include "swarm_world.h"

// Changes to the shape of a world, recorded while a system runs and applied together afterwards. Creating,
// destroying and moving motes while a loop walks the tables would shift the columns under it, so a system
// writes here instead. The buffer has no clock and no random source, and it applies commands in the order
// they were recorded, so two runs with the same input end the same way.
//
// A command that names a mote destroyed earlier is skipped without a message, because two systems can both
// ask for the same mote to go.
class CommandBuffer final {
	enum Kind : uint8_t {
		CREATE,
		INIT,
		DESTROY,
		ADD,
		REMOVE,
		SET,
	};

	struct Command {
		Kind kind;
		MoteId mote;
		ComponentId component;
		// CREATE: the position of its set in `sets`. INIT and SET: where its value starts in `data`.
		uint32_t offset;
		uint32_t size;
	};

	LocalVector<Command> commands;
	LocalVector<ComponentSet> sets;
	LocalVector<uint8_t> data;

	void _record_value(Kind in_kind, MoteId in_mote, ComponentId in_component, const void *in_value, uint32_t in_size_arg);

public:
	// Makes a mote with the default of every component in the set.
	void create(const ComponentSet &in_set_arg);
	// Sets a value on the mote the last `create` made. Nothing happens when that create failed.
	void init(ComponentId in_component, const void *in_value, uint32_t in_size_arg);
	void destroy(MoteId in_mote);
	void add(MoteId in_mote, ComponentId in_component);
	void remove(MoteId in_mote, ComponentId in_component);
	void set(MoteId in_mote, ComponentId in_component, const void *in_value, uint32_t in_size_arg);

	template <class T>
	void init(ComponentId in_component, const T &in_value) {
		static_assert(std::is_trivially_copyable_v<T>);
		init(in_component, &in_value, sizeof(T));
	}
	template <class T>
	void set(MoteId in_mote, ComponentId in_component, const T &in_value) {
		static_assert(std::is_trivially_copyable_v<T>);
		set(in_mote, in_component, &in_value, sizeof(T));
	}

	[[nodiscard]] uint32_t get_count() const { return commands.size(); }
	[[nodiscard]] bool is_empty() const { return commands.is_empty(); }

	// Runs every command on the world in the order recorded, then empties the buffer.
	void apply(SwarmWorld &in_world);
};
