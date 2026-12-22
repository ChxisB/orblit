/**************************************************************************/
/*  photon_multiplayer_peer.h                                             */

#pragma once

#include "photon_client.h"

#include "core/containers/hash_set.h"
#include "scene/stage/multiplayer_peer.h"

#include <optional>

// A peer in a Photon room. The player who opens the room is the server, and clients talk to nobody else.
class PhotonMultiplayerPeer final : public MultiplayerPeer {
	ORBLIT_CLASS(PhotonMultiplayerPeer, MultiplayerPeer);

	struct Packet {
		int source = 0;
		TransferMode mode = TRANSFER_MODE_RELIABLE;
		PackedByteArray data;
	};

	std::optional<PhotonClient> client;
	ConnectionStatus status = CONNECTION_DISCONNECTED;
	// The host or the connection is gone, and the peer closes once the last packets had a chance to be read.
	bool room_lost = false;
	bool hosting = false;
	String room;
	uint8_t seats = 0;
	int unique_id = 0;
	int target_peer = 0;
	HashSet<int> peers;
	// Players who left or were cut off. Photon never gives a number out twice, so what still comes from them is ignored.
	HashSet<int> gone;
	// Players whose peer_disconnected signal waits for the next poll.
	List<int> departed;
	List<PhotonEvent> events;
	List<Packet> packets;
	Packet current_packet;

	Error open(const String &in_room);
	void handle(const PhotonEvent &in_event);
	void ask_for_room();
	void enter_room();
	void announce_early_players();
	void add_player(int in_player);
	void remove_player(int in_player);
	void receive(const PhotonEvent &in_event);
	void drop(int in_player);
	void end_room();
	[[nodiscard]] bool knows_sender(int in_player) const;

protected:
	static void register_members();

public:
	Error create_room(const String &in_room, int in_max_clients = 32);
	Error join_room(const String &in_room);

	void set_refuse_new_connections(bool in_enable) override;
	bool is_server_relay_supported() const override { return true; }
	void set_target_peer(int in_peer_id) override { target_peer = in_peer_id; }
	int get_packet_peer() const override;
	TransferMode get_packet_mode() const override;
	// shortcut: Photon does not tell the receiver the channel. Send it in the data when a game needs to read it.
	int get_packet_channel() const override { return 0; }
	void disconnect_peer(int in_peer, bool in_force = false) override;
	bool is_server() const override { return hosting; }
	void poll() override;
	void close() override;
	int get_unique_id() const override { return unique_id; }
	ConnectionStatus get_connection_status() const override { return status; }

	int get_available_packet_count() const override { return packets.size(); }
	Error get_packet(const uint8_t **out_buffer_arg, int &out_buffer_size) override;
	Error put_packet(const uint8_t *in_buffer_arg, int in_buffer_size) override;
	int get_max_packet_size() const override;
};
