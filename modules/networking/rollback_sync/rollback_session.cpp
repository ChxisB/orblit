/**************************************************************************/
/*  rollback_session.cpp                                                  */

#include "rollback_session.h"

#include "core/io/marshalls.h"

Error RollbackConfig::validate(const RollbackConfig &in_config) {
	const bool players_ok = in_config.players >= 2 && in_config.players <= MAX_PLAYERS && in_config.local_player >= 0 && in_config.local_player < in_config.players;
	const bool size_ok = in_config.slots >= 1 && in_config.slots <= MAX_SLOTS && in_config.window >= MIN_WINDOW && in_config.window <= MAX_WINDOW;
	// A delay of half the window or more leaves too little room to guess ahead.
	const bool delay_ok = in_config.input_delay >= 0 && in_config.input_delay <= MAX_DELAY && in_config.input_delay < in_config.window / 2;
	const bool delta_ok = in_config.delta_limit >= 0 && in_config.delta_limit <= in_config.slots;
	// This peer must sit in a filled seat. The mask is read only when `players` is in range.
	const bool seat_ok = players_ok && ((in_config.occupied_seats >> in_config.local_player) & 1) != 0;
	return players_ok && size_ok && delay_ok && delta_ok && seat_ok ? OK : ERR_INVALID_PARAMETER;
}

RollbackSession::RollbackSession(const RollbackConfig &in_config, RollbackGame &in_game, RollbackLink &in_link) :
		config(in_config), game(in_game), link(in_link) {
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
	seat_from.resize(config.players);
	for (int p = 0; p < config.players; p++) {
		seat_from[p] = ((config.occupied_seats >> p) & 1) != 0 ? 0 : EMPTY_SEAT;
		// Nobody can have pressed anything before the first tick the delay allows.
		for (int t = 0; t < config.input_delay; t++) {
			held[input_index(p, t)] = { t, 0 };
		}
		known[p] = config.input_delay;
		acked[p] = config.input_delay;
	}
}

uint64_t RollbackSession::hash_state(const int64_t *in_state_arg, int in_count) {
	uint64_t hash = 0;
	for (int i = 0; i < in_count; i++) {
		// A counter mixer per value. Only integer math, so it matches everywhere.
		uint64_t z = hash + uint64_t(in_state_arg[i]) + 0x9E3779B97F4A7C15ULL;
		z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
		z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
		hash = z ^ (z >> 31);
	}
	return hash;
}

int RollbackSession::input_index(int in_player, int64_t in_tick) const {
	return in_player * input_cap + int(in_tick % input_cap);
}

int RollbackSession::hash_index(int64_t in_tick) const {
	return int(in_tick % config.window);
}

int64_t RollbackSession::get_confirmed_tick() const {
	int64_t least = INT64_MAX;
	for (int p = 0; p < config.players; p++) {
		if (is_seated(p)) {
			least = MIN(least, known[p]);
		}
	}
	return least;
}

int64_t RollbackSession::get_least_acked() const {
	int64_t least = INT64_MAX;
	for (int p = 0; p < config.players; p++) {
		if (p != config.local_player && is_seated(p)) {
			least = MIN(least, acked[p]);
		}
	}
	return least;
}

bool RollbackSession::is_stalled() const {
	// The second test keeps the backlog a peer is owed inside one message.
	return tick >= MAX_TICK || tick - get_confirmed_tick() >= config.window - 1 || tick - get_least_acked() >= config.window - 1;
}

int64_t RollbackSession::get_input_for(int in_player, int64_t in_tick) const {
	if (in_tick < seat_from[in_player]) {
		return 0;
	}
	const HeldInput &input = held[input_index(in_player, in_tick)];
	if (input.tick == in_tick) {
		return input.value;
	}
	// Repeat the last input that came.
	const int64_t last = known[in_player] - 1;
	return last >= 0 ? held[input_index(in_player, last)].value : 0;
}

void RollbackSession::hold_input(int in_player, int64_t in_tick, int64_t in_value) {
	held[input_index(in_player, in_tick)] = { in_tick, in_value };
	if (in_player == config.local_player) {
		known[in_player] = in_tick + 1;
	}
}

void RollbackSession::simulate(int64_t in_tick) {
	for (int p = 0; p < config.players; p++) {
		inputs_now[p] = get_input_for(p, in_tick);
		used[input_index(p, in_tick)] = inputs_now[p];
	}
	game.step(state.ptr(), inputs_now.ptr(), in_tick);
}

void RollbackSession::fault(const char *in_reason) {
	faulted = true;
	PRINT_ERROR(in_reason);
}

bool RollbackSession::run_tick(int64_t in_tick) {
	history->begin(in_tick, state.ptr());
	simulate(in_tick);
	if (!history->end(in_tick, state.ptr())) {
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
			capture_join_state(final_to, settled);
			for (int p = 0; p < config.players; p++) {
				if (p != config.local_player) {
					check_hash(p, final_to);
				}
			}
		}
		final_to++;
	}
}

void RollbackSession::capture_join_state(int64_t in_tick, const int64_t *in_settled) {
	if (join_pending && in_tick == join_tick) {
		memcpy(join_state.ptr(), in_settled, size_t(config.slots) * sizeof(int64_t));
		join_pending = false;
	}
}

void RollbackSession::report_desync(int in_player, int64_t in_tick) {
	if (desync_tick < 0 || in_tick < desync_tick) {
		desync_tick = in_tick;
		desync_player = in_player;
	}
}

void RollbackSession::check_hash(int in_player, int64_t in_tick) {
	const int slot = hash_index(in_tick);
	const HashEntry &mine = finals[slot];
	const HashEntry &theirs = remote_hashes[size_t(in_player) * config.window + slot];
	if (mine.tick == in_tick && theirs.tick == in_tick && mine.hash != theirs.hash) {
		report_desync(in_player, in_tick);
	}
}

void RollbackSession::accept_hash(int in_player, int64_t in_tick, uint64_t in_hash) {
	remote_hashes[size_t(in_player) * config.window + hash_index(in_tick)] = { in_tick, in_hash };
	check_hash(in_player, in_tick);
}

void RollbackSession::accept_input(int in_player, int64_t in_tick, int64_t in_value) {
	// Older than what is known is a repeat. Newer than a peer can have got to is wrong.
	if (in_tick < known[in_player] || in_tick > tick + config.window + 2 * config.input_delay) {
		return;
	}
	held[input_index(in_player, in_tick)] = { in_tick, in_value };
	if (in_tick < tick && used[input_index(in_player, in_tick)] != in_value) {
		rollback_to = rollback_pending ? MIN(rollback_to, in_tick) : in_tick;
		rollback_pending = true;
	}
	while (held[input_index(in_player, known[in_player])].tick == known[in_player]) {
		known[in_player]++;
	}
}

int RollbackSession::write_message(int in_player) {
	uint8_t *out = message.ptr();
	const int64_t newest = known[config.local_player];
	// A seat opened for a join can be owed inputs from a tick this session has not reached.
	const int64_t first = MIN(newest, MAX(acked[in_player], newest - MAX_BATCH));
	const int count = int(newest - first);
	const HashEntry latest = final_to > 0 ? finals[hash_index(final_to - 1)] : HashEntry();
	out[0] = MAGIC;
	out[1] = uint8_t(count);
	encode_uint32(uint32_t(known[in_player]), out + 2);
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
		if (p != config.local_player && is_seated(p)) {
			link.send(p, message.ptr(), write_message(p));
		}
	}
}

RollbackSession::AdvanceResult RollbackSession::advance(int64_t in_local_input) {
	resolve_rollback();
	if (!faulted) {
		finalize_hashes();
	}
	AdvanceResult result = STALLED;
	if (!faulted && !is_stalled()) {
		hold_input(config.local_player, tick + config.input_delay, in_local_input);
		if (run_tick(tick)) {
			tick++;
			result = ADVANCED;
		}
	}
	send_all();
	return result;
}

void RollbackSession::receive(int in_from, const uint8_t *in_data_arg, int in_size_arg) {
	if (in_from < 0 || in_from >= config.players || in_from == config.local_player || !is_seated(in_from) || in_size_arg < HEADER_SIZE || in_data_arg[0] != MAGIC) {
		return;
	}
	const int count = in_data_arg[1];
	if (count > MAX_BATCH || in_size_arg != HEADER_SIZE + 8 * count) {
		return;
	}
	const int64_t ack = int32_t(decode_uint32(in_data_arg + 2));
	const int64_t first = int32_t(decode_uint32(in_data_arg + 6));
	const int64_t hash_tick = int32_t(decode_uint32(in_data_arg + 10));
	if (first < 0) {
		return;
	}
	// A peer cannot have got more than this session has sent.
	acked[in_from] = MAX(acked[in_from], MIN(ack, known[config.local_player]));
	for (int i = 0; i < count; i++) {
		accept_input(in_from, first + i, int64_t(decode_uint64(in_data_arg + HEADER_SIZE + 8 * i)));
	}
	if (hash_tick >= 0) {
		accept_hash(in_from, hash_tick, decode_uint64(in_data_arg + 14));
	}
}

Error RollbackSession::set_start_value(int in_slot, int64_t in_value) {
	RETURN_VALUE_IF_BAD_INDEX(in_slot, config.slots, ERR_INVALID_PARAMETER);
	if (tick != 0) {
		return ERR_UNAVAILABLE;
	}
	state[in_slot] = in_value;
	return OK;
}

Error RollbackSession::start_at(int64_t in_tick, const int64_t *in_state_arg) {
	if (tick != 0) {
		return ERR_UNAVAILABLE;
	}
	if (in_state_arg == nullptr || in_tick < 0 || in_tick > MAX_TICK - 2 * config.window) {
		return ERR_INVALID_PARAMETER;
	}
	tick = in_tick;
	final_to = in_tick;
	memcpy(state.ptr(), in_state_arg, size_t(config.slots) * sizeof(int64_t));
	for (int p = 0; p < config.players; p++) {
		if (p == config.local_player) {
			// Nobody can have pressed anything before the first tick the delay allows.
			known[p] = in_tick + config.input_delay;
			for (int64_t t = in_tick; t < known[p]; t++) {
				held[input_index(p, t)] = { t, 0 };
			}
		} else if (is_seated(p)) {
			// The peers play on from this tick and have sent nothing of it yet.
			known[p] = in_tick;
			acked[p] = in_tick + config.input_delay;
		}
	}
	return OK;
}

Error RollbackSession::open_seat(int in_player, int64_t in_tick) {
	if (in_player < 0 || in_player >= config.players || in_tick < 0 || in_tick > MAX_TICK - 2 * config.window) {
		return ERR_INVALID_PARAMETER;
	}
	if (is_seated(in_player)) {
		return ERR_ALREADY_IN_USE;
	}
	if (in_tick < tick) {
		return ERR_UNAVAILABLE;
	}
	if (join_pending) {
		return ERR_BUSY;
	}
	// The joiner's inputs for the ticks the delay covers are known to be 0, as at the start.
	seat_from[in_player] = in_tick;
	known[in_player] = in_tick + config.input_delay;
	// The joiner has none of the inputs from the join tick on.
	acked[in_player] = in_tick;
	for (int64_t t = in_tick; t < known[in_player]; t++) {
		held[input_index(in_player, t)] = { t, 0 };
	}
	join_tick = in_tick;
	join_pending = true;
	join_state.resize_initialized(config.slots);
	return OK;
}

bool RollbackSession::has_hash(int64_t in_tick) const {
	return in_tick >= 0 && finals[hash_index(in_tick)].tick == in_tick;
}

uint64_t RollbackSession::get_hash(int64_t in_tick) const {
	return has_hash(in_tick) ? finals[hash_index(in_tick)].hash : 0;
}
