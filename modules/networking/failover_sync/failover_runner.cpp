/**************************************************************************/
/*  failover_runner.cpp                                                   */

#include "failover_runner.h"

FailoverRunner::FailoverRunner(const FailoverConfig &p_config, RollbackGame &p_game) :
		config(p_config), game(p_game) {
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

Error FailoverRunner::set_start_value(int p_slot, int64_t p_value) {
	if (p_slot < 0 || p_slot >= config.slots) {
		return ERR_INVALID_PARAMETER;
	}
	if (tick != 0) {
		return ERR_UNAVAILABLE;
	}
	envelope[config.players + p_slot] = p_value;
	return OK;
}

Error FailoverRunner::receive_input(int p_seat, int64_t p_tick, int64_t p_value) {
	const bool seat_ok = p_seat >= 0 && p_seat < config.players;
	if (!seat_ok || p_tick < tick || p_tick > tick + FailoverConfig::MAX_LEAD) {
		return ERR_INVALID_PARAMETER;
	}
	const int index = held_index(p_seat, p_tick);
	if (held_ticks[index] == p_tick) {
		return ERR_ALREADY_IN_USE;
	}
	held_ticks[index] = p_tick;
	held_values[index] = p_value;
	return OK;
}

void FailoverRunner::step() {
	for (int seat = 0; seat < config.players; seat++) {
		const int index = held_index(seat, tick);
		applied[seat] = held_ticks[index] == tick ? held_values[index] : envelope[seat];
	}
	step_with(applied.ptr());
}

void FailoverRunner::step_with(const int64_t *p_inputs) {
	// `p_inputs` may be `applied`, so each value is read before it is written.
	for (int seat = 0; seat < config.players; seat++) {
		const int64_t input = p_inputs[seat];
		envelope[seat] = input;
		applied[seat] = input;
	}
	game.step(envelope.ptr() + config.players, applied.ptr(), tick);
	tick++;
}

void FailoverRunner::load_envelope(int64_t p_tick, const int64_t *p_envelope) {
	for (int i = 0; i < get_envelope_size(); i++) {
		envelope[i] = p_envelope[i];
	}
	tick = p_tick;
}
