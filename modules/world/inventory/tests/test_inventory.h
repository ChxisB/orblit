/**************************************************************************/
/*  test_inventory.h                                                      */

#pragma once

#include "../inventory.h"

#include "tests/signal_watcher.h"
#include "tests/test_macros.h"

namespace TestInventory {

static Ref<ItemDefinition> make_item(const char *in_id_arg, int in_max_stack = 10, float in_weight = 0.0f) {
	Ref<ItemDefinition> item;
	item.instantiate();
	item->set_item_id(in_id_arg);
	item->set_max_stack(in_max_stack);
	item->set_weight(in_weight);
	return item;
}

TEST_CASE("[Inventory] An item definition clamps its stack size and weight") {
	Ref<ItemDefinition> item = make_item("x");
	item->set_max_stack(-4);
	item->set_weight(-1.0f);
	CHECK(item->get_max_stack() == 1);
	CHECK(item->get_weight() == doctest::Approx(0.0f));
	CHECK(item->get_rules().max_stack == 1);
}

TEST_CASE("[Inventory] Adding stores the item and tells listeners") {
	Inventory *inventory = heap_new(Inventory);
	SIGNAL_WATCH(inventory, "item_added");
	SIGNAL_WATCH(inventory, "slot_changed");
	const Ref<ItemDefinition> potion = make_item("potion", 5);

	inventory->add_item(potion, 7);
	CHECK(inventory->get_count("potion") == 7);
	CHECK(inventory->has_item("potion", 7));
	CHECK_FALSE(inventory->has_item("potion", 8));
	CHECK(inventory->get_slot_item(0) == potion);
	CHECK(inventory->get_slot_amount(0) == 5);
	CHECK(inventory->get_slot_amount(1) == 2);
	CHECK(inventory->get_item("potion") == potion);

	Array added;
	Array args;
	args.push_back(potion);
	args.push_back(7);
	added.push_back(args);
	SIGNAL_CHECK("item_added", added);

	Array slots;
	Array first;
	first.push_back(0);
	Array second;
	second.push_back(1);
	slots.push_back(first);
	slots.push_back(second);
	SIGNAL_CHECK("slot_changed", slots);
	SIGNAL_UNWATCH(inventory, "item_added");
	SIGNAL_UNWATCH(inventory, "slot_changed");
	heap_delete(inventory);
}

TEST_CASE("[Inventory] An item that does not fit is rejected with the leftover") {
	Inventory *inventory = heap_new(Inventory);
	inventory->set_slot_count(1);
	SIGNAL_WATCH(inventory, "rejected");
	const Ref<ItemDefinition> gem = make_item("gem", 3);

	CHECK(inventory->get_room_for(gem) == 3);
	inventory->add_item(gem, 5);
	CHECK(inventory->get_count("gem") == 3);
	CHECK(inventory->get_room_for(gem) == 0);

	Array rejected;
	Array args;
	args.push_back(gem);
	args.push_back(2);
	rejected.push_back(args);
	SIGNAL_CHECK("rejected", rejected);
	SIGNAL_UNWATCH(inventory, "rejected");
	heap_delete(inventory);
}

TEST_CASE("[Inventory] Removing tells listeners and frees the slot") {
	Inventory *inventory = heap_new(Inventory);
	const Ref<ItemDefinition> gem = make_item("gem", 4);
	inventory->add_item(gem, 4);
	SIGNAL_WATCH(inventory, "item_removed");

	inventory->remove_item("gem", 3);
	CHECK(inventory->get_count("gem") == 1);

	Array removed;
	Array args;
	args.push_back(gem);
	args.push_back(3);
	removed.push_back(args);
	SIGNAL_CHECK("item_removed", removed);
	SIGNAL_UNWATCH(inventory, "item_removed");

	inventory->remove_item("gem", 1);
	CHECK(inventory->get_slot_item(0).is_null());
	CHECK(inventory->get_slot_amount(0) == 0);
	heap_delete(inventory);
}

TEST_CASE("[Inventory] Weight is read back and limits the room") {
	Inventory *inventory = heap_new(Inventory);
	inventory->set_max_weight(10.0f);
	const Ref<ItemDefinition> brick = make_item("brick", 99, 4.0f);

	CHECK(inventory->get_room_for(brick) == 2);
	inventory->add_item(brick, 5);
	CHECK(inventory->get_count("brick") == 2);
	CHECK(inventory->get_weight() == doctest::Approx(8.0f));
	heap_delete(inventory);
}

TEST_CASE("[Inventory] Moving and splitting slots tell listeners which slots changed") {
	Inventory *inventory = heap_new(Inventory);
	const Ref<ItemDefinition> arrow = make_item("arrow", 20);
	inventory->add_item(arrow, 10);
	SIGNAL_WATCH(inventory, "slot_changed");

	inventory->split_slot(0, 3, 4);
	CHECK(inventory->get_slot_amount(0) == 6);
	CHECK(inventory->get_slot_amount(3) == 4);

	Array slots;
	Array first;
	first.push_back(0);
	Array second;
	second.push_back(3);
	slots.push_back(first);
	slots.push_back(second);
	SIGNAL_CHECK("slot_changed", slots);

	inventory->move_slot(3, 0);
	CHECK(inventory->get_slot_amount(0) == 10);
	CHECK(inventory->get_slot_item(3).is_null());
	SIGNAL_UNWATCH(inventory, "slot_changed");
	heap_delete(inventory);
}

TEST_CASE("[Inventory] A bad slot or a bad argument prints an error and changes nothing") {
	Inventory *inventory = heap_new(Inventory);
	const Ref<ItemDefinition> arrow = make_item("arrow");
	MUTE_ERROR_PRINTING;
	inventory->add_item(Ref<ItemDefinition>(), 1);
	inventory->add_item(make_item(""), 1);
	inventory->add_item(arrow, 0);
	inventory->remove_item("arrow", 0);
	inventory->move_slot(0, 99);
	CHECK(inventory->get_slot_item(99).is_null());
	CHECK(inventory->get_slot_amount(-1) == 0);
	UNMUTE_ERROR_PRINTING;

	CHECK(inventory->get_count("arrow") == 0);
	heap_delete(inventory);
}

TEST_CASE("[Inventory] The contents save and load through the catalog") {
	TypedArray<ItemDefinition> catalog;
	catalog.push_back(make_item("potion", 5));
	catalog.push_back(make_item("key", 1));

	Inventory *source = heap_new(Inventory);
	source->set_catalog(catalog);
	source->add_item(catalog[0], 7);
	source->add_item(catalog[1], 1);
	const Array saved = source->get_contents();
	CHECK(saved.size() == source->get_slot_count());

	Inventory *target = heap_new(Inventory);
	target->set_catalog(catalog);
	target->add_item(catalog[1], 1);
	target->set_contents(saved);
	CHECK(target->get_count("potion") == 7);
	CHECK(target->get_count("key") == 1);
	CHECK(target->get_slot_amount(0) == 5);
	CHECK(target->get_slot_amount(1) == 2);
	CHECK(target->get_slot_amount(2) == 1);
	heap_delete(source);
	heap_delete(target);
}

TEST_CASE("[Inventory] Loading skips unknown items and entries it cannot read") {
	TypedArray<ItemDefinition> catalog;
	catalog.push_back(make_item("potion", 5));

	Array unknown;
	unknown.push_back("ghost");
	unknown.push_back(2);
	Array known_with_floats;
	known_with_floats.push_back("potion");
	known_with_floats.push_back(3.0);
	Array too_short;
	too_short.push_back("potion");
	Array wrong_types;
	wrong_types.push_back(4);
	wrong_types.push_back("x");
	Array contents;
	contents.push_back(unknown);
	contents.push_back(known_with_floats);
	contents.push_back(too_short);
	contents.push_back(wrong_types);
	contents.push_back(7);
	contents.push_back(Array());

	Inventory *inventory = heap_new(Inventory);
	inventory->set_catalog(catalog);
	MUTE_ERROR_PRINTING;
	inventory->set_contents(contents);
	UNMUTE_ERROR_PRINTING;
	CHECK(inventory->get_count("potion") == 3);
	CHECK(inventory->get_count("ghost") == 0);
	CHECK(inventory->get_slot_amount(0) == 0);
	CHECK(inventory->get_slot_amount(1) == 3);
	heap_delete(inventory);
}

TEST_CASE("[Inventory] Loading keeps only what the slots can hold") {
	TypedArray<ItemDefinition> catalog;
	catalog.push_back(make_item("potion", 5));
	Array entry;
	entry.push_back("potion");
	entry.push_back(50);
	Array contents;
	contents.push_back(entry);
	contents.push_back(entry);
	contents.push_back(entry);

	Inventory *inventory = heap_new(Inventory);
	inventory->set_slot_count(2);
	inventory->set_catalog(catalog);
	inventory->set_contents(contents);
	CHECK(inventory->get_count("potion") == 10);
	heap_delete(inventory);
}

TEST_CASE("[Inventory] Clearing empties it and tells the slots") {
	Inventory *inventory = heap_new(Inventory);
	inventory->add_item(make_item("a", 2), 3);
	SIGNAL_WATCH(inventory, "slot_changed");
	inventory->clear();
	CHECK(inventory->get_count("a") == 0);
	Array slots;
	Array first;
	first.push_back(0);
	Array second;
	second.push_back(1);
	slots.push_back(first);
	slots.push_back(second);
	SIGNAL_CHECK("slot_changed", slots);
	SIGNAL_UNWATCH(inventory, "slot_changed");
	heap_delete(inventory);
}

TEST_CASE("[Inventory] The slot count is clamped and shrinking reports what it drops") {
	Inventory *inventory = heap_new(Inventory);
	CHECK(inventory->get_slot_count() == 20);
	inventory->set_slot_count(0);
	CHECK(inventory->get_slot_count() == 1);
	inventory->set_slot_count(100000);
	CHECK(inventory->get_slot_count() == 4096);

	inventory->set_slot_count(3);
	inventory->add_item(make_item("a", 1), 3);
	SIGNAL_WATCH(inventory, "item_removed");
	inventory->set_slot_count(1);
	CHECK(inventory->get_count("a") == 1);
	Array removed;
	Array args;
	args.push_back(inventory->get_item("a"));
	args.push_back(1);
	removed.push_back(args);
	args = Array();
	args.push_back(inventory->get_item("a"));
	args.push_back(1);
	removed.push_back(args);
	SIGNAL_CHECK("item_removed", removed);
	SIGNAL_UNWATCH(inventory, "item_removed");
	heap_delete(inventory);
}

TEST_CASE("[Inventory] A catalog item with no id is a configuration warning") {
	Inventory *inventory = heap_new(Inventory);
	CHECK(inventory->get_configuration_warnings().is_empty());
	TypedArray<ItemDefinition> catalog;
	catalog.push_back(make_item("potion"));
	catalog.push_back(make_item(""));
	inventory->set_catalog(catalog);
	CHECK(inventory->get_configuration_warnings().size() == 1);
	CHECK(inventory->get_item("potion").is_valid());
	heap_delete(inventory);
}

} // namespace TestInventory
