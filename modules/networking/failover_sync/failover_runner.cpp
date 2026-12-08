/**************************************************************************/
/*  failover_runner.cpp                                                   */

#include "failover_runner.h"

FailoverRunner::FailoverRunner(const FailoverConfig &in_config, RollbackGame &in_game) :
		config(in_config), game(in_game) {
	envelope.resize(config.players + config.slots);
	applied.resize(config.players);
	held_ticks.resize(config.players * RING);
	held_values.resize(config.players * RING);
	for (int64_t &value : envelope) {
		value = 0;
	}
	for (int64_t &value : applied) {
		value = 0;
	}
	for (int64_t &value : held_ticks) {
		value = -1;
	}
}

Error FailoverRunner::set_start_value(int in_slot, int64_t in_value) {
	if (in_slot < 0 || in_slot >= config.slots) {
		return ERR_INVALID_PARAMETER;
	}
	if (tick != 0) {
		return ERR_UNAVAILABLE;
	}
	envelope[config.players + in_slot] = in_value;
	return OK;
}

Error FailoverRunner::receive_input(int in_seat, int64_t in_tick, int64_t in_value) {
	const bool seat_ok = in_seat >= 0 && in_seat < config.players;
	if (!seat_ok || in_tick < tick || in_tick > tick + FailoverConfig::MAX_LEAD) {
		return ERR_INVALID_PARAMETER;
	}
	const int index = held_index(in_seat, in_tick);
	if (held_ticks[index] == in_tick) {
		return ERR_ALREADY_IN_USE;
	}
	held_ticks[index] = in_tick;
	held_values[index] = in_value;
	return OK;
}

void FailoverRunner::step() {
	for (int seat = 0; seat < config.players; seat++) {
		const int index = held_index(seat, tick);
		applied[seat] = held_ticks[index] == tick ? held_values[index] : envelope[seat];
	}
	step_with(applied.ptr());
}

void FailoverRunner::step_with(const int64_t *in_inputs) {
	// `in_inputs` may be `applied`, so each value is read before it is written.
	for (int seat = 0; seat < config.players; seat++) {
		const int64_t input = in_inputs[seat];
		envelope[seat] = input;
		applied[seat] = input;
	}
	game.step(envelope.ptr() + config.players, applied.ptr(), tick);
	tick++;
}

void FailoverRunner::load_envelope(int64_t in_tick, const int64_t *in_envelope) {
	for (int i = 0; i < get_envelope_size(); i++) {
		envelope[i] = in_envelope[i];
	}
	tick = in_tick;
}
