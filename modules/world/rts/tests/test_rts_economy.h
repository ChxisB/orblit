/**************************************************************************/
/*  test_rts_economy.h                                                    */

#pragma once

#include "../rts_production_queue.h"

#include "tests/test_macros.h"

namespace TestRtsEconomy {

static RtsCost cost_of(float in_wood, float in_gold = 0.0f) {
	RtsCost cost;
	cost.push_back({ StringName("wood"), in_wood });
	if (in_gold > 0.0f) {
		cost.push_back({ StringName("gold"), in_gold });
	}
	return cost;
}

static void run(RtsProductionQueue &out_queue_arg, RtsEconomy &out_economy, int in_steps, float in_delta_arg) {
	for (int i = 0; i < in_steps; i++) {
		out_queue_arg.advance(out_economy, in_delta_arg);
	}
}

TEST_CASE("[RtsEconomy] Deposit and read, and an unknown resource is zero") {
	RtsEconomy economy;
	economy.deposit("wood", 40.0f);
	economy.deposit("wood", 10.0f);
	CHECK(Math::is_equal_approx(economy.get_amount("wood"), 50.0f));
	CHECK_EQ(economy.get_amount("stone"), 0.0f);
	economy.deposit("wood", -5.0f);
	economy.deposit("wood", float(Math::NaN));
	CHECK(Math::is_equal_approx(economy.get_amount("wood"), 50.0f));
}

TEST_CASE("[RtsEconomy] Spend takes all of the cost or none of it") {
	RtsEconomy economy;
	economy.deposit("wood", 50.0f);
	economy.deposit("gold", 5.0f);
	const RtsCost too_dear = cost_of(10.0f, 100.0f);
	CHECK_FALSE(economy.can_afford(too_dear));
	economy.spend(too_dear);
	CHECK(Math::is_equal_approx(economy.get_amount("wood"), 50.0f));
	CHECK(Math::is_equal_approx(economy.get_amount("gold"), 5.0f));
	const RtsCost fair = cost_of(20.0f, 5.0f);
	CHECK(economy.can_afford(fair));
	economy.spend(fair);
	CHECK(Math::is_equal_approx(economy.get_amount("wood"), 30.0f));
	CHECK(Math::is_equal_approx(economy.get_amount("gold"), 0.0f));
}

TEST_CASE("[RtsEconomy] A cap holds income") {
	RtsEconomy economy;
	economy.set_cap("wood", 100.0f);
	economy.deposit("wood", 80.0f);
	economy.deposit("wood", 80.0f);
	CHECK(Math::is_equal_approx(economy.get_amount("wood"), 100.0f));
	economy.set_cap("wood", 60.0f);
	CHECK(Math::is_equal_approx(economy.get_amount("wood"), 60.0f));
	economy.set_cap("wood", -1.0f);
	economy.deposit("wood", 500.0f);
	CHECK(Math::is_equal_approx(economy.get_amount("wood"), 560.0f));
}

TEST_CASE("[RtsEconomy] Progress pays the cost evenly") {
	RtsEconomy economy;
	economy.deposit("wood", 100.0f);
	RtsProductionQueue queue;
	queue.enqueue(3, 10.0f, cost_of(100.0f));
	run(queue, economy, 5, 1.0f);
	CHECK(Math::is_equal_approx(economy.get_amount("wood"), 50.0f));
	CHECK(Math::is_equal_approx(queue.get_progress(), 0.5f));
	CHECK_FALSE(queue.is_stalled());
}

TEST_CASE("[RtsEconomy] A short team stalls the work and it resumes when the team can pay") {
	RtsEconomy economy;
	economy.deposit("wood", 30.0f);
	RtsProductionQueue queue;
	queue.enqueue(0, 10.0f, cost_of(100.0f));
	run(queue, economy, 8, 1.0f);
	CHECK(queue.is_stalled());
	CHECK(Math::is_equal_approx(queue.get_progress(), 0.3f));
	CHECK(Math::abs(economy.get_amount("wood")) < 0.01f);
	economy.deposit("wood", 100.0f);
	run(queue, economy, 7, 1.0f);
	CHECK_FALSE(queue.is_stalled());
	CHECK_EQ(queue.get_finished(), 0);
	CHECK(Math::is_equal_approx(economy.get_amount("wood"), 30.0f));
}

TEST_CASE("[RtsEconomy] A cancel refunds what was paid") {
	RtsEconomy economy;
	economy.deposit("wood", 100.0f);
	economy.deposit("gold", 50.0f);
	RtsProductionQueue queue;
	queue.enqueue(1, 10.0f, cost_of(100.0f, 50.0f));
	run(queue, economy, 4, 1.0f);
	CHECK(Math::is_equal_approx(economy.get_amount("wood"), 60.0f));
	queue.cancel(0, economy);
	CHECK(queue.is_empty());
	CHECK(Math::is_equal_approx(economy.get_amount("wood"), 100.0f));
	CHECK(Math::is_equal_approx(economy.get_amount("gold"), 50.0f));
}

TEST_CASE("[RtsEconomy] A cancel behind the front refunds nothing and a bad index is ignored") {
	RtsEconomy economy;
	economy.deposit("wood", 100.0f);
	RtsProductionQueue queue;
	queue.enqueue(1, 10.0f, cost_of(50.0f));
	queue.enqueue(2, 10.0f, cost_of(50.0f));
	run(queue, economy, 2, 1.0f);
	const float before = economy.get_amount("wood");
	queue.cancel(1, economy);
	CHECK_EQ(queue.size(), 1);
	CHECK(Math::is_equal_approx(economy.get_amount("wood"), before));
	queue.cancel(5, economy);
	queue.cancel(-1, economy);
	CHECK_EQ(queue.size(), 1);
}

TEST_CASE("[RtsEconomy] The queue reports an item done once and starts the next") {
	RtsEconomy economy;
	RtsProductionQueue queue;
	queue.enqueue(7, 1.0f, RtsCost());
	queue.enqueue(8, 1.0f, RtsCost());
	int reports = 0;
	int last = -1;
	for (int i = 0; i < 20; i++) {
		queue.advance(economy, 0.1f);
		if (queue.get_finished() >= 0) {
			reports++;
			last = queue.get_finished();
		}
	}
	CHECK_EQ(reports, 2);
	CHECK_EQ(last, 8);
	queue.advance(economy, 0.1f);
	CHECK_EQ(queue.get_finished(), -1);
	CHECK(queue.is_empty());
}

TEST_CASE("[RtsEconomy] A zero build time finishes in one step and pays the whole cost") {
	RtsEconomy economy;
	economy.deposit("wood", 40.0f);
	RtsProductionQueue queue;
	queue.enqueue(4, 0.0f, cost_of(40.0f));
	queue.advance(economy, 0.016f);
	CHECK_EQ(queue.get_finished(), 4);
	CHECK(Math::abs(economy.get_amount("wood")) < 0.01f);
	CHECK(queue.is_empty());
}

TEST_CASE("[RtsEconomy] The queue holds five items") {
	RtsProductionQueue queue;
	for (int i = 0; i < 8; i++) {
		queue.enqueue(i, 5.0f, RtsCost());
	}
	CHECK_EQ(queue.size(), RtsProductionQueue::MAX_ITEMS);
	CHECK(queue.is_full());
}

TEST_CASE("[RtsEconomy] A step with a delta that is not a number does nothing") {
	RtsEconomy economy;
	economy.deposit("wood", 10.0f);
	RtsProductionQueue queue;
	queue.enqueue(0, 5.0f, cost_of(10.0f));
	queue.advance(economy, float(Math::NaN));
	queue.advance(economy, -3.0f);
	CHECK(Math::abs(queue.get_progress()) < 0.0001f);
	CHECK(Math::is_equal_approx(economy.get_amount("wood"), 10.0f));
}

} // namespace TestRtsEconomy
