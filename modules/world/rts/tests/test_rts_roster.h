/**************************************************************************/
/*  test_rts_roster.h                                                     */

#pragma once

#include "../rts_roster.h"

#include "tests/test_macros.h"

namespace TestRtsRoster {

static ObjectID oid(uint64_t in_value) {
	return ObjectID(in_value);
}

static Vector<uint64_t> list(const RtsRoster &in_roster) {
	Vector<uint64_t> ids;
	for (const ObjectID &id : in_roster) {
		ids.push_back(id);
	}
	return ids;
}

TEST_CASE("[RtsRoster] Units come back in the order they joined") {
	RtsRoster roster;
	CHECK(roster.add(oid(7)));
	CHECK(roster.add(oid(3)));
	CHECK(roster.add(oid(9)));
	CHECK_EQ(roster.size(), 3);
	CHECK(roster.has(oid(3)));
	CHECK_FALSE(roster.has(oid(4)));
	const Vector<uint64_t> ids = list(roster);
	REQUIRE_EQ(ids.size(), 3);
	CHECK_EQ(ids[0], 7);
	CHECK_EQ(ids[1], 3);
	CHECK_EQ(ids[2], 9);
}

TEST_CASE("[RtsRoster] A null id and a repeat are refused") {
	RtsRoster roster;
	CHECK_FALSE(roster.add(ObjectID()));
	CHECK(roster.add(oid(5)));
	CHECK_FALSE(roster.add(oid(5)));
	CHECK_EQ(roster.size(), 1);
	CHECK_FALSE(roster.remove(oid(6)));
	CHECK_FALSE(roster.remove(ObjectID()));
	CHECK_EQ(roster.size(), 1);
}

TEST_CASE("[RtsRoster] A removal keeps the order of the units left") {
	RtsRoster roster;
	for (uint64_t id = 1; id <= 5; id++) {
		roster.add(oid(id));
	}
	CHECK(roster.remove(oid(2)));
	CHECK(roster.remove(oid(5)));
	CHECK_FALSE(roster.has(oid(2)));
	CHECK_FALSE(roster.remove(oid(2)));
	const Vector<uint64_t> ids = list(roster);
	REQUIRE_EQ(ids.size(), 3);
	CHECK_EQ(ids[0], 1);
	CHECK_EQ(ids[1], 3);
	CHECK_EQ(ids[2], 4);
	CHECK(roster.add(oid(2)));
	CHECK_EQ(list(roster)[3], 2);
}

TEST_CASE("[RtsRoster] An empty roster and one with every unit removed iterate nothing") {
	RtsRoster roster;
	CHECK_EQ(list(roster).size(), 0);
	roster.add(oid(1));
	roster.add(oid(2));
	roster.remove(oid(1));
	roster.remove(oid(2));
	CHECK_EQ(roster.size(), 0);
	CHECK_EQ(list(roster).size(), 0);
}

TEST_CASE("[RtsRoster] Packing out the holes keeps order, size and every lookup") {
	RtsRoster roster;
	const uint64_t total = 1000;
	for (uint64_t id = 1; id <= total; id++) {
		roster.add(oid(id));
	}
	// Removing all but every tenth unit passes the packing limit many times over.
	for (uint64_t id = 1; id <= total; id++) {
		if (id % 10 != 0) {
			CHECK(roster.remove(oid(id)));
		}
	}
	CHECK_EQ(roster.size(), 100);
	const Vector<uint64_t> ids = list(roster);
	REQUIRE_EQ(ids.size(), 100);
	for (int i = 0; i < 100; i++) {
		CHECK_EQ(ids[i], uint64_t((i + 1) * 10));
		CHECK(roster.has(oid(ids[i])));
	}
	CHECK(roster.remove(oid(500)));
	CHECK_EQ(roster.size(), 99);
	CHECK_FALSE(roster.has(oid(500)));
}

} // namespace TestRtsRoster
