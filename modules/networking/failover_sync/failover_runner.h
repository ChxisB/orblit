/**************************************************************************/
/*  failover_runner.h                                                     */

#pragma once

#include "failover_config.h"

#include "core/containers/local_vector.h"

#include "modules/networking/rollback_sync/rollback_session.h"

// One copy of the match. The host, the shadow and the prediction of each
// player are each one runner. It holds the tick, the inputs that came for
// ticks not yet run, and the envelope: the last input of every seat followed
// by the state of the game. A seat with no input for a tick repeats its last
// one, and that last input is part of the envelope, so two runners that hold
// the same envelope run the same from there.
// All buffers are made once, so a tick allocates nothing.
class FailoverRunner final {
	// A power of two above `MAX_LEAD`, so ticks that are held at once never share a slot.
	static constexpr int RING = 256;
	static_assert(RING > FailoverConfig::MAX_LEAD);

	FailoverConfig config;
	RollbackGame &game;
	int64_t tick = 0;
	LocalVector<int64_t> envelope;
	// The inputs the last tick ran with.
	LocalVector<int64_t> applied;
	// An input is held for a slot when its tick matches the tick asked for.
	LocalVector<int64_t> held_ticks;
	LocalVector<int64_t> held_values;

	int held_index(int in_seat, int64_t in_tick) const { return in_seat * RING + int(in_tick % RING); }

public:
	// `in_config` must pass `FailoverConfig::validate`.
	FailoverRunner(const FailoverConfig &in_config, RollbackGame &in_game);

	// Sets a slot of the first state. Only before the first tick, and ERR_UNAVAILABLE after.
	Error set_start_value(int in_slot, int64_t in_value);
	// Holds an input for a tick that has not run. ERR_INVALID_PARAMETER for a
	// seat out of range, a tick that has run, or a tick more than `MAX_LEAD` ahead.
	// ERR_ALREADY_IN_USE when that seat and tick already hold an input, because
	// the first one stays, so a late copy cannot change what ran.
	Error receive_input(int in_seat, int64_t in_tick, int64_t in_value);
	// Runs one tick with the held inputs, and the last input for a seat with none.
	void step();
	// Runs one tick with these inputs, one per seat, and holds them as the last.
	void step_with(const int64_t *in_inputs);
	// Replaces the envelope and the tick. The held inputs stay, so inputs that
	// came ahead are not lost.
	void load_envelope(int64_t in_tick, const int64_t *in_envelope);

	int64_t get_tick() const { return tick; }
	int get_envelope_size() const { return config.players + config.slots; }
	const int64_t *get_envelope() const { return envelope.ptr(); }
	const int64_t *get_state() const { return envelope.ptr() + config.players; }
	// The inputs the last tick ran with.
	const int64_t *get_applied() const { return applied.ptr(); }
	uint64_t get_hash() const { return RollbackSession::hash_state(envelope.ptr(), get_envelope_size()); }
};
