/**************************************************************************/
/*  test_inventory_table.h                                                */

#pragma once

#include "../inventory_table.h"

#include "tests/test_macros.h"

namespace TestInventoryTable {

static ItemRules stack_of(int in_max_stack, float in_unit_weight = 0.0f) {
	ItemRules rules;
	rules.max_stack = in_max_stack;
	rules.unit_weight = in_unit_weight;
	return rules;
}

static InventoryTable make_table(int in_slots) {
	InventoryTable table;
	table.resize(in_slots);
	return table;
}

TEST_CASE("[InventoryTable] Adding fills the open stacks before the empty slots") {
	InventoryTable table = make_table(4);
	table.add("arrow", 15, stack_of(10));
	CHECK(table.get_slot(0).count == 10);
	CHECK(table.get_slot(1).count == 5);
	CHECK(table.get_slot(2).is_empty());

	table.add("arrow", 7, stack_of(10));
	CHECK(table.get_slot(1).count == 10);
	CHECK(table.get_slot(2).count == 2);
	CHECK(table.get_count("arrow") == 22);
}

TEST_CASE("[InventoryTable] What does not fit is reported as rejected") {
	InventoryTable table = make_table(2);
	table.add("gem", 5, stack_of(2));
	CHECK(table.get_count("gem") == 4);

	const LocalVector<InventoryTable::Change> &changes = table.get_changes();
	const InventoryTable::Change &last = changes[changes.size() - 1];
	CHECK(last.kind == InventoryTable::CHANGE_REJECTED);
	CHECK(last.count == 1);
	CHECK(table.get_room_for("gem", stack_of(2)) == 0);
	CHECK(table.get_room_for("other", stack_of(2)) == 0);
}

TEST_CASE("[InventoryTable] The room counts open stack space, empty slots and a different item") {
	InventoryTable table = make_table(3);
	table.add("a", 3, stack_of(5));
	CHECK(table.get_room_for("a", stack_of(5)) == 12);
	CHECK(table.get_room_for("b", stack_of(4)) == 8);
}

TEST_CASE("[InventoryTable] Weight limits the count in whole units") {
	InventoryTable table = make_table(10);
	table.set_max_weight(1.0f);
	table.add("rock", 10, stack_of(99, 0.3f));
	CHECK(table.get_count("rock") == 3);
	CHECK(table.get_weight() == doctest::Approx(0.9f));

	table.remove("rock", 2);
	CHECK(table.get_weight() == doctest::Approx(0.3f));
	CHECK(table.get_room_for("rock", stack_of(99, 0.3f)) == 2);
}

TEST_CASE("[InventoryTable] A float sum does not cost a unit at the limit") {
	InventoryTable table = make_table(4);
	table.set_max_weight(0.3f);
	table.add("feather", 3, stack_of(99, 0.1f));
	CHECK(table.get_count("feather") == 3);
}

TEST_CASE("[InventoryTable] A weight of zero or no limit never blocks") {
	InventoryTable table = make_table(2);
	table.set_max_weight(1.0f);
	table.add("light", 50, stack_of(99, 0.0f));
	CHECK(table.get_count("light") == 50);

	InventoryTable open = make_table(2);
	open.add("heavy", 50, stack_of(99, 1000.0f));
	CHECK(open.get_count("heavy") == 50);
}

TEST_CASE("[InventoryTable] Removing takes the last stack first and stops at what is held") {
	InventoryTable table = make_table(3);
	table.add("gem", 25, stack_of(10));
	table.remove("gem", 7);
	CHECK(table.get_slot(0).count == 10);
	CHECK(table.get_slot(1).count == 8);
	CHECK(table.get_slot(2).count == 0);
	CHECK(table.get_slot(2).item == StringName());

	table.clear_changes();
	table.remove("gem", 100);
	CHECK(table.get_count("gem") == 0);
	const LocalVector<InventoryTable::Change> &changes = table.get_changes();
	const InventoryTable::Change &last = changes[changes.size() - 1];
	CHECK(last.kind == InventoryTable::CHANGE_REMOVED);
	CHECK(last.count == 18);
}

TEST_CASE("[InventoryTable] Removing an item that is not held changes nothing") {
	InventoryTable table = make_table(2);
	table.add("a", 3, stack_of(5));
	table.clear_changes();
	table.remove("b", 2);
	CHECK(table.get_changes().is_empty());
}

TEST_CASE("[InventoryTable] Moving into an empty slot, onto the same item and onto another item") {
	InventoryTable table = make_table(4);
	table.add("a", 4, stack_of(5));
	table.add("b", 2, stack_of(5));
	table.move(0, 3);
	CHECK(table.get_slot(0).is_empty());
	CHECK(table.get_slot(3).item == StringName("a"));
	CHECK(table.get_slot(3).count == 4);

	table.move(1, 3);
	CHECK(table.get_slot(1).item == StringName("a"));
	CHECK(table.get_slot(1).count == 4);
	CHECK(table.get_slot(3).item == StringName("b"));
}

TEST_CASE("[InventoryTable] Moving onto a stack with little room moves only what fits") {
	InventoryTable table = make_table(2);
	table.place(0, "a", 4, stack_of(5));
	table.place(1, "a", 3, stack_of(5));
	table.move(1, 0);
	CHECK(table.get_slot(0).count == 5);
	CHECK(table.get_slot(1).count == 2);

	table.clear_changes();
	table.move(1, 0);
	CHECK(table.get_changes().is_empty());
	CHECK(table.get_slot(1).count == 2);
}

TEST_CASE("[InventoryTable] Moves with a bad slot, the same slot or an empty source do nothing") {
	InventoryTable table = make_table(3);
	table.add("a", 2, stack_of(5));
	table.clear_changes();
	table.move(0, 0);
	table.move(0, 9);
	table.move(-1, 0);
	table.move(2, 0);
	CHECK(table.get_changes().is_empty());
	CHECK(table.get_slot(0).count == 2);
}

TEST_CASE("[InventoryTable] Splitting moves part of a stack into an empty slot") {
	InventoryTable table = make_table(3);
	table.add("a", 8, stack_of(10));
	table.split(0, 2, 3);
	CHECK(table.get_slot(0).count == 5);
	CHECK(table.get_slot(2).count == 3);
	CHECK(table.get_slot(2).item == StringName("a"));
	CHECK(table.get_slot(2).rules.max_stack == 10);
}

TEST_CASE("[InventoryTable] A split that cannot happen changes nothing") {
	InventoryTable table = make_table(3);
	table.add("a", 8, stack_of(10));
	table.add("b", 2, stack_of(10));
	table.clear_changes();
	table.split(0, 1, 2);
	table.split(0, 2, 0);
	table.split(0, 2, 8);
	table.split(0, 2, 20);
	table.split(2, 1, 1);
	CHECK(table.get_changes().is_empty());
}

TEST_CASE("[InventoryTable] Placing a slot cuts the count to the stack size and counts its weight") {
	InventoryTable table = make_table(3);
	table.place(1, "gem", 50, stack_of(9, 2.0f));
	CHECK(table.get_slot(1).count == 9);
	CHECK(table.get_weight() == doctest::Approx(18.0f));

	table.place(1, StringName(), 4, stack_of(9, 2.0f));
	CHECK(table.get_slot(1).is_empty());
	CHECK(table.get_weight() == doctest::Approx(0.0f));
}

TEST_CASE("[InventoryTable] Clearing empties every slot and the weight") {
	InventoryTable table = make_table(3);
	table.add("a", 4, stack_of(2, 1.0f));
	table.clear_changes();
	table.clear();
	CHECK(table.get_count("a") == 0);
	CHECK(table.get_weight() == doctest::Approx(0.0f));
	CHECK(table.get_changes().size() == 2);
}

TEST_CASE("[InventoryTable] Shrinking drops the slots past the end and reports what they held") {
	InventoryTable table = make_table(4);
	table.add("a", 18, stack_of(5));
	table.clear_changes();
	table.resize(2);
	CHECK(table.get_size() == 2);
	CHECK(table.get_count("a") == 10);

	const LocalVector<InventoryTable::Change> &changes = table.get_changes();
	REQUIRE(changes.size() == 2);
	CHECK(changes[0].kind == InventoryTable::CHANGE_REMOVED);
	CHECK(changes[0].count == 5);
	CHECK(changes[1].count == 3);
}

TEST_CASE("[InventoryTable] The size stays between one and the cap") {
	InventoryTable table;
	table.resize(0);
	CHECK(table.get_size() == 1);
	table.resize(100000);
	CHECK(table.get_size() == InventoryTable::MAX_SLOTS);
}

TEST_CASE("[InventoryTable] Each touched slot is queued once, then the totals") {
	InventoryTable table = make_table(3);
	table.add("a", 7, stack_of(5));
	const LocalVector<InventoryTable::Change> &changes = table.get_changes();
	REQUIRE(changes.size() == 3);
	CHECK(changes[0].kind == InventoryTable::CHANGE_SLOT);
	CHECK(changes[0].slot == 0);
	CHECK(changes[1].slot == 1);
	CHECK(changes[2].kind == InventoryTable::CHANGE_ADDED);
	CHECK(changes[2].count == 7);
}

TEST_CASE("[InventoryTable] A bad add changes nothing") {
	InventoryTable table = make_table(2);
	table.add(StringName(), 3, stack_of(5));
	table.add("a", 0, stack_of(5));
	table.add("a", -2, stack_of(5));
	CHECK(table.get_changes().is_empty());
}

TEST_CASE("[InventoryTable] A stack size below one is treated as one") {
	InventoryTable table = make_table(3);
	table.add("a", 2, stack_of(0));
	CHECK(table.get_slot(0).count == 1);
	CHECK(table.get_slot(1).count == 1);
}

} // namespace TestInventoryTable
