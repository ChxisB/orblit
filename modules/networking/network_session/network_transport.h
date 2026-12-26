/**************************************************************************/
/*  network_transport.h                                                   */

#pragma once

#include "core/object/ref_counted.h"
#include "scene/stage/multiplayer_peer.h"

// How a match reaches its peers. A transport is a registered class named
// `<Name>Transport`, so a new one is one class and one registration. The
// peers come from the class registry and not from module headers, so a build
// that lacks a peer's module reports the transport as unavailable and still
// compiles.
class NetworkTransport : public RefCounted {
	ORBLIT_CLASS(NetworkTransport, RefCounted);

protected:
	// Makes the peer and calls `in_method` on it. A peer class without the
	// method, as on a web build with no WebSocket server, gives ERR_UNAVAILABLE.
	Ref<MultiplayerPeer> open_peer(const StringName &in_method, const Array &in_args, Error &out_error_arg) const;

public:
	// The class name of the transport called `in_name_arg`, or an empty name.
	static StringName find_class(const String &in_name_arg);

	// The multiplayer peer class this transport builds.
	virtual StringName get_peer_class() const = 0;

	// Peers meet at an address or in a named room. A peer class has the methods
	// for one of the two, and the other gives ERR_UNAVAILABLE.
	virtual Ref<MultiplayerPeer> create_host(int in_port_arg, int in_max_players, Error &out_error_arg) const;
	virtual Ref<MultiplayerPeer> create_client(const String &in_address, int in_port_arg, Error &out_error_arg) const;
	Ref<MultiplayerPeer> create_room(const String &in_room, int in_max_players, Error &out_error_arg) const;
	Ref<MultiplayerPeer> join_room(const String &in_room, Error &out_error_arg) const;

	bool is_available() const;
};

class ENetTransport final : public NetworkTransport {
	ORBLIT_CLASS(ENetTransport, NetworkTransport);

public:
	virtual StringName get_peer_class() const override;
};

// Peers meet in a room on Photon's servers. Only desktop builds have the peer.
class PhotonTransport final : public NetworkTransport {
	ORBLIT_CLASS(PhotonTransport, NetworkTransport);

public:
	virtual StringName get_peer_class() const override;
};

// Web builds can join but cannot host.
class WebSocketTransport final : public NetworkTransport {
	ORBLIT_CLASS(WebSocketTransport, NetworkTransport);

public:
	virtual StringName get_peer_class() const override;
	virtual Ref<MultiplayerPeer> create_host(int in_port_arg, int in_max_players, Error &out_error_arg) const override;
	virtual Ref<MultiplayerPeer> create_client(const String &in_address, int in_port_arg, Error &out_error_arg) const override;
};
