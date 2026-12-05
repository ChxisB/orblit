/**************************************************************************/
/*  rollback_session.cpp                                                  */

#include "rollback_session.h"

#include "core/io/marshalls.h"

Error RollbackConfig::validate(const RollbackConfig &p_config) {
	const bool players_ok = p_config.players >= 2 && p_config.players <= MAX_PLAYERS && p_config.local_player >= 0 && p_config.local_player < p_config.players;
	const bool size_ok = p_config.slots >= 1 && p_config.slots <= MAX_SLOTS && p_config.window >= MIN_WINDOW && p_config.window <= MAX_WINDOW;
	// A delay of half the window or more leaves too little room to guess ahead.
	const bool delay_ok = p_config.input_delay >= 0 && p_config.input_delay <= MAX_DELAY && p_config.input_delay < p_config.window / 2;
	const bool delta_ok = p_config.delta_limit >= 0 && p_config.delta_limit <= p_config.slots;
	return players_ok && size_ok && delay_ok && delta_ok ? OK : ERR_INVALID_PARAMETER;
}

RollbackSession::RollbackSession(const RollbackConfig &p_config, RollbackGame &p_game, RollbackLink &p_link) :
		config(p_config), game(p_game), link(p_link) {
	// Wide enough to hold every tick from the oldest one a replay reads to the
	// newest one a peer can send.
	input_cap = 2 * (config.window + config.input_delay) + 2;
	const size_t slots = config.slots;
	state.resize_initialized(slots);
	if (config.delta_limit > 0) {
		history = std::make_unique<DeltaHistory>(config.slots, config.window, config.delta_limit);
	} else {
		history = std::make_unique<SnapshotHistory>(config.slots, config.window);
	}
	held.resize(size_t(config.players) * input_cap);
	used.resize_initialized(size_t(config.players) * input_cap);
	finals.resize(config.window);
	remote_hashes.resize(size_t(config.players) * config.window);
	inputs_now.resize_initialized(config.players);
	message.resize_initialized(MAX_MESSAGE_SIZE);
	known.resize(config.players);
	acked.resize(config.players);
	for (int p = 0; p < config.players; p++) {
		// Nobody can have pressed anything before the first tick the delay allows.
		for (int t = 0; t < config.input_delay; t++) {
			held[input_index(p, t)] = { t, 0 };
		}
		known[p] = config.input_delay;
		acked[p] = config.input_delay;
	}
}

uint64_t RollbackSession::hash_state(const int64_t *p_state, int p_count) {
	uint64_t hash = 0;
	for (int i = 0; i < p_count; i++) {
		// A counter mixer per value. Only integer math, so it matches everywhere.
		uint64_t z = hash + uint64_t(p_state[i]) + 0x9E3779B97F4A7C15ULL;
		z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
		z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
		hash = z ^ (z >> 31);
	}
	return hash;
}

int RollbackSession::input_index(int p_player, int64_t p_tick) const {
	return p_player * input_cap + int(p_tick % input_cap);
}

int RollbackSession::hash_index(int64_t p_tick) const {
	return int(p_tick % config.window);
}

int64_t RollbackSession::get_confirmed_tick() const {
	int64_t least = known[0];
	for (int p = 1; p < config.players; p++) {
		least = MIN(least, known[p]);
	}
	return least;
}

int64_t RollbackSession::get_least_acked() const {
	int64_t least = INT64_MAX;
	for (int p = 0; p < config.players; p++) {
		if (p != config.local_player) {
			least = MIN(least, acked[p]);
		}
	}
	return least;
}

bool RollbackSession::is_stalled() const {
	// The second test keeps the backlog a peer is owed inside one message.
	return tick >= MAX_TICK || tick - get_confirmed_tick() >= config.window - 1 || tick - get_least_acked() >= config.window - 1;
}

int64_t RollbackSession::get_input_for(int p_player, int64_t p_tick) const {
	const HeldInput &input = held[input_index(p_player, p_tick)];
	if (input.tick == p_tick) {
		return input.value;
	}
	// Repeat the last input that came.
	const int64_t last = known[p_player] - 1;
	return last >= 0 ? held[input_index(p_player, last)].value : 0;
}

void RollbackSession::hold_input(int p_player, int64_t p_tick, int64_t p_value) {
	held[input_index(p_player, p_tick)] = { p_tick, p_value };
	if (p_player == config.local_player) {
		known[p_player] = p_tick + 1;
	}
}

void RollbackSession::simulate(int64_t p_tick) {
	for (int p = 0; p < config.players; p++) {
		inputs_now[p] = get_input_for(p, p_tick);
		used[input_index(p, p_tick)] = inputs_now[p];
	}
	game.step(state.ptr(), inputs_now.ptr(), p_tick);
}

void RollbackSession::fault(const char *p_reason) {
	faulted = true;
	ERR_PRINT(p_reason);
}

bool RollbackSession::run_tick(int64_t p_tick) {
	history->begin(p_tick, state.ptr());
	simulate(p_tick);
	if (!history->end(p_tick, state.ptr())) {
		fault("A tick changed more slots than delta_limit keeps. Raise delta_limit or set it to 0.");
		return false;
	}
	return true;
}

void RollbackSession::resolve_rollback() {
	if (!rollback_pending) {
		return;
	}
	rollback_pending = false;
	rollback_count++;
	if (!history->restore(rollback_to, state.ptr())) {
		fault("The history no longer holds the tick to roll back to.");
		return;
	}
	for (int64_t t = rollback_to; t < tick; t++) {
		if (!run_tick(t)) {
			return;
		}
		resimulated_count++;
	}
}

void RollbackSession::finalize_hashes() {
	const int64_t confirmed = get_confirmed_tick();
	while (final_to <= confirmed && final_to < tick) {
		history->settle(final_to);
		const int64_t *settled = history->get_settled(final_to);
		if (settled) {
			const int slot = hash_index(final_to);
			finals[slot] = { final_to, hash_state(settled, config.slots) };
			for (int p = 0; p < config.players; p++) {
				if (p != config.local_player) {
					check_hash(p, final_to);
				}
			}
		}
		final_to++;
	}
}

void RollbackSession::report_desync(int p_player, int64_t p_tick) {
	if (desync_tick < 0 || p_tick < desync_tick) {
		desync_tick = p_tick;
		desync_player = p_player;
	}
}

void RollbackSession::check_hash(int p_player, int64_t p_tick) {
	const int slot = hash_index(p_tick);
	const HashEntry &mine = finals[slot];
	const HashEntry &theirs = remote_hashes[size_t(p_player) * config.window + slot];
	if (mine.tick == p_tick && theirs.tick == p_tick && mine.hash != theirs.hash) {
		report_desync(p_player, p_tick);
	}
}

void RollbackSession::accept_hash(int p_player, int64_t p_tick, uint64_t p_hash) {
	remote_hashes[size_t(p_player) * config.window + hash_index(p_tick)] = { p_tick, p_hash };
	check_hash(p_player, p_tick);
}

void RollbackSession::accept_input(int p_player, int64_t p_tick, int64_t p_value) {
	// Older than what is known is a repeat. Newer than a peer can have got to is wrong.
	if (p_tick < known[p_player] || p_tick > tick + config.window + 2 * config.input_delay) {
		return;
	}
	held[input_index(p_player, p_tick)] = { p_tick, p_value };
	if (p_tick < tick && used[input_index(p_player, p_tick)] != p_value) {
		rollback_to = rollback_pending ? MIN(rollback_to, p_tick) : p_tick;
		rollback_pending = true;
	}
	while (held[input_index(p_player, known[p_player])].tick == known[p_player]) {
		known[p_player]++;
	}
}

int RollbackSession::write_message(int p_player) {
	uint8_t *out = message.ptr();
	const int64_t newest = known[config.local_player];
	const int64_t first = MAX(acked[p_player], newest - MAX_BATCH);
	const int count = int(newest - first);
	const HashEntry latest = final_to > 0 ? finals[hash_index(final_to - 1)] : HashEntry();
	out[0] = MAGIC;
	out[1] = uint8_t(count);
	encode_uint32(uint32_t(known[p_player]), out + 2);
	encode_uint32(uint32_t(first), out + 6);
	encode_uint32(uint32_t(int32_t(latest.tick)), out + 10);
	encode_uint64(latest.hash, out + 14);
	for (int i = 0; i < count; i++) {
		encode_uint64(uint64_t(held[input_index(config.local_player, first + i)].value), out + HEADER_SIZE + 8 * i);
	}
	return HEADER_SIZE + 8 * count;
}

void RollbackSession::send_all() {
	for (int p = 0; p < config.players; p++) {
		if (p != config.local_player) {
			link.send(p, message.ptr(), write_message(p));
		}
	}
}

RollbackSession::AdvanceResult RollbackSession::advance(int64_t p_local_input) {
	resolve_rollback();
	if (!faulted) {
		finalize_hashes();
	}
	AdvanceResult result = STALLED;
	if (!faulted && !is_stalled()) {
		hold_input(config.local_player, tick + config.input_delay, p_local_input);
		if (run_tick(tick)) {
			tick++;
			result = ADVANCED;
		}
	}
	send_all();
	return result;
}

void RollbackSession::receive(int p_from, const uint8_t *p_data, int p_size) {
	if (p_from < 0 || p_from >= config.players || p_from == config.local_player || p_size < HEADER_SIZE || p_data[0] != MAGIC) {
		return;
	}
	const int count = p_data[1];
	if (count > MAX_BATCH || p_size != HEADER_SIZE + 8 * count) {
		return;
	}
	const int64_t ack = int32_t(decode_uint32(p_data + 2));
	const int64_t first = int32_t(decode_uint32(p_data + 6));
	const int64_t hash_tick = int32_t(decode_uint32(p_data + 10));
	if (first < 0) {
		return;
	}
	// A peer cannot have got more than this session has sent.
	acked[p_from] = MAX(acked[p_from], MIN(ack, known[config.local_player]));
	for (int i = 0; i < count; i++) {
		accept_input(p_from, first + i, int64_t(decode_uint64(p_data + HEADER_SIZE + 8 * i)));
	}
	if (hash_tick >= 0) {
		accept_hash(p_from, hash_tick, decode_uint64(p_data + 14));
	}
}

Error RollbackSession::set_start_value(int p_slot, int64_t p_value) {
	ERR_FAIL_INDEX_V(p_slot, config.slots, ERR_INVALID_PARAMETER);
	if (tick != 0) {
		return ERR_UNAVAILABLE;
	}
	state[p_slot] = p_value;
	return OK;
}

bool RollbackSession::has_hash(int64_t p_tick) const {
	return p_tick >= 0 && finals[hash_index(p_tick)].tick == p_tick;
}

uint64_t RollbackSession::get_hash(int64_t p_tick) const {
	return has_hash(p_tick) ? finals[hash_index(p_tick)].hash : 0;
}
