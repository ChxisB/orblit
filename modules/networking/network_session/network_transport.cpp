/**************************************************************************/
/*  network_transport.cpp                                                 */

#include "network_transport.h"

#include "core/object/class_registry.h"

Ref<MultiplayerPeer> NetworkTransport::open_peer(const StringName &in_method, const Array &in_args, Error &out_error_arg) const {
	Ref<MultiplayerPeer> peer;
	if (is_available()) {
		peer = Object::cast_to<MultiplayerPeer>(ClassRegistry::instantiate(get_peer_class()));
	}
	if (peer.is_null() || !peer->has_method(in_method)) {
		out_error_arg = ERR_UNAVAILABLE;
		return Ref<MultiplayerPeer>();
	}
	out_error_arg = Error(int(peer->callv(in_method, in_args)));
	return out_error_arg == OK ? peer : Ref<MultiplayerPeer>();
}

StringName NetworkTransport::find_class(const String &in_name_arg) {
	const StringName name = in_name_arg + "Transport";
	if (in_name_arg.is_empty() || !ClassRegistry::class_exists(name) || !ClassRegistry::can_instantiate(name) || !ClassRegistry::is_parent_class(name, get_static_class_name())) {
		return StringName();
	}
	return name;
}

bool NetworkTransport::is_available() const {
	return ClassRegistry::class_exists(get_peer_class());
}

Ref<MultiplayerPeer> NetworkTransport::create_host(int in_port_arg, int in_max_players, Error &out_error_arg) const {
	return open_peer("create_server", Array{ in_port_arg, in_max_players }, out_error_arg);
}

Ref<MultiplayerPeer> NetworkTransport::create_client(const String &in_address, int in_port_arg, Error &out_error_arg) const {
	return open_peer("create_client", Array{ in_address, in_port_arg }, out_error_arg);
}

Ref<MultiplayerPeer> NetworkTransport::create_room(const String &in_room, int in_max_players, Error &out_error_arg) const {
	return open_peer("create_room", Array{ in_room, in_max_players }, out_error_arg);
}

Ref<MultiplayerPeer> NetworkTransport::join_room(const String &in_room, Error &out_error_arg) const {
	return open_peer("join_room", Array{ in_room }, out_error_arg);
}

StringName ENetTransport::get_peer_class() const {
	return "ENetMultiplayerPeer";
}

StringName PhotonTransport::get_peer_class() const {
	return "PhotonMultiplayerPeer";
}

StringName WebSocketTransport::get_peer_class() const {
	return "WebSocketMultiplayerPeer";
}

// The lobby, not the socket, limits how many players join.
Ref<MultiplayerPeer> WebSocketTransport::create_host(int in_port_arg, int in_max_players, Error &out_error_arg) const {
	return open_peer("create_server", Array{ in_port_arg }, out_error_arg);
}

Ref<MultiplayerPeer> WebSocketTransport::create_client(const String &in_address, int in_port_arg, Error &out_error_arg) const {
	return open_peer("create_client", Array{ vformat("ws://%s:%d", in_address, in_port_arg) }, out_error_arg);
}
