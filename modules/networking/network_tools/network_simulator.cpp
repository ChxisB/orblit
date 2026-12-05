/**************************************************************************/
/*  network_simulator.cpp                                                 */

#include "network_simulator.h"

#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "core/os/os.h"

uint64_t NetworkSimulator::get_now() {
	return OS::get_singleton()->get_ticks_usec();
}

void NetworkSimulator::apply_config() {
	condition.set_config(config);
}

void NetworkSimulator::on_peer_connected(int in_id_arg) {
	emit_signal(CACHED_NAME("peer_connected"), in_id_arg);
}

void NetworkSimulator::on_peer_disconnected(int in_id_arg) {
	emit_signal(CACHED_NAME("peer_disconnected"), in_id_arg);
}

void NetworkSimulator::drain_peer() {
	const uint64_t now = get_now();
	while (peer->get_available_packet_count() > 0) {
		NetworkCondition::Packet packet;
		packet.from = peer->get_packet_peer();
		packet.mode = peer->get_packet_mode();
		packet.channel = peer->get_packet_channel();
		const uint8_t *buffer = nullptr;
		int size = 0;
		if (peer->get_packet(&buffer, size) != OK) {
			return;
		}
		packet.data.resize(size);
		memcpy(packet.data.ptrw(), buffer, size_t(size));
		condition.submit(now, packet);
	}
}

void NetworkSimulator::set_peer(const Ref<MultiplayerPeer> &in_peer) {
	RETURN_IF_MSG(in_peer.ptr() == this, "A simulator cannot wrap itself.");
	if (peer.is_valid()) {
		peer->disconnect("peer_connected", member_callable(this, &NetworkSimulator::on_peer_connected));
		peer->disconnect("peer_disconnected", member_callable(this, &NetworkSimulator::on_peer_disconnected));
	}
	condition.clear();
	peer = in_peer;
	if (peer.is_valid()) {
		peer->connect("peer_connected", member_callable(this, &NetworkSimulator::on_peer_connected));
		peer->connect("peer_disconnected", member_callable(this, &NetworkSimulator::on_peer_disconnected));
	}
}

void NetworkSimulator::set_latency_ms(int in_latency) {
	NetworkConditionConfig next = config;
	next.latency_ms = in_latency;
	RETURN_IF_MSG(NetworkConditionConfig::validate(next) != OK, "The latency must be from 0 to 5000 ms.");
	config = next;
	apply_config();
}

void NetworkSimulator::set_jitter_ms(int in_jitter) {
	NetworkConditionConfig next = config;
	next.jitter_ms = in_jitter;
	RETURN_IF_MSG(NetworkConditionConfig::validate(next) != OK, "The jitter must be from 0 to 5000 ms.");
	config = next;
	apply_config();
}

void NetworkSimulator::set_loss_percent(float in_loss) {
	NetworkConditionConfig next = config;
	next.loss_percent = in_loss;
	RETURN_IF_MSG(NetworkConditionConfig::validate(next) != OK, "The loss must be from 0 to 100 percent.");
	config = next;
	apply_config();
}

void NetworkSimulator::set_seed(int64_t in_seed) {
	seed = uint64_t(in_seed);
	condition.set_seed(seed);
}

Error NetworkSimulator::get_packet(const uint8_t **out_buffer_arg, int &out_buffer_size) {
	const NetworkCondition::Packet *next = condition.peek(get_now());
	RETURN_VALUE_IF_NULL_MSG(next, ERR_UNAVAILABLE, "No packet is due.");
	current = *next;
	condition.pop();
	*out_buffer_arg = current.data.ptr();
	out_buffer_size = current.data.size();
	return OK;
}

Error NetworkSimulator::put_packet(const uint8_t *in_buffer_arg, int in_buffer_size) {
	RETURN_VALUE_IF_MSG(peer.is_null(), ERR_UNCONFIGURED, "The simulator wraps no peer.");
	peer->set_transfer_channel(get_transfer_channel());
	peer->set_transfer_mode(get_transfer_mode());
	return peer->put_packet(in_buffer_arg, in_buffer_size);
}

int NetworkSimulator::get_available_packet_count() const {
	return condition.get_due_count(get_now());
}

int NetworkSimulator::get_max_packet_size() const {
	return peer.is_valid() ? peer->get_max_packet_size() : 0;
}

void NetworkSimulator::set_refuse_new_connections(bool in_enable) {
	MultiplayerPeer::set_refuse_new_connections(in_enable);
	if (peer.is_valid()) {
		peer->set_refuse_new_connections(in_enable);
	}
}

bool NetworkSimulator::is_refusing_new_connections() const {
	return peer.is_valid() ? peer->is_refusing_new_connections() : MultiplayerPeer::is_refusing_new_connections();
}

bool NetworkSimulator::is_server_relay_supported() const {
	return peer.is_valid() && peer->is_server_relay_supported();
}

void NetworkSimulator::set_target_peer(int in_peer_id) {
	if (peer.is_valid()) {
		peer->set_target_peer(in_peer_id);
	}
}

int NetworkSimulator::get_packet_peer() const {
	const NetworkCondition::Packet *next = condition.peek(get_now());
	return next ? next->from : 0;
}

MultiplayerPeer::TransferMode NetworkSimulator::get_packet_mode() const {
	const NetworkCondition::Packet *next = condition.peek(get_now());
	return next ? next->mode : TRANSFER_MODE_RELIABLE;
}

int NetworkSimulator::get_packet_channel() const {
	const NetworkCondition::Packet *next = condition.peek(get_now());
	return next ? next->channel : 0;
}

void NetworkSimulator::disconnect_peer(int in_peer, bool in_force) {
	if (peer.is_valid()) {
		peer->disconnect_peer(in_peer, in_force);
	}
}

bool NetworkSimulator::is_server() const {
	return peer.is_valid() && peer->is_server();
}

void NetworkSimulator::poll() {
	if (peer.is_valid()) {
		peer->poll();
		drain_peer();
	}
}

void NetworkSimulator::close() {
	condition.clear();
	if (peer.is_valid()) {
		peer->close();
	}
}

int NetworkSimulator::get_unique_id() const {
	return peer.is_valid() ? peer->get_unique_id() : 0;
}

MultiplayerPeer::ConnectionStatus NetworkSimulator::get_connection_status() const {
	return peer.is_valid() ? peer->get_connection_status() : CONNECTION_DISCONNECTED;
}

NetworkSimulator::NetworkSimulator() :
		condition(seed) {}

NetworkSimulator::~NetworkSimulator() {
	set_peer(Ref<MultiplayerPeer>());
}

void NetworkSimulator::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_peer", "peer"), &NetworkSimulator::set_peer);
	ClassRegistry::bind_method(D_METHOD("get_peer"), &NetworkSimulator::get_peer);
	ClassRegistry::bind_method(D_METHOD("set_latency_ms", "latency"), &NetworkSimulator::set_latency_ms);
	ClassRegistry::bind_method(D_METHOD("get_latency_ms"), &NetworkSimulator::get_latency_ms);
	ClassRegistry::bind_method(D_METHOD("set_jitter_ms", "jitter"), &NetworkSimulator::set_jitter_ms);
	ClassRegistry::bind_method(D_METHOD("get_jitter_ms"), &NetworkSimulator::get_jitter_ms);
	ClassRegistry::bind_method(D_METHOD("set_loss_percent", "loss"), &NetworkSimulator::set_loss_percent);
	ClassRegistry::bind_method(D_METHOD("get_loss_percent"), &NetworkSimulator::get_loss_percent);
	ClassRegistry::bind_method(D_METHOD("set_seed", "seed"), &NetworkSimulator::set_seed);
	ClassRegistry::bind_method(D_METHOD("get_seed"), &NetworkSimulator::get_seed);
	ClassRegistry::bind_method(D_METHOD("get_dropped_count"), &NetworkSimulator::get_dropped_count);
	ClassRegistry::bind_method(D_METHOD("get_held_count"), &NetworkSimulator::get_held_count);

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "peer", PROPERTY_HINT_RESOURCE_TYPE, "MultiplayerPeer", PROPERTY_USAGE_NONE), "set_peer", "get_peer");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "latency_ms", PROPERTY_HINT_RANGE, "0,5000,1,suffix:ms"), "set_latency_ms", "get_latency_ms");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "jitter_ms", PROPERTY_HINT_RANGE, "0,5000,1,suffix:ms"), "set_jitter_ms", "get_jitter_ms");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "loss_percent", PROPERTY_HINT_RANGE, "0,100,0.1,suffix:%"), "set_loss_percent", "get_loss_percent");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "seed"), "set_seed", "get_seed");
}
