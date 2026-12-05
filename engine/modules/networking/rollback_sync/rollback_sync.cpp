/**************************************************************************/
/*  rollback_sync.cpp                                                     */

#include "rollback_sync.h"

#include "rollback_random.h"

#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"

void RollbackSync::Bridge::step(int64_t *p_state, const int64_t *p_inputs, int64_t p_tick) {
	owner.step_state = p_state;
	owner.step_inputs = p_inputs;
	owner.emit_signal(SNAME("step_requested"), p_tick);
	owner.step_state = nullptr;
	owner.step_inputs = nullptr;
}

void RollbackSync::Bridge::send(int p_player, const uint8_t *p_data, int p_size) {
	Vector<uint8_t> packet;
	packet.resize(p_size);
	memcpy(packet.ptrw(), p_data, p_size);
	owner.multiplayer->send_bytes(packet, owner.players[p_player], MultiplayerPeer::TRANSFER_MODE_UNRELIABLE);
}

int RollbackSync::find_player(int p_peer) const {
	return players.find(p_peer);
}

const RollbackPool *RollbackSync::find_pool(int p_pool) const {
	ERR_FAIL_INDEX_V_MSG(p_pool, pools.size(), nullptr, "No pool has this number.");
	return &pools[p_pool];
}

void RollbackSync::on_packet(int p_from, const Vector<uint8_t> &p_bytes) {
	const int player = find_player(p_from);
	if (session && player >= 0) {
		session->receive(player, p_bytes.ptr(), p_bytes.size());
	}
}

void RollbackSync::set_players(const PackedInt32Array &p_players) {
	ERR_FAIL_COND_MSG(is_running(), "Stop the sync before changing its players.");
	players = p_players;
}

void RollbackSync::set_slot_count(int p_count) {
	ERR_FAIL_COND_MSG(is_running(), "Stop the sync before changing its slot count.");
	slot_count = p_count;
}

void RollbackSync::set_rollback_window(int p_window) {
	ERR_FAIL_COND_MSG(is_running(), "Stop the sync before changing its window.");
	window = p_window;
}

void RollbackSync::set_input_delay(int p_delay) {
	ERR_FAIL_COND_MSG(is_running(), "Stop the sync before changing its input delay.");
	input_delay = p_delay;
}

void RollbackSync::set_delta_limit(int p_limit) {
	ERR_FAIL_COND_MSG(is_running(), "Stop the sync before changing its delta limit.");
	delta_limit = p_limit;
}

int RollbackSync::add_pool(int p_base, int p_capacity, int p_fields) {
	ERR_FAIL_COND_V_MSG(is_running(), -1, "Add pools before the sync starts.");
	ERR_FAIL_COND_V_MSG(RollbackPool::validate(p_base, p_capacity, p_fields, slot_count) != OK, -1, "The pool does not fit in the state.");
	RollbackPool pool;
	pool.base = p_base;
	pool.capacity = p_capacity;
	pool.fields = p_fields;
	for (const RollbackPool &other : pools) {
		ERR_FAIL_COND_V_MSG(pool.overlaps(other), -1, "The pool overlaps another pool.");
	}
	pools.push_back(pool);
	return pools.size() - 1;
}

void RollbackSync::use_multiplayer(const Ref<SceneMultiplayer> &p_multiplayer) {
	ERR_FAIL_COND_MSG(is_running(), "Stop the sync before changing its multiplayer.");
	multiplayer = p_multiplayer;
}

Error RollbackSync::set_log_path(const String &p_path) {
	log_path = p_path;
	log.unref();
	logged_to = session ? session->get_final_tick() : 0;
	if (p_path.is_empty()) {
		return OK;
	}
	Error error = OK;
	log = FileAccess::open(p_path, FileAccess::WRITE, &error);
	return error;
}

int64_t RollbackSync::first_difference(const String &p_first, const String &p_second) {
	Ref<FileAccess> first = FileAccess::open(p_first, FileAccess::READ);
	Ref<FileAccess> second = FileAccess::open(p_second, FileAccess::READ);
	ERR_FAIL_COND_V_MSG(first.is_null() || second.is_null(), -1, "A log could not be opened.");
	for (;;) {
		const String a = first->get_line();
		const String b = second->get_line();
		// The shorter log ended, and every tick both hold agrees.
		if (a.is_empty() || b.is_empty()) {
			return -1;
		}
		if (a != b) {
			return a.get_slicec(' ', 0).to_int();
		}
	}
}

Error RollbackSync::start() {
	ERR_FAIL_COND_V_MSG(is_running(), ERR_ALREADY_IN_USE, "The sync is already running.");
	if (multiplayer.is_null()) {
		multiplayer = get_multiplayer();
	}
	ERR_FAIL_COND_V_MSG(multiplayer.is_null(), ERR_UNCONFIGURED, "The sync has no multiplayer. Call use_multiplayer.");
	RollbackConfig config;
	config.players = players.size();
	config.local_player = find_player(multiplayer->get_unique_id());
	config.slots = slot_count;
	config.window = window;
	config.input_delay = input_delay;
	config.delta_limit = delta_limit;
	config.occupied_seats = 0;
	for (int i = 0; i < MIN(players.size(), RollbackConfig::MAX_PLAYERS); i++) {
		if (players[i] != 0) {
			config.occupied_seats |= uint32_t(1) << i;
		}
	}
	ERR_FAIL_COND_V_MSG(config.local_player < 0, ERR_UNCONFIGURED, "The local peer is not in the player list.");
	ERR_FAIL_COND_V_MSG(RollbackConfig::validate(config) != OK, ERR_INVALID_PARAMETER, "The players, slot count, window, input delay or delta limit is out of range.");
	session = std::make_unique<RollbackSession>(config, bridge, bridge);
	desync_reported = false;
	logged_to = 0;
	multiplayer->connect("peer_packet", callable_mp(this, &RollbackSync::on_packet));
	set_internal_step_enabled(true);
	return OK;
}

void RollbackSync::stop() {
	if (!session) {
		return;
	}
	multiplayer->disconnect("peer_packet", callable_mp(this, &RollbackSync::on_packet));
	set_internal_step_enabled(false);
	session.reset();
	log.unref();
}

int64_t RollbackSync::get_state(int p_slot) const {
	ERR_FAIL_COND_V_MSG(!session, 0, "The sync is not running.");
	ERR_FAIL_INDEX_V(p_slot, slot_count, 0);
	return step_state ? step_state[p_slot] : session->get_state()[p_slot];
}

void RollbackSync::set_state(int p_slot, int64_t p_value) {
	ERR_FAIL_COND_MSG(!session, "The sync is not running.");
	ERR_FAIL_INDEX(p_slot, slot_count);
	if (step_state) {
		step_state[p_slot] = p_value;
		return;
	}
	// A value set anywhere else would differ from peer to peer, so only the start is open.
	ERR_FAIL_COND_MSG(session->set_start_value(p_slot, p_value) != OK, "The state can be set only inside a step or before the first tick.");
}

int64_t RollbackSync::get_input(int p_player) const {
	ERR_FAIL_COND_V_MSG(!step_inputs, 0, "Inputs can be read only inside a step.");
	ERR_FAIL_INDEX_V(p_player, players.size(), 0);
	return step_inputs[p_player];
}

int64_t RollbackSync::next_random(int p_slot) {
	ERR_FAIL_COND_V_MSG(!step_state, 0, "A random number can be drawn only inside a step.");
	ERR_FAIL_INDEX_V(p_slot, slot_count, 0);
	return int64_t(RollbackRandom::next(step_state[p_slot]));
}

int64_t RollbackSync::next_random_below(int p_slot, int64_t p_bound) {
	ERR_FAIL_COND_V_MSG(!step_state, 0, "A random number can be drawn only inside a step.");
	ERR_FAIL_INDEX_V(p_slot, slot_count, 0);
	return RollbackRandom::next_below(step_state[p_slot], p_bound);
}

bool RollbackSync::step_timer(int p_slot) {
	ERR_FAIL_COND_V_MSG(!step_state, false, "A timer can step only inside a step.");
	ERR_FAIL_INDEX_V(p_slot, slot_count, false);
	if (step_state[p_slot] <= 0) {
		return false;
	}
	step_state[p_slot]--;
	return step_state[p_slot] == 0;
}

int RollbackSync::spawn(int p_pool) {
	ERR_FAIL_COND_V_MSG(!step_state, -1, "A spawn can happen only inside a step.");
	const RollbackPool *pool = find_pool(p_pool);
	return pool ? pool->spawn(step_state) : -1;
}

void RollbackSync::despawn(int p_pool, int p_index) {
	ERR_FAIL_COND_MSG(!step_state, "A despawn can happen only inside a step.");
	const RollbackPool *pool = find_pool(p_pool);
	if (pool) {
		pool->despawn(step_state, p_index);
	}
}

bool RollbackSync::is_alive(int p_pool, int p_index) const {
	ERR_FAIL_COND_V_MSG(!session, false, "The sync is not running.");
	const RollbackPool *pool = find_pool(p_pool);
	return pool && pool->is_alive(step_state ? step_state : session->get_state(), p_index);
}

int RollbackSync::get_pool_slot(int p_pool, int p_index, int p_field) const {
	const RollbackPool *pool = find_pool(p_pool);
	return pool ? pool->get_slot(p_index, p_field) : -1;
}

int64_t RollbackSync::get_tick() const {
	return session ? session->get_tick() : 0;
}

int64_t RollbackSync::get_confirmed_tick() const {
	return session ? session->get_confirmed_tick() : 0;
}

int64_t RollbackSync::get_desync_tick() const {
	return session ? session->get_desync_tick() : -1;
}

int64_t RollbackSync::get_rollback_count() const {
	return session ? session->get_rollback_count() : 0;
}

int64_t RollbackSync::get_resimulated_ticks() const {
	return session ? session->get_resimulated_count() : 0;
}

bool RollbackSync::is_faulted() const {
	return session && session->is_faulted();
}

int64_t RollbackSync::get_history_bytes() const {
	return session ? session->get_history_bytes() : 0;
}

int RollbackSync::get_peak_changes() const {
	return session ? session->get_peak_changes() : 0;
}

Error RollbackSync::open_seat(int p_seat, int p_peer, int64_t p_tick) {
	ERR_FAIL_COND_V_MSG(!session, ERR_UNCONFIGURED, "The sync is not running.");
	ERR_FAIL_INDEX_V(p_seat, players.size(), ERR_INVALID_PARAMETER);
	ERR_FAIL_COND_V_MSG(p_peer <= 0 || find_player(p_peer) >= 0, ERR_INVALID_PARAMETER, "The joining peer needs an id that is not in the player list yet.");
	const Error error = session->open_seat(p_seat, p_tick);
	if (error == OK) {
		players.set(p_seat, p_peer);
	}
	return error;
}

bool RollbackSync::has_join_state() const {
	return session && session->has_join_state();
}

int64_t RollbackSync::get_join_tick() const {
	return session ? session->get_join_tick() : -1;
}

PackedInt64Array RollbackSync::get_join_state() const {
	PackedInt64Array state;
	if (has_join_state()) {
		state.resize(slot_count);
		memcpy(state.ptrw(), session->get_join_state(), size_t(slot_count) * sizeof(int64_t));
	}
	return state;
}

Error RollbackSync::join_from(int64_t p_tick, const PackedInt64Array &p_state) {
	ERR_FAIL_COND_V_MSG(!session, ERR_UNCONFIGURED, "The sync is not running.");
	ERR_FAIL_COND_V_MSG(p_state.size() != slot_count, ERR_INVALID_PARAMETER, "The join state must hold one value per slot.");
	const Error error = session->start_at(p_tick, p_state.ptr());
	if (error == OK) {
		// The log holds only the ticks this peer has played.
		logged_to = p_tick;
	}
	return error;
}

void RollbackSync::write_log() {
	if (log.is_null()) {
		return;
	}
	for (; logged_to < session->get_final_tick(); logged_to++) {
		if (session->has_hash(logged_to)) {
			log->store_line(vformat("%d %s", logged_to, String::num_uint64(session->get_hash(logged_to), 16)));
		}
	}
}

void RollbackSync::run_tick() {
	emit_signal(SNAME("input_requested"));
	session->advance(local_input);
	write_log();
	if (!desync_reported && session->get_desync_tick() >= 0) {
		desync_reported = true;
		emit_signal(SNAME("desync_detected"), session->get_desync_tick(), session->get_desync_player());
	}
}

void RollbackSync::_notification(int p_what) {
	if (p_what == NOTIFICATION_INTERNAL_STEP && session) {
		run_tick();
	}
}

RollbackSync::RollbackSync() = default;

RollbackSync::~RollbackSync() {
	stop();
}

void RollbackSync::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_players", "players"), &RollbackSync::set_players);
	ClassRegistry::bind_method(D_METHOD("get_players"), &RollbackSync::get_players);
	ClassRegistry::bind_method(D_METHOD("set_slot_count", "count"), &RollbackSync::set_slot_count);
	ClassRegistry::bind_method(D_METHOD("get_slot_count"), &RollbackSync::get_slot_count);
	ClassRegistry::bind_method(D_METHOD("set_rollback_window", "rollback_window"), &RollbackSync::set_rollback_window);
	ClassRegistry::bind_method(D_METHOD("get_rollback_window"), &RollbackSync::get_rollback_window);
	ClassRegistry::bind_method(D_METHOD("set_input_delay", "delay"), &RollbackSync::set_input_delay);
	ClassRegistry::bind_method(D_METHOD("get_input_delay"), &RollbackSync::get_input_delay);
	ClassRegistry::bind_method(D_METHOD("set_delta_limit", "limit"), &RollbackSync::set_delta_limit);
	ClassRegistry::bind_method(D_METHOD("get_delta_limit"), &RollbackSync::get_delta_limit);
	ClassRegistry::bind_method(D_METHOD("add_pool", "base", "capacity", "fields"), &RollbackSync::add_pool);
	ClassRegistry::bind_method(D_METHOD("use_multiplayer", "multiplayer"), &RollbackSync::use_multiplayer);
	ClassRegistry::bind_method(D_METHOD("set_log_path", "path"), &RollbackSync::set_log_path);
	ClassRegistry::bind_static_method(get_static_class_name(), D_METHOD("first_difference", "first_log", "second_log"), &RollbackSync::first_difference);
	ClassRegistry::bind_method(D_METHOD("start"), &RollbackSync::start);
	ClassRegistry::bind_method(D_METHOD("stop"), &RollbackSync::stop);
	ClassRegistry::bind_method(D_METHOD("is_running"), &RollbackSync::is_running);
	ClassRegistry::bind_method(D_METHOD("set_local_input", "input"), &RollbackSync::set_local_input);
	ClassRegistry::bind_method(D_METHOD("get_state", "slot"), &RollbackSync::get_state);
	ClassRegistry::bind_method(D_METHOD("set_state", "slot", "value"), &RollbackSync::set_state);
	ClassRegistry::bind_method(D_METHOD("get_input", "player"), &RollbackSync::get_input);
	ClassRegistry::bind_method(D_METHOD("next_random", "slot"), &RollbackSync::next_random);
	ClassRegistry::bind_method(D_METHOD("next_random_below", "slot", "bound"), &RollbackSync::next_random_below);
	ClassRegistry::bind_method(D_METHOD("step_timer", "slot"), &RollbackSync::step_timer);
	ClassRegistry::bind_method(D_METHOD("spawn", "pool"), &RollbackSync::spawn);
	ClassRegistry::bind_method(D_METHOD("despawn", "pool", "index"), &RollbackSync::despawn);
	ClassRegistry::bind_method(D_METHOD("is_alive", "pool", "index"), &RollbackSync::is_alive);
	ClassRegistry::bind_method(D_METHOD("get_pool_slot", "pool", "index", "field"), &RollbackSync::get_pool_slot);
	ClassRegistry::bind_method(D_METHOD("get_tick"), &RollbackSync::get_tick);
	ClassRegistry::bind_method(D_METHOD("get_confirmed_tick"), &RollbackSync::get_confirmed_tick);
	ClassRegistry::bind_method(D_METHOD("get_desync_tick"), &RollbackSync::get_desync_tick);
	ClassRegistry::bind_method(D_METHOD("get_rollback_count"), &RollbackSync::get_rollback_count);
	ClassRegistry::bind_method(D_METHOD("get_resimulated_ticks"), &RollbackSync::get_resimulated_ticks);
	ClassRegistry::bind_method(D_METHOD("is_faulted"), &RollbackSync::is_faulted);
	ClassRegistry::bind_method(D_METHOD("get_history_bytes"), &RollbackSync::get_history_bytes);
	ClassRegistry::bind_method(D_METHOD("get_peak_changes"), &RollbackSync::get_peak_changes);
	ClassRegistry::bind_method(D_METHOD("open_seat", "seat", "peer", "tick"), &RollbackSync::open_seat);
	ClassRegistry::bind_method(D_METHOD("has_join_state"), &RollbackSync::has_join_state);
	ClassRegistry::bind_method(D_METHOD("get_join_tick"), &RollbackSync::get_join_tick);
	ClassRegistry::bind_method(D_METHOD("get_join_state"), &RollbackSync::get_join_state);
	ClassRegistry::bind_method(D_METHOD("join_from", "tick", "state"), &RollbackSync::join_from);

	ADD_PROPERTY(PropertyInfo(Variant::PACKED_INT32_ARRAY, "players"), "set_players", "get_players");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "slot_count", PROPERTY_HINT_RANGE, "1,65536,1"), "set_slot_count", "get_slot_count");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "rollback_window", PROPERTY_HINT_RANGE, "4,64,1"), "set_rollback_window", "get_rollback_window");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "input_delay", PROPERTY_HINT_RANGE, "0,8,1"), "set_input_delay", "get_input_delay");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "delta_limit", PROPERTY_HINT_RANGE, "0,65536,1"), "set_delta_limit", "get_delta_limit");

	ADD_SIGNAL(MethodInfo("input_requested"));
	ADD_SIGNAL(MethodInfo("step_requested", PropertyInfo(Variant::INT, "tick")));
	ADD_SIGNAL(MethodInfo("desync_detected", PropertyInfo(Variant::INT, "tick"), PropertyInfo(Variant::INT, "player")));
}
