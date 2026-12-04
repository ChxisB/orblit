/**************************************************************************/
/*  enet_packet_peer.h                                                    */

#pragma once

#include "core/io/packet_peer.h"

#include <enet/enet.h>

class ENetPacketPeer : public PacketPeer {
	ORBLIT_CLASS(ENetPacketPeer, PacketPeer);

private:
	ENetPeer *peer = nullptr;
	List<ENetPacket *> packet_queue;
	ENetPacket *last_packet = nullptr;

	static void register_members();
	Error _send(int in_channel, PackedByteArray in_packet, int in_flags_arg);

protected:
	friend class ENetConnection;
	// Internally used by ENetConnection during service, destroy, etc.
	void _on_disconnect();
	void _queue_packet(ENetPacket *in_packet);

public:
	enum {
		PACKET_THROTTLE_SCALE = ENET_PEER_PACKET_THROTTLE_SCALE,
		PACKET_LOSS_SCALE = ENET_PEER_PACKET_LOSS_SCALE,
	};

	enum {
		FLAG_RELIABLE = ENET_PACKET_FLAG_RELIABLE,
		FLAG_UNSEQUENCED = ENET_PACKET_FLAG_UNSEQUENCED,
		FLAG_UNRELIABLE_FRAGMENT = ENET_PACKET_FLAG_UNRELIABLE_FRAGMENT,
		FLAG_ALLOWED = ENET_PACKET_FLAG_RELIABLE | ENET_PACKET_FLAG_UNSEQUENCED | ENET_PACKET_FLAG_UNRELIABLE_FRAGMENT,
	};

	enum PeerState {
		STATE_DISCONNECTED = ENET_PEER_STATE_DISCONNECTED,
		STATE_CONNECTING = ENET_PEER_STATE_CONNECTING,
		STATE_ACKNOWLEDGING_CONNECT = ENET_PEER_STATE_ACKNOWLEDGING_CONNECT,
		STATE_CONNECTION_PENDING = ENET_PEER_STATE_CONNECTION_PENDING,
		STATE_CONNECTION_SUCCEEDED = ENET_PEER_STATE_CONNECTION_SUCCEEDED,
		STATE_CONNECTED = ENET_PEER_STATE_CONNECTED,
		STATE_DISCONNECT_LATER = ENET_PEER_STATE_DISCONNECT_LATER,
		STATE_DISCONNECTING = ENET_PEER_STATE_DISCONNECTING,
		STATE_ACKNOWLEDGING_DISCONNECT = ENET_PEER_STATE_ACKNOWLEDGING_DISCONNECT,
		STATE_ZOMBIE = ENET_PEER_STATE_ZOMBIE,
	};

	enum PeerStatistic {
		PEER_PACKET_LOSS,
		PEER_PACKET_LOSS_VARIANCE,
		PEER_PACKET_LOSS_EPOCH,
		PEER_ROUND_TRIP_TIME,
		PEER_ROUND_TRIP_TIME_VARIANCE,
		PEER_LAST_ROUND_TRIP_TIME,
		PEER_LAST_ROUND_TRIP_TIME_VARIANCE,
		PEER_PACKET_THROTTLE,
		PEER_PACKET_THROTTLE_LIMIT,
		PEER_PACKET_THROTTLE_COUNTER,
		PEER_PACKET_THROTTLE_EPOCH,
		PEER_PACKET_THROTTLE_ACCELERATION,
		PEER_PACKET_THROTTLE_DECELERATION,
		PEER_PACKET_THROTTLE_INTERVAL,
	};

	int get_max_packet_size() const override;
	int get_available_packet_count() const override;
	Error get_packet(const uint8_t **out_buffer_arg, int &out_buffer_size) override; ///< buffer is GONE after next get_packet
	Error put_packet(const uint8_t *in_buffer_arg, int in_buffer_size) override;

	void peer_disconnect(int in_data_arg = 0);
	void peer_disconnect_later(int in_data_arg = 0);
	void peer_disconnect_now(int in_data_arg = 0);

	void ping();
	void ping_interval(int in_interval);
	void reset();
	int send(uint8_t in_channel, ENetPacket *in_packet);
	void throttle_configure(int interval, int acceleration, int deceleration);
	void set_timeout(int in_timeout, int in_timeout_min, int in_timeout_max);
	double get_statistic(PeerStatistic in_stat);
	PeerState get_state() const;
	int get_channels() const;
	int get_packet_flags() const;

	// Extras
	IPAddress get_remote_address() const;
	int get_remote_port() const;

	// Used by ENetMultiplayer (TODO use meta? If only they where StringNames)
	bool is_active() const;

	ENetPacketPeer(ENetPeer *in_peer);
	~ENetPacketPeer();
};

DECLARE_VARIANT_ENUM(ENetPacketPeer::PeerState);
DECLARE_VARIANT_ENUM(ENetPacketPeer::PeerStatistic);
