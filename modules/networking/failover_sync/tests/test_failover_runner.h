/**************************************************************************/
/*  test_failover_runner.h                                                */

#pragma once

#include "../failover_runner.h"
#include "test_failover_game.h"

#include "tests/test_macros.h"

namespace TestFailoverRunner {

using TestFailoverGame::SLOT_COUNT;
using TestFailoverGame::SLOT_STEPS;
using TestFailoverGame::SLOT_SUM;
using TestFailoverGame::ToyGame;

FailoverConfig runner_config() {
	FailoverConfig config;
	config.players = 3;
	config.slots = SLOT_COUNT;
	return config;
}

// A varied input for a seat at a tick, the same for every runner.
int64_t input_for(int in_seat, int64_t in_tick) {
	return (in_tick * 7 + in_seat * 13) % 5 - 2;
}

TEST_CASE("[Failover][Runner] A new runner is at tick 0 with an empty envelope") {
	ToyGame game;
	FailoverRunner runner(runner_config(), game);
	CHECK(runner.get_tick() == 0);
	CHECK(runner.get_envelope_size() == 3 + SLOT_COUNT);
	for (int i = 0; i < runner.get_envelope_size(); i++) {
		CHECK(runner.get_envelope()[i] == 0);
	}
}

TEST_CASE("[Failover][Runner] A start value is set before the first tick only") {
	ToyGame game;
	FailoverRunner runner(runner_config(), game);
	CHECK(runner.set_start_value(SLOT_SUM, 40) == OK);
	CHECK(runner.get_state()[SLOT_SUM] == 40);
	CHECK(runner.set_start_value(-1, 1) == ERR_INVALID_PARAMETER);
	CHECK(runner.set_start_value(SLOT_COUNT, 1) == ERR_INVALID_PARAMETER);
	runner.step();
	CHECK(runner.set_start_value(SLOT_SUM, 1) == ERR_UNAVAILABLE);
}

TEST_CASE("[Failover][Runner] A seat with no input for a tick repeats its last one") {
	ToyGame game;
	FailoverRunner runner(runner_config(), game);
	REQUIRE(runner.receive_input(1, 0, 5) == OK);
	runner.step();
	CHECK(runner.get_applied()[1] == 5);
	runner.step();
	CHECK(runner.get_applied()[1] == 5);
	REQUIRE(runner.receive_input(1, 2, -4) == OK);
	runner.step();
	CHECK(runner.get_applied()[1] == -4);
	runner.step();
	CHECK(runner.get_applied()[1] == -4);
	CHECK(runner.get_envelope()[1] == -4);
	CHECK(runner.get_applied()[0] == 0);
}

TEST_CASE("[Failover][Runner] The first input for a tick wins") {
	ToyGame game;
	FailoverRunner runner(runner_config(), game);
	CHECK(runner.receive_input(2, 3, 9) == OK);
	CHECK(runner.receive_input(2, 3, 8) == ERR_ALREADY_IN_USE);
	for (int i = 0; i < 4; i++) {
		runner.step();
	}
	CHECK(runner.get_applied()[2] == 9);
}

TEST_CASE("[Failover][Runner] An input for a tick that has run is refused") {
	ToyGame game;
	FailoverRunner runner(runner_config(), game);
	runner.step();
	runner.step();
	CHECK(runner.receive_input(1, 1, 3) == ERR_INVALID_PARAMETER);
	CHECK(runner.receive_input(1, 2, 3) == OK);
}

TEST_CASE("[Failover][Runner] An input too far ahead or from a seat that is not there is refused") {
	ToyGame game;
	FailoverRunner runner(runner_config(), game);
	CHECK(runner.receive_input(1, FailoverConfig::MAX_LEAD, 3) == OK);
	CHECK(runner.receive_input(1, FailoverConfig::MAX_LEAD + 1, 3) == ERR_INVALID_PARAMETER);
	CHECK(runner.receive_input(3, 1, 3) == ERR_INVALID_PARAMETER);
	CHECK(runner.receive_input(-1, 1, 3) == ERR_INVALID_PARAMETER);
	CHECK(runner.receive_input(1, INT64_MAX, 3) == ERR_INVALID_PARAMETER);
}

TEST_CASE("[Failover][Runner] Inputs held far ahead do not clash with later ones") {
	ToyGame game;
	FailoverRunner runner(runner_config(), game);
	for (int64_t t = 0; t < 1000; t++) {
		REQUIRE(runner.receive_input(1, t + FailoverConfig::MAX_LEAD, t) == OK);
		runner.step();
	}
	CHECK(runner.get_tick() == 1000);
	// The input for tick 999 was given at tick 759, and held through 240 ticks.
	CHECK(runner.get_applied()[1] == 999 - FailoverConfig::MAX_LEAD);
}

TEST_CASE("[Failover][Runner] A step with given inputs equals a step with held ones") {
	ToyGame held_game;
	ToyGame given_game;
	FailoverRunner held(runner_config(), held_game);
	FailoverRunner given(runner_config(), given_game);
	for (int64_t t = 0; t < 50; t++) {
		int64_t inputs[3];
		for (int seat = 0; seat < 3; seat++) {
			inputs[seat] = input_for(seat, t);
			REQUIRE(held.receive_input(seat, t, inputs[seat]) == OK);
		}
		held.step();
		given.step_with(inputs);
		CHECK(held.get_hash() == given.get_hash());
	}
	CHECK(held.get_state()[SLOT_STEPS] == 50);
}

TEST_CASE("[Failover][Runner] The step reports the inputs it ran with") {
	ToyGame game;
	FailoverRunner runner(runner_config(), game);
	for (int seat = 0; seat < 3; seat++) {
		REQUIRE(runner.receive_input(seat, 0, seat + 10) == OK);
	}
	runner.step();
	for (int seat = 0; seat < 3; seat++) {
		CHECK(runner.get_applied()[seat] == seat + 10);
	}
}

TEST_CASE("[Failover][Runner] A runner loaded from an envelope steps the same as the original") {
	ToyGame game_a;
	ToyGame game_b;
	FailoverRunner a(runner_config(), game_a);
	FailoverRunner b(runner_config(), game_b);
	for (int64_t t = 0; t < 40; t++) {
		for (int seat = 0; seat < 3; seat++) {
			REQUIRE(a.receive_input(seat, t, input_for(seat, t)) == OK);
		}
		a.step();
	}
	b.load_envelope(a.get_tick(), a.get_envelope());
	CHECK(b.get_hash() == a.get_hash());
	for (int64_t t = 40; t < 60; t++) {
		for (int seat = 0; seat < 3; seat++) {
			REQUIRE(a.receive_input(seat, t, input_for(seat, t)) == OK);
			REQUIRE(b.receive_input(seat, t, input_for(seat, t)) == OK);
		}
		a.step();
		b.step();
		CHECK(a.get_hash() == b.get_hash());
	}
}

TEST_CASE("[Failover][Runner] A runner that goes back to an earlier envelope replays to the same state") {
	ToyGame game_a;
	ToyGame game_b;
	FailoverRunner a(runner_config(), game_a);
	FailoverRunner b(runner_config(), game_b);
	LocalVector<int64_t> saved;
	for (int64_t t = 0; t < 50; t++) {
		if (t == 30) {
			saved.resize(a.get_envelope_size());
			memcpy(saved.ptr(), a.get_envelope(), sizeof(int64_t) * a.get_envelope_size());
		}
		for (int seat = 0; seat < 3; seat++) {
			REQUIRE(a.receive_input(seat, t, input_for(seat, t)) == OK);
			REQUIRE(b.receive_input(seat, t, input_for(seat, t)) == OK);
		}
		a.step();
		b.step();
	}
	// B drops back to tick 30 and replays the inputs it still holds.
	b.load_envelope(30, saved.ptr());
	CHECK(b.get_tick() == 30);
	for (int t = 30; t < 50; t++) {
		b.step();
	}
	CHECK(b.get_tick() == 50);
	CHECK(b.get_hash() == a.get_hash());
}

TEST_CASE("[Failover][Runner] Inputs that came ahead stay held after a load") {
	ToyGame game_a;
	ToyGame game_b;
	FailoverRunner a(runner_config(), game_a);
	FailoverRunner b(runner_config(), game_b);
	REQUIRE(b.receive_input(1, 5, 77) == OK);
	a.step();
	b.load_envelope(a.get_tick(), a.get_envelope());
	CHECK(b.receive_input(1, 5, 78) == ERR_ALREADY_IN_USE);
	for (int i = 0; i < 6; i++) {
		b.step();
	}
	CHECK(b.get_applied()[1] == 77);
}

TEST_CASE("[Failover][Runner] The hash covers the last inputs as well as the state") {
	ToyGame game_a;
	ToyGame game_b;
	FailoverRunner a(runner_config(), game_a);
	FailoverRunner b(runner_config(), game_b);
	const int64_t zeros[3] = {};
	const int64_t other[3] = { 0, 0, 1 };
	a.step_with(zeros);
	b.step_with(zeros);
	CHECK(a.get_hash() == b.get_hash());
	a.step_with(zeros);
	b.step_with(zeros);
	CHECK(a.get_hash() == b.get_hash());
	LocalVector<int64_t> tampered;
	tampered.resize(a.get_envelope_size());
	memcpy(tampered.ptr(), a.get_envelope(), sizeof(int64_t) * a.get_envelope_size());
	tampered[2] = other[2];
	b.load_envelope(a.get_tick(), tampered.ptr());
	CHECK(a.get_hash() != b.get_hash());
}

TEST_CASE("[Failover][Runner] A step and a load never move the buffers") {
	ToyGame game;
	FailoverRunner runner(runner_config(), game);
	const int64_t *envelope = runner.get_envelope();
	const int64_t *applied = runner.get_applied();
	for (int64_t t = 0; t < 600; t++) {
		REQUIRE(runner.receive_input(1, t, t) == OK);
		runner.step();
	}
	runner.load_envelope(5, runner.get_envelope());
	CHECK(runner.get_envelope() == envelope);
	CHECK(runner.get_applied() == applied);
}

} // namespace TestFailoverRunner
