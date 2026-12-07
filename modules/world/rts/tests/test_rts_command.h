/**************************************************************************/
/*  test_rts_command.h                                                    */

#pragma once

#include "../rts_command.h"

#include "tests/test_macros.h"

namespace TestRtsCommand {

static ObjectID id(uint64_t in_value) {
	return ObjectID(in_value);
}

static RtsCommand move_to(float in_x_arg) {
	return RtsCommand(RtsCommandKind::MOVE, Vector3(in_x_arg, 0, 0));
}

TEST_CASE("[RtsCommand] A command keeps what it was made with") {
	const RtsCommand command(RtsCommandKind::ATTACK, Vector3(1, 2, 3), id(9), 4);
	CHECK(command.get_kind() == RtsCommandKind::ATTACK);
	CHECK(command.get_point() == Vector3(1, 2, 3));
	CHECK(command.get_target() == id(9));
	CHECK_EQ(command.get_amount(), 4);
}

TEST_CASE("[RtsCommand] A point that is not a number is the origin and an amount below zero is zero") {
	const RtsCommand nan_point(RtsCommandKind::MOVE, Vector3(Math::NaN, 1, 1));
	CHECK(nan_point.get_point() == Vector3());
	const RtsCommand infinite(RtsCommandKind::MOVE, Vector3(1, Math::INF, 1));
	CHECK(infinite.get_point() == Vector3());
	const RtsCommand negative(RtsCommandKind::BUILD, Vector3(), ObjectID(), -3);
	CHECK_EQ(negative.get_amount(), 0);
}

TEST_CASE("[RtsCommand] A plain order replaces every order in the line") {
	RtsCommandQueue queue;
	queue.issue(move_to(1), false);
	queue.issue(move_to(2), true);
	queue.issue(move_to(3), false);
	REQUIRE_EQ(queue.size(), 1);
	CHECK(queue.get_front()->get_point() == Vector3(3, 0, 0));
}

TEST_CASE("[RtsCommand] A queued order joins the back and orders come out oldest first") {
	RtsCommandQueue queue;
	queue.issue(move_to(1), false);
	queue.issue(move_to(2), true);
	queue.issue(move_to(3), true);
	REQUIRE_EQ(queue.size(), 3);
	for (int expected = 1; expected <= 3; expected++) {
		REQUIRE(queue.get_front() != nullptr);
		CHECK(queue.get_front()->get_point() == Vector3(float(expected), 0, 0));
		queue.drop_front();
	}
	CHECK(queue.is_empty());
}

TEST_CASE("[RtsCommand] The line stops at its cap and keeps the oldest orders") {
	RtsCommandQueue queue;
	for (int i = 0; i < RtsCommandQueue::MAX_COMMANDS + 8; i++) {
		queue.issue(move_to(float(i)), i > 0);
	}
	CHECK_EQ(queue.size(), RtsCommandQueue::MAX_COMMANDS);
	CHECK(queue.is_full());
	CHECK(queue.get_front()->get_point() == Vector3(0, 0, 0));
}

TEST_CASE("[RtsCommand] A plain order lands on a full line") {
	RtsCommandQueue queue;
	for (int i = 0; i < RtsCommandQueue::MAX_COMMANDS; i++) {
		queue.issue(move_to(float(i)), i > 0);
	}
	queue.issue(move_to(99), false);
	REQUIRE_EQ(queue.size(), 1);
	CHECK(queue.get_front()->get_point() == Vector3(99, 0, 0));
}

TEST_CASE("[RtsCommand] A stop clears the line, and an empty line has no front") {
	RtsCommandQueue queue;
	CHECK(queue.get_front() == nullptr);
	// Dropping from an empty line is harmless.
	queue.drop_front();
	queue.issue(move_to(1), false);
	queue.issue(move_to(2), true);
	queue.clear();
	CHECK(queue.is_empty());
	CHECK(queue.get_front() == nullptr);
}

} // namespace TestRtsCommand
