/**************************************************************************/
/*  network_clock.cpp                                                     */

#include "network_clock.h"

#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "core/os/os.h"

constexpr int MAX_TICK_RATE = 240;
constexpr double MIN_SYNC_INTERVAL = 0.1;
constexpr double MAX_SYNC_INTERVAL = 10.0;

uint64_t NetworkClock::get_now() {
	return OS::get_singleton()->get_ticks_usec();
}

int64_t NetworkClock::get_server_usec() const {
	if (!running) {
		return -1;
	}
	if (multiplayer->is_server()) {
		return int64_t(get_now() - epoch);
	}
	return estimator.is_synced() ? int64_t(get_now()) + estimator.get_offset() : -1;
}

bool NetworkClock::should_ping(uint64_t in_now) const {
	if (multiplayer->is_server() || multiplayer->get_multiplayer_peer()->get_connection_status() != MultiplayerPeer::CONNECTION_CONNECTED) {
		return false;
	}
	return last_ping == 0 || in_now - last_ping >= uint64_t(sync_interval * 1000000.0);
}

void NetworkClock::send_ping(uint64_t in_now) {
	ClockMessage ping;
	ping.kind = ClockMessage::PING;
	ping.sent = in_now;
	Vector<uint8_t> packet;
	packet.resize(ClockMessage::PING_SIZE);
	ping.write(packet.ptrw());
	multiplayer->send_bytes(packet, MultiplayerPeer::TARGET_PEER_SERVER, MultiplayerPeer::TRANSFER_MODE_UNRELIABLE);
	last_ping = in_now;
}

void NetworkClock::on_packet(int in_from, const Vector<uint8_t> &in_bytes_arg) {
	ClockMessage message;
	if (!running || !ClockMessage::read(in_bytes_arg.ptr(), in_bytes_arg.size(), message)) {
		return;
	}
	const bool is_server = multiplayer->is_server();
	if (is_server && message.kind == ClockMessage::PING) {
		ClockMessage pong;
		pong.kind = ClockMessage::PONG;
		pong.sent = message.sent;
		pong.server = get_now() - epoch;
		Vector<uint8_t> packet;
		packet.resize(ClockMessage::PONG_SIZE);
		pong.write(packet.ptrw());
		multiplayer->send_bytes(packet, in_from, MultiplayerPeer::TRANSFER_MODE_UNRELIABLE);
	} else if (!is_server && message.kind == ClockMessage::PONG && in_from == MultiplayerPeer::TARGET_PEER_SERVER) {
		estimator.add_sample(message.sent, get_now(), message.server);
	}
}

void NetworkClock::run_step() {
	const uint64_t now = get_now();
	if (should_ping(now)) {
		send_ping(now);
	}
	if (!synced_reported && is_synced()) {
		synced_reported = true;
		emit_signal(CACHED_NAME("synced"));
	}
}

void NetworkClock::set_tick_rate(int in_rate) {
	RETURN_IF_MSG(running, "Stop the clock before changing its tick rate.");
	RETURN_IF_MSG(in_rate < 1 || in_rate > MAX_TICK_RATE, "The tick rate must be from 1 to 240.");
	tick_rate = in_rate;
}

void NetworkClock::set_sync_interval(double in_seconds) {
	RETURN_IF_MSG(running, "Stop the clock before changing its sync interval.");
	RETURN_IF_MSG(in_seconds < MIN_SYNC_INTERVAL || in_seconds > MAX_SYNC_INTERVAL, "The sync interval must be from 0.1 to 10 seconds.");
	sync_interval = in_seconds;
}

void NetworkClock::use_multiplayer(const Ref<SceneMultiplayer> &in_multiplayer) {
	RETURN_IF_MSG(running, "Stop the clock before changing its multiplayer.");
	multiplayer = in_multiplayer;
}

Error NetworkClock::start() {
	RETURN_VALUE_IF_MSG(running, ERR_ALREADY_IN_USE, "The clock is already running.");
	if (multiplayer.is_null()) {
		multiplayer = get_multiplayer();
	}
	RETURN_VALUE_IF_MSG(multiplayer.is_null(), ERR_UNCONFIGURED, "The clock has no multiplayer. Call use_multiplayer.");
	estimator.clear();
	synced_reported = false;
	epoch = get_now();
	last_ping = 0;
	running = true;
	multiplayer->connect("peer_packet", member_callable(this, &NetworkClock::on_packet));
	set_internal_step_enabled(true);
	return OK;
}

void NetworkClock::stop() {
	if (!running) {
		return;
	}
	multiplayer->disconnect("peer_packet", member_callable(this, &NetworkClock::on_packet));
	set_internal_step_enabled(false);
	running = false;
}

bool NetworkClock::is_synced() const {
	return running && (multiplayer->is_server() || estimator.is_synced());
}

double NetworkClock::get_time() const {
	return double(MAX(get_server_usec(), int64_t(0))) / 1000000.0;
}

int64_t NetworkClock::get_tick() const {
	return MAX(get_server_usec(), int64_t(0)) * tick_rate / 1000000;
}

double NetworkClock::get_rtt_ms() const {
	return double(estimator.get_rtt()) / 1000.0;
}

void NetworkClock::_notification(int in_what) {
	if (in_what == NOTIFICATION_INTERNAL_STEP && running) {
		run_step();
	}
}

NetworkClock::NetworkClock() = default;

NetworkClock::~NetworkClock() {
	stop();
}

void NetworkClock::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_tick_rate", "rate"), &NetworkClock::set_tick_rate);
	ClassRegistry::bind_method(D_METHOD("get_tick_rate"), &NetworkClock::get_tick_rate);
	ClassRegistry::bind_method(D_METHOD("set_sync_interval", "seconds"), &NetworkClock::set_sync_interval);
	ClassRegistry::bind_method(D_METHOD("get_sync_interval"), &NetworkClock::get_sync_interval);
	ClassRegistry::bind_method(D_METHOD("use_multiplayer", "multiplayer"), &NetworkClock::use_multiplayer);
	ClassRegistry::bind_method(D_METHOD("start"), &NetworkClock::start);
	ClassRegistry::bind_method(D_METHOD("stop"), &NetworkClock::stop);
	ClassRegistry::bind_method(D_METHOD("is_running"), &NetworkClock::is_running);
	ClassRegistry::bind_method(D_METHOD("is_synced"), &NetworkClock::is_synced);
	ClassRegistry::bind_method(D_METHOD("get_time"), &NetworkClock::get_time);
	ClassRegistry::bind_method(D_METHOD("get_tick"), &NetworkClock::get_tick);
	ClassRegistry::bind_method(D_METHOD("get_rtt_ms"), &NetworkClock::get_rtt_ms);
	ClassRegistry::bind_method(D_METHOD("get_sample_count"), &NetworkClock::get_sample_count);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "tick_rate", PROPERTY_HINT_RANGE, "1,240,1,suffix:Hz"), "set_tick_rate", "get_tick_rate");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "sync_interval", PROPERTY_HINT_RANGE, "0.1,10,0.1,suffix:s"), "set_sync_interval", "get_sync_interval");

	ADD_SIGNAL(MethodInfo("synced"));
}
