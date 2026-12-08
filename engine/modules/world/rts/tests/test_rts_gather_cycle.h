/**************************************************************************/
/*  test_rts_gather_cycle.h                                               */

#pragma once

#include "../rts_gather.h"

#include "tests/test_macros.h"

namespace TestRtsGatherCycle {

using RtsGather::Action;
using RtsGather::View;

TEST_CASE("[RtsGather] A worker walks to the node, harvests, walks home, empties and goes back") {
	View view;
	view.capacity = 10.0f;
	view.node_has_stock = true;
	view.has_drop_off = true;
	CHECK(RtsGather::decide(view) == Action::GO_TO_NODE);
	view.node_in_reach = true;
	CHECK(RtsGather::decide(view) == Action::HARVEST);
	view.carried = 10.0f;
	CHECK(RtsGather::decide(view) == Action::GO_TO_DROP_OFF);
	view.drop_off_in_reach = true;
	CHECK(RtsGather::decide(view) == Action::DEPOSIT);
	view.carried = 0.0f;
	view.node_in_reach = false;
	view.drop_off_in_reach = false;
	CHECK(RtsGather::decide(view) == Action::GO_TO_NODE);
}

TEST_CASE("[RtsGather] A node that ran dry sends a loaded worker home and lets an empty one go") {
	View view;
	view.capacity = 10.0f;
	view.has_drop_off = true;
	CHECK(RtsGather::decide(view) == Action::FINISH);
	view.carried = 4.0f;
	CHECK(RtsGather::decide(view) == Action::GO_TO_DROP_OFF);
	view.drop_off_in_reach = true;
	CHECK(RtsGather::decide(view) == Action::DEPOSIT);
}

TEST_CASE("[RtsGather] A load with no drop off blocks the worker, an empty worker needs none") {
	View view;
	view.capacity = 10.0f;
	view.node_has_stock = true;
	view.node_in_reach = true;
	CHECK(RtsGather::decide(view) == Action::HARVEST);
	view.carried = 10.0f;
	CHECK(RtsGather::decide(view) == Action::BLOCKED);
}

TEST_CASE("[RtsGather] A step takes the rate unless the hands or the node run out first") {
	CHECK(RtsGather::get_harvest_amount(2.0f, 0.5f, 10.0f, 10.0f) == doctest::Approx(1.0f));
	CHECK(RtsGather::get_harvest_amount(2.0f, 0.5f, 0.4f, 10.0f) == doctest::Approx(0.4f));
	CHECK(RtsGather::get_harvest_amount(2.0f, 0.5f, 10.0f, 0.25f) == doctest::Approx(0.25f));
	CHECK(RtsGather::get_harvest_amount(2.0f, 0.5f, -1.0f, 10.0f) == doctest::Approx(0.0f));
	CHECK(RtsGather::get_harvest_amount(-2.0f, 0.5f, 10.0f, 10.0f) == doctest::Approx(0.0f));
	CHECK(RtsGather::get_harvest_amount(NAN, 0.5f, 10.0f, 10.0f) == doctest::Approx(0.0f));
	CHECK(RtsGather::get_harvest_amount(2.0f, 0.5f, 10.0f, NAN) == doctest::Approx(0.0f));
}

} // namespace TestRtsGatherCycle
