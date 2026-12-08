/**************************************************************************/
/*  swarm_world.h                                                         */

#pragma once

#include "archetype.h"

#include "core/containers/hash_map.h"
#include "core/object/ref_counted.h"
#include "core/variant/variant.h"

// A world of motes. A mote is an id with components and no behavior, held in tables beside the node
// tree. A table holds the motes that have the same set of components, so adding or removing a component
// moves a mote to another table. The move along each edge is remembered, so it costs one lookup.
//
// Pointers into a table are good until a mote is created, destroyed or changed in structure. A system
// that needs to do that while it runs queues the change and applies it at a sync point.
class SwarmWorld final : public RefCounted {
	ORBLIT_CLASS(SwarmWorld, RefCounted);

	static constexpr uint32_t NO_ARCHETYPE = UINT32_MAX;

	struct Slot {
		uint32_t generation = 1;
		uint32_t archetype = NO_ARCHETYPE;
		uint32_t row = 0;
	};

	ComponentRegistry registry;
	// Table zero holds the motes with no components.
	LocalVector<Archetype> archetypes;
	HashMap<ComponentSet, uint32_t> archetype_by_set;
	HashMap<uint64_t, uint32_t> add_edges;
	HashMap<uint64_t, uint32_t> remove_edges;
	LocalVector<Slot> slots;
	// The slots of destroyed motes. The last one freed is the first one reused.
	LocalVector<uint32_t> free_slots;
	uint32_t mote_count = 0;
	// How many passes are walking the tables. While it is above zero the tables must not change shape.
	uint32_t lock_depth = 0;

	[[nodiscard]] static uint64_t _edge_key(uint32_t in_archetype, ComponentId in_component) {
		return (uint64_t(in_archetype) << 32) | in_component;
	}

	// The table for a set, made on first use. NO_ARCHETYPE when the set names a component that does not exist.
	[[nodiscard]] uint32_t _archetype_for(const ComponentSet &in_set_arg);
	[[nodiscard]] uint32_t _added_archetype(uint32_t in_from, ComponentId in_component);
	[[nodiscard]] uint32_t _removed_archetype(uint32_t in_from, ComponentId in_component);
	// The slot of a live mote, or -1.
	[[nodiscard]] int64_t _find_slot(MoteId in_mote) const;
	// The slot of a live mote when the component exists too, or -1. Prints why when it is -1.
	[[nodiscard]] int64_t _find_slot_to_change(MoteId in_mote, ComponentId in_component) const;
	[[nodiscard]] uint32_t _take_slot();
	void _drop_row(uint32_t in_archetype, uint32_t in_row_arg);
	void _move_to(uint32_t in_slot, uint32_t in_archetype);
	// The value of a field, which is in the mote's table. nullptr, with the reason printed, for a bad mote, component or field.
	[[nodiscard]] uint8_t *_find_field_value(int64_t in_mote, const StringName &in_component, const StringName &in_field, const SwarmField *&out_field);

protected:
	static void register_members();

public:
	SwarmWorld();

	// Returns INVALID_COMPONENT and prints why when the name or a field is wrong. A name registered again
	// with the same layout returns its first id.
	[[nodiscard]] ComponentId register_schema(const StringName &in_name_arg, const LocalVector<SwarmField> &in_fields) { return registry.add_schema(in_name_arg, in_fields); }
	template <class T>
	[[nodiscard]] ComponentId register_native(const StringName &in_name_arg, const LocalVector<SwarmField> &in_fields) { return registry.add_native<T>(in_name_arg, in_fields); }
	[[nodiscard]] ComponentId find_component(const StringName &in_name_arg) const { return registry.find(in_name_arg); }
	// Appends the ids of the named components. False, with the first missing name printed, when one does not exist.
	[[nodiscard]] bool find_components(const PackedStringArray &in_names, LocalVector<ComponentId> &out_ids) const;
	[[nodiscard]] const SwarmComponent &get_component_info(ComponentId in_component) const;
	[[nodiscard]] uint32_t get_component_count() const { return registry.get_count(); }

	// A mote with the default of every component in the set. An invalid id when the set names a component
	// the world does not have.
	MoteId create_mote(const ComponentSet &in_set_arg);
	bool destroy_mote(MoteId in_mote);
	[[nodiscard]] bool is_alive(MoteId in_mote) const { return _find_slot(in_mote) >= 0; }
	[[nodiscard]] uint32_t get_mote_count() const { return mote_count; }

	// While locked, creating, destroying, adding and removing are refused with an error, because a pass
	// over a table holds pointers that those would move. Setting a value is still allowed. Use `SwarmLock`.
	void lock() { lock_depth++; }
	void unlock() { lock_depth--; }
	[[nodiscard]] bool is_locked() const { return lock_depth > 0; }

	// Adding a component the mote has, or removing one it lacks, does nothing and returns true. Both
	// return false when the mote is dead or the component is unknown.
	bool add_component(MoteId in_mote, ComponentId in_component);
	bool remove_component(MoteId in_mote, ComponentId in_component);
	[[nodiscard]] bool has_component(MoteId in_mote, ComponentId in_component) const;

	// The value of a component, or nullptr for a tag. nullptr and an error when the mote lacks it.
	[[nodiscard]] uint8_t *get_component_data(MoteId in_mote, ComponentId in_component);
	[[nodiscard]] const uint8_t *get_component_data(MoteId in_mote, ComponentId in_component) const;
	// Copies `in_size_arg` bytes into the value of a component. Refused, with the reason printed, when the mote
	// is dead or lacks the component, or when `in_size_arg` is not the size the component was registered with.
	bool set_component_data(MoteId in_mote, ComponentId in_component, const void *in_data_arg, uint32_t in_size_arg);
	// The same value as a native struct. Refused when `T` is not the size or the alignment it was registered with.
	template <class T>
	[[nodiscard]] T *get_component(MoteId in_mote, ComponentId in_component) {
		RETURN_VALUE_IF_MSG(!registry.has(in_component), nullptr, "The component does not exist.");
		const SwarmComponent &info = registry.get(in_component);
		RETURN_VALUE_IF_MSG(info.size != sizeof(T) || alignof(T) > info.align, nullptr, vformat("The component \"%s\" is not the size of the struct that was asked for.", info.name));
		return reinterpret_cast<T *>(get_component_data(in_mote, in_component));
	}

	// The calls a script makes. A component is named, and a mote is an int that holds its id. A mote id from
	// a script that is not a live mote is refused, never read, so a stale or made up number is safe.
	int64_t script_define_component(const StringName &in_name_arg, const Dictionary &in_fields);
	int64_t script_create_mote(const PackedStringArray &in_components);
	bool script_destroy_mote(int64_t in_mote);
	[[nodiscard]] bool script_is_alive(int64_t in_mote) const;
	bool script_add_component(int64_t in_mote, const StringName &in_component);
	bool script_remove_component(int64_t in_mote, const StringName &in_component);
	[[nodiscard]] bool script_has_component(int64_t in_mote, const StringName &in_component) const;
	[[nodiscard]] Variant script_get_value(int64_t in_mote, const StringName &in_component, const StringName &in_field);
	bool script_set_value(int64_t in_mote, const StringName &in_component, const StringName &in_field, const Variant &in_value);
	void script_run_query(const PackedStringArray &in_with, const PackedStringArray &in_without, const PackedStringArray &in_optional, const Callable &in_callback);

	[[nodiscard]] uint32_t get_archetype_count() const { return archetypes.size(); }
	[[nodiscard]] Archetype &get_archetype(uint32_t in_index) { return archetypes[in_index]; }
	[[nodiscard]] const Archetype &get_archetype(uint32_t in_index) const { return archetypes[in_index]; }
};

// Holds a world locked for the length of a scope.
class SwarmLock final {
	SwarmWorld &world;

public:
	explicit SwarmLock(SwarmWorld &in_world) :
			world(in_world) { world.lock(); }
	~SwarmLock() { world.unlock(); }
	SwarmLock(const SwarmLock &) = delete;
	SwarmLock &operator=(const SwarmLock &) = delete;
};
