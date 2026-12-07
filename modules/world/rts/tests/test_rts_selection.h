/**************************************************************************/
/*  test_rts_selection.h                                                  */

#pragma once

#include "../rts_selection_set.h"

#include "tests/test_macros.h"

namespace TestRtsSelection {

static ObjectID id(uint64_t in_value) {
	return ObjectID(in_value);
}

static void pick(RtsSelectionSet &out_set, std::initializer_list<uint64_t> in_values_arg) {
	LocalVector<ObjectID> ids;
	for (const uint64_t value : in_values_arg) {
		ids.push_back(id(value));
	}
	out_set.replace(ids);
}

TEST_CASE("[RtsSelection] Replace swaps the set and keeps the order") {
	RtsSelectionSet set;
	pick(set, { 1, 2 });
	pick(set, { 5, 3, 4 });
	REQUIRE_EQ(set.size(), 3);
	CHECK(set.get_ids()[0] == id(5));
	CHECK(set.get_ids()[2] == id(4));
	CHECK_FALSE(set.has(id(1)));
}

TEST_CASE("[RtsSelection] Add, toggle and remove") {
	RtsSelectionSet set;
	set.add(id(1));
	set.add(id(2));
	set.toggle(id(2));
	CHECK_FALSE(set.has(id(2)));
	set.toggle(id(3));
	CHECK(set.has(id(3)));
	set.remove(id(1));
	CHECK_EQ(set.size(), 1);
	set.remove(id(9));
	CHECK_EQ(set.size(), 1);
	set.clear();
	CHECK(set.is_empty());
}

TEST_CASE("[RtsSelection] The set never holds an id twice or a null id") {
	RtsSelectionSet set;
	set.add(id(4));
	set.add(id(4));
	set.add(ObjectID());
	CHECK_EQ(set.size(), 1);
	pick(set, { 7, 7, 8, 0, 8 });
	CHECK_EQ(set.size(), 2);
}

TEST_CASE("[RtsSelection] Prune drops the ids that are gone") {
	RtsSelectionSet set;
	pick(set, { 1, 2, 3, 4 });
	set.prune([](ObjectID in_id_arg) { return uint64_t(in_id_arg) % 2 == 0; });
	REQUIRE_EQ(set.size(), 2);
	CHECK(set.get_ids()[0] == id(2));
	CHECK(set.get_ids()[1] == id(4));
	set.prune([](ObjectID) { return false; });
	CHECK(set.is_empty());
}

TEST_CASE("[RtsSelection] Groups store and recall") {
	RtsSelectionSet set;
	pick(set, { 1, 2 });
	set.assign_group(3);
	pick(set, { 9 });
	CHECK(set.has_group(3));
	set.recall_group(3);
	REQUIRE_EQ(set.size(), 2);
	CHECK(set.has(id(1)));
	CHECK(set.has(id(2)));
}

TEST_CASE("[RtsSelection] Assigning a group copies the set") {
	RtsSelectionSet set;
	pick(set, { 1, 2 });
	set.assign_group(0);
	set.add(id(3));
	set.assign_group(1);
	set.remove(id(1));
	set.recall_group(0);
	CHECK_EQ(set.size(), 2);
	set.recall_group(1);
	CHECK_EQ(set.size(), 3);
}

TEST_CASE("[RtsSelection] Recalling an empty or unknown group does nothing") {
	RtsSelectionSet set;
	pick(set, { 1, 2 });
	set.recall_group(5);
	set.recall_group(-1);
	set.recall_group(RtsSelectionSet::GROUP_COUNT);
	CHECK_EQ(set.size(), 2);
	set.assign_group(RtsSelectionSet::GROUP_COUNT);
	CHECK_FALSE(set.has_group(RtsSelectionSet::GROUP_COUNT));
	CHECK_FALSE(set.has_group(5));
}

TEST_CASE("[RtsSelection] Forget removes a unit from the set and every group") {
	RtsSelectionSet set;
	pick(set, { 1, 2 });
	set.assign_group(0);
	set.forget(id(1));
	CHECK_FALSE(set.has(id(1)));
	set.clear();
	set.recall_group(0);
	REQUIRE_EQ(set.size(), 1);
	CHECK(set.get_ids()[0] == id(2));
}

TEST_CASE("[RtsSelection] Keep first type drops the units of other kinds") {
	RtsSelectionSet set;
	pick(set, { 1, 2, 3, 4 });
	// Ids 1 and 3 are knights and the rest are archers.
	const auto type_of = [](ObjectID in_id_arg) { return StringName(uint64_t(in_id_arg) % 2 == 1 ? "Knight" : "Archer"); };
	set.keep_first_type(type_of);
	REQUIRE_EQ(set.size(), 2);
	CHECK(set.has(id(1)));
	CHECK(set.has(id(3)));
	RtsSelectionSet empty;
	empty.keep_first_type(type_of);
	CHECK(empty.is_empty());
}

} // namespace TestRtsSelection
