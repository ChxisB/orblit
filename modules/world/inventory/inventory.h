/**************************************************************************/
/*  inventory.h                                                           */

#pragma once

#include "inventory_table.h"
#include "item_definition.h"

#include "core/containers/hash_map.h"
#include "core/variant/typed_array.h"
#include "scene/stage/entity.h"

// The bag of one actor or one chest. It wraps an InventoryTable and turns the table's queued changes into
// signals. It never steps, so it costs nothing per frame.
class Inventory final : public Entity {
	ORBLIT_CLASS(Inventory, Entity);

	static constexpr int DEFAULT_SLOTS = 20;

	TypedArray<ItemDefinition> catalog;
	HashMap<StringName, Ref<ItemDefinition>> known;
	InventoryTable table;

	void _publish();
	void _rebuild_known();
	[[nodiscard]] Ref<ItemDefinition> _find_item(const StringName &p_item_id) const;

protected:
	static void register_members();

public:
	Inventory();

	void set_slot_count(int p_slot_count);
	int get_slot_count() const { return table.get_size(); }
	void set_max_weight(float p_max_weight) { table.set_max_weight(p_max_weight); }
	float get_max_weight() const { return table.get_max_weight(); }
	// The items this inventory knows by id. set_contents looks saved ids up here.
	void set_catalog(const TypedArray<ItemDefinition> &p_catalog);
	TypedArray<ItemDefinition> get_catalog() const { return catalog; }

	// Adds what fits and sends rejected for the rest. Ask get_room_for first to know how much fits.
	void add_item(const Ref<ItemDefinition> &p_item, int p_count = 1);
	void remove_item(const StringName &p_item_id, int p_count = 1);
	int get_room_for(const Ref<ItemDefinition> &p_item) const;
	int get_count(const StringName &p_item_id) const { return table.get_count(p_item_id); }
	bool has_item(const StringName &p_item_id, int p_count = 1) const { return table.get_count(p_item_id) >= p_count; }
	Ref<ItemDefinition> get_item(const StringName &p_item_id) const { return _find_item(p_item_id); }
	float get_weight() const { return table.get_weight(); }

	Ref<ItemDefinition> get_slot_item(int p_slot) const;
	int get_slot_amount(int p_slot) const;
	void move_slot(int p_from, int p_to);
	void split_slot(int p_from, int p_to, int p_amount);
	void clear();

	// One entry per slot. A filled slot is [item_id, amount] and an empty one is [].
	Array get_contents() const;
	void set_contents(const Array &p_contents);

	PackedStringArray get_configuration_warnings() const override;
};
