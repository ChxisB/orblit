/**************************************************************************/
/*  websocket_multiplayer_peer.h                                          */

#pragma once

#include "websocket_peer.h"

#include "core/containers/list.h"
#include "core/io/tcp_server.h"
#include "scene/stage/multiplayer_peer.h"

class WebSocketMultiplayerPeer : public MultiplayerPeer {
	ORBLIT_CLASS(WebSocketMultiplayerPeer, MultiplayerPeer);

private:
	Ref<WebSocketPeer> _create_peer();

protected:
	enum {
		SYS_NONE = 0,
		SYS_ADD = 1,
		SYS_DEL = 2,
		SYS_ID = 3,

		PROTO_SIZE = 9
	};

	struct Packet {
		int source = 0;
		uint8_t *data = nullptr;
		uint32_t size = 0;
	};

	struct PendingPeer {
		uint64_t time = 0;
		Ref<StreamPeerTCP> tcp;
		Ref<StreamPeer> connection;
		Ref<WebSocketPeer> ws;
	};

	uint64_t handshake_timeout = 3000;
	Ref<WebSocketPeer> peer_config;
	HashMap<int, PendingPeer> pending_peers;
	Ref<TCPServer> tcp_server;
	Ref<TLSOptions> tls_server_options;

	ConnectionStatus connection_status = CONNECTION_DISCONNECTED;

	List<Packet> incoming_packets;
	HashMap<int, Ref<WebSocketPeer>> peers_map;
	Packet current_packet;

	int target_peer = 0;
	int unique_id = 0;

	static void register_members();

	void _poll_client();
	void _poll_server();
	void _clear();

public:
	/* MultiplayerPeer */
	virtual void set_target_peer(int in_target_peer) override;
	virtual int get_packet_peer() const override;
	virtual int get_packet_channel() const override { return 0; }
	virtual TransferMode get_packet_mode() const override { return TRANSFER_MODE_RELIABLE; }
	virtual int get_unique_id() const override;
	virtual bool is_server_relay_supported() const override { return true; }

	virtual int get_max_packet_size() const override;
	virtual bool is_server() const override;
	virtual void poll() override;
	virtual void close() override;
	virtual void disconnect_peer(int in_peer_id, bool in_force = false) override;

	virtual ConnectionStatus get_connection_status() const override;

	/* PacketPeer */
	virtual int get_available_packet_count() const override;
	virtual Error get_packet(const uint8_t **out_buffer_arg, int &out_buffer_size) override;
	virtual Error put_packet(const uint8_t *in_buffer_arg, int in_buffer_size) override;

	/* WebSocketPeer */
	virtual Ref<WebSocketPeer> get_peer(int in_peer_id) const;

	Error create_client(const String &in_url, const Ref<TLSOptions> &in_options);
	Error create_server(int in_port_arg, IPAddress in_bind_ip, const Ref<TLSOptions> &in_options);

	void set_supported_protocols(const Vector<String> &in_protocols);
	Vector<String> get_supported_protocols() const;

	void set_handshake_headers(const Vector<String> &in_headers);
	Vector<String> get_handshake_headers() const;

	void set_outbound_buffer_size(int in_buffer_size);
	int get_outbound_buffer_size() const;

	void set_inbound_buffer_size(int in_buffer_size);
	int get_inbound_buffer_size() const;

	float get_handshake_timeout() const;
	void set_handshake_timeout(float in_timeout);

	IPAddress get_peer_address(int in_peer_id) const;
	int get_peer_port(int in_peer_id) const;

	void set_max_queued_packets(int in_max_queued_packets);
	int get_max_queued_packets() const;

	WebSocketMultiplayerPeer();
	~WebSocketMultiplayerPeer();
};
