/**************************************************************************/
/*  enet_multiplayer_peer.h                                               */

#pragma once

#include "enet_connection.h"

#include "scene/stage/multiplayer_peer.h"

#include <enet/enet.h>

class ENetMultiplayerPeer : public MultiplayerPeer {
	ORBLIT_CLASS(ENetMultiplayerPeer, MultiplayerPeer);

private:
	enum {
		SYSMSG_ADD_PEER,
		SYSMSG_REMOVE_PEER
	};

	enum {
		SYSCH_RELIABLE = 0,
		SYSCH_UNRELIABLE = 1,
		SYSCH_MAX = 2
	};

	enum Mode {
		MODE_NONE,
		MODE_SERVER,
		MODE_CLIENT,
		MODE_MESH,
	};

	Mode active_mode = MODE_NONE;

	uint32_t unique_id = 0;

	int target_peer = 0;

	ConnectionStatus connection_status = CONNECTION_DISCONNECTED;

	HashMap<int, Ref<ENetConnection>> hosts;
	HashMap<int, Ref<ENetPacketPeer>> peers;

	struct Packet {
		ENetPacket *packet = nullptr;
		int from = 0;
		int channel = 0;
		TransferMode transfer_mode = TRANSFER_MODE_RELIABLE;
	};

	List<Packet> incoming_packets;

	Packet current_packet;

	void _store_packet(int32_t in_source, ENetConnection::Event &in_event);
	void _pop_current_packet();
	void _disconnect_inactive_peers();
	void _destroy_unused(ENetPacket *in_packet);
	_FORCE_INLINE_ bool _is_active() const { return active_mode != MODE_NONE; }

	IPAddress bind_ip;

protected:
	static void register_members();

public:
	virtual void set_target_peer(int in_peer) override;

	virtual int get_packet_peer() const override;
	virtual TransferMode get_packet_mode() const override;
	virtual int get_packet_channel() const override;

	virtual void poll() override;
	virtual void close() override;
	virtual void disconnect_peer(int in_peer, bool in_force = false) override;

	virtual bool is_server() const override;
	virtual bool is_server_relay_supported() const override;

	// Overridden so we can instrument the DTLSServer when needed.
	virtual void set_refuse_new_connections(bool in_enabled) override;

	virtual ConnectionStatus get_connection_status() const override;

	virtual int get_unique_id() const override;

	virtual int get_max_packet_size() const override;
	virtual int get_available_packet_count() const override;
	virtual Error get_packet(const uint8_t **out_buffer_arg, int &out_buffer_size) override;
	virtual Error put_packet(const uint8_t *in_buffer_arg, int in_buffer_size) override;

	Error create_server(int in_port_arg, int in_max_clients = 32, int in_max_channels = 0, int in_in_bandwidth = 0, int in_out_bandwidth = 0);
	Error create_client(const String &in_address, int in_port_arg, int in_channel_count = 0, int in_in_bandwidth = 0, int in_out_bandwidth = 0, int in_local_port = 0);
	Error create_mesh(int in_id_arg);
	Error add_mesh_peer(int in_id_arg, Ref<ENetConnection> in_host);

	void set_bind_ip(const IPAddress &in_ip);

	Ref<ENetConnection> get_host() const;
	Ref<ENetPacketPeer> get_peer(int in_id_arg) const;

	ENetMultiplayerPeer();
	~ENetMultiplayerPeer();
};
