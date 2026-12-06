/**************************************************************************/
/*  inventory.cpp                                                         */

#include "inventory.h"

#include "core/object/class_registry.h"

Inventory::Inventory() {
	table.resize(DEFAULT_SLOTS);
}

Ref<ItemDefinition> Inventory::_find_item(const StringName &in_item_id) const {
	const Ref<ItemDefinition> *found = known.getptr(in_item_id);
	return found ? *found : Ref<ItemDefinition>();
}

void Inventory::_publish() {
	// A handler may change the inventory again, and that nested call publishes its own changes. So the queue is
	// cleared before the first signal goes out.
	const LocalVector<InventoryTable::Change> changes(table.get_changes());
	table.clear_changes();
	for (const InventoryTable::Change &change : changes) {
		switch (change.kind) {
			case InventoryTable::CHANGE_SLOT: {
				emit_signal(CACHED_NAME("slot_changed"), change.slot);
			} break;
			case InventoryTable::CHANGE_ADDED: {
				emit_signal(CACHED_NAME("item_added"), _find_item(change.item), change.count);
			} break;
			case InventoryTable::CHANGE_REMOVED: {
				emit_signal(CACHED_NAME("item_removed"), _find_item(change.item), change.count);
			} break;
			case InventoryTable::CHANGE_REJECTED: {
				emit_signal(CACHED_NAME("rejected"), _find_item(change.item), change.count);
			} break;
		}
	}
}

void Inventory::_rebuild_known() {
	known.clear();
	for (int i = 0; i < catalog.size(); i++) {
		const Ref<ItemDefinition> item = catalog[i];
		if (item.is_valid() && !item->get_item_id().is_empty()) {
			known.insert(item->get_item_id(), item);
		}
	}
}

void Inventory::set_slot_count(int in_slot_count) {
	table.resize(in_slot_count);
	_publish();
}

void Inventory::set_catalog(const TypedArray<ItemDefinition> &in_catalog) {
	catalog = in_catalog;
	_rebuild_known();
}

void Inventory::add_item(const Ref<ItemDefinition> &in_item, int in_count) {
	RETURN_IF_MSG(in_item.is_null(), "An item to add is needed.");
	RETURN_IF_MSG(in_item->get_item_id().is_empty(), "The item has no item_id, so it cannot be added.");
	RETURN_IF_MSG(in_count < 1, "The amount to add must be at least 1.");
	known.insert(in_item->get_item_id(), in_item);
	table.add(in_item->get_item_id(), in_count, in_item->get_rules());
	_publish();
}

void Inventory::remove_item(const StringName &in_item_id, int in_count) {
	RETURN_IF_MSG(in_count < 1, "The amount to remove must be at least 1.");
	table.remove(in_item_id, in_count);
	_publish();
}

int Inventory::get_room_for(const Ref<ItemDefinition> &in_item) const {
	RETURN_VALUE_IF_MSG(in_item.is_null(), 0, "An item is needed.");
	return table.get_room_for(in_item->get_item_id(), in_item->get_rules());
}

Ref<ItemDefinition> Inventory::get_slot_item(int in_slot) const {
	RETURN_VALUE_IF_BAD_INDEX(in_slot, table.get_size(), Ref<ItemDefinition>());
	const InventoryTable::Slot &slot = table.get_slot(in_slot);
	return slot.is_empty() ? Ref<ItemDefinition>() : _find_item(slot.item);
}

int Inventory::get_slot_amount(int in_slot) const {
	RETURN_VALUE_IF_BAD_INDEX(in_slot, table.get_size(), 0);
	return MAX(table.get_slot(in_slot).count, 0);
}

void Inventory::move_slot(int in_from, int in_to) {
	RETURN_IF_BAD_INDEX(in_from, table.get_size());
	RETURN_IF_BAD_INDEX(in_to, table.get_size());
	table.move(in_from, in_to);
	_publish();
}

void Inventory::split_slot(int in_from, int in_to, int in_amount) {
	RETURN_IF_BAD_INDEX(in_from, table.get_size());
	RETURN_IF_BAD_INDEX(in_to, table.get_size());
	table.split(in_from, in_to, in_amount);
	_publish();
}

void Inventory::clear() {
	table.clear();
	_publish();
}

Array Inventory::get_contents() const {
	Array contents;
	for (int i = 0; i < table.get_size(); i++) {
		Array entry;
		const InventoryTable::Slot &slot = table.get_slot(i);
		if (!slot.is_empty()) {
			entry.push_back(slot.item);
			entry.push_back(slot.count);
		}
		contents.push_back(entry);
	}
	return contents;
}

void Inventory::set_contents(const Array &in_contents) {
	table.clear();
	const int slots = MIN(in_contents.size(), table.get_size());
	for (int i = 0; i < slots; i++) {
		if (in_contents[i].get_type() != Variant::ARRAY) {
			continue;
		}
		const Array entry = in_contents[i];
		if (entry.size() < 2) {
			continue;
		}
		// A saved file read as JSON holds its numbers as floats.
		const bool name_ok = entry[0].get_type() == Variant::STRING || entry[0].get_type() == Variant::STRING_NAME;
		const bool count_ok = entry[1].get_type() == Variant::INT || entry[1].get_type() == Variant::FLOAT;
		if (!name_ok || !count_ok) {
			continue;
		}
		const StringName item_id = entry[0];
		const Ref<ItemDefinition> item = _find_item(item_id);
		if (item.is_null()) {
			PRINT_WARNING(vformat("The saved item \"%s\" is not in the catalog, so slot %d stays empty.", item_id, i));
			continue;
		}
		table.place(i, item_id, int(entry[1]), item->get_rules());
	}
	_publish();
}

PackedStringArray Inventory::get_configuration_warnings() const {
	PackedStringArray warnings = Entity::get_configuration_warnings();
	for (int i = 0; i < catalog.size(); i++) {
		const Ref<ItemDefinition> item = catalog[i];
		if (item.is_null() || item->get_item_id().is_empty()) {
			warnings.push_back(RTR("An item in the catalog is empty or has no item_id."));
			break;
		}
	}
	return warnings;
}

void Inventory::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_slot_count", "slot_count"), &Inventory::set_slot_count);
	ClassRegistry::bind_method(D_METHOD("get_slot_count"), &Inventory::get_slot_count);
	ClassRegistry::bind_method(D_METHOD("set_max_weight", "max_weight"), &Inventory::set_max_weight);
	ClassRegistry::bind_method(D_METHOD("get_max_weight"), &Inventory::get_max_weight);
	ClassRegistry::bind_method(D_METHOD("set_catalog", "catalog"), &Inventory::set_catalog);
	ClassRegistry::bind_method(D_METHOD("get_catalog"), &Inventory::get_catalog);
	ClassRegistry::bind_method(D_METHOD("add_item", "item", "count"), &Inventory::add_item, DEFVAL(1));
	ClassRegistry::bind_method(D_METHOD("remove_item", "item_id", "count"), &Inventory::remove_item, DEFVAL(1));
	ClassRegistry::bind_method(D_METHOD("get_room_for", "item"), &Inventory::get_room_for);
	ClassRegistry::bind_method(D_METHOD("get_count", "item_id"), &Inventory::get_count);
	ClassRegistry::bind_method(D_METHOD("has_item", "item_id", "count"), &Inventory::has_item, DEFVAL(1));
	ClassRegistry::bind_method(D_METHOD("get_item", "item_id"), &Inventory::get_item);
	ClassRegistry::bind_method(D_METHOD("get_weight"), &Inventory::get_weight);
	ClassRegistry::bind_method(D_METHOD("get_slot_item", "slot"), &Inventory::get_slot_item);
	ClassRegistry::bind_method(D_METHOD("get_slot_amount", "slot"), &Inventory::get_slot_amount);
	ClassRegistry::bind_method(D_METHOD("move_slot", "from", "to"), &Inventory::move_slot);
	ClassRegistry::bind_method(D_METHOD("split_slot", "from", "to", "amount"), &Inventory::split_slot);
	ClassRegistry::bind_method(D_METHOD("clear"), &Inventory::clear);
	ClassRegistry::bind_method(D_METHOD("get_contents"), &Inventory::get_contents);
	ClassRegistry::bind_method(D_METHOD("set_contents", "contents"), &Inventory::set_contents);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "slot_count", PROPERTY_HINT_RANGE, "1,4096,1"), "set_slot_count", "get_slot_count");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "max_weight", PROPERTY_HINT_RANGE, "0,100000,0.01,or_greater"), "set_max_weight", "get_max_weight");
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "catalog", PROPERTY_HINT_ARRAY_TYPE, MAKE_RESOURCE_TYPE_HINT("ItemDefinition")), "set_catalog", "get_catalog");

	ADD_SIGNAL(MethodInfo("slot_changed", PropertyInfo(Variant::INT, "slot")));
	ADD_SIGNAL(MethodInfo("item_added", PropertyInfo(Variant::OBJECT, "item", PROPERTY_HINT_RESOURCE_TYPE, "ItemDefinition"), PropertyInfo(Variant::INT, "count")));
	ADD_SIGNAL(MethodInfo("item_removed", PropertyInfo(Variant::OBJECT, "item", PROPERTY_HINT_RESOURCE_TYPE, "ItemDefinition"), PropertyInfo(Variant::INT, "count")));
	ADD_SIGNAL(MethodInfo("rejected", PropertyInfo(Variant::OBJECT, "item", PROPERTY_HINT_RESOURCE_TYPE, "ItemDefinition"), PropertyInfo(Variant::INT, "count")));
}
