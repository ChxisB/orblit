/**************************************************************************/
/*  network_session.cpp                                                   */

#include "network_session.h"

#include "core/config/project_settings.h"
#include "core/io/marshalls.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"

Vector<String> NetworkSession::get_transports() {
	LocalVector<StringName> classes;
	ClassRegistry::get_inheriters_from_class(NetworkTransport::get_static_class_name(), classes);
	Vector<String> names;
	for (const StringName &name : classes) {
		const Ref<NetworkTransport> found = Object::cast_to<NetworkTransport>(ClassRegistry::instantiate(name));
		if (found.is_valid() && found->is_available()) {
			names.push_back(String(name).trim_suffix("Transport"));
		}
	}
	names.sort();
	return names;
}

Error NetworkSession::set_transport(const String &in_name_arg) {
	if (state != STATE_IDLE) {
		return ERR_ALREADY_IN_USE;
	}
	if (NetworkTransport::find_class(in_name_arg).is_empty()) {
		return ERR_INVALID_PARAMETER;
	}
	transport = in_name_arg;
	return OK;
}

String NetworkSession::get_transport() const {
	return transport;
}

Error NetworkSession::set_dedicated(bool in_dedicated) {
	if (state != STATE_IDLE) {
		return ERR_ALREADY_IN_USE;
	}
	dedicated = in_dedicated;
	return OK;
}

bool NetworkSession::is_dedicated() const {
	return dedicated;
}

Ref<NetworkTransport> NetworkSession::make_transport() const {
	return Object::cast_to<NetworkTransport>(ClassRegistry::instantiate(NetworkTransport::find_class(transport)));
}

void NetworkSession::set_state(State in_state_arg) {
	if (state == in_state_arg) {
		return;
	}
	state = in_state_arg;
	set_internal_frame_enabled(state != STATE_IDLE);
	emit_signal(CACHED_NAME("state_changed"), int(state));
}

void NetworkSession::close_peer() {
	const Ref<MultiplayerPeer> peer = multiplayer->get_multiplayer_peer();
	if (peer.is_valid()) {
		peer->close();
	}
	multiplayer->set_multiplayer_peer(Ref<MultiplayerPeer>());
}

void NetworkSession::begin_hosting(const Ref<MultiplayerPeer> &in_peer, int in_max_players, const String &in_name_arg) {
	hosting = true;
	max_players = in_max_players;
	local_name = NetworkLobby::clean_name(in_name_arg);
	multiplayer->set_multiplayer_peer(in_peer);
	if (in_peer->get_connection_status() == MultiplayerPeer::CONNECTION_CONNECTED) {
		open_lobby();
	} else {
		set_state(STATE_CONNECTING);
	}
}

void NetworkSession::begin_joining(const Ref<MultiplayerPeer> &in_peer, const String &in_name_arg) {
	local_name = NetworkLobby::clean_name(in_name_arg);
	multiplayer->set_multiplayer_peer(in_peer);
	set_state(STATE_CONNECTING);
}

void NetworkSession::open_lobby() {
	if (dedicated) {
		set_state(STATE_LOBBY);
		return;
	}
	// The host has its place before anything hears that the lobby is open.
	NetworkLobby first;
	first.add_player(MultiplayerPeer::TARGET_PEER_SERVER, local_name);
	adopt(first);
}

Error NetworkSession::host(int in_port_arg, int in_max_players, const String &in_name_arg) {
	if (state != STATE_IDLE) {
		return ERR_ALREADY_IN_USE;
	}
	if (in_port_arg < 0 || in_port_arg > 65535 || in_max_players < 1 || in_max_players > NetworkLobby::MAX_PLAYERS) {
		return ERR_INVALID_PARAMETER;
	}
	Error error = OK;
	const Ref<MultiplayerPeer> peer = make_transport()->create_host(in_port_arg, in_max_players, error);
	if (error != OK) {
		return error;
	}
	begin_hosting(peer, in_max_players, in_name_arg);
	return OK;
}

Error NetworkSession::join(const String &in_address, int in_port_arg, const String &in_name_arg) {
	if (state != STATE_IDLE) {
		return ERR_ALREADY_IN_USE;
	}
	if (in_address.is_empty() || in_port_arg < 1 || in_port_arg > 65535) {
		return ERR_INVALID_PARAMETER;
	}
	Error error = OK;
	const Ref<MultiplayerPeer> peer = make_transport()->create_client(in_address, in_port_arg, error);
	if (error != OK) {
		return error;
	}
	begin_joining(peer, in_name_arg);
	return OK;
}

Error NetworkSession::host_room(const String &in_room, int in_max_players, const String &in_name_arg) {
	if (state != STATE_IDLE) {
		return ERR_ALREADY_IN_USE;
	}
	if (in_room.is_empty() || in_max_players < 1 || in_max_players > NetworkLobby::MAX_PLAYERS) {
		return ERR_INVALID_PARAMETER;
	}
	Error error = OK;
	const Ref<MultiplayerPeer> peer = make_transport()->create_room(in_room, in_max_players, error);
	if (error != OK) {
		return error;
	}
	begin_hosting(peer, in_max_players, in_name_arg);
	return OK;
}

Error NetworkSession::join_room(const String &in_room, const String &in_name_arg) {
	if (state != STATE_IDLE) {
		return ERR_ALREADY_IN_USE;
	}
	if (in_room.is_empty()) {
		return ERR_INVALID_PARAMETER;
	}
	Error error = OK;
	const Ref<MultiplayerPeer> peer = make_transport()->join_room(in_room, error);
	if (error != OK) {
		return error;
	}
	begin_joining(peer, in_name_arg);
	return OK;
}

void NetworkSession::leave() {
	if (state == STATE_IDLE) {
		return;
	}
	hosting = false;
	close_peer();
	joining.clear();
	pending_failure = String();
	lobby = NetworkLobby();
	set_state(STATE_IDLE);
}

Error NetworkSession::set_ready(bool in_ready) {
	if (state != STATE_LOBBY) {
		return ERR_UNCONFIGURED;
	}
	const int id = get_local_id();
	if (!lobby.has_player(id)) {
		return ERR_UNAUTHORIZED;
	}
	if (!is_host()) {
		return multiplayer->send_bytes(Vector<uint8_t>{ MESSAGE_READY, uint8_t(in_ready) }, MultiplayerPeer::TARGET_PEER_SERVER);
	}
	NetworkLobby next = lobby;
	next.set_ready(id, in_ready);
	announce(next);
	return OK;
}

Error NetworkSession::start() {
	if (!is_host()) {
		return ERR_UNAUTHORIZED;
	}
	if (state != STATE_LOBBY) {
		return ERR_UNCONFIGURED;
	}
	if (!lobby.can_start()) {
		return ERR_BUSY;
	}
	NetworkLobby next = lobby;
	next.start();
	announce(next);
	return OK;
}

void NetworkSession::poll() {
	if (state == STATE_IDLE) {
		return;
	}
	multiplayer->poll();
	const Ref<MultiplayerPeer> peer = multiplayer->get_multiplayer_peer();
	const bool connected = peer.is_valid() && peer->get_connection_status() == MultiplayerPeer::CONNECTION_CONNECTED;
	if (hosting && state == STATE_CONNECTING && connected) {
		open_lobby();
	}
	if (pending_failure.is_empty()) {
		return;
	}
	const String reason = pending_failure;
	leave();
	emit_signal(CACHED_NAME("failed"), reason);
}

NetworkSession::State NetworkSession::get_state() const {
	return state;
}

bool NetworkSession::is_host() const {
	return hosting;
}

int NetworkSession::get_local_id() const {
	return state == STATE_IDLE ? 0 : multiplayer->get_unique_id();
}

Vector<int> NetworkSession::get_player_ids() const {
	return lobby.get_ids();
}

String NetworkSession::get_player_name(int in_id_arg) const {
	return lobby.get_player(in_id_arg).name;
}

bool NetworkSession::is_player_ready(int in_id_arg) const {
	return lobby.get_player(in_id_arg).ready;
}

Ref<SceneMultiplayer> NetworkSession::get_scene_multiplayer() const {
	return multiplayer;
}

void NetworkSession::adopt(const NetworkLobby &in_next) {
	const Vector<NetworkLobby::Change> changes = lobby.changes_to(in_next);
	lobby = in_next;
	set_state(lobby.is_started() ? STATE_PLAYING : STATE_LOBBY);
	for (const NetworkLobby::Change &change : changes) {
		switch (change.kind) {
			case NetworkLobby::CHANGE_JOINED:
				emit_signal(CACHED_NAME("player_joined"), change.id, lobby.get_player(change.id).name);
				break;
			case NetworkLobby::CHANGE_LEFT:
				emit_signal(CACHED_NAME("player_left"), change.id);
				break;
			case NetworkLobby::CHANGE_READY:
				emit_signal(CACHED_NAME("player_ready_changed"), change.id, lobby.get_player(change.id).ready);
				break;
			case NetworkLobby::CHANGE_STARTED:
				emit_signal(CACHED_NAME("match_started"));
				break;
		}
	}
}

void NetworkSession::announce(const NetworkLobby &in_next) {
	if (lobby.changes_to(in_next).is_empty()) {
		return;
	}
	if (!multiplayer->get_peer_ids().is_empty()) {
		multiplayer->send_bytes(pack_lobby(in_next));
	}
	adopt(in_next);
}

void NetworkSession::fail_later(const String &in_reason) {
	if (state != STATE_IDLE && pending_failure.is_empty()) {
		pending_failure = in_reason;
	}
}

Vector<uint8_t> NetworkSession::pack_lobby(const NetworkLobby &in_lobby) {
	const Variant value = in_lobby.to_variant();
	int length = 0;
	encode_variant(value, nullptr, length);
	Vector<uint8_t> bytes;
	bytes.resize(length + 1);
	bytes.write[0] = MESSAGE_LOBBY;
	encode_variant(value, bytes.ptrw() + 1, length);
	return bytes;
}

void NetworkSession::read_lobby(int in_from, const Vector<uint8_t> &in_bytes_arg) {
	if (is_host() || in_from != MultiplayerPeer::TARGET_PEER_SERVER) {
		return;
	}
	Variant value;
	NetworkLobby next;
	if (decode_variant(value, in_bytes_arg.ptr() + 1, in_bytes_arg.size() - 1) == OK && NetworkLobby::from_variant(value, next)) {
		adopt(next);
	}
}

void NetworkSession::read_ready(int in_from, const Vector<uint8_t> &in_bytes_arg) {
	if (!is_host() || in_bytes_arg.size() != 2 || !lobby.has_player(in_from)) {
		return;
	}
	NetworkLobby next = lobby;
	next.set_ready(in_from, in_bytes_arg[1] != 0);
	announce(next);
}

NetworkSession::Reply NetworkSession::check_hello(const Vector<uint8_t> &in_data_arg, String &out_name_arg) const {
	if (in_data_arg.size() > MAX_HELLO_SIZE || in_data_arg[0] != PROTOCOL_VERSION) {
		return REPLY_REFUSED;
	}
	if (lobby.is_started()) {
		return REPLY_STARTED;
	}
	// The poll that opens a room can bring the first hello, before the host has
	// its place in the lobby.
	const int present = state == STATE_CONNECTING && !dedicated ? 1 : lobby.get_player_count();
	if (present + int(joining.size()) >= max_players) {
		return REPLY_FULL;
	}
	out_name_arg = NetworkLobby::clean_name(String::utf8(reinterpret_cast<const char *>(in_data_arg.ptr() + 1), in_data_arg.size() - 1));
	return REPLY_WELCOME;
}

void NetworkSession::answer_hello(int in_from, const Vector<uint8_t> &in_data_arg) {
	String name;
	const Reply reply = check_hello(in_data_arg, name);
	multiplayer->send_auth(in_from, Vector<uint8_t>{ reply });
	// A refused peer is not cut off here, because a disconnect can reach it
	// before the reason does. It leaves on reading the reason, and the auth
	// timeout drops one that does not.
	if (reply == REPLY_WELCOME) {
		joining[in_from] = name;
		multiplayer->complete_auth(in_from);
	}
}

String NetworkSession::reply_reason(Reply in_reply) {
	switch (in_reply) {
		case REPLY_FULL:
			return "The match is full.";
		case REPLY_STARTED:
			return "The match has already started.";
		default:
			return "The host refused the connection.";
	}
}

void NetworkSession::on_peer_authenticating(int in_id_arg) {
	if (is_host()) {
		return;
	}
	Vector<uint8_t> hello{ PROTOCOL_VERSION };
	hello.append_array(local_name.to_utf8_buffer());
	multiplayer->send_auth(in_id_arg, hello);
}

void NetworkSession::on_auth(int in_from, const Vector<uint8_t> &in_data_arg) {
	if (in_data_arg.is_empty()) {
		return;
	}
	if (is_host()) {
		answer_hello(in_from, in_data_arg);
	} else if (in_data_arg[0] == REPLY_WELCOME) {
		multiplayer->complete_auth(in_from);
	} else {
		fail_later(reply_reason(Reply(in_data_arg[0])));
	}
}

void NetworkSession::on_peer_connected(int in_id_arg) {
	// The stage can poll the multiplayer while the session is paused.
	if (is_host() && state == STATE_CONNECTING) {
		open_lobby();
	}
	if (!is_host()) {
		return;
	}
	const bool known = joining.has(in_id_arg);
	const String name = known ? joining[in_id_arg] : String();
	joining.erase(in_id_arg);
	NetworkLobby next = lobby;
	if (!known || !next.can_add_player(in_id_arg)) {
		multiplayer->disconnect_peer(in_id_arg);
		return;
	}
	next.add_player(in_id_arg, name);
	announce(next);
}

void NetworkSession::on_peer_disconnected(int in_id_arg) {
	if (!is_host()) {
		return;
	}
	joining.erase(in_id_arg);
	NetworkLobby next = lobby;
	next.remove_player(in_id_arg);
	announce(next);
}

void NetworkSession::on_peer_authentication_failed(int in_id_arg) {
	joining.erase(in_id_arg);
}

void NetworkSession::on_connection_failed() {
	fail_later(hosting ? "Could not open the room." : "Could not reach the host.");
}

void NetworkSession::on_server_disconnected() {
	if (hosting) {
		fail_later("The connection to the room was lost.");
		return;
	}
	fail_later(state == STATE_CONNECTING ? reply_reason(REPLY_REFUSED) : "The host left the match.");
}

void NetworkSession::on_packet(int in_from, const Vector<uint8_t> &in_bytes_arg) {
	if (in_bytes_arg.is_empty()) {
		return;
	}
	switch (in_bytes_arg[0]) {
		case MESSAGE_LOBBY:
			read_lobby(in_from, in_bytes_arg);
			break;
		case MESSAGE_READY:
			read_ready(in_from, in_bytes_arg);
			break;
		default:
			break;
	}
}

void NetworkSession::_notification(int in_what) {
	if (in_what == NOTIFICATION_INTERNAL_FRAME) {
		poll();
	}
}

NetworkSession::NetworkSession() {
	multiplayer.instantiate();
	// The multiplayer drops every packet until it has a root, as in the stage's own.
	multiplayer->set_root_path(EntityPath("/root"));
	multiplayer->set_auth_callback(member_callable(this, &NetworkSession::on_auth));
	multiplayer->connect("peer_authenticating", member_callable(this, &NetworkSession::on_peer_authenticating));
	multiplayer->connect("peer_authentication_failed", member_callable(this, &NetworkSession::on_peer_authentication_failed));
	multiplayer->connect("peer_connected", member_callable(this, &NetworkSession::on_peer_connected));
	multiplayer->connect("peer_disconnected", member_callable(this, &NetworkSession::on_peer_disconnected));
	multiplayer->connect("connection_failed", member_callable(this, &NetworkSession::on_connection_failed));
	multiplayer->connect("server_disconnected", member_callable(this, &NetworkSession::on_server_disconnected));
	multiplayer->connect("peer_packet", member_callable(this, &NetworkSession::on_packet));

	const String chosen = GET_PROJECT_SETTING("network/session/transport");
	if (set_transport(chosen) != OK) {
		PRINT_WARNING(vformat("The project setting \"network/session/transport\" names no transport: \"%s\". The session uses %s.", chosen, transport));
	}
}

NetworkSession::~NetworkSession() {
	close_peer();
}

void NetworkSession::register_members() {
	ClassRegistry::bind_static_method(get_static_class_name(), D_METHOD("get_transports"), &NetworkSession::get_transports);
	ClassRegistry::bind_method(D_METHOD("set_transport", "name"), &NetworkSession::set_transport);
	ClassRegistry::bind_method(D_METHOD("get_transport"), &NetworkSession::get_transport);
	ClassRegistry::bind_method(D_METHOD("set_dedicated", "dedicated"), &NetworkSession::set_dedicated);
	ClassRegistry::bind_method(D_METHOD("is_dedicated"), &NetworkSession::is_dedicated);
	ClassRegistry::bind_method(D_METHOD("host", "port", "max_players", "player_name"), &NetworkSession::host);
	ClassRegistry::bind_method(D_METHOD("join", "address", "port", "player_name"), &NetworkSession::join);
	ClassRegistry::bind_method(D_METHOD("host_room", "room", "max_players", "player_name"), &NetworkSession::host_room);
	ClassRegistry::bind_method(D_METHOD("join_room", "room", "player_name"), &NetworkSession::join_room);
	ClassRegistry::bind_method(D_METHOD("leave"), &NetworkSession::leave);
	ClassRegistry::bind_method(D_METHOD("set_ready", "ready"), &NetworkSession::set_ready);
	ClassRegistry::bind_method(D_METHOD("start"), &NetworkSession::start);
	ClassRegistry::bind_method(D_METHOD("poll"), &NetworkSession::poll);
	ClassRegistry::bind_method(D_METHOD("get_state"), &NetworkSession::get_state);
	ClassRegistry::bind_method(D_METHOD("is_host"), &NetworkSession::is_host);
	ClassRegistry::bind_method(D_METHOD("get_local_id"), &NetworkSession::get_local_id);
	ClassRegistry::bind_method(D_METHOD("get_player_ids"), &NetworkSession::get_player_ids);
	ClassRegistry::bind_method(D_METHOD("get_player_name", "id"), &NetworkSession::get_player_name);
	ClassRegistry::bind_method(D_METHOD("is_player_ready", "id"), &NetworkSession::is_player_ready);
	ClassRegistry::bind_method(D_METHOD("get_scene_multiplayer"), &NetworkSession::get_scene_multiplayer);

	BIND_ENUM_VALUE(STATE_IDLE);
	BIND_ENUM_VALUE(STATE_CONNECTING);
	BIND_ENUM_VALUE(STATE_LOBBY);
	BIND_ENUM_VALUE(STATE_PLAYING);

	ADD_SIGNAL(MethodInfo("state_changed", PropertyInfo(Variant::INT, "state")));
	ADD_SIGNAL(MethodInfo("player_joined", PropertyInfo(Variant::INT, "id"), PropertyInfo(Variant::STRING, "name")));
	ADD_SIGNAL(MethodInfo("player_left", PropertyInfo(Variant::INT, "id")));
	ADD_SIGNAL(MethodInfo("player_ready_changed", PropertyInfo(Variant::INT, "id"), PropertyInfo(Variant::BOOL, "ready")));
	ADD_SIGNAL(MethodInfo("match_started"));
	ADD_SIGNAL(MethodInfo("failed", PropertyInfo(Variant::STRING, "reason")));
}
