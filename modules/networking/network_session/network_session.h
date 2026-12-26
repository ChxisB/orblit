/**************************************************************************/
/*  network_session.h                                                     */

#pragma once

#include "network_lobby.h"
#include "network_transport.h"

#include "core/containers/hash_map.h"
#include "scene/stage/entity.h"

#include "modules/networking/multiplayer/scene_multiplayer.h"

// One match over a `SceneMultiplayer`: host or join, a lobby with a ready flag
// per player, and a start. The host owns the lobby and sends it whole after
// each change. Peers send only their own ready flag, and a peer's name travels
// in the authentication step, so a peer that never says hello is dropped by
// the multiplayer timeout and never takes a place.
// Handlers that run inside `SceneMultiplayer::poll` never close the peer,
// because that poll still reads it. They record a failure, and `poll` ends the
// session once the multiplayer returns.
// A room opens on a server far away, so its host connects first and has a lobby
// once the room is open.
// A host that leaves ends the match. Host migration is not part of a session.
class NetworkSession : public Entity {
	ORBLIT_CLASS(NetworkSession, Entity);

public:
	enum State {
		STATE_IDLE,
		STATE_CONNECTING,
		STATE_LOBBY,
		STATE_PLAYING,
	};

private:
	enum Message : uint8_t {
		MESSAGE_LOBBY = 1,
		MESSAGE_READY,
	};

	// The first byte of the host's answer to a hello.
	enum Reply : uint8_t {
		REPLY_WELCOME,
		REPLY_FULL,
		REPLY_STARTED,
		REPLY_REFUSED,
	};

	static constexpr uint8_t PROTOCOL_VERSION = 1;
	// A name is at most MAX_NAME_LENGTH characters of four bytes each.
	static constexpr int MAX_HELLO_SIZE = 1 + 4 * NetworkLobby::MAX_NAME_LENGTH;

	Ref<SceneMultiplayer> multiplayer;
	String transport = "ENet";
	bool dedicated = false;
	bool hosting = false;
	State state = STATE_IDLE;
	int max_players = 0;
	String local_name;
	String pending_failure;
	// What every peer shows. The host changes a copy and announces it.
	NetworkLobby lobby;
	// Host only: names of peers that are still authenticating.
	HashMap<int, String> joining;

	void set_state(State in_state_arg);
	Ref<NetworkTransport> make_transport() const;
	void close_peer();
	void begin_hosting(const Ref<MultiplayerPeer> &in_peer, int in_max_players, const String &in_name_arg);
	void begin_joining(const Ref<MultiplayerPeer> &in_peer, const String &in_name_arg);
	void open_lobby();
	void adopt(const NetworkLobby &in_next);
	void announce(const NetworkLobby &in_next);
	void fail_later(const String &in_reason);

	static Vector<uint8_t> pack_lobby(const NetworkLobby &in_lobby);
	void read_lobby(int in_from, const Vector<uint8_t> &in_bytes_arg);
	void read_ready(int in_from, const Vector<uint8_t> &in_bytes_arg);

	Reply check_hello(const Vector<uint8_t> &in_data_arg, String &out_name_arg) const;
	void answer_hello(int in_from, const Vector<uint8_t> &in_data_arg);
	static String reply_reason(Reply in_reply);

	void on_peer_authenticating(int in_id_arg);
	void on_auth(int in_from, const Vector<uint8_t> &in_data_arg);
	void on_peer_connected(int in_id_arg);
	void on_peer_disconnected(int in_id_arg);
	void on_peer_authentication_failed(int in_id_arg);
	void on_connection_failed();
	void on_server_disconnected();
	void on_packet(int in_from, const Vector<uint8_t> &in_bytes_arg);

protected:
	static void register_members();
	void _notification(int in_what);

public:
	// Names of the transports this build can use.
	static Vector<String> get_transports();

	Error set_transport(const String &in_name_arg);
	String get_transport() const;
	// A dedicated host runs the match and takes no place in the lobby.
	Error set_dedicated(bool in_dedicated);
	bool is_dedicated() const;

	Error host(int in_port_arg, int in_max_players, const String &in_name_arg);
	Error join(const String &in_address, int in_port_arg, const String &in_name_arg);
	Error host_room(const String &in_room, int in_max_players, const String &in_name_arg);
	Error join_room(const String &in_room, const String &in_name_arg);
	void leave();
	Error set_ready(bool in_ready);
	Error start();
	void poll();

	State get_state() const;
	bool is_host() const;
	int get_local_id() const;
	Vector<int> get_player_ids() const;
	String get_player_name(int in_id_arg) const;
	bool is_player_ready(int in_id_arg) const;
	Ref<SceneMultiplayer> get_scene_multiplayer() const;

	NetworkSession();
	~NetworkSession();
};

DECLARE_VARIANT_ENUM(NetworkSession::State);
