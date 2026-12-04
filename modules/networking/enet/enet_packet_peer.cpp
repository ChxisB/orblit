/**************************************************************************/
/*  enet_packet_peer.cpp                                                  */

#include "enet_packet_peer.h"

#include "core/object/class_registry.h"

void ENetPacketPeer::peer_disconnect(int in_data_arg) {
	RETURN_IF_NULL(peer);
	enet_peer_disconnect(peer, in_data_arg);
}

void ENetPacketPeer::peer_disconnect_later(int in_data_arg) {
	RETURN_IF_NULL(peer);
	enet_peer_disconnect_later(peer, in_data_arg);
}

void ENetPacketPeer::peer_disconnect_now(int in_data_arg) {
	RETURN_IF_NULL(peer);
	enet_peer_disconnect_now(peer, in_data_arg);
	_on_disconnect();
}

void ENetPacketPeer::ping() {
	RETURN_IF_NULL(peer);
	enet_peer_ping(peer);
}

void ENetPacketPeer::ping_interval(int in_interval) {
	RETURN_IF_NULL(peer);
	enet_peer_ping_interval(peer, in_interval);
}

int ENetPacketPeer::send(uint8_t in_channel, ENetPacket *in_packet) {
	RETURN_VALUE_IF_NULL(peer, -1);
	RETURN_VALUE_IF_NULL(in_packet, -1);
	RETURN_VALUE_IF_MSG(in_channel >= peer->channelCount, -1, vformat("Unable to send packet on channel %d, max channels: %d", in_channel, (int)peer->channelCount));
	return enet_peer_send(peer, in_channel, in_packet);
}

void ENetPacketPeer::reset() {
	RETURN_IF_NULL_MSG(peer, "Peer not connected.");
	enet_peer_reset(peer);
	_on_disconnect();
}

void ENetPacketPeer::throttle_configure(int in_interval, int in_acceleration, int in_deceleration) {
	RETURN_IF_NULL_MSG(peer, "Peer not connected.");
	enet_peer_throttle_configure(peer, in_interval, in_acceleration, in_deceleration);
}

void ENetPacketPeer::set_timeout(int in_timeout, int in_timeout_min, int in_timeout_max) {
	RETURN_IF_NULL_MSG(peer, "Peer not connected.");
	RETURN_IF_MSG(in_timeout > in_timeout_min || in_timeout_min > in_timeout_max, "Timeout limit must be less than minimum timeout, which itself must be less than maximum timeout");
	enet_peer_timeout(peer, in_timeout, in_timeout_min, in_timeout_max);
}

int ENetPacketPeer::get_max_packet_size() const {
	return 1 << 24;
}

int ENetPacketPeer::get_available_packet_count() const {
	return packet_queue.size();
}

Error ENetPacketPeer::get_packet(const uint8_t **out_buffer_arg, int &out_buffer_size) {
	RETURN_VALUE_IF_NULL(peer, ERR_UNCONFIGURED);
	RETURN_VALUE_IF(packet_queue.is_empty(), ERR_UNAVAILABLE);
	if (last_packet) {
		enet_packet_destroy(last_packet);
		last_packet = nullptr;
	}
	last_packet = packet_queue.front()->get();
	packet_queue.pop_front();
	*out_buffer_arg = (const uint8_t *)(last_packet->data);
	out_buffer_size = last_packet->dataLength;
	return OK;
}

Error ENetPacketPeer::put_packet(const uint8_t *in_buffer_arg, int in_buffer_size) {
	RETURN_VALUE_IF_NULL(peer, ERR_UNCONFIGURED);
	ENetPacket *packet = enet_packet_create(in_buffer_arg, in_buffer_size, ENET_PACKET_FLAG_RELIABLE);
	return send(0, packet) < 0 ? FAILED : OK;
}

IPAddress ENetPacketPeer::get_remote_address() const {
	RETURN_VALUE_IF_NULL(peer, IPAddress());
	IPAddress out;
#ifdef ORBLIT_ENET
	out.set_ipv6((uint8_t *)&(peer->address.host));
#else
	out.set_ipv4((uint8_t *)&(peer->address.host));
#endif
	return out;
}

int ENetPacketPeer::get_remote_port() const {
	RETURN_VALUE_IF_NULL(peer, 0);
	return peer->address.port;
}

bool ENetPacketPeer::is_active() const {
	return peer != nullptr;
}

double ENetPacketPeer::get_statistic(PeerStatistic in_stat) {
	RETURN_VALUE_IF_NULL(peer, 0);
	switch (in_stat) {
		case PEER_PACKET_LOSS:
			return peer->packetLoss;
		case PEER_PACKET_LOSS_VARIANCE:
			return peer->packetLossVariance;
		case PEER_PACKET_LOSS_EPOCH:
			return peer->packetLossEpoch;
		case PEER_ROUND_TRIP_TIME:
			return peer->roundTripTime;
		case PEER_ROUND_TRIP_TIME_VARIANCE:
			return peer->roundTripTimeVariance;
		case PEER_LAST_ROUND_TRIP_TIME:
			return peer->lastRoundTripTime;
		case PEER_LAST_ROUND_TRIP_TIME_VARIANCE:
			return peer->lastRoundTripTimeVariance;
		case PEER_PACKET_THROTTLE:
			return peer->packetThrottle;
		case PEER_PACKET_THROTTLE_LIMIT:
			return peer->packetThrottleLimit;
		case PEER_PACKET_THROTTLE_COUNTER:
			return peer->packetThrottleCounter;
		case PEER_PACKET_THROTTLE_EPOCH:
			return peer->packetThrottleEpoch;
		case PEER_PACKET_THROTTLE_ACCELERATION:
			return peer->packetThrottleAcceleration;
		case PEER_PACKET_THROTTLE_DECELERATION:
			return peer->packetThrottleDeceleration;
		case PEER_PACKET_THROTTLE_INTERVAL:
			return peer->packetThrottleInterval;
	}
	RETURN_VALUE_AFTER_ERROR(0);
}

ENetPacketPeer::PeerState ENetPacketPeer::get_state() const {
	if (!is_active()) {
		return STATE_DISCONNECTED;
	}
	return (PeerState)peer->state;
}

int ENetPacketPeer::get_channels() const {
	RETURN_VALUE_IF_NULL_MSG(peer, 0, "The ENetConnection instance isn't currently active.");
	return peer->channelCount;
}

int ENetPacketPeer::get_packet_flags() const {
	RETURN_VALUE_IF(packet_queue.is_empty(), 0);
	return packet_queue.front()->get()->flags;
}

void ENetPacketPeer::_on_disconnect() {
	if (peer) {
#ifdef ORBLIT_ENET
		enet_peer_socket_destroy(peer);
#endif
		peer->data = nullptr;
	}
	peer = nullptr;
}

void ENetPacketPeer::_queue_packet(ENetPacket *in_packet) {
	RETURN_IF_NULL(peer);
	packet_queue.push_back(in_packet);
}

Error ENetPacketPeer::_send(int in_channel, PackedByteArray in_packet, int in_flags_arg) {
	RETURN_VALUE_IF_NULL_MSG(peer, ERR_UNCONFIGURED, "Peer not connected.");
	RETURN_VALUE_IF_MSG(in_channel < 0 || in_channel > (int)peer->channelCount, ERR_INVALID_PARAMETER, "Invalid channel");
	RETURN_VALUE_IF_MSG(in_flags_arg & ~FLAG_ALLOWED, ERR_INVALID_PARAMETER, "Invalid flags");
	ENetPacket *packet = enet_packet_create(in_packet.ptr(), in_packet.size(), in_flags_arg);
	return send(in_channel, packet) == 0 ? OK : FAILED;
}

void ENetPacketPeer::register_members() {
	ClassRegistry::bind_method(D_METHOD("peer_disconnect", "data"), &ENetPacketPeer::peer_disconnect, DEFVAL(0));
	ClassRegistry::bind_method(D_METHOD("peer_disconnect_later", "data"), &ENetPacketPeer::peer_disconnect_later, DEFVAL(0));
	ClassRegistry::bind_method(D_METHOD("peer_disconnect_now", "data"), &ENetPacketPeer::peer_disconnect_now, DEFVAL(0));

	ClassRegistry::bind_method(D_METHOD("ping"), &ENetPacketPeer::ping);
	ClassRegistry::bind_method(D_METHOD("ping_interval", "ping_interval"), &ENetPacketPeer::ping_interval);
	ClassRegistry::bind_method(D_METHOD("reset"), &ENetPacketPeer::reset);
	ClassRegistry::bind_method(D_METHOD("send", "channel", "packet", "flags"), &ENetPacketPeer::_send);
	ClassRegistry::bind_method(D_METHOD("throttle_configure", "interval", "acceleration", "deceleration"), &ENetPacketPeer::throttle_configure);
	ClassRegistry::bind_method(D_METHOD("set_timeout", "timeout", "timeout_min", "timeout_max"), &ENetPacketPeer::set_timeout);
	ClassRegistry::bind_method(D_METHOD("get_packet_flags"), &ENetPacketPeer::get_packet_flags);
	ClassRegistry::bind_method(D_METHOD("get_remote_address"), &ENetPacketPeer::get_remote_address);
	ClassRegistry::bind_method(D_METHOD("get_remote_port"), &ENetPacketPeer::get_remote_port);
	ClassRegistry::bind_method(D_METHOD("get_statistic", "statistic"), &ENetPacketPeer::get_statistic);
	ClassRegistry::bind_method(D_METHOD("get_state"), &ENetPacketPeer::get_state);
	ClassRegistry::bind_method(D_METHOD("get_channels"), &ENetPacketPeer::get_channels);
	ClassRegistry::bind_method(D_METHOD("is_active"), &ENetPacketPeer::is_active);

	BIND_ENUM_VALUE(STATE_DISCONNECTED);
	BIND_ENUM_VALUE(STATE_CONNECTING);
	BIND_ENUM_VALUE(STATE_ACKNOWLEDGING_CONNECT);
	BIND_ENUM_VALUE(STATE_CONNECTION_PENDING);
	BIND_ENUM_VALUE(STATE_CONNECTION_SUCCEEDED);
	BIND_ENUM_VALUE(STATE_CONNECTED);
	BIND_ENUM_VALUE(STATE_DISCONNECT_LATER);
	BIND_ENUM_VALUE(STATE_DISCONNECTING);
	BIND_ENUM_VALUE(STATE_ACKNOWLEDGING_DISCONNECT);
	BIND_ENUM_VALUE(STATE_ZOMBIE);

	BIND_ENUM_VALUE(PEER_PACKET_LOSS);
	BIND_ENUM_VALUE(PEER_PACKET_LOSS_VARIANCE);
	BIND_ENUM_VALUE(PEER_PACKET_LOSS_EPOCH);
	BIND_ENUM_VALUE(PEER_ROUND_TRIP_TIME);
	BIND_ENUM_VALUE(PEER_ROUND_TRIP_TIME_VARIANCE);
	BIND_ENUM_VALUE(PEER_LAST_ROUND_TRIP_TIME);
	BIND_ENUM_VALUE(PEER_LAST_ROUND_TRIP_TIME_VARIANCE);
	BIND_ENUM_VALUE(PEER_PACKET_THROTTLE);
	BIND_ENUM_VALUE(PEER_PACKET_THROTTLE_LIMIT);
	BIND_ENUM_VALUE(PEER_PACKET_THROTTLE_COUNTER);
	BIND_ENUM_VALUE(PEER_PACKET_THROTTLE_EPOCH);
	BIND_ENUM_VALUE(PEER_PACKET_THROTTLE_ACCELERATION);
	BIND_ENUM_VALUE(PEER_PACKET_THROTTLE_DECELERATION);
	BIND_ENUM_VALUE(PEER_PACKET_THROTTLE_INTERVAL);

	BIND_CONSTANT(PACKET_LOSS_SCALE);
	BIND_CONSTANT(PACKET_THROTTLE_SCALE);

	BIND_CONSTANT(FLAG_RELIABLE);
	BIND_CONSTANT(FLAG_UNSEQUENCED);
	BIND_CONSTANT(FLAG_UNRELIABLE_FRAGMENT);
}

ENetPacketPeer::ENetPacketPeer(ENetPeer *in_peer) {
	peer = in_peer;
	peer->data = this;
#ifdef ORBLIT_ENET
	enet_peer_socket_bind(peer);
#endif
}

ENetPacketPeer::~ENetPacketPeer() {
	_on_disconnect();
	if (last_packet) {
		enet_packet_destroy(last_packet);
		last_packet = nullptr;
	}
	for (List<ENetPacket *>::Element *E = packet_queue.front(); E; E = E->next()) {
		enet_packet_destroy(E->get());
	}
	packet_queue.clear();
}
