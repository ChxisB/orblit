/**************************************************************************/
/*  rollback_sync.cpp                                                     */

#include "rollback_sync.h"

#include "rollback_random.h"

#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"

void RollbackSync::Bridge::step(int64_t *in_state_arg, const int64_t *in_inputs, int64_t in_tick) {
	owner.step_state = in_state_arg;
	owner.step_inputs = in_inputs;
	owner.emit_signal(CACHED_NAME("step_requested"), in_tick);
	owner.step_state = nullptr;
	owner.step_inputs = nullptr;
}

void RollbackSync::Bridge::send(int in_player, const uint8_t *in_data_arg, int in_size_arg) {
	Vector<uint8_t> packet;
	packet.resize(in_size_arg);
	memcpy(packet.ptrw(), in_data_arg, in_size_arg);
	owner.multiplayer->send_bytes(packet, owner.players[in_player], MultiplayerPeer::TRANSFER_MODE_UNRELIABLE);
}

int RollbackSync::find_player(int in_peer) const {
	return players.find(in_peer);
}

const RollbackPool *RollbackSync::find_pool(int in_pool) const {
	RETURN_VALUE_IF_BAD_INDEX_MSG(in_pool, pools.size(), nullptr, "No pool has this number.");
	return &pools[in_pool];
}

void RollbackSync::on_packet(int in_from, const Vector<uint8_t> &in_bytes_arg) {
	const int player = find_player(in_from);
	if (session && player >= 0) {
		session->receive(player, in_bytes_arg.ptr(), in_bytes_arg.size());
	}
}

void RollbackSync::set_players(const PackedInt32Array &in_players) {
	RETURN_IF_MSG(is_running(), "Stop the sync before changing its players.");
	players = in_players;
}

void RollbackSync::set_slot_count(int in_count) {
	RETURN_IF_MSG(is_running(), "Stop the sync before changing its slot count.");
	slot_count = in_count;
}

void RollbackSync::set_rollback_window(int in_window_arg) {
	RETURN_IF_MSG(is_running(), "Stop the sync before changing its window.");
	window = in_window_arg;
}

void RollbackSync::set_input_delay(int in_delay) {
	RETURN_IF_MSG(is_running(), "Stop the sync before changing its input delay.");
	input_delay = in_delay;
}

void RollbackSync::set_delta_limit(int in_limit) {
	RETURN_IF_MSG(is_running(), "Stop the sync before changing its delta limit.");
	delta_limit = in_limit;
}

int RollbackSync::add_pool(int in_base, int in_capacity, int in_fields) {
	RETURN_VALUE_IF_MSG(is_running(), -1, "Add pools before the sync starts.");
	RETURN_VALUE_IF_MSG(RollbackPool::validate(in_base, in_capacity, in_fields, slot_count) != OK, -1, "The pool does not fit in the state.");
	RollbackPool pool;
	pool.base = in_base;
	pool.capacity = in_capacity;
	pool.fields = in_fields;
	for (const RollbackPool &other : pools) {
		RETURN_VALUE_IF_MSG(pool.overlaps(other), -1, "The pool overlaps another pool.");
	}
	pools.push_back(pool);
	return pools.size() - 1;
}

void RollbackSync::use_multiplayer(const Ref<SceneMultiplayer> &in_multiplayer) {
	RETURN_IF_MSG(is_running(), "Stop the sync before changing its multiplayer.");
	multiplayer = in_multiplayer;
}

Error RollbackSync::set_log_path(const String &in_path) {
	log_path = in_path;
	log.unref();
	logged_to = session ? session->get_final_tick() : 0;
	if (in_path.is_empty()) {
		return OK;
	}
	Error error = OK;
	log = FileAccess::open(in_path, FileAccess::WRITE, &error);
	return error;
}

int64_t RollbackSync::first_difference(const String &in_first, const String &in_second) {
	Ref<FileAccess> first = FileAccess::open(in_first, FileAccess::READ);
	Ref<FileAccess> second = FileAccess::open(in_second, FileAccess::READ);
	RETURN_VALUE_IF_MSG(first.is_null() || second.is_null(), -1, "A log could not be opened.");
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
	RETURN_VALUE_IF_MSG(is_running(), ERR_ALREADY_IN_USE, "The sync is already running.");
	if (multiplayer.is_null()) {
		multiplayer = get_multiplayer();
	}
	RETURN_VALUE_IF_MSG(multiplayer.is_null(), ERR_UNCONFIGURED, "The sync has no multiplayer. Call use_multiplayer.");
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
	RETURN_VALUE_IF_MSG(config.local_player < 0, ERR_UNCONFIGURED, "The local peer is not in the player list.");
	RETURN_VALUE_IF_MSG(RollbackConfig::validate(config) != OK, ERR_INVALID_PARAMETER, "The players, slot count, window, input delay or delta limit is out of range.");
	session = std::make_unique<RollbackSession>(config, bridge, bridge);
	desync_reported = false;
	logged_to = 0;
	multiplayer->connect("peer_packet", member_callable(this, &RollbackSync::on_packet));
	set_internal_step_enabled(true);
	return OK;
}

void RollbackSync::stop() {
	if (!session) {
		return;
	}
	multiplayer->disconnect("peer_packet", member_callable(this, &RollbackSync::on_packet));
	set_internal_step_enabled(false);
	session.reset();
	log.unref();
}

int64_t RollbackSync::get_state(int in_slot) const {
	RETURN_VALUE_IF_MSG(!session, 0, "The sync is not running.");
	RETURN_VALUE_IF_BAD_INDEX(in_slot, slot_count, 0);
	return step_state ? step_state[in_slot] : session->get_state()[in_slot];
}

void RollbackSync::set_state(int in_slot, int64_t in_value) {
	RETURN_IF_MSG(!session, "The sync is not running.");
	RETURN_IF_BAD_INDEX(in_slot, slot_count);
	if (step_state) {
		step_state[in_slot] = in_value;
		return;
	}
	// A value set anywhere else would differ from peer to peer, so only the start is open.
	RETURN_IF_MSG(session->set_start_value(in_slot, in_value) != OK, "The state can be set only inside a step or before the first tick.");
}

int64_t RollbackSync::get_input(int in_player) const {
	RETURN_VALUE_IF_MSG(!step_inputs, 0, "Inputs can be read only inside a step.");
	RETURN_VALUE_IF_BAD_INDEX(in_player, players.size(), 0);
	return step_inputs[in_player];
}

int64_t RollbackSync::next_random(int in_slot) {
	RETURN_VALUE_IF_MSG(!step_state, 0, "A random number can be drawn only inside a step.");
	RETURN_VALUE_IF_BAD_INDEX(in_slot, slot_count, 0);
	return int64_t(RollbackRandom::next(step_state[in_slot]));
}

int64_t RollbackSync::next_random_below(int in_slot, int64_t in_bound) {
	RETURN_VALUE_IF_MSG(!step_state, 0, "A random number can be drawn only inside a step.");
	RETURN_VALUE_IF_BAD_INDEX(in_slot, slot_count, 0);
	return RollbackRandom::next_below(step_state[in_slot], in_bound);
}

bool RollbackSync::step_timer(int in_slot) {
	RETURN_VALUE_IF_MSG(!step_state, false, "A timer can step only inside a step.");
	RETURN_VALUE_IF_BAD_INDEX(in_slot, slot_count, false);
	if (step_state[in_slot] <= 0) {
		return false;
	}
	step_state[in_slot]--;
	return step_state[in_slot] == 0;
}

int RollbackSync::spawn(int in_pool) {
	RETURN_VALUE_IF_MSG(!step_state, -1, "A spawn can happen only inside a step.");
	const RollbackPool *pool = find_pool(in_pool);
	return pool ? pool->spawn(step_state) : -1;
}

void RollbackSync::despawn(int in_pool, int in_index) {
	RETURN_IF_MSG(!step_state, "A despawn can happen only inside a step.");
	const RollbackPool *pool = find_pool(in_pool);
	if (pool) {
		pool->despawn(step_state, in_index);
	}
}

bool RollbackSync::is_alive(int in_pool, int in_index) const {
	RETURN_VALUE_IF_MSG(!session, false, "The sync is not running.");
	const RollbackPool *pool = find_pool(in_pool);
	return pool && pool->is_alive(step_state ? step_state : session->get_state(), in_index);
}

int RollbackSync::get_pool_slot(int in_pool, int in_index, int in_field) const {
	const RollbackPool *pool = find_pool(in_pool);
	return pool ? pool->get_slot(in_index, in_field) : -1;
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

Error RollbackSync::open_seat(int in_seat, int in_peer, int64_t in_tick) {
	RETURN_VALUE_IF_MSG(!session, ERR_UNCONFIGURED, "The sync is not running.");
	RETURN_VALUE_IF_BAD_INDEX(in_seat, players.size(), ERR_INVALID_PARAMETER);
	RETURN_VALUE_IF_MSG(in_peer <= 0 || find_player(in_peer) >= 0, ERR_INVALID_PARAMETER, "The joining peer needs an id that is not in the player list yet.");
	const Error error = session->open_seat(in_seat, in_tick);
	if (error == OK) {
		players.set(in_seat, in_peer);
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

Error RollbackSync::join_from(int64_t in_tick, const PackedInt64Array &in_state_arg) {
	RETURN_VALUE_IF_MSG(!session, ERR_UNCONFIGURED, "The sync is not running.");
	RETURN_VALUE_IF_MSG(in_state_arg.size() != slot_count, ERR_INVALID_PARAMETER, "The join state must hold one value per slot.");
	const Error error = session->start_at(in_tick, in_state_arg.ptr());
	if (error == OK) {
		// The log holds only the ticks this peer has played.
		logged_to = in_tick;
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
	emit_signal(CACHED_NAME("input_requested"));
	session->advance(local_input);
	write_log();
	if (!desync_reported && session->get_desync_tick() >= 0) {
		desync_reported = true;
		emit_signal(CACHED_NAME("desync_detected"), session->get_desync_tick(), session->get_desync_player());
	}
}

void RollbackSync::_notification(int in_what) {
	if (in_what == NOTIFICATION_INTERNAL_STEP && session) {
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
