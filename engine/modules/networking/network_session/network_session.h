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
	State state = STATE_IDLE;
	int max_players = 0;
	String local_name;
	String pending_failure;
	// What every peer shows. The host changes a copy and announces it.
	NetworkLobby lobby;
	// Host only: names of peers that are still authenticating.
	HashMap<int, String> joining;

	void set_state(State p_state);
	Ref<NetworkTransport> make_transport() const;
	void close_peer();
	void adopt(const NetworkLobby &p_next);
	void announce(const NetworkLobby &p_next);
	void fail_later(const String &p_reason);

	static Vector<uint8_t> pack_lobby(const NetworkLobby &p_lobby);
	void read_lobby(int p_from, const Vector<uint8_t> &p_bytes);
	void read_ready(int p_from, const Vector<uint8_t> &p_bytes);

	Reply check_hello(const Vector<uint8_t> &p_data, String &r_name) const;
	void answer_hello(int p_from, const Vector<uint8_t> &p_data);
	static String reply_reason(Reply p_reply);

	void on_peer_authenticating(int p_id);
	void on_auth(int p_from, const Vector<uint8_t> &p_data);
	void on_peer_connected(int p_id);
	void on_peer_disconnected(int p_id);
	void on_peer_authentication_failed(int p_id);
	void on_connection_failed();
	void on_server_disconnected();
	void on_packet(int p_from, const Vector<uint8_t> &p_bytes);

protected:
	static void register_members();
	void _notification(int p_what);

public:
	// Names of the transports this build can use.
	static Vector<String> get_transports();

	Error set_transport(const String &p_name);
	String get_transport() const;
	// A dedicated host runs the match and takes no place in the lobby.
	Error set_dedicated(bool p_dedicated);
	bool is_dedicated() const;

	Error host(int p_port, int p_max_players, const String &p_name);
	Error join(const String &p_address, int p_port, const String &p_name);
	void leave();
	Error set_ready(bool p_ready);
	Error start();
	void poll();

	State get_state() const;
	bool is_host() const;
	int get_local_id() const;
	Vector<int> get_player_ids() const;
	String get_player_name(int p_id) const;
	bool is_player_ready(int p_id) const;
	Ref<SceneMultiplayer> get_scene_multiplayer() const;

	NetworkSession();
	~NetworkSession();
};

VARIANT_ENUM_CAST(NetworkSession::State);
