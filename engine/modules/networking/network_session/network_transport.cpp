/**************************************************************************/
/*  network_transport.cpp                                                 */

#include "network_transport.h"

#include "core/object/class_registry.h"

Ref<MultiplayerPeer> NetworkTransport::open_peer(const StringName &p_method, const Array &p_args, Error &r_error) const {
	Ref<MultiplayerPeer> peer;
	if (is_available()) {
		peer = Object::cast_to<MultiplayerPeer>(ClassRegistry::instantiate(get_peer_class()));
	}
	if (peer.is_null() || !peer->has_method(p_method)) {
		r_error = ERR_UNAVAILABLE;
		return Ref<MultiplayerPeer>();
	}
	r_error = Error(int(peer->callv(p_method, p_args)));
	return r_error == OK ? peer : Ref<MultiplayerPeer>();
}

StringName NetworkTransport::find_class(const String &p_name) {
	const StringName name = p_name + "Transport";
	if (p_name.is_empty() || !ClassRegistry::class_exists(name) || !ClassRegistry::can_instantiate(name) || !ClassRegistry::is_parent_class(name, get_static_class_name())) {
		return StringName();
	}
	return name;
}

bool NetworkTransport::is_available() const {
	return ClassRegistry::class_exists(get_peer_class());
}

StringName ENetTransport::get_peer_class() const {
	return "ENetMultiplayerPeer";
}

Ref<MultiplayerPeer> ENetTransport::create_host(int p_port, int p_max_players, Error &r_error) const {
	return open_peer("create_server", Array{ p_port, p_max_players }, r_error);
}

Ref<MultiplayerPeer> ENetTransport::create_client(const String &p_address, int p_port, Error &r_error) const {
	return open_peer("create_client", Array{ p_address, p_port }, r_error);
}

StringName WebSocketTransport::get_peer_class() const {
	return "WebSocketMultiplayerPeer";
}

// The lobby, not the socket, limits how many players join.
Ref<MultiplayerPeer> WebSocketTransport::create_host(int p_port, int p_max_players, Error &r_error) const {
	return open_peer("create_server", Array{ p_port }, r_error);
}

Ref<MultiplayerPeer> WebSocketTransport::create_client(const String &p_address, int p_port, Error &r_error) const {
	return open_peer("create_client", Array{ vformat("ws://%s:%d", p_address, p_port) }, r_error);
}
