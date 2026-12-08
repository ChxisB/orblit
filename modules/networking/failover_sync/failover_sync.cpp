/**************************************************************************/
/*  failover_sync.cpp                                                     */

#include "failover_sync.h"

#include "core/config/engine.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "core/os/os.h"

void FailoverSync::Bridge::step(int64_t *in_state_arg, const int64_t *in_inputs, int64_t in_tick) {
	owner.step_state = in_state_arg;
	owner.step_inputs = in_inputs;
	owner.emit_signal(CACHED_NAME("step_requested"), in_tick);
	owner.step_state = nullptr;
	owner.step_inputs = nullptr;
}

void FailoverSync::Bridge::send(int in_player, const uint8_t *in_data_arg, int in_size_arg) {
	const int peer = owner.players[in_player];
	// A peer that left, or has not joined yet, has no link. The session learns that from its silence.
	if (!owner.multiplayer->get_peer_ids().has(peer)) {
		return;
	}
	Vector<uint8_t> packet;
	packet.resize(in_size_arg);
	memcpy(packet.ptrw(), in_data_arg, in_size_arg);
	owner.multiplayer->send_bytes(packet, peer, MultiplayerPeer::TRANSFER_MODE_UNRELIABLE);
}

class FailoverSync::SessionCall final {
	FailoverSync &owner;

public:
	explicit SessionCall(FailoverSync &in_owner) :
			owner(in_owner) {
		owner.calls_open++;
	}
	// A guard that holds a reference is never copied, so all five are settled: the destructor does the work and the copies are deleted.
	SessionCall(const SessionCall &) = delete;
	SessionCall &operator=(const SessionCall &) = delete;
	~SessionCall() {
		owner.calls_open--;
		if (owner.calls_open == 0 && owner.stop_requested) {
			owner.stop_requested = false;
			owner.stop();
		}
	}
};

int64_t FailoverSync::get_now_ms() {
	return int64_t(OS::get_singleton()->get_ticks_msec());
}

bool FailoverSync::has_valid_players() const {
	for (int i = 0; i < players.size(); i++) {
		// A seat is a peer id, and a peer id names one seat.
		if (players[i] <= 0 || players.find(players[i]) != i) {
			return false;
		}
	}
	return true;
}

void FailoverSync::on_packet(int in_from, const Vector<uint8_t> &in_bytes_arg) {
	const int seat = players.find(in_from);
	if (session && seat >= 0) {
		{
			SessionCall call(*this);
			session->receive(seat, in_bytes_arg.ptr(), in_bytes_arg.size(), get_now_ms());
		}
		report_changes();
	}
}

void FailoverSync::report_changes() {
	if (!session) {
		return;
	}
	const Role role = get_role();
	if (role != reported_role) {
		reported_role = role;
		emit_signal(CACHED_NAME("role_changed"), int(role));
	}
	// A signal handler may have stopped the sync.
	if (session && session->get_epoch() != reported_epoch) {
		reported_epoch = session->get_epoch();
		emit_signal(CACHED_NAME("authority_changed"), get_authority(), reported_epoch);
	}
	if (session && !audit_reported && session->get_audit().get_first().tick >= 0) {
		audit_reported = true;
		emit_signal(CACHED_NAME("audit_failed"), get_audit_tick(), get_audit_slot());
	}
}

void FailoverSync::set_players(const PackedInt32Array &in_players) {
	RETURN_IF_MSG(is_running(), "Stop the sync before changing its players.");
	players = in_players;
}

void FailoverSync::set_slot_count(int in_count) {
	RETURN_IF_MSG(is_running(), "Stop the sync before changing its slot count.");
	slot_count = in_count;
}

void FailoverSync::use_multiplayer(const Ref<SceneMultiplayer> &in_multiplayer) {
	RETURN_IF_MSG(is_running(), "Stop the sync before changing its multiplayer.");
	multiplayer = in_multiplayer;
}

Error FailoverSync::start() {
	RETURN_VALUE_IF_MSG(is_running(), ERR_ALREADY_IN_USE, "The sync is already running.");
	if (multiplayer.is_null()) {
		multiplayer = get_multiplayer();
	}
	RETURN_VALUE_IF_MSG(multiplayer.is_null(), ERR_UNCONFIGURED, "The sync has no multiplayer. Call use_multiplayer.");
	FailoverConfig config;
	config.players = players.size();
	config.local_player = players.find(multiplayer->get_unique_id());
	config.slots = slot_count;
	// Rounded, so a 60 Hz stage gives 17 ms and not 16.
	const int ticks_per_second = MAX(1, Engine::get_singleton()->get_physics_ticks_per_second());
	config.tick_ms = (1000 + ticks_per_second / 2) / ticks_per_second;
	RETURN_VALUE_IF_MSG(config.local_player < 0, ERR_UNCONFIGURED, "The local peer is not in the player list.");
	RETURN_VALUE_IF_MSG(!has_valid_players() || FailoverConfig::validate(config) != OK, ERR_INVALID_PARAMETER, "The players or the slot count are out of range, or the physics tick rate is.");
	session = std::make_unique<FailoverSession>(config, bridge, bridge);
	reported_role = get_role();
	reported_epoch = session->get_epoch();
	audit_reported = false;
	multiplayer->connect("peer_packet", member_callable(this, &FailoverSync::on_packet));
	set_internal_step_enabled(true);
	return OK;
}

void FailoverSync::stop() {
	if (!session) {
		return;
	}
	if (calls_open > 0) {
		stop_requested = true;
		return;
	}
	multiplayer->disconnect("peer_packet", member_callable(this, &FailoverSync::on_packet));
	set_internal_step_enabled(false);
	session.reset();
}

int64_t FailoverSync::get_state(int in_slot) const {
	RETURN_VALUE_IF_MSG(!session, 0, "The sync is not running.");
	RETURN_VALUE_IF_BAD_INDEX(in_slot, slot_count, 0);
	return step_state ? step_state[in_slot] : session->get_state()[in_slot];
}

void FailoverSync::set_state(int in_slot, int64_t in_value) {
	RETURN_IF_MSG(!session, "The sync is not running.");
	RETURN_IF_BAD_INDEX(in_slot, slot_count);
	if (step_state) {
		step_state[in_slot] = in_value;
		return;
	}
	// A value set anywhere else would differ from peer to peer, so only the start is open.
	RETURN_IF_MSG(session->set_start_value(in_slot, in_value) != OK, "The state can be set only inside a step or before the first tick.");
}

int64_t FailoverSync::get_input(int in_player) const {
	RETURN_VALUE_IF_MSG(!step_inputs, 0, "Inputs can be read only inside a step.");
	RETURN_VALUE_IF_BAD_INDEX(in_player, players.size(), 0);
	return step_inputs[in_player];
}

FailoverSync::Role FailoverSync::get_role() const {
	return session ? Role(session->get_role()) : ROLE_PLAYER;
}

int FailoverSync::get_epoch() const {
	return session ? session->get_epoch() : 0;
}

int FailoverSync::get_authority() const {
	return session ? players[session->get_authority()] : 0;
}

bool FailoverSync::has_state() const {
	return session && session->has_state();
}

int64_t FailoverSync::get_tick() const {
	return session ? session->get_tick() : 0;
}

int64_t FailoverSync::get_confirmed_tick() const {
	return session ? session->get_confirmed_tick() : -1;
}

bool FailoverSync::is_cut_off() const {
	return session && session->is_cut_off(get_now_ms());
}

int64_t FailoverSync::get_audit_tick() const {
	return session ? session->get_audit().get_first().tick : -1;
}

int FailoverSync::get_audit_slot() const {
	return session ? session->get_audit().get_first().slot : -1;
}

Error FailoverSync::hand_off() {
	RETURN_VALUE_IF_MSG(!session, ERR_UNCONFIGURED, "The sync is not running.");
	const Error error = session->hand_off();
	report_changes();
	return error;
}

void FailoverSync::run_tick() {
	emit_signal(CACHED_NAME("input_requested"));
	// A signal handler may have stopped the sync.
	if (session) {
		{
			SessionCall call(*this);
			session->advance(get_now_ms(), local_input);
		}
		report_changes();
	}
}

void FailoverSync::_notification(int in_what) {
	if (in_what == NOTIFICATION_INTERNAL_STEP && session) {
		run_tick();
	}
}

FailoverSync::FailoverSync() = default;

FailoverSync::~FailoverSync() {
	stop();
}

void FailoverSync::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_players", "players"), &FailoverSync::set_players);
	ClassRegistry::bind_method(D_METHOD("get_players"), &FailoverSync::get_players);
	ClassRegistry::bind_method(D_METHOD("set_slot_count", "count"), &FailoverSync::set_slot_count);
	ClassRegistry::bind_method(D_METHOD("get_slot_count"), &FailoverSync::get_slot_count);
	ClassRegistry::bind_method(D_METHOD("use_multiplayer", "multiplayer"), &FailoverSync::use_multiplayer);
	ClassRegistry::bind_method(D_METHOD("start"), &FailoverSync::start);
	ClassRegistry::bind_method(D_METHOD("stop"), &FailoverSync::stop);
	ClassRegistry::bind_method(D_METHOD("is_running"), &FailoverSync::is_running);
	ClassRegistry::bind_method(D_METHOD("set_local_input", "input"), &FailoverSync::set_local_input);
	ClassRegistry::bind_method(D_METHOD("get_state", "slot"), &FailoverSync::get_state);
	ClassRegistry::bind_method(D_METHOD("set_state", "slot", "value"), &FailoverSync::set_state);
	ClassRegistry::bind_method(D_METHOD("get_input", "player"), &FailoverSync::get_input);
	ClassRegistry::bind_method(D_METHOD("get_role"), &FailoverSync::get_role);
	ClassRegistry::bind_method(D_METHOD("get_epoch"), &FailoverSync::get_epoch);
	ClassRegistry::bind_method(D_METHOD("get_authority"), &FailoverSync::get_authority);
	ClassRegistry::bind_method(D_METHOD("has_state"), &FailoverSync::has_state);
	ClassRegistry::bind_method(D_METHOD("get_tick"), &FailoverSync::get_tick);
	ClassRegistry::bind_method(D_METHOD("get_confirmed_tick"), &FailoverSync::get_confirmed_tick);
	ClassRegistry::bind_method(D_METHOD("is_cut_off"), &FailoverSync::is_cut_off);
	ClassRegistry::bind_method(D_METHOD("get_audit_tick"), &FailoverSync::get_audit_tick);
	ClassRegistry::bind_method(D_METHOD("get_audit_slot"), &FailoverSync::get_audit_slot);
	ClassRegistry::bind_method(D_METHOD("hand_off"), &FailoverSync::hand_off);

	BIND_ENUM_VALUE(ROLE_HOST);
	BIND_ENUM_VALUE(ROLE_SHADOW);
	BIND_ENUM_VALUE(ROLE_STANDBY);
	BIND_ENUM_VALUE(ROLE_PLAYER);

	ADD_PROPERTY(PropertyInfo(Variant::PACKED_INT32_ARRAY, "players"), "set_players", "get_players");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "slot_count", PROPERTY_HINT_RANGE, "1,8192,1"), "set_slot_count", "get_slot_count");

	ADD_SIGNAL(MethodInfo("input_requested"));
	ADD_SIGNAL(MethodInfo("step_requested", PropertyInfo(Variant::INT, "tick")));
	ADD_SIGNAL(MethodInfo("role_changed", PropertyInfo(Variant::INT, "role")));
	ADD_SIGNAL(MethodInfo("authority_changed", PropertyInfo(Variant::INT, "peer"), PropertyInfo(Variant::INT, "epoch")));
	ADD_SIGNAL(MethodInfo("audit_failed", PropertyInfo(Variant::INT, "tick"), PropertyInfo(Variant::INT, "slot")));
}
