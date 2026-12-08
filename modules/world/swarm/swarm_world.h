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

	[[nodiscard]] static uint64_t _edge_key(uint32_t p_archetype, ComponentId p_component) {
		return (uint64_t(p_archetype) << 32) | p_component;
	}

	// The table for a set, made on first use. NO_ARCHETYPE when the set names a component that does not exist.
	[[nodiscard]] uint32_t _archetype_for(const ComponentSet &p_set);
	[[nodiscard]] uint32_t _added_archetype(uint32_t p_from, ComponentId p_component);
	[[nodiscard]] uint32_t _removed_archetype(uint32_t p_from, ComponentId p_component);
	// The slot of a live mote, or -1.
	[[nodiscard]] int64_t _find_slot(MoteId p_mote) const;
	// The slot of a live mote when the component exists too, or -1. Prints why when it is -1.
	[[nodiscard]] int64_t _find_slot_to_change(MoteId p_mote, ComponentId p_component) const;
	[[nodiscard]] uint32_t _take_slot();
	void _drop_row(uint32_t p_archetype, uint32_t p_row);
	void _move_to(uint32_t p_slot, uint32_t p_archetype);
	// The value of a field, which is in the mote's table. nullptr, with the reason printed, for a bad mote, component or field.
	[[nodiscard]] uint8_t *_find_field_value(int64_t p_mote, const StringName &p_component, const StringName &p_field, const SwarmField *&r_field);

protected:
	static void register_members();

public:
	SwarmWorld();

	// Returns INVALID_COMPONENT and prints why when the name or a field is wrong. A name registered again
	// with the same layout returns its first id.
	[[nodiscard]] ComponentId register_schema(const StringName &p_name, const LocalVector<SwarmField> &p_fields) { return registry.add_schema(p_name, p_fields); }
	template <class T>
	[[nodiscard]] ComponentId register_native(const StringName &p_name, const LocalVector<SwarmField> &p_fields) { return registry.add_native<T>(p_name, p_fields); }
	[[nodiscard]] ComponentId find_component(const StringName &p_name) const { return registry.find(p_name); }
	// Appends the ids of the named components. False, with the first missing name printed, when one does not exist.
	[[nodiscard]] bool find_components(const PackedStringArray &p_names, LocalVector<ComponentId> &r_ids) const;
	[[nodiscard]] const SwarmComponent &get_component_info(ComponentId p_component) const;
	[[nodiscard]] uint32_t get_component_count() const { return registry.get_count(); }

	// A mote with the default of every component in the set. An invalid id when the set names a component
	// the world does not have.
	MoteId create_mote(const ComponentSet &p_set);
	bool destroy_mote(MoteId p_mote);
	[[nodiscard]] bool is_alive(MoteId p_mote) const { return _find_slot(p_mote) >= 0; }
	[[nodiscard]] uint32_t get_mote_count() const { return mote_count; }

	// While locked, creating, destroying, adding and removing are refused with an error, because a pass
	// over a table holds pointers that those would move. Setting a value is still allowed. Use `SwarmLock`.
	void lock() { lock_depth++; }
	void unlock() { lock_depth--; }
	[[nodiscard]] bool is_locked() const { return lock_depth > 0; }

	// Adding a component the mote has, or removing one it lacks, does nothing and returns true. Both
	// return false when the mote is dead or the component is unknown.
	bool add_component(MoteId p_mote, ComponentId p_component);
	bool remove_component(MoteId p_mote, ComponentId p_component);
	[[nodiscard]] bool has_component(MoteId p_mote, ComponentId p_component) const;

	// The value of a component, or nullptr for a tag. nullptr and an error when the mote lacks it.
	[[nodiscard]] uint8_t *get_component_data(MoteId p_mote, ComponentId p_component);
	[[nodiscard]] const uint8_t *get_component_data(MoteId p_mote, ComponentId p_component) const;
	// Copies `p_size` bytes into the value of a component. Refused, with the reason printed, when the mote
	// is dead or lacks the component, or when `p_size` is not the size the component was registered with.
	bool set_component_data(MoteId p_mote, ComponentId p_component, const void *p_data, uint32_t p_size);
	// The same value as a native struct. Refused when `T` is not the size or the alignment it was registered with.
	template <class T>
	[[nodiscard]] T *get_component(MoteId p_mote, ComponentId p_component) {
		ERR_FAIL_COND_V_MSG(!registry.has(p_component), nullptr, "The component does not exist.");
		const SwarmComponent &info = registry.get(p_component);
		ERR_FAIL_COND_V_MSG(info.size != sizeof(T) || alignof(T) > info.align, nullptr, vformat("The component \"%s\" is not the size of the struct that was asked for.", info.name));
		return reinterpret_cast<T *>(get_component_data(p_mote, p_component));
	}

	// The calls a script makes. A component is named, and a mote is an int that holds its id. A mote id from
	// a script that is not a live mote is refused, never read, so a stale or made up number is safe.
	int64_t script_define_component(const StringName &p_name, const Dictionary &p_fields);
	int64_t script_create_mote(const PackedStringArray &p_components);
	bool script_destroy_mote(int64_t p_mote);
	[[nodiscard]] bool script_is_alive(int64_t p_mote) const;
	bool script_add_component(int64_t p_mote, const StringName &p_component);
	bool script_remove_component(int64_t p_mote, const StringName &p_component);
	[[nodiscard]] bool script_has_component(int64_t p_mote, const StringName &p_component) const;
	[[nodiscard]] Variant script_get_value(int64_t p_mote, const StringName &p_component, const StringName &p_field);
	bool script_set_value(int64_t p_mote, const StringName &p_component, const StringName &p_field, const Variant &p_value);
	void script_run_query(const PackedStringArray &p_with, const PackedStringArray &p_without, const PackedStringArray &p_optional, const Callable &p_callback);

	[[nodiscard]] uint32_t get_archetype_count() const { return archetypes.size(); }
	[[nodiscard]] Archetype &get_archetype(uint32_t p_index) { return archetypes[p_index]; }
	[[nodiscard]] const Archetype &get_archetype(uint32_t p_index) const { return archetypes[p_index]; }
};

// Holds a world locked for the length of a scope.
class SwarmLock final {
	SwarmWorld &world;

public:
	explicit SwarmLock(SwarmWorld &p_world) :
			world(p_world) { world.lock(); }
	~SwarmLock() { world.unlock(); }
	SwarmLock(const SwarmLock &) = delete;
	SwarmLock &operator=(const SwarmLock &) = delete;
};
