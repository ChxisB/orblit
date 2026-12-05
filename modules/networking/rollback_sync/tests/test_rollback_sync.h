/**************************************************************************/
/*  test_rollback_sync.h                                                  */

#pragma once

#include "../fixed_point.h"
#include "../rollback_pool.h"
#include "../rollback_random.h"
#include "../rollback_session.h"
#include "../rollback_sync.h"

#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/marshalls.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "core/os/os.h"
#include "tests/test_macros.h"
#include "tests/test_utils.h"

#include <memory>

namespace TestRollbackSync {

constexpr int SLOTS = 32;
constexpr int SLOT_SEED = 0;
constexpr int SLOT_POS = 1;
constexpr int SLOT_VEL = 3;
constexpr int SLOT_TIMER = 5;
constexpr int SLOT_COUNT = 6;
constexpr int64_t SEED = 0x5EED5EED;
constexpr int TICKS = 10000;
constexpr uint64_t GOLDEN_HASH = 0xEFD066D1F941E2E8ULL;

RollbackPool toy_pool() {
	RollbackPool pool;
	pool.base = 8;
	pool.capacity = 6;
	pool.fields = 2;
	return pool;
}

RollbackConfig toy_config(int in_local_player, int in_delta_limit = 0) {
	RollbackConfig config;
	config.players = 2;
	config.local_player = in_local_player;
	config.slots = SLOTS;
	config.window = 32;
	config.input_delay = 2;
	config.delta_limit = in_delta_limit;
	return config;
}

// What a player presses on a tick. It holds for six ticks, so a guess of "the same again" is often right.
int64_t input_for(int in_player, int64_t in_tick) {
	const int64_t key[2] = { in_player, in_tick / 6 };
	return int64_t(RollbackSession::hash_state(key, 2) & 7);
}

// Moves, spawns, ages and times with every piece a game uses: fixed point, the random stream, a pool and a timer.
class ToyGame final : public RollbackGame {
	static void move_player(int64_t *in_state_arg, int in_player, int64_t in_input) {
		int64_t push = 0;
		if (in_input & 1) {
			push = FixedPoint::ONE / 8;
		} else if (in_input & 2) {
			push = -FixedPoint::ONE / 8;
		}
		const int64_t drag = FixedPoint::ONE - FixedPoint::ONE / 64;
		int64_t &velocity = in_state_arg[SLOT_VEL + in_player];
		velocity = FixedPoint::mul(velocity + push, drag);
		in_state_arg[SLOT_POS + in_player] = FixedPoint::saturate(in_state_arg[SLOT_POS + in_player] + velocity);
	}

	static void spawn_shot(int64_t *in_state_arg, int in_player) {
		const RollbackPool pool = toy_pool();
		const int index = pool.spawn(in_state_arg);
		if (index < 0) {
			return;
		}
		in_state_arg[pool.get_slot(index, 0)] = in_state_arg[SLOT_POS + in_player];
		in_state_arg[pool.get_slot(index, 1)] = 1 + RollbackRandom::next_below(in_state_arg[SLOT_SEED], 30);
	}

	static void age_shots(int64_t *in_state_arg) {
		const RollbackPool pool = toy_pool();
		for (int i = 0; i < pool.capacity; i++) {
			if (!pool.is_alive(in_state_arg, i)) {
				continue;
			}
			int64_t &life = in_state_arg[pool.get_slot(i, 1)];
			life--;
			if (life <= 0) {
				pool.despawn(in_state_arg, i);
			}
		}
	}

public:
	virtual void step(int64_t *in_state_arg, const int64_t *in_inputs, int64_t in_tick) override {
		for (int p = 0; p < 2; p++) {
			move_player(in_state_arg, p, in_inputs[p]);
			if (in_inputs[p] & 4) {
				spawn_shot(in_state_arg, p);
			}
		}
		age_shots(in_state_arg);
		if (in_state_arg[SLOT_TIMER] > 0) {
			in_state_arg[SLOT_TIMER]--;
		} else if (RollbackRandom::next_below(in_state_arg[SLOT_SEED], 50) == 0) {
			in_state_arg[SLOT_TIMER] = 20;
			in_state_arg[SLOT_COUNT] += in_tick % 100;
		}
	}
};

// Adds a change to the state on one tick, as a game would that reads a clock or an uninitialized value.
class DriftGame final : public RollbackGame {
	RollbackGame &inner;
	int64_t drift_tick;

public:
	DriftGame(RollbackGame &in_inner, int64_t in_drift_tick) :
			inner(in_inner), drift_tick(in_drift_tick) {}
	virtual void step(int64_t *in_state_arg, const int64_t *in_inputs, int64_t in_tick) override {
		inner.step(in_state_arg, in_inputs, in_tick);
		if (in_tick == drift_tick) {
			in_state_arg[SLOT_COUNT]++;
		}
	}
};

// A big world where a tick touches a handful of slots, as a game with a large map does.
class SparseGame final : public RollbackGame {
public:
	static constexpr int SLOTS = 4096;
	static constexpr int FIRST_CELL = 8;
	// The most slots one tick changes: two totals, the random stream and two cells.
	static constexpr int MOST_CHANGES = 5;

	virtual void step(int64_t *in_state_arg, const int64_t *in_inputs, int64_t in_tick) override {
		constexpr int half = (SLOTS - FIRST_CELL) / 2;
		for (int p = 0; p < 2; p++) {
			in_state_arg[p] += in_inputs[p];
			// Each player has a half of the cells to itself, so the two never meet.
			const int64_t key[2] = { p, in_tick / 3 };
			const int cell = FIRST_CELL + p * half + int(RollbackSession::hash_state(key, 2) % half);
			in_state_arg[cell] += in_inputs[p] + 1;
		}
		RollbackRandom::next(in_state_arg[2]);
	}
};

// Changes far more slots than the others on one tick.
class BurstGame final : public RollbackGame {
	RollbackGame &inner;
	int64_t burst_tick;

public:
	BurstGame(RollbackGame &in_inner, int64_t in_burst_tick) :
			inner(in_inner), burst_tick(in_burst_tick) {}
	virtual void step(int64_t *in_state_arg, const int64_t *in_inputs, int64_t in_tick) override {
		inner.step(in_state_arg, in_inputs, in_tick);
		if (in_tick == burst_tick) {
			for (int i = 100; i < 140; i++) {
				in_state_arg[i]++;
			}
		}
	}
};

struct NullLink final : RollbackLink {
	virtual void send(int, const uint8_t *, int) override {}
};

// Both peers run in one thread, so the link is a queue the test drains, in frames of one tick.
class SimNetwork {
	struct Packet {
		int64_t due;
		int from;
		int to;
		Vector<uint8_t> bytes;
	};

	LocalVector<Packet> queue;
	int64_t now = 0;
	int latency;
	int loss_percent;
	int64_t loss_slot;

public:
	int dropped = 0;

	SimNetwork(int in_latency, int in_loss_percent, int64_t in_seed) :
			latency(in_latency), loss_percent(in_loss_percent), loss_slot(in_seed) {}

	void set_frame(int64_t in_frame_arg) { now = in_frame_arg; }

	void push(int in_from, int in_to, const uint8_t *in_data_arg, int in_size_arg) {
		if (RollbackRandom::next_below(loss_slot, 100) < loss_percent) {
			dropped++;
			return;
		}
		Packet packet{ now + latency, in_from, in_to, Vector<uint8_t>() };
		packet.bytes.resize(in_size_arg);
		memcpy(packet.bytes.ptrw(), in_data_arg, in_size_arg);
		queue.push_back(packet);
	}

	// Packets for a peer that has no session yet are lost, as on a real link.
	void discard(int in_to) {
		for (uint32_t i = 0; i < queue.size();) {
			if (queue[i].to == in_to) {
				queue.remove_at(i);
			} else {
				i++;
			}
		}
	}

	void deliver(int in_to, RollbackSession &in_session_arg) {
		for (uint32_t i = 0; i < queue.size();) {
			if (queue[i].to == in_to && queue[i].due <= now) {
				in_session_arg.receive(queue[i].from, queue[i].bytes.ptr(), queue[i].bytes.size());
				queue.remove_at(i);
			} else {
				i++;
			}
		}
	}
};

class SimEndpoint final : public RollbackLink {
	SimNetwork &network;
	int from;

public:
	SimEndpoint(SimNetwork &in_network, int in_from) :
			network(in_network), from(in_from) {}
	virtual void send(int in_player, const uint8_t *in_data_arg, int in_size_arg) override {
		network.push(from, in_player, in_data_arg, in_size_arg);
	}
};

struct MatchOptions {
	// In frames. A frame is one tick of each peer.
	int latency = 1;
	int loss_percent = 0;
	int slots = SLOTS;
	// For each peer. Zero keeps full copies.
	int delta_limit[2] = { 0, 0 };
};

// Two sessions over a simulated link. The hash of every settled tick is kept for the checks.
class Match {
	static constexpr int64_t MAX_FRAMES = 4 * TICKS;

	SimNetwork network;
	SimEndpoint endpoints[2] = { SimEndpoint(network, 0), SimEndpoint(network, 1) };
	int64_t frame = 0;

	void log_hashes(int in_peer) {
		const RollbackSession &session = *sessions[in_peer];
		for (int64_t t = logs[in_peer].size(); t < session.get_final_tick(); t++) {
			logs[in_peer].push_back(session.get_hash(t));
		}
	}

public:
	std::unique_ptr<RollbackSession> sessions[2];
	Vector<uint64_t> logs[2];

	Match(RollbackGame &in_first, RollbackGame &in_second, const MatchOptions &in_options) :
			network(in_options.latency, in_options.loss_percent, 0xFA11) {
		RollbackGame *games[2] = { &in_first, &in_second };
		for (int i = 0; i < 2; i++) {
			RollbackConfig config = toy_config(i, in_options.delta_limit[i]);
			config.slots = in_options.slots;
			sessions[i] = std::make_unique<RollbackSession>(config, *games[i], endpoints[i]);
			sessions[i]->set_start_value(SLOT_SEED, SEED);
		}
	}

	int get_dropped() const { return network.dropped; }

	// Runs until every tick before `in_ticks` is settled on both peers.
	bool run_until(int64_t in_ticks) {
		while (frame < MAX_FRAMES && MIN(sessions[0]->get_final_tick(), sessions[1]->get_final_tick()) < in_ticks) {
			network.set_frame(frame++);
			for (int i = 0; i < 2; i++) {
				network.deliver(i, *sessions[i]);
				sessions[i]->advance(input_for(i, sessions[i]->get_tick()));
				log_hashes(i);
			}
		}
		return frame < MAX_FRAMES;
	}
};

// The hash of every tick of a game that never rolls back. It is what the sessions must match.
Vector<uint64_t> run_oracle(RollbackGame &in_game, int in_ticks, int in_input_delay, int in_slots) {
	Vector<uint64_t> hashes;
	LocalVector<int64_t> state;
	state.resize_initialized(in_slots);
	state[SLOT_SEED] = SEED;
	for (int t = 0; t < in_ticks; t++) {
		hashes.push_back(RollbackSession::hash_state(state.ptr(), in_slots));
		int64_t inputs[2];
		for (int p = 0; p < 2; p++) {
			inputs[p] = t >= in_input_delay ? input_for(p, t - in_input_delay) : 0;
		}
		in_game.step(state.ptr(), inputs, t);
	}
	return hashes;
}

bool is_same_state(const RollbackSession &in_first, const RollbackSession &in_second, int in_slots) {
	return memcmp(in_first.get_state(), in_second.get_state(), size_t(in_slots) * sizeof(int64_t)) == 0;
}

// The first tick from `in_from` where two runs differ, or -1.
int64_t first_mismatch(const Vector<uint64_t> &in_first, const Vector<uint64_t> &in_second, int in_count, int in_from = 0) {
	for (int t = in_from; t < in_count; t++) {
		if (in_first[t] != in_second[t]) {
			return t;
		}
	}
	return -1;
}

TEST_CASE("[RollbackSync][FixedPoint] Whole numbers and fractions") {
	CHECK_EQ(FixedPoint::from_int(3), 3 * FixedPoint::ONE);
	CHECK_EQ(FixedPoint::to_int(FixedPoint::from_int(-7)), -7);
	CHECK_EQ(FixedPoint::from_float(0.5), FixedPoint::ONE / 2);
	CHECK_EQ(FixedPoint::to_float(FixedPoint::ONE / 4), 0.25);
	// Toward zero, in both directions.
	CHECK_EQ(FixedPoint::to_int(FixedPoint::from_float(2.99)), 2);
	CHECK_EQ(FixedPoint::to_int(FixedPoint::from_float(-2.99)), -2);
	CHECK_EQ(FixedPoint::from_float(std::numeric_limits<double>::quiet_NaN()), 0);
	CHECK_EQ(FixedPoint::from_float(std::numeric_limits<double>::infinity()), 0);
}

TEST_CASE("[RollbackSync][FixedPoint] Math") {
	const int64_t two = FixedPoint::from_int(2);
	const int64_t half = FixedPoint::from_float(0.5);
	CHECK_EQ(FixedPoint::mul(two, half), FixedPoint::ONE);
	CHECK_EQ(FixedPoint::mul(-two, half), -FixedPoint::ONE);
	CHECK_EQ(FixedPoint::div(FixedPoint::ONE, two), half);
	CHECK_EQ(FixedPoint::div(-FixedPoint::ONE, two), -half);
	CHECK_EQ(FixedPoint::sqrt(FixedPoint::from_int(9)), FixedPoint::from_int(3));
	CHECK_EQ(FixedPoint::sqrt(FixedPoint::from_int(2)), 92681);
	CHECK_EQ(FixedPoint::sqrt(0), 0);
	CHECK_EQ(FixedPoint::sqrt(-FixedPoint::ONE), 0);
}

TEST_CASE("[RollbackSync][FixedPoint] Large values are cut and never wrap") {
	const int64_t limit = FixedPoint::LIMIT;
	CHECK_EQ(FixedPoint::saturate(limit + 1), limit);
	CHECK_EQ(FixedPoint::saturate(-limit - 1), -limit);
	CHECK(ClassRegistry::has_method("FixedPoint", "saturate"));
	CHECK_EQ(FixedPoint::from_int(INT64_MAX), limit);
	CHECK_EQ(FixedPoint::mul(limit, limit), limit);
	CHECK_EQ(FixedPoint::mul(limit, -limit), -limit);
	CHECK_EQ(FixedPoint::mul(INT64_MAX, INT64_MAX), limit);
	CHECK_EQ(FixedPoint::div(FixedPoint::ONE, 0), limit);
	CHECK_EQ(FixedPoint::div(-FixedPoint::ONE, 0), -limit);
	CHECK_EQ(FixedPoint::div(0, 0), 0);
	CHECK_EQ(FixedPoint::div(limit, 1), limit);
	CHECK_EQ(FixedPoint::sqrt(INT64_MAX), FixedPoint::sqrt(limit));
}

TEST_CASE("[RollbackSync][FixedPoint] The class is reachable from scripts") {
	CHECK(ClassRegistry::class_exists("FixedPoint"));
	CHECK_FALSE(ClassRegistry::can_instantiate("FixedPoint"));
	CHECK(ClassRegistry::has_method("FixedPoint", "mul"));
	CHECK_EQ(ClassRegistry::get_integer_constant("FixedPoint", "ONE"), FixedPoint::ONE);
}

TEST_CASE("[RollbackSync][Random] A stream is the same from the same seed") {
	int64_t first = 42;
	int64_t second = 42;
	for (int i = 0; i < 100; i++) {
		CHECK_EQ(RollbackRandom::next(first), RollbackRandom::next(second));
	}
	CHECK_EQ(first, second);
	int64_t other = 43;
	CHECK_NE(RollbackRandom::next(other), RollbackRandom::next(first = 42));
}

TEST_CASE("[RollbackSync][Random] A bounded draw stays inside its bound") {
	int64_t slot = 7;
	int seen[5] = {};
	for (int i = 0; i < 1000; i++) {
		const int64_t value = RollbackRandom::next_below(slot, 5);
		REQUIRE_GE(value, 0);
		REQUIRE_LT(value, 5);
		seen[value]++;
	}
	for (int count : seen) {
		CHECK_GT(count, 100);
	}
	CHECK_EQ(RollbackRandom::next_below(slot, 0), 0);
	CHECK_EQ(RollbackRandom::next_below(slot, -4), 0);
	CHECK_EQ(RollbackRandom::next_below(slot, 1), 0);
}

TEST_CASE("[RollbackSync][Pool] A pool must fit in the state") {
	CHECK_EQ(RollbackPool::validate(0, 4, 2, 12), OK);
	CHECK_EQ(RollbackPool::validate(0, 4, 2, 11), ERR_INVALID_PARAMETER);
	CHECK_EQ(RollbackPool::validate(-1, 4, 2, 100), ERR_INVALID_PARAMETER);
	CHECK_EQ(RollbackPool::validate(0, 0, 2, 100), ERR_INVALID_PARAMETER);
	CHECK_EQ(RollbackPool::validate(0, 4, -1, 100), ERR_INVALID_PARAMETER);
	CHECK_EQ(RollbackPool::validate(0, RollbackPool::MAX_CAPACITY + 1, 1, INT32_MAX), ERR_INVALID_PARAMETER);
	CHECK_EQ(RollbackPool::validate(0, 1, RollbackPool::MAX_FIELDS + 1, INT32_MAX), ERR_INVALID_PARAMETER);
	// A base near the top of an int must not wrap the end past the check.
	CHECK_EQ(RollbackPool::validate(INT32_MAX, 4096, 64, INT32_MAX), ERR_INVALID_PARAMETER);
}

TEST_CASE("[RollbackSync][Pool] Spawns take the lowest free place and despawns free it") {
	const RollbackPool pool = toy_pool();
	int64_t state[SLOTS] = {};
	CHECK_EQ(pool.spawn(state), 0);
	CHECK_EQ(pool.spawn(state), 1);
	CHECK_EQ(pool.spawn(state), 2);
	pool.despawn(state, 1);
	CHECK_FALSE(pool.is_alive(state, 1));
	CHECK_EQ(pool.spawn(state), 1);

	state[pool.get_slot(1, 0)] = 99;
	pool.despawn(state, 1);
	CHECK_EQ(pool.spawn(state), 1);
	CHECK_EQ(state[pool.get_slot(1, 0)], 0);

	for (int i = 0; i < pool.capacity; i++) {
		pool.spawn(state);
	}
	CHECK_EQ(pool.spawn(state), -1);
}

TEST_CASE("[RollbackSync][Pool] Places and fields out of range are refused") {
	const RollbackPool pool = toy_pool();
	int64_t state[SLOTS] = {};
	CHECK_EQ(pool.get_slot(0, 0), pool.base + 1);
	CHECK_EQ(pool.get_slot(1, 1), pool.base + pool.get_record_size() + 2);
	CHECK_EQ(pool.get_slot(-1, 0), -1);
	CHECK_EQ(pool.get_slot(pool.capacity, 0), -1);
	CHECK_EQ(pool.get_slot(0, pool.fields), -1);
	CHECK_EQ(pool.get_slot(0, -1), -1);
	CHECK_FALSE(pool.is_alive(state, -1));
	CHECK_FALSE(pool.is_alive(state, pool.capacity));
	pool.despawn(state, -1);
	pool.despawn(state, pool.capacity);

	RollbackPool next;
	next.base = pool.get_end();
	next.capacity = 1;
	next.fields = 1;
	CHECK_FALSE(pool.overlaps(next));
	next.base = pool.get_end() - 1;
	CHECK(pool.overlaps(next));
}

TEST_CASE("[RollbackSync][Session] A config is checked") {
	RollbackConfig config = toy_config(0);
	CHECK_EQ(RollbackConfig::validate(config), OK);

	const auto breaks = [&config](auto in_change) {
		RollbackConfig copy = config;
		in_change(copy);
		return RollbackConfig::validate(copy) != OK;
	};
	CHECK(breaks([](RollbackConfig &c) { c.players = 1; }));
	CHECK(breaks([](RollbackConfig &c) { c.players = RollbackConfig::MAX_PLAYERS + 1; }));
	CHECK(breaks([](RollbackConfig &c) { c.local_player = 2; }));
	CHECK(breaks([](RollbackConfig &c) { c.local_player = -1; }));
	CHECK(breaks([](RollbackConfig &c) { c.slots = 0; }));
	CHECK(breaks([](RollbackConfig &c) { c.slots = RollbackConfig::MAX_SLOTS + 1; }));
	CHECK(breaks([](RollbackConfig &c) { c.window = RollbackConfig::MIN_WINDOW - 1; }));
	CHECK(breaks([](RollbackConfig &c) { c.window = RollbackConfig::MAX_WINDOW + 1; }));
	CHECK(breaks([](RollbackConfig &c) { c.input_delay = -1; }));
	CHECK(breaks([](RollbackConfig &c) { c.input_delay = RollbackConfig::MAX_DELAY + 1; }));
	// Half the window or more leaves no room to guess ahead.
	CHECK(breaks([](RollbackConfig &c) { c.window = 8; c.input_delay = 4; }));
	// The local seat must be filled.
	CHECK(breaks([](RollbackConfig &c) { c.occupied_seats = 0b10; }));
	CHECK(breaks([](RollbackConfig &c) { c.occupied_seats = 0; }));
	CHECK(breaks([](RollbackConfig &c) { c.delta_limit = -1; }));
	CHECK(breaks([](RollbackConfig &c) { c.delta_limit = c.slots + 1; }));
	config.delta_limit = config.slots;
	CHECK_EQ(RollbackConfig::validate(config), OK);
	// The other seat may be empty, and a bit past the last seat means nothing.
	config.occupied_seats = 0b01;
	CHECK_EQ(RollbackConfig::validate(config), OK);
	config.occupied_seats = 0xFFFFFF01;
	CHECK_EQ(RollbackConfig::validate(config), OK);
}

TEST_CASE("[RollbackSync][Session] A peer that hears nothing stops at the window") {
	NullLink link;
	ToyGame game;
	const RollbackConfig config = toy_config(0);
	RollbackSession session(config, game, link);

	int advanced = 0;
	for (int i = 0; i < 4 * config.window; i++) {
		advanced += session.advance(0) == RollbackSession::ADVANCED ? 1 : 0;
	}
	// The other peer's inputs are known to the delay, and the stop comes `window - 1` ticks on.
	CHECK_EQ(session.get_tick(), config.window + config.input_delay - 1);
	CHECK_EQ(advanced, session.get_tick());
	CHECK_EQ(session.get_confirmed_tick(), config.input_delay);
	CHECK_EQ(session.get_rollback_count(), 0);
}

TEST_CASE("[RollbackSync][Session] Start values are open only before the first tick") {
	NullLink link;
	ToyGame game;
	RollbackSession session(toy_config(0), game, link);

	CHECK_EQ(session.set_start_value(SLOT_SEED, 5), OK);
	CHECK_EQ(session.get_state()[SLOT_SEED], 5);
	MUTE_ERROR_PRINTING;
	CHECK_EQ(session.set_start_value(SLOTS, 5), ERR_INVALID_PARAMETER);
	CHECK_EQ(session.set_start_value(-1, 5), ERR_INVALID_PARAMETER);
	UNMUTE_ERROR_PRINTING;
	session.advance(0);
	CHECK_EQ(session.set_start_value(SLOT_SEED, 6), ERR_UNAVAILABLE);
	CHECK_NE(session.get_state()[SLOT_SEED], 6);
}

TEST_CASE("[RollbackSync][Session] A link with no delay never rolls back") {
	ToyGame game;
	Match match(game, game, MatchOptions());
	REQUIRE(match.run_until(1000));
	for (int i = 0; i < 2; i++) {
		CHECK_EQ(match.sessions[i]->get_rollback_count(), 0);
		CHECK_EQ(match.sessions[i]->get_desync_tick(), -1);
	}
	const Vector<uint64_t> oracle = run_oracle(game, 1000, 2, SLOTS);
	CHECK_EQ(first_mismatch(match.logs[0], oracle, 1000), -1);
	CHECK_EQ(first_mismatch(match.logs[1], oracle, 1000), -1);
}

TEST_CASE("[RollbackSync][Session] Two peers over a slow, lossy link end on the same state") {
	ToyGame game;
	// 100 ms is six frames at sixty frames a second.
	MatchOptions options;
	options.latency = 6;
	options.loss_percent = 5;
	Match match(game, game, options);
	REQUIRE(match.run_until(TICKS));
	CHECK_GT(match.get_dropped(), 0);

	const Vector<uint64_t> oracle = run_oracle(game, TICKS, 2, SLOTS);
	for (int i = 0; i < 2; i++) {
		const RollbackSession &session = *match.sessions[i];
		REQUIRE_GE(match.logs[i].size(), TICKS);
		CHECK_EQ(first_mismatch(match.logs[i], oracle, TICKS), -1);
		CHECK_EQ(session.get_desync_tick(), -1);
		CHECK_GT(session.get_rollback_count(), 0);
		CHECK_GE(session.get_resimulated_count(), session.get_rollback_count());
	}
	CHECK_EQ(match.logs[0][TICKS - 1], match.logs[1][TICKS - 1]);
	// The same hash on every platform. A different one on any leg means the math differs there.
	CHECK_EQ(oracle[TICKS - 1], GOLDEN_HASH);
}

TEST_CASE("[RollbackSync][Session] A game that differs on one peer is reported at its first tick") {
	ToyGame game;
	DriftGame drifting(game, 500);
	MatchOptions options;
	options.latency = 2;
	Match match(game, drifting, options);
	REQUIRE(match.run_until(700));
	// The change is made while tick 500 runs, so the state differs from the start of tick 501.
	CHECK_EQ(match.sessions[0]->get_desync_tick(), 501);
	CHECK_EQ(match.sessions[0]->get_desync_player(), 1);
	CHECK_EQ(match.sessions[1]->get_desync_tick(), 501);
	CHECK_EQ(match.sessions[1]->get_desync_player(), 0);
	CHECK_EQ(first_mismatch(match.logs[0], match.logs[1], 501), -1);
	CHECK_NE(match.logs[0][501], match.logs[1][501]);
}

TEST_CASE("[RollbackSync][Session] A message that is not well formed changes nothing") {
	struct CaptureLink final : RollbackLink {
		Vector<uint8_t> last;
		virtual void send(int, const uint8_t *in_data_arg, int in_size_arg) override {
			last.resize(in_size_arg);
			memcpy(last.ptrw(), in_data_arg, in_size_arg);
		}
	} link_a, link_b;
	ToyGame game;
	RollbackSession a(toy_config(0), game, link_a);
	RollbackSession b(toy_config(1), game, link_b);
	// Both peers have played six ticks, so a good message settles the ticks it carries.
	for (int i = 0; i < 6; i++) {
		a.advance(input_for(0, i));
		b.advance(input_for(1, i));
	}
	const Vector<uint8_t> good = link_a.last;
	REQUIRE_GT(good.size(), RollbackSession::HEADER_SIZE);

	const auto ignored = [&b](int in_from, const Vector<uint8_t> &in_bytes_arg) {
		const int64_t confirmed = b.get_confirmed_tick();
		const int64_t tick = b.get_tick();
		b.receive(in_from, in_bytes_arg.ptr(), in_bytes_arg.size());
		return b.get_confirmed_tick() == confirmed && b.get_tick() == tick && b.get_rollback_count() == 0;
	};
	const auto edited = [&good](auto in_edit) {
		Vector<uint8_t> copy = good;
		in_edit(copy);
		return copy;
	};

	CHECK(ignored(0, Vector<uint8_t>()));
	CHECK(ignored(0, edited([](Vector<uint8_t> &c) { c.write[0] = 0; })));
	CHECK(ignored(0, edited([](Vector<uint8_t> &c) { c.resize(c.size() - 1); })));
	CHECK(ignored(0, edited([](Vector<uint8_t> &c) { c.resize(RollbackSession::HEADER_SIZE - 1); })));
	CHECK(ignored(0, edited([](Vector<uint8_t> &c) { c.write[1]++; })));
	CHECK(ignored(0, edited([](Vector<uint8_t> &c) { c.write[1] = 255; })));
	// A first tick below zero.
	CHECK(ignored(0, edited([](Vector<uint8_t> &c) { encode_uint32(0xFFFFFFFF, c.ptrw() + 6); })));
	// Inputs for ticks no peer can have reached.
	CHECK(ignored(0, edited([](Vector<uint8_t> &c) { encode_uint32(5000, c.ptrw() + 6); })));
	// From a peer that does not exist, or from itself.
	CHECK(ignored(-1, good));
	CHECK(ignored(2, good));
	CHECK(ignored(1, good));

	b.receive(0, good.ptr(), good.size());
	CHECK_EQ(b.get_confirmed_tick(), 8);
	CHECK_EQ(b.get_desync_tick(), -1);
}

// What a tick does to a few slots, so a history can be checked against copies.
void touch_slots(int64_t *in_state_arg, int in_count, int64_t in_tick) {
	in_state_arg[in_tick % in_count] += in_tick + 1;
	in_state_arg[(in_tick * 3) % in_count] ^= 0x55;
}

// Runs a history for many ticks, going back a little every few ticks the way a session does, and checks
// every state it gives against a copy kept on the side.
void check_history_matches_copies(RollbackHistory &in_history_arg) {
	constexpr int count = 8;
	constexpr int ticks = 200;
	LocalVector<int64_t> state;
	state.resize_initialized(count);
	LocalVector<int64_t> copies;
	copies.resize_initialized(size_t(ticks) * count);
	LocalVector<int64_t> restored;
	restored.resize_initialized(count);

	for (int64_t t = 0; t < ticks; t++) {
		memcpy(copies.ptr() + t * count, state.ptr(), count * sizeof(int64_t));
		in_history_arg.begin(t, state.ptr());
		touch_slots(state.ptr(), count, t);
		REQUIRE(in_history_arg.end(t, state.ptr()));
		if (t >= 3) {
			in_history_arg.settle(t - 3);
			const int64_t *settled = in_history_arg.get_settled(t - 3);
			REQUIRE_NE(settled, nullptr);
			CHECK_EQ(memcmp(settled, copies.ptr() + (t - 3) * count, count * sizeof(int64_t)), 0);
		}
		if (t >= 6 && t % 4 == 0) {
			const int64_t back = t - 2;
			REQUIRE(in_history_arg.restore(back, restored.ptr()));
			CHECK_EQ(memcmp(restored.ptr(), copies.ptr() + back * count, count * sizeof(int64_t)), 0);
			// Run the ticks again as a session does. The state must come out the same.
			LocalVector<int64_t> expected;
			expected.resize_initialized(count);
			memcpy(expected.ptr(), state.ptr(), count * sizeof(int64_t));
			memcpy(state.ptr(), restored.ptr(), count * sizeof(int64_t));
			for (int64_t r = back; r <= t; r++) {
				in_history_arg.begin(r, state.ptr());
				touch_slots(state.ptr(), count, r);
				REQUIRE(in_history_arg.end(r, state.ptr()));
			}
			CHECK_EQ(memcmp(state.ptr(), expected.ptr(), count * sizeof(int64_t)), 0);
		}
	}
}

TEST_CASE("[RollbackSync][History] Copies give back every state a session asks for") {
	SnapshotHistory history(8, 8);
	check_history_matches_copies(history);
	CHECK_EQ(history.get_peak_changes(), 0);
}

TEST_CASE("[RollbackSync][History] Changes give back every state a session asks for") {
	DeltaHistory history(8, 8, 2);
	check_history_matches_copies(history);
	CHECK_EQ(history.get_peak_changes(), 2);
}

TEST_CASE("[RollbackSync][History] A history says so when it cannot give a state") {
	int64_t state[8] = {};
	int64_t out[8] = {};
	DeltaHistory history(8, 8, 1);
	CHECK_FALSE(history.restore(0, out));
	CHECK_EQ(history.get_settled(0), nullptr);

	for (int64_t t = 0; t < 4; t++) {
		history.begin(t, state);
		state[t]++;
		REQUIRE(history.end(t, state));
	}
	history.settle(2);
	// The state before a settled tick is gone, and a tick not yet run was never kept.
	CHECK_FALSE(history.restore(1, out));
	CHECK_FALSE(history.restore(5, out));
	CHECK_EQ(history.get_settled(1), nullptr);
	CHECK_NE(history.get_settled(2), nullptr);

	// Two slots change and the limit is one. The tick is not kept and the next one cannot be reached.
	history.begin(4, state);
	state[4]++;
	state[5]++;
	CHECK_FALSE(history.end(4, state));
	CHECK_EQ(history.get_peak_changes(), 2);
	CHECK_FALSE(history.restore(5, out));
	CHECK(history.restore(4, out));
}

TEST_CASE("[RollbackSync][History] Changes cost less memory than copies for a big state") {
	const SnapshotHistory copies(4096, 32);
	const DeltaHistory changes(4096, 32, 16);
	CHECK_LT(changes.get_byte_count() * 10, copies.get_byte_count());
	// Two states, 16 changes of 12 bytes for each of 32 ticks, and a count and a tick for each.
	CHECK_EQ(changes.get_byte_count(), 2 * 4096 * 8 + 32 * 16 * 12 + 32 * 4 + 32 * 8);
	CHECK_EQ(copies.get_byte_count(), 32 * 4096 * 8 + 32 * 8);
}

// Runs the same two peers with full copies and with changes, and compares what they did.
TEST_CASE("[RollbackSync][Session] Keeping changes gives the same run as keeping copies") {
	ToyGame game;
	MatchOptions options;
	options.latency = 6;
	options.loss_percent = 5;
	Match copies(game, game, options);
	options.delta_limit[0] = SLOTS;
	options.delta_limit[1] = SLOTS;
	Match changes(game, game, options);
	REQUIRE(copies.run_until(TICKS));
	REQUIRE(changes.run_until(TICKS));

	const Vector<uint64_t> oracle = run_oracle(game, TICKS, 2, SLOTS);
	for (int i = 0; i < 2; i++) {
		const RollbackSession &kept = *changes.sessions[i];
		const RollbackSession &other = *copies.sessions[i];
		REQUIRE_GE(changes.logs[i].size(), TICKS);
		CHECK_EQ(first_mismatch(changes.logs[i], oracle, TICKS), -1);
		CHECK_EQ(first_mismatch(changes.logs[i], copies.logs[i], TICKS), -1);
		CHECK_EQ(kept.get_desync_tick(), -1);
		CHECK_FALSE(kept.is_faulted());
		CHECK_GT(kept.get_rollback_count(), 0);
		CHECK_EQ(kept.get_rollback_count(), other.get_rollback_count());
		CHECK_EQ(kept.get_resimulated_count(), other.get_resimulated_count());
		CHECK_EQ(kept.get_tick(), other.get_tick());
		CHECK(is_same_state(kept, other, SLOTS));
	}
	// The same hash on every platform, whichever way the states are kept.
	CHECK_EQ(changes.logs[0][TICKS - 1], GOLDEN_HASH);
}

TEST_CASE("[RollbackSync][Session] A peer that keeps changes and one that keeps copies agree") {
	ToyGame game;
	MatchOptions options;
	options.latency = 4;
	options.loss_percent = 8;
	options.delta_limit[1] = SLOTS;
	Match match(game, game, options);
	REQUIRE(match.run_until(2000));
	CHECK_EQ(first_mismatch(match.logs[0], match.logs[1], 2000), -1);
	CHECK_EQ(match.sessions[0]->get_desync_tick(), -1);
	CHECK_EQ(match.sessions[1]->get_desync_tick(), -1);
	CHECK_GT(match.sessions[1]->get_rollback_count(), 0);
}

TEST_CASE("[RollbackSync][Session] A big state with few changes keeps far less and plays the same") {
	SparseGame game;
	MatchOptions options;
	options.latency = 4;
	options.loss_percent = 5;
	options.slots = SparseGame::SLOTS;
	Match copies(game, game, options);
	options.delta_limit[0] = 16;
	options.delta_limit[1] = 16;
	Match changes(game, game, options);
	REQUIRE(copies.run_until(3000));
	REQUIRE(changes.run_until(3000));

	const Vector<uint64_t> oracle = run_oracle(game, 3000, 2, SparseGame::SLOTS);
	for (int i = 0; i < 2; i++) {
		const RollbackSession &kept = *changes.sessions[i];
		const RollbackSession &other = *copies.sessions[i];
		CHECK_EQ(first_mismatch(changes.logs[i], oracle, 3000), -1);
		CHECK_EQ(first_mismatch(changes.logs[i], copies.logs[i], 3000), -1);
		CHECK_GT(kept.get_rollback_count(), 0);
		CHECK_EQ(kept.get_rollback_count(), other.get_rollback_count());
		CHECK(is_same_state(kept, other, SparseGame::SLOTS));
		CHECK_GT(kept.get_peak_changes(), 0);
		CHECK_LE(kept.get_peak_changes(), SparseGame::MOST_CHANGES);
		CHECK_EQ(other.get_peak_changes(), 0);
		CHECK_LT(kept.get_history_bytes() * 10, other.get_history_bytes());
	}
}

TEST_CASE("[RollbackSync][Session] A tick that changes more than the limit stops the session") {
	SparseGame sparse;
	BurstGame game(sparse, 10);
	struct CountLink final : RollbackLink {
		int sent = 0;
		virtual void send(int, const uint8_t *, int) override { sent++; }
	} link;
	RollbackConfig config = toy_config(0);
	config.slots = SparseGame::SLOTS;
	config.delta_limit = 16;
	RollbackSession session(config, game, link);

	MUTE_ERROR_PRINTING;
	for (int i = 0; i < 10; i++) {
		CHECK_EQ(session.advance(0), RollbackSession::ADVANCED);
	}
	CHECK_FALSE(session.is_faulted());
	CHECK_EQ(session.advance(0), RollbackSession::STALLED);
	UNMUTE_ERROR_PRINTING;
	CHECK(session.is_faulted());
	CHECK_EQ(session.get_tick(), 10);
	CHECK_GT(session.get_peak_changes(), 16);

	// It stays stopped, and still sends what a peer is owed.
	const int sent = link.sent;
	for (int i = 0; i < 5; i++) {
		CHECK_EQ(session.advance(0), RollbackSession::STALLED);
	}
	CHECK_EQ(session.get_tick(), 10);
	CHECK_EQ(link.sent, sent + 5);
}

TEST_CASE("[RollbackSync][Session] A limit that is too small stops at the first tick") {
	SparseGame game;
	NullLink link;
	RollbackConfig config = toy_config(0);
	config.slots = SparseGame::SLOTS;
	config.delta_limit = 2;
	RollbackSession session(config, game, link);
	MUTE_ERROR_PRINTING;
	CHECK_EQ(session.advance(0), RollbackSession::STALLED);
	UNMUTE_ERROR_PRINTING;
	CHECK(session.is_faulted());
	CHECK_EQ(session.get_tick(), 0);
	CHECK_EQ(session.get_peak_changes(), 3);
}

#ifdef DEBUG_ENABLED
// Runs two peers that lose most messages, so they guess and replay, and checks that more ticks add no memory.
void check_steady_memory(int in_delta_limit) {
	struct DirectLink final : RollbackLink {
		uint8_t bytes[RollbackSession::MAX_MESSAGE_SIZE];
		int size = 0;
		virtual void send(int, const uint8_t *in_data_arg, int in_size_arg) override {
			memcpy(bytes, in_data_arg, in_size_arg);
			size = in_size_arg;
		}
	} link_a, link_b;
	ToyGame game;
	RollbackSession a(toy_config(0, in_delta_limit), game, link_a);
	RollbackSession b(toy_config(1, in_delta_limit), game, link_b);

	const auto run = [&](int in_frames) {
		for (int i = 0; i < in_frames; i++) {
			a.advance(input_for(0, a.get_tick()));
			// Four messages in five never arrive, which is more than the input delay covers, so the peers guess and replay.
			if (i % 5 == 0) {
				b.receive(0, link_a.bytes, link_a.size);
			}
			b.advance(input_for(1, b.get_tick()));
			if (i % 5 == 0) {
				a.receive(1, link_b.bytes, link_b.size);
			}
		}
	};
	run(300);
	const uint64_t before = Memory::get_mem_usage();
	run(5000);
	const uint64_t after = Memory::get_mem_usage();

	CHECK_GT(a.get_rollback_count(), 100);
	CHECK_GT(b.get_rollback_count(), 100);
	CHECK_EQ(a.get_desync_tick(), -1);
	// One kept allocation a tick would add tens of kilobytes. The slack covers a stray one from another thread.
	CHECK_LE(after, before + 4096);
}

TEST_CASE("[RollbackSync][Session] Running and rolling back for thousands of ticks holds no more memory") {
	check_steady_memory(0);
}

TEST_CASE("[RollbackSync][Session] Keeping changes for thousands of ticks holds no more memory") {
	check_steady_memory(SLOTS);
}
#endif

// Three seats. Each total mixes in its seat's input and the random stream, so a wrong input anywhere shows in every later state.
class RosterGame final : public RollbackGame {
public:
	static constexpr int SEATS = 3;
	static constexpr int SLOTS = 16;
	static constexpr int MOST_CHANGES = 4;

	virtual void step(int64_t *in_state_arg, const int64_t *in_inputs, int64_t) override {
		for (int p = 0; p < SEATS; p++) {
			const int64_t pair[2] = { in_state_arg[1 + p], in_inputs[p] };
			in_state_arg[1 + p] = int64_t(RollbackSession::hash_state(pair, 2));
		}
		RollbackRandom::next(in_state_arg[0]);
	}
};

RollbackConfig roster_config(int in_local_player, uint32_t in_seats, int in_delta_limit) {
	RollbackConfig config = toy_config(in_local_player, in_delta_limit);
	config.players = RosterGame::SEATS;
	config.slots = RosterGame::SLOTS;
	config.occupied_seats = in_seats;
	return config;
}

// What the roster game gives when nothing rolls back. A seat that joins plays 0 until its first input lands.
Vector<uint64_t> run_roster_oracle(int in_ticks, int64_t in_join_tick) {
	constexpr int DELAY = 2;
	Vector<uint64_t> hashes;
	LocalVector<int64_t> state;
	state.resize_initialized(RosterGame::SLOTS);
	state[0] = SEED;
	RosterGame game;
	for (int t = 0; t < in_ticks; t++) {
		hashes.push_back(RollbackSession::hash_state(state.ptr(), RosterGame::SLOTS));
		int64_t inputs[RosterGame::SEATS];
		for (int p = 0; p < RosterGame::SEATS; p++) {
			const int64_t first_tick = p < 2 ? 0 : in_join_tick;
			inputs[p] = t >= first_tick + DELAY ? input_for(p, t - DELAY) : 0;
		}
		game.step(state.ptr(), inputs, t);
	}
	return hashes;
}

struct JoinOptions {
	int latency = 1;
	int loss_percent = 0;
	// For the two peers that start and for the joiner. Zero keeps full copies.
	int delta_limit[3] = { 0, 0, 0 };
};

// Peers 0 and 1 play from the start. Peer 2 has no session until the test starts one.
class JoinMatch {
	static constexpr int MAX_FRAMES = 4000;

	SimNetwork network;
	SimEndpoint endpoints[3] = { SimEndpoint(network, 0), SimEndpoint(network, 1), SimEndpoint(network, 2) };
	RosterGame games[3];
	int64_t frame = 0;
	JoinOptions options;

	void log_hashes(int in_peer) {
		const RollbackSession &session = *sessions[in_peer];
		for (int64_t t = logs[in_peer].size(); t < session.get_final_tick(); t++) {
			logs[in_peer].push_back(session.get_hash(t));
		}
	}

public:
	std::unique_ptr<RollbackSession> sessions[3];
	// The hash of every tick. A joiner has none before its first tick.
	Vector<uint64_t> logs[3];

	explicit JoinMatch(const JoinOptions &in_options) :
			network(in_options.latency, in_options.loss_percent, 0xFA11), options(in_options) {
		for (int i = 0; i < 2; i++) {
			sessions[i] = std::make_unique<RollbackSession>(roster_config(i, 0b011, options.delta_limit[i]), games[i], endpoints[i]);
			sessions[i]->set_start_value(0, SEED);
		}
	}

	void play(int in_frames) {
		for (int f = 0; f < in_frames; f++) {
			network.set_frame(frame++);
			for (int i = 0; i < 3; i++) {
				if (!sessions[i]) {
					network.discard(i);
					continue;
				}
				network.deliver(i, *sessions[i]);
				sessions[i]->advance(input_for(i, sessions[i]->get_tick()));
				log_hashes(i);
			}
		}
	}

	// Plays until every session has settled the ticks before `in_tick`.
	bool play_until(int64_t in_tick) {
		for (int guard = 0; guard < MAX_FRAMES; guard++) {
			int64_t settled = INT64_MAX;
			for (int i = 0; i < 3; i++) {
				settled = sessions[i] ? MIN(settled, sessions[i]->get_final_tick()) : settled;
			}
			if (settled >= in_tick) {
				return true;
			}
			play(1);
		}
		return false;
	}

	// Opens seat 2 on both peers a few ticks ahead of them, and gives that tick.
	int64_t open_seat_ahead() {
		const int64_t join_tick = MAX(sessions[0]->get_tick(), sessions[1]->get_tick()) + 10;
		for (int i = 0; i < 2; i++) {
			REQUIRE_EQ(sessions[i]->open_seat(2, join_tick), OK);
		}
		return join_tick;
	}

	bool wait_for_join_state() {
		for (int guard = 0; guard < MAX_FRAMES; guard++) {
			if (sessions[0]->has_join_state() && sessions[1]->has_join_state()) {
				return true;
			}
			play(1);
		}
		return false;
	}

	// Peer 0 hands over what it kept.
	void start_joiner() {
		sessions[2] = std::make_unique<RollbackSession>(roster_config(2, 0b111, options.delta_limit[2]), games[2], endpoints[2]);
		REQUIRE_EQ(sessions[2]->start_at(sessions[0]->get_join_tick(), sessions[0]->get_join_state()), OK);
	}
};

void check_late_join(const JoinOptions &in_options) {
	constexpr int TICKS_AFTER_JOIN = 300;
	JoinMatch match(in_options);
	match.play(40);
	const int64_t join_tick = match.open_seat_ahead();
	REQUIRE(match.wait_for_join_state());
	for (int i = 0; i < 2; i++) {
		CHECK_EQ(match.sessions[i]->get_join_tick(), join_tick);
	}
	// Both peers kept the same state, and it is the state of a game that never rolled back.
	CHECK_EQ(memcmp(match.sessions[0]->get_join_state(), match.sessions[1]->get_join_state(), size_t(RosterGame::SLOTS) * sizeof(int64_t)), 0);
	const int end = int(join_tick) + TICKS_AFTER_JOIN;
	const Vector<uint64_t> oracle = run_roster_oracle(end, join_tick);
	CHECK_EQ(RollbackSession::hash_state(match.sessions[0]->get_join_state(), RosterGame::SLOTS), oracle[join_tick]);

	match.start_joiner();
	REQUIRE(match.play_until(end));
	for (int i = 0; i < 3; i++) {
		CHECK_EQ(match.sessions[i]->get_desync_tick(), -1);
		CHECK_EQ(first_mismatch(match.logs[i], oracle, end, i == 2 ? int(join_tick) : 0), -1);
	}
	CHECK_FALSE(match.sessions[2]->is_faulted());
	// The joiner guesses 0 for the others at first, so it has to roll back.
	CHECK_GT(match.sessions[2]->get_rollback_count(), 0);
}

TEST_CASE("[RollbackSync][Session] A seat nobody has taken is not waited for") {
	JoinMatch match(JoinOptions{});
	match.play(300);
	for (int i = 0; i < 2; i++) {
		CHECK_EQ(match.sessions[i]->get_tick(), 300);
		CHECK_GE(match.sessions[i]->get_final_tick(), 280);
		CHECK_EQ(match.sessions[i]->get_desync_tick(), -1);
	}
	// The seat plays 0 for ever, so the run is the one the oracle gives for a join that never comes.
	const Vector<uint64_t> oracle = run_roster_oracle(280, int64_t(1) << 40);
	CHECK_EQ(first_mismatch(match.logs[0], oracle, 280), -1);
	CHECK_EQ(first_mismatch(match.logs[1], oracle, 280), -1);
}

TEST_CASE("[RollbackSync][Session] A peer that joins a running match agrees with the others") {
	check_late_join(JoinOptions{});
}

TEST_CASE("[RollbackSync][Session] A peer joins over a slow, lossy link and still agrees") {
	JoinOptions options;
	options.latency = 4;
	options.loss_percent = 10;
	check_late_join(options);
}

TEST_CASE("[RollbackSync][Session] A join works with any mix of copies and changes") {
	JoinOptions options;
	options.latency = 2;
	options.loss_percent = 5;
	const int modes[3][3] = { { 0, RosterGame::MOST_CHANGES + 2, 0 }, { RosterGame::MOST_CHANGES + 2, 0, RosterGame::MOST_CHANGES + 2 }, { 0, 0, RosterGame::MOST_CHANGES + 2 } };
	for (const auto &mode : modes) {
		memcpy(options.delta_limit, mode, sizeof(options.delta_limit));
		check_late_join(options);
	}
}

TEST_CASE("[RollbackSync][Session] A seat opens only while the session can still use it") {
	NullLink link;
	RosterGame game;
	// Seats 1 and 2 are empty, so this peer plays alone and never stalls.
	RollbackSession session(roster_config(0, 0b001, 0), game, link);
	session.set_start_value(0, SEED);
	CHECK_EQ(session.open_seat(-1, 10), ERR_INVALID_PARAMETER);
	CHECK_EQ(session.open_seat(RosterGame::SEATS, 10), ERR_INVALID_PARAMETER);
	CHECK_EQ(session.open_seat(1, -1), ERR_INVALID_PARAMETER);
	CHECK_EQ(session.open_seat(1, RollbackSession::MAX_TICK), ERR_INVALID_PARAMETER);
	CHECK_EQ(session.open_seat(0, 10), ERR_ALREADY_IN_USE);
	CHECK_FALSE(session.has_join_state());
	CHECK_EQ(session.get_join_tick(), -1);

	for (int i = 0; i < 20; i++) {
		session.advance(0);
	}
	CHECK_EQ(session.get_tick(), 20);
	// Tick 10 has run already.
	CHECK_EQ(session.open_seat(1, 10), ERR_UNAVAILABLE);
	CHECK_EQ(session.open_seat(1, 30), OK);
	CHECK_EQ(session.get_join_tick(), 30);
	CHECK_FALSE(session.has_join_state());
	// The state of that join has not settled, so a second seat has to wait.
	CHECK_EQ(session.open_seat(2, 30), ERR_BUSY);
	CHECK_EQ(session.open_seat(1, 40), ERR_ALREADY_IN_USE);

	// Seat 1 never answers, so this peer plays on to the end of its window and waits there.
	for (int i = 0; i < 40; i++) {
		session.advance(0);
	}
	REQUIRE(session.has_join_state());
	// Nobody pressed anything, so the state at tick 30 is 30 ticks of the rules on zeros.
	LocalVector<int64_t> expected;
	expected.resize_initialized(RosterGame::SLOTS);
	expected[0] = SEED;
	const int64_t no_input[RosterGame::SEATS] = { 0, 0, 0 };
	for (int t = 0; t < 30; t++) {
		game.step(expected.ptr(), no_input, t);
	}
	CHECK_EQ(memcmp(session.get_join_state(), expected.ptr(), size_t(RosterGame::SLOTS) * sizeof(int64_t)), 0);
	// The session is at tick 60 by now, so the next seat opens after that.
	CHECK_EQ(session.open_seat(2, 70), OK);
	CHECK_EQ(session.get_join_tick(), 70);
	CHECK_FALSE(session.has_join_state());
}

TEST_CASE("[RollbackSync][Session] A joiner begins from the state it is given and nowhere else") {
	NullLink link;
	RosterGame game;
	LocalVector<int64_t> given;
	given.resize_initialized(RosterGame::SLOTS);
	for (int i = 0; i < RosterGame::SLOTS; i++) {
		given[i] = 100 + i;
	}
	RollbackSession session(roster_config(2, 0b100, 0), game, link);
	CHECK_EQ(session.start_at(5, nullptr), ERR_INVALID_PARAMETER);
	CHECK_EQ(session.start_at(-1, given.ptr()), ERR_INVALID_PARAMETER);
	CHECK_EQ(session.start_at(RollbackSession::MAX_TICK, given.ptr()), ERR_INVALID_PARAMETER);
	CHECK_EQ(session.get_tick(), 0);
	CHECK_EQ(session.start_at(5, given.ptr()), OK);
	CHECK_EQ(session.get_tick(), 5);
	CHECK_EQ(session.get_final_tick(), 5);
	CHECK_EQ(memcmp(session.get_state(), given.ptr(), size_t(RosterGame::SLOTS) * sizeof(int64_t)), 0);
	// The state is no longer open to set, and a second start is refused.
	CHECK_EQ(session.set_start_value(0, 1), ERR_UNAVAILABLE);
	CHECK_EQ(session.start_at(8, given.ptr()), ERR_UNAVAILABLE);
	CHECK_EQ(session.advance(0), RollbackSession::ADVANCED);
	CHECK_EQ(session.get_tick(), 6);
	CHECK_EQ(session.start_at(8, given.ptr()), ERR_UNAVAILABLE);
}

TEST_CASE("[RollbackSync][Log] The first differing tick of two logs is found") {
	const String first = TestUtils::get_temp_path("rollback_first.log");
	const String second = TestUtils::get_temp_path("rollback_second.log");
	FileAccess::open(first, FileAccess::WRITE)->store_string("0 aa\n1 bb\n2 cc\n");
	FileAccess::open(second, FileAccess::WRITE)->store_string("0 aa\n1 bb\n2 dd\n3 ee\n");

	CHECK_EQ(RollbackSync::first_difference(first, second), 2);
	CHECK_EQ(RollbackSync::first_difference(second, first), 2);
	CHECK_EQ(RollbackSync::first_difference(first, first), -1);

	// A log that ends early holds no tick that differs.
	FileAccess::open(second, FileAccess::WRITE)->store_string("0 aa\n1 bb\n");
	CHECK_EQ(RollbackSync::first_difference(first, second), -1);

	MUTE_ERROR_PRINTING;
	CHECK_EQ(RollbackSync::first_difference(first, TestUtils::get_temp_path("rollback_missing.log")), -1);
	UNMUTE_ERROR_PRINTING;
	DirAccess::remove_absolute(first);
	DirAccess::remove_absolute(second);
}

TEST_CASE("[RollbackSync][Stage] Settings are checked before a start") {
	Ref<SceneMultiplayer> multiplayer;
	multiplayer.instantiate();
	multiplayer->set_root_path(EntityPath("/root"));
	RollbackSync *sync = heap_new(RollbackSync);

	CHECK_FALSE(sync->is_running());
	CHECK_EQ(sync->get_slot_count(), 64);
	CHECK_EQ(sync->get_rollback_window(), 32);
	CHECK_EQ(sync->get_input_delay(), 2);
	CHECK_EQ(sync->get_delta_limit(), 0);
	CHECK_FALSE(sync->is_faulted());
	CHECK_EQ(sync->get_history_bytes(), 0);

	MUTE_ERROR_PRINTING;
	CHECK_EQ(sync->start(), ERR_UNCONFIGURED);
	sync->use_multiplayer(multiplayer);
	// This peer, number 1, is not in the player list yet.
	CHECK_EQ(sync->start(), ERR_UNCONFIGURED);
	sync->set_players(PackedInt32Array({ 1, 2 }));
	sync->set_slot_count(0);
	CHECK_EQ(sync->start(), ERR_INVALID_PARAMETER);
	sync->set_slot_count(SLOTS);
	sync->set_rollback_window(2);
	CHECK_EQ(sync->start(), ERR_INVALID_PARAMETER);
	sync->set_rollback_window(32);
	sync->set_input_delay(20);
	CHECK_EQ(sync->start(), ERR_INVALID_PARAMETER);
	sync->set_input_delay(2);
	sync->set_delta_limit(SLOTS + 1);
	CHECK_EQ(sync->start(), ERR_INVALID_PARAMETER);
	sync->set_delta_limit(0);
	UNMUTE_ERROR_PRINTING;

	CHECK_EQ(sync->add_pool(8, 4, 1), 0);
	MUTE_ERROR_PRINTING;
	CHECK_EQ(sync->add_pool(10, 4, 1), -1);
	CHECK_EQ(sync->add_pool(30, 4, 1), -1);
	CHECK_EQ(sync->add_pool(-1, 4, 1), -1);
	CHECK_EQ(sync->add_pool(0, 0, 1), -1);
	UNMUTE_ERROR_PRINTING;
	CHECK_EQ(sync->add_pool(0, 4, 1), 1);
	CHECK_EQ(sync->get_pool_slot(0, 0, 0), 9);
	CHECK_EQ(sync->get_pool_slot(0, 4, 0), -1);

	heap_delete(sync);
}

TEST_CASE("[RollbackSync][Stage] A running sync guards its state and its settings") {
	Ref<SceneMultiplayer> multiplayer;
	multiplayer.instantiate();
	multiplayer->set_root_path(EntityPath("/root"));
	RollbackSync *sync = heap_new(RollbackSync);
	sync->use_multiplayer(multiplayer);
	sync->set_players(PackedInt32Array({ 1, 2 }));
	sync->set_slot_count(SLOTS);
	sync->set_delta_limit(SLOTS);
	REQUIRE_EQ(sync->add_pool(8, 4, 1), 0);
	REQUIRE_EQ(sync->start(), OK);
	CHECK(sync->is_running());
	CHECK_GT(sync->get_history_bytes(), 0);
	MUTE_ERROR_PRINTING;
	CHECK_EQ(sync->start(), ERR_ALREADY_IN_USE);
	UNMUTE_ERROR_PRINTING;

	sync->set_state(SLOT_COUNT, 11);
	CHECK_EQ(sync->get_state(SLOT_COUNT), 11);

	// Outside a step a game can read, and cannot draw, spawn or read inputs.
	MUTE_ERROR_PRINTING;
	CHECK_EQ(sync->get_state(SLOTS), 0);
	CHECK_EQ(sync->get_input(0), 0);
	CHECK_EQ(sync->next_random(SLOT_SEED), 0);
	CHECK_EQ(sync->next_random_below(SLOT_SEED, 4), 0);
	CHECK_FALSE(sync->step_timer(SLOT_TIMER));
	CHECK_EQ(sync->spawn(0), -1);
	sync->despawn(0, 0);
	CHECK_EQ(sync->add_pool(20, 2, 1), -1);
	sync->set_players(PackedInt32Array({ 1, 2, 3 }));
	sync->set_rollback_window(8);
	sync->set_slot_count(4);
	sync->set_input_delay(1);
	sync->set_delta_limit(4);
	sync->use_multiplayer(Ref<SceneMultiplayer>());
	UNMUTE_ERROR_PRINTING;
	CHECK_EQ(sync->get_players(), PackedInt32Array({ 1, 2 }));
	CHECK_EQ(sync->get_rollback_window(), 32);
	CHECK_EQ(sync->get_slot_count(), SLOTS);
	CHECK_EQ(sync->get_input_delay(), 2);
	CHECK_EQ(sync->get_delta_limit(), SLOTS);
	CHECK_EQ(sync->get_tick(), 0);
	CHECK_EQ(sync->get_desync_tick(), -1);

	sync->stop();
	CHECK_FALSE(sync->is_running());
	CHECK_EQ(sync->get_tick(), 0);
	heap_delete(sync);
}

// Plays the toy rules on a `RollbackSync`, the way a script would, through its methods and signals.
class SyncRules final : public Object {
	ORBLIT_CLASS(SyncRules, Object);

	RollbackSync *sync;
	int local_player;

public:
	SyncRules(RollbackSync *in_sync, int in_local_player) :
			sync(in_sync), local_player(in_local_player) {}

	void give_input() { sync->set_local_input(input_for(local_player, sync->get_tick())); }

	void step(int64_t in_tick) {
		for (int p = 0; p < 2; p++) {
			sync->set_state(SLOT_POS + p, sync->get_state(SLOT_POS + p) + sync->get_input(p));
		}
		sync->set_state(SLOT_COUNT, sync->get_state(SLOT_COUNT) + sync->next_random_below(SLOT_SEED, 10));
		if (in_tick % 5 == 0) {
			sync->spawn(0);
		}
		if (in_tick % 7 == 0) {
			sync->despawn(0, 0);
		}
		if (sync->step_timer(SLOT_TIMER)) {
			sync->set_state(SLOT_VEL, in_tick);
		} else if (in_tick % 11 == 0) {
			sync->set_state(SLOT_TIMER, 3);
		}
	}
};

constexpr int PORT = 48711;

// Joins a sync to a multiplayer, and the rules to the sync.
struct SyncPeer {
	Ref<SceneMultiplayer> multiplayer;
	RollbackSync *sync = nullptr;
	SyncRules *rules = nullptr;
	String log_path;

	void make(int in_local_player, const String &in_log_name) {
		multiplayer.instantiate();
		multiplayer->set_root_path(EntityPath("/root"));
		sync = heap_new(RollbackSync);
		rules = heap_new(SyncRules(sync, in_local_player));
		sync->connect("input_requested", member_callable(rules, &SyncRules::give_input));
		sync->connect("step_requested", member_callable(rules, &SyncRules::step));
		log_path = TestUtils::get_temp_path(in_log_name);
	}

	void begin(const PackedInt32Array &in_players) {
		sync->use_multiplayer(multiplayer);
		sync->set_players(in_players);
		sync->set_slot_count(SLOTS);
		sync->add_pool(8, 4, 1);
		REQUIRE_EQ(sync->start(), OK);
		sync->set_state(SLOT_SEED, SEED);
		REQUIRE_EQ(sync->set_log_path(log_path), OK);
	}

	void tick() { sync->notification(Entity::NOTIFICATION_INTERNAL_STEP); }

	void free_all() {
		sync->stop();
		multiplayer->set_multiplayer_peer(Ref<MultiplayerPeer>());
		heap_delete(rules);
		heap_delete(sync);
		DirAccess::remove_absolute(log_path);
	}
};

TEST_CASE("[RollbackSync][Stage] Two entities play on over a real connection") {
	const int objects_before = ObjectRegistry::get_object_count();
	{
		SyncPeer server;
		SyncPeer client;
		server.make(0, "rollback_server.log");
		client.make(1, "rollback_client.log");

		Ref<MultiplayerPeer> server_peer = Object::cast_to<MultiplayerPeer>(ClassRegistry::instantiate("ENetMultiplayerPeer"));
		Ref<MultiplayerPeer> client_peer = Object::cast_to<MultiplayerPeer>(ClassRegistry::instantiate("ENetMultiplayerPeer"));
		REQUIRE_EQ(int(server_peer->call("create_server", PORT, 2)), OK);
		REQUIRE_EQ(int(client_peer->call("create_client", "127.0.0.1", PORT)), OK);
		server.multiplayer->set_multiplayer_peer(server_peer);
		client.multiplayer->set_multiplayer_peer(client_peer);

		bool connected = false;
		for (int i = 0; i < 400 && !connected; i++) {
			server.multiplayer->poll();
			client.multiplayer->poll();
			connected = client_peer->get_connection_status() == MultiplayerPeer::CONNECTION_CONNECTED && server.multiplayer->get_peer_ids().size() == 1;
			OS::get_singleton()->delay_usec(5000);
		}
		REQUIRE(connected);

		const PackedInt32Array players({ 1, client.multiplayer->get_unique_id() });
		server.begin(players);
		client.begin(players);

		int pumps = 0;
		while (pumps++ < 3000 && MIN(server.sync->get_confirmed_tick(), client.sync->get_confirmed_tick()) < 300) {
			server.multiplayer->poll();
			client.multiplayer->poll();
			server.tick();
			client.tick();
			OS::get_singleton()->delay_usec(1000);
		}
		CHECK_GE(server.sync->get_confirmed_tick(), 300);
		CHECK_GE(client.sync->get_confirmed_tick(), 300);
		CHECK_EQ(server.sync->get_desync_tick(), -1);
		CHECK_EQ(client.sync->get_desync_tick(), -1);

		// Once the first tick has run, the state can change only inside a step.
		MUTE_ERROR_PRINTING;
		server.sync->set_state(SLOT_COUNT, 1);
		UNMUTE_ERROR_PRINTING;
		CHECK_NE(server.sync->get_state(SLOT_COUNT), 1);

		server.sync->stop();
		client.sync->stop();
		const String server_text = FileAccess::get_file_as_string(server.log_path);
		const String client_text = FileAccess::get_file_as_string(client.log_path);
		CHECK(server_text.begins_with("0 "));
		CHECK_GE(server_text.split("\n").size(), 250);
		CHECK_GE(client_text.split("\n").size(), 250);
		CHECK_EQ(RollbackSync::first_difference(server.log_path, client.log_path), -1);

		server.free_all();
		client.free_all();
	}
	CHECK_EQ(ObjectRegistry::get_object_count(), objects_before);
}

TEST_CASE("[RollbackSync][Stage] A late joiner takes a seat and starts from the state it is sent") {
	Ref<SceneMultiplayer> multiplayer;
	multiplayer.instantiate();
	multiplayer->set_root_path(EntityPath("/root"));
	RollbackSync *host = heap_new(RollbackSync);
	RollbackSync *joiner = heap_new(RollbackSync);

	MUTE_ERROR_PRINTING;
	CHECK_EQ(host->open_seat(1, 7, 30), ERR_UNCONFIGURED);
	CHECK_EQ(host->join_from(0, PackedInt64Array()), ERR_UNCONFIGURED);
	UNMUTE_ERROR_PRINTING;
	CHECK_FALSE(host->has_join_state());
	CHECK_EQ(host->get_join_tick(), -1);

	// Seats 1 and 2 are empty, so the host plays alone and no packet leaves it.
	host->use_multiplayer(multiplayer);
	host->set_players(PackedInt32Array({ 1, 0, 0 }));
	host->set_slot_count(SLOTS);
	REQUIRE_EQ(host->start(), OK);
	host->set_state(SLOT_SEED, SEED);
	for (int i = 0; i < 20; i++) {
		host->notification(Entity::NOTIFICATION_INTERNAL_STEP);
	}
	CHECK_EQ(host->get_tick(), 20);

	MUTE_ERROR_PRINTING;
	CHECK_EQ(host->open_seat(5, 7, 30), ERR_INVALID_PARAMETER);
	CHECK_EQ(host->open_seat(1, 0, 30), ERR_INVALID_PARAMETER);
	// Peer 1 already has a seat.
	CHECK_EQ(host->open_seat(1, 1, 30), ERR_INVALID_PARAMETER);
	UNMUTE_ERROR_PRINTING;
	CHECK_EQ(host->open_seat(0, 7, 30), ERR_ALREADY_IN_USE);
	CHECK_EQ(host->open_seat(1, 7, 10), ERR_UNAVAILABLE);
	CHECK_EQ(host->get_players(), PackedInt32Array({ 1, 0, 0 }));
	CHECK_EQ(host->open_seat(1, 7, 30), OK);
	CHECK_EQ(host->get_players(), PackedInt32Array({ 1, 7, 0 }));
	CHECK_EQ(host->get_join_tick(), 30);
	CHECK_FALSE(host->has_join_state());

	// Peer 7 never answers, so the host sends to it in vain and waits at the end of its window.
	MUTE_ERROR_PRINTING;
	for (int i = 0; i < 40; i++) {
		host->notification(Entity::NOTIFICATION_INTERNAL_STEP);
	}
	UNMUTE_ERROR_PRINTING;
	REQUIRE(host->has_join_state());
	const PackedInt64Array state = host->get_join_state();
	REQUIRE_EQ(state.size(), SLOTS);
	CHECK_EQ(state[SLOT_SEED], SEED);

	// Offline every sync is peer 1, so the joiner takes seat 0 here. The tick and the state are what move.
	joiner->use_multiplayer(multiplayer);
	joiner->set_players(PackedInt32Array({ 1, 0, 0 }));
	joiner->set_slot_count(SLOTS);
	REQUIRE_EQ(joiner->start(), OK);
	MUTE_ERROR_PRINTING;
	CHECK_EQ(joiner->join_from(30, PackedInt64Array()), ERR_INVALID_PARAMETER);
	UNMUTE_ERROR_PRINTING;
	CHECK_EQ(joiner->join_from(30, state), OK);
	CHECK_EQ(joiner->get_tick(), 30);
	for (int i = 0; i < SLOTS; i++) {
		CHECK_EQ(joiner->get_state(i), state[i]);
	}
	joiner->notification(Entity::NOTIFICATION_INTERNAL_STEP);
	CHECK_EQ(joiner->get_tick(), 31);
	CHECK_EQ(joiner->join_from(40, state), ERR_UNAVAILABLE);

	heap_delete(joiner);
	heap_delete(host);
}

TEST_CASE("[RollbackSync][Stage] Starting and stopping again leaks nothing") {
	const int objects_before = ObjectRegistry::get_object_count();
	{
		Ref<SceneMultiplayer> multiplayer;
		multiplayer.instantiate();
		multiplayer->set_root_path(EntityPath("/root"));
		for (int i = 0; i < 50; i++) {
			RollbackSync *sync = heap_new(RollbackSync);
			sync->use_multiplayer(multiplayer);
			sync->set_players(PackedInt32Array({ 1, 2 }));
			sync->set_slot_count(SLOTS);
			REQUIRE_EQ(sync->start(), OK);
			sync->stop();
			CHECK_EQ(sync->start(), OK);
			// Freed while running, so the destructor must stop it.
			heap_delete(sync);
		}
	}
	CHECK_EQ(ObjectRegistry::get_object_count(), objects_before);
}

} // namespace TestRollbackSync
