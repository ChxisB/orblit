/**************************************************************************/
/*  network_session.cpp                                                   */

#include "network_session.h"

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

Error NetworkSession::set_transport(const String &p_name) {
	if (state != STATE_IDLE) {
		return ERR_ALREADY_IN_USE;
	}
	if (NetworkTransport::find_class(p_name).is_empty()) {
		return ERR_INVALID_PARAMETER;
	}
	transport = p_name;
	return OK;
}

String NetworkSession::get_transport() const {
	return transport;
}

Error NetworkSession::set_dedicated(bool p_dedicated) {
	if (state != STATE_IDLE) {
		return ERR_ALREADY_IN_USE;
	}
	dedicated = p_dedicated;
	return OK;
}

bool NetworkSession::is_dedicated() const {
	return dedicated;
}

Ref<NetworkTransport> NetworkSession::make_transport() const {
	return Object::cast_to<NetworkTransport>(ClassRegistry::instantiate(NetworkTransport::find_class(transport)));
}

void NetworkSession::set_state(State p_state) {
	if (state == p_state) {
		return;
	}
	state = p_state;
	set_internal_frame_enabled(state != STATE_IDLE);
	emit_signal(SNAME("state_changed"), int(state));
}

void NetworkSession::close_peer() {
	const Ref<MultiplayerPeer> peer = multiplayer->get_multiplayer_peer();
	if (peer.is_valid()) {
		peer->close();
	}
	multiplayer->set_multiplayer_peer(Ref<MultiplayerPeer>());
}

Error NetworkSession::host(int p_port, int p_max_players, const String &p_name) {
	if (state != STATE_IDLE) {
		return ERR_ALREADY_IN_USE;
	}
	if (p_port < 0 || p_port > 65535 || p_max_players < 1 || p_max_players > NetworkLobby::MAX_PLAYERS) {
		return ERR_INVALID_PARAMETER;
	}
	Error error = OK;
	const Ref<MultiplayerPeer> peer = make_transport()->create_host(p_port, p_max_players, error);
	if (error != OK) {
		return error;
	}
	max_players = p_max_players;
	multiplayer->set_multiplayer_peer(peer);
	set_state(STATE_LOBBY);
	if (!dedicated) {
		NetworkLobby first;
		first.add_player(MultiplayerPeer::TARGET_PEER_SERVER, p_name);
		adopt(first);
	}
	return OK;
}

Error NetworkSession::join(const String &p_address, int p_port, const String &p_name) {
	if (state != STATE_IDLE) {
		return ERR_ALREADY_IN_USE;
	}
	if (p_address.is_empty() || p_port < 1 || p_port > 65535) {
		return ERR_INVALID_PARAMETER;
	}
	Error error = OK;
	const Ref<MultiplayerPeer> peer = make_transport()->create_client(p_address, p_port, error);
	if (error != OK) {
		return error;
	}
	local_name = NetworkLobby::clean_name(p_name);
	multiplayer->set_multiplayer_peer(peer);
	set_state(STATE_CONNECTING);
	return OK;
}

void NetworkSession::leave() {
	if (state == STATE_IDLE) {
		return;
	}
	close_peer();
	joining.clear();
	pending_failure = String();
	lobby = NetworkLobby();
	set_state(STATE_IDLE);
}

Error NetworkSession::set_ready(bool p_ready) {
	if (state != STATE_LOBBY) {
		return ERR_UNCONFIGURED;
	}
	const int id = get_local_id();
	if (!lobby.has_player(id)) {
		return ERR_UNAUTHORIZED;
	}
	if (!is_host()) {
		return multiplayer->send_bytes(Vector<uint8_t>{ MESSAGE_READY, uint8_t(p_ready) }, MultiplayerPeer::TARGET_PEER_SERVER);
	}
	NetworkLobby next = lobby;
	next.set_ready(id, p_ready);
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
	if (pending_failure.is_empty()) {
		return;
	}
	const String reason = pending_failure;
	leave();
	emit_signal(SNAME("failed"), reason);
}

NetworkSession::State NetworkSession::get_state() const {
	return state;
}

bool NetworkSession::is_host() const {
	return state != STATE_IDLE && multiplayer->is_server();
}

int NetworkSession::get_local_id() const {
	return state == STATE_IDLE ? 0 : multiplayer->get_unique_id();
}

Vector<int> NetworkSession::get_player_ids() const {
	return lobby.get_ids();
}

String NetworkSession::get_player_name(int p_id) const {
	return lobby.get_player(p_id).name;
}

bool NetworkSession::is_player_ready(int p_id) const {
	return lobby.get_player(p_id).ready;
}

Ref<SceneMultiplayer> NetworkSession::get_scene_multiplayer() const {
	return multiplayer;
}

void NetworkSession::adopt(const NetworkLobby &p_next) {
	const Vector<NetworkLobby::Change> changes = lobby.changes_to(p_next);
	lobby = p_next;
	set_state(lobby.is_started() ? STATE_PLAYING : STATE_LOBBY);
	for (const NetworkLobby::Change &change : changes) {
		switch (change.kind) {
			case NetworkLobby::CHANGE_JOINED:
				emit_signal(SNAME("player_joined"), change.id, lobby.get_player(change.id).name);
				break;
			case NetworkLobby::CHANGE_LEFT:
				emit_signal(SNAME("player_left"), change.id);
				break;
			case NetworkLobby::CHANGE_READY:
				emit_signal(SNAME("player_ready_changed"), change.id, lobby.get_player(change.id).ready);
				break;
			case NetworkLobby::CHANGE_STARTED:
				emit_signal(SNAME("match_started"));
				break;
		}
	}
}

void NetworkSession::announce(const NetworkLobby &p_next) {
	if (lobby.changes_to(p_next).is_empty()) {
		return;
	}
	if (!multiplayer->get_peer_ids().is_empty()) {
		multiplayer->send_bytes(pack_lobby(p_next));
	}
	adopt(p_next);
}

void NetworkSession::fail_later(const String &p_reason) {
	if (state != STATE_IDLE && pending_failure.is_empty()) {
		pending_failure = p_reason;
	}
}

Vector<uint8_t> NetworkSession::pack_lobby(const NetworkLobby &p_lobby) {
	const Variant value = p_lobby.to_variant();
	int length = 0;
	encode_variant(value, nullptr, length);
	Vector<uint8_t> bytes;
	bytes.resize(length + 1);
	bytes.write[0] = MESSAGE_LOBBY;
	encode_variant(value, bytes.ptrw() + 1, length);
	return bytes;
}

void NetworkSession::read_lobby(int p_from, const Vector<uint8_t> &p_bytes) {
	if (is_host() || p_from != MultiplayerPeer::TARGET_PEER_SERVER) {
		return;
	}
	Variant value;
	NetworkLobby next;
	if (decode_variant(value, p_bytes.ptr() + 1, p_bytes.size() - 1) == OK && NetworkLobby::from_variant(value, next)) {
		adopt(next);
	}
}

void NetworkSession::read_ready(int p_from, const Vector<uint8_t> &p_bytes) {
	if (!is_host() || p_bytes.size() != 2 || !lobby.has_player(p_from)) {
		return;
	}
	NetworkLobby next = lobby;
	next.set_ready(p_from, p_bytes[1] != 0);
	announce(next);
}

NetworkSession::Reply NetworkSession::check_hello(const Vector<uint8_t> &p_data, String &r_name) const {
	if (p_data.size() > MAX_HELLO_SIZE || p_data[0] != PROTOCOL_VERSION) {
		return REPLY_REFUSED;
	}
	if (lobby.is_started()) {
		return REPLY_STARTED;
	}
	if (lobby.get_player_count() + int(joining.size()) >= max_players) {
		return REPLY_FULL;
	}
	r_name = NetworkLobby::clean_name(String::utf8(reinterpret_cast<const char *>(p_data.ptr() + 1), p_data.size() - 1));
	return REPLY_WELCOME;
}

void NetworkSession::answer_hello(int p_from, const Vector<uint8_t> &p_data) {
	String name;
	const Reply reply = check_hello(p_data, name);
	multiplayer->send_auth(p_from, Vector<uint8_t>{ reply });
	// A refused peer is not cut off here, because a disconnect can reach it
	// before the reason does. It leaves on reading the reason, and the auth
	// timeout drops one that does not.
	if (reply == REPLY_WELCOME) {
		joining[p_from] = name;
		multiplayer->complete_auth(p_from);
	}
}

String NetworkSession::reply_reason(Reply p_reply) {
	switch (p_reply) {
		case REPLY_FULL:
			return "The match is full.";
		case REPLY_STARTED:
			return "The match has already started.";
		default:
			return "The host refused the connection.";
	}
}

void NetworkSession::on_peer_authenticating(int p_id) {
	if (is_host()) {
		return;
	}
	Vector<uint8_t> hello{ PROTOCOL_VERSION };
	hello.append_array(local_name.to_utf8_buffer());
	multiplayer->send_auth(p_id, hello);
}

void NetworkSession::on_auth(int p_from, const Vector<uint8_t> &p_data) {
	if (p_data.is_empty()) {
		return;
	}
	if (is_host()) {
		answer_hello(p_from, p_data);
	} else if (p_data[0] == REPLY_WELCOME) {
		multiplayer->complete_auth(p_from);
	} else {
		fail_later(reply_reason(Reply(p_data[0])));
	}
}

void NetworkSession::on_peer_connected(int p_id) {
	if (!is_host()) {
		return;
	}
	const bool known = joining.has(p_id);
	const String name = known ? joining[p_id] : String();
	joining.erase(p_id);
	NetworkLobby next = lobby;
	if (!known || !next.can_add_player(p_id)) {
		multiplayer->disconnect_peer(p_id);
		return;
	}
	next.add_player(p_id, name);
	announce(next);
}

void NetworkSession::on_peer_disconnected(int p_id) {
	if (!is_host()) {
		return;
	}
	joining.erase(p_id);
	NetworkLobby next = lobby;
	next.remove_player(p_id);
	announce(next);
}

void NetworkSession::on_peer_authentication_failed(int p_id) {
	joining.erase(p_id);
}

void NetworkSession::on_connection_failed() {
	fail_later("Could not reach the host.");
}

void NetworkSession::on_server_disconnected() {
	fail_later(state == STATE_CONNECTING ? reply_reason(REPLY_REFUSED) : "The host left the match.");
}

void NetworkSession::on_packet(int p_from, const Vector<uint8_t> &p_bytes) {
	if (p_bytes.is_empty()) {
		return;
	}
	switch (p_bytes[0]) {
		case MESSAGE_LOBBY:
			read_lobby(p_from, p_bytes);
			break;
		case MESSAGE_READY:
			read_ready(p_from, p_bytes);
			break;
		default:
			break;
	}
}

void NetworkSession::_notification(int p_what) {
	if (p_what == NOTIFICATION_INTERNAL_FRAME) {
		poll();
	}
}

NetworkSession::NetworkSession() {
	multiplayer.instantiate();
	// The multiplayer drops every packet until it has a root, as in the stage's own.
	multiplayer->set_root_path(EntityPath("/root"));
	multiplayer->set_auth_callback(callable_mp(this, &NetworkSession::on_auth));
	multiplayer->connect("peer_authenticating", callable_mp(this, &NetworkSession::on_peer_authenticating));
	multiplayer->connect("peer_authentication_failed", callable_mp(this, &NetworkSession::on_peer_authentication_failed));
	multiplayer->connect("peer_connected", callable_mp(this, &NetworkSession::on_peer_connected));
	multiplayer->connect("peer_disconnected", callable_mp(this, &NetworkSession::on_peer_disconnected));
	multiplayer->connect("connection_failed", callable_mp(this, &NetworkSession::on_connection_failed));
	multiplayer->connect("server_disconnected", callable_mp(this, &NetworkSession::on_server_disconnected));
	multiplayer->connect("peer_packet", callable_mp(this, &NetworkSession::on_packet));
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

	BIND_ENUM_CONSTANT(STATE_IDLE);
	BIND_ENUM_CONSTANT(STATE_CONNECTING);
	BIND_ENUM_CONSTANT(STATE_LOBBY);
	BIND_ENUM_CONSTANT(STATE_PLAYING);

	ADD_SIGNAL(MethodInfo("state_changed", PropertyInfo(Variant::INT, "state")));
	ADD_SIGNAL(MethodInfo("player_joined", PropertyInfo(Variant::INT, "id"), PropertyInfo(Variant::STRING, "name")));
	ADD_SIGNAL(MethodInfo("player_left", PropertyInfo(Variant::INT, "id")));
	ADD_SIGNAL(MethodInfo("player_ready_changed", PropertyInfo(Variant::INT, "id"), PropertyInfo(Variant::BOOL, "ready")));
	ADD_SIGNAL(MethodInfo("match_started"));
	ADD_SIGNAL(MethodInfo("failed", PropertyInfo(Variant::STRING, "reason")));
}
