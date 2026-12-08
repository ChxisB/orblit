/**************************************************************************/
/*  test_failover_history.h                                               */

#pragma once

#include "../failover_history.h"

#include "tests/test_macros.h"

namespace TestFailoverHistory {

TEST_CASE("[Failover][History] A put envelope is found by its tick") {
	FailoverHistory history(3);
	const int64_t values[3] = { 4, -5, 6 };
	CHECK(history.find(7) == nullptr);
	history.put(7, values);
	const int64_t *found = history.find(7);
	REQUIRE(found != nullptr);
	CHECK(found[0] == 4);
	CHECK(found[1] == -5);
	CHECK(found[2] == 6);
	CHECK(history.find(8) == nullptr);
}

TEST_CASE("[Failover][History] A tick that is a whole depth later pushes the old one out") {
	FailoverHistory history(1);
	const int64_t first = 1;
	const int64_t second = 2;
	history.put(5, &first);
	history.put(5 + FailoverHistory::DEPTH, &second);
	CHECK(history.find(5) == nullptr);
	const int64_t *found = history.find(5 + FailoverHistory::DEPTH);
	REQUIRE(found != nullptr);
	CHECK(*found == 2);
}

TEST_CASE("[Failover][History] The ticks within one depth are all kept") {
	FailoverHistory history(1);
	for (int64_t t = 100; t < 100 + FailoverHistory::DEPTH; t++) {
		history.put(t, &t);
	}
	for (int64_t t = 100; t < 100 + FailoverHistory::DEPTH; t++) {
		const int64_t *found = history.find(t);
		REQUIRE(found != nullptr);
		CHECK(*found == t);
	}
}

TEST_CASE("[Failover][History] A negative tick is never stored or found") {
	FailoverHistory history(1);
	const int64_t value = 9;
	history.put(-1, &value);
	CHECK(history.find(-1) == nullptr);
	CHECK(history.find(FailoverHistory::DEPTH - 1) == nullptr);
}

TEST_CASE("[Failover][History] Clearing forgets every tick") {
	FailoverHistory history(1);
	const int64_t value = 9;
	history.put(3, &value);
	history.clear();
	CHECK(history.find(3) == nullptr);
}

} // namespace TestFailoverHistory
