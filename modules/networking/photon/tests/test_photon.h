/**************************************************************************/
/*  test_photon.h                                                         */

#pragma once

#include "../photon_multiplayer_peer.h"
#include "fake_photon.h"

#include "tests/signal_watcher.h"
#include "tests/test_macros.h"

namespace TestPhoton {

// Runs every peer often enough to connect, ask for a room, enter it and hear from the others.
void poll_all(std::initializer_list<Ref<PhotonMultiplayerPeer>> in_peers) {
	for (int i = 0; i < 6; i++) {
		for (const Ref<PhotonMultiplayerPeer> &peer : in_peers) {
			peer->poll();
		}
	}
}

Ref<PhotonMultiplayerPeer> make_host(const String &in_room, int in_max_clients = 32) {
	Ref<PhotonMultiplayerPeer> host;
	host.instantiate();
	CHECK_EQ(host->create_room(in_room, in_max_clients), OK);
	return host;
}

Ref<PhotonMultiplayerPeer> make_client(const String &in_room) {
	Ref<PhotonMultiplayerPeer> client;
	client.instantiate();
	CHECK_EQ(client->join_room(in_room), OK);
	return client;
}

Error send_text(const Ref<PhotonMultiplayerPeer> &in_peer, int in_target, const String &in_text) {
	in_peer->set_target_peer(in_target);
	const PackedByteArray bytes = in_text.to_utf8_buffer();
	return in_peer->put_packet(bytes.ptr(), int(bytes.size()));
}

// The next packet as text, or nothing when no packet waits.
String take_text(const Ref<PhotonMultiplayerPeer> &in_peer) {
	const uint8_t *data = nullptr;
	int size = 0;
	if (in_peer->get_available_packet_count() == 0 || in_peer->get_packet(&data, size) != OK) {
		return String();
	}
	return String::utf8(reinterpret_cast<const char *>(data), size);
}

class LibraryWithout final : public PhotonSymbolSource {
	String missing;

public:
	explicit LibraryWithout(const String &in_missing) :
			missing(in_missing) {}

	void *find(const char *in_name_arg) const override {
		static int symbol = 0;
		return missing == in_name_arg ? nullptr : &symbol;
	}
};

TEST_CASE("[Photon] A library that lacks one call gives no calls") {
	CHECK(PhotonCalls::resolve(LibraryWithout("")).is_complete());
	const PhotonCalls calls = PhotonCalls::resolve(LibraryWithout("realtime_service"));
	CHECK_FALSE(calls.is_complete());
	CHECK(calls.create == nullptr);
}

TEST_CASE("[Photon] A room needs a name, an App ID and the library") {
	Ref<PhotonMultiplayerPeer> peer;
	peer.instantiate();
	MUTE_ERROR_PRINTING;
	{
		FakePhoton photon;
		CHECK_EQ(peer->create_room(""), ERR_INVALID_PARAMETER);
		CHECK_EQ(peer->create_room("den", 0), ERR_INVALID_PARAMETER);
		ProjectSettings::get_singleton()->set_setting("network/photon/app_id", " ");
		CHECK_EQ(peer->create_room("den"), ERR_UNCONFIGURED);
		ProjectSettings::get_singleton()->set_setting("network/photon/app_id", "test-app");
		PhotonLibrary::replace_calls(PhotonCalls());
		CHECK_EQ(peer->join_room("den"), ERR_UNCONFIGURED);
		ProjectSettings::get_singleton()->set_setting("network/photon/library", "res://no_such_library.so");
		CHECK_NE(peer->join_room("den"), OK);
		ProjectSettings::get_singleton()->set_setting("network/photon/library", "");
	}
	UNMUTE_ERROR_PRINTING;
	CHECK_EQ(peer->get_connection_status(), MultiplayerPeer::CONNECTION_DISCONNECTED);
	CHECK_EQ(peer->get_unique_id(), 0);
}

TEST_CASE("[Photon] A host and a client meet in a room") {
	FakePhoton photon;
	const Ref<PhotonMultiplayerPeer> host = make_host("den", 3);
	SIGNAL_WATCH(host.ptr(), "peer_connected");
	CHECK(host->is_server());
	CHECK_EQ(host->get_unique_id(), 1);
	CHECK_EQ(host->get_connection_status(), MultiplayerPeer::CONNECTION_CONNECTING);
	poll_all({ host });
	CHECK_EQ(host->get_connection_status(), MultiplayerPeer::CONNECTION_CONNECTED);
	CHECK_EQ(photon.rooms["den"].seats, 4);
	CHECK_EQ(photon.version, "1.0");
	SIGNAL_CHECK_FALSE("peer_connected");

	const Ref<PhotonMultiplayerPeer> client = make_client("den");
	SIGNAL_WATCH(client.ptr(), "peer_connected");
	CHECK_FALSE(client->is_server());
	CHECK_EQ(client->get_unique_id(), 0);
	poll_all({ client });
	CHECK_EQ(client->get_connection_status(), MultiplayerPeer::CONNECTION_CONNECTED);
	CHECK_EQ(client->get_unique_id(), 2);
	SIGNAL_CHECK("peer_connected", once(1));
	poll_all({ host });
	SIGNAL_CHECK("peer_connected", once(2));

	MUTE_ERROR_PRINTING;
	CHECK_EQ(host->create_room("other"), ERR_ALREADY_IN_USE);
	UNMUTE_ERROR_PRINTING;
	SIGNAL_UNWATCH(host.ptr(), "peer_connected");
	SIGNAL_UNWATCH(client.ptr(), "peer_connected");
}

TEST_CASE("[Photon] Packets carry their sender and transfer mode") {
	FakePhoton photon;
	const Ref<PhotonMultiplayerPeer> host = make_host("den");
	poll_all({ host });
	const Ref<PhotonMultiplayerPeer> client = make_client("den");
	poll_all({ host, client });

	client->set_transfer_channel(7);
	CHECK_EQ(send_text(client, 1, "hello"), OK);
	CHECK(photon.last_reliable);
	CHECK_EQ(photon.last_channel, 7);
	host->set_transfer_mode(MultiplayerPeer::TRANSFER_MODE_UNRELIABLE_ORDERED);
	CHECK_EQ(send_text(host, 2, "welcome"), OK);
	CHECK_FALSE(photon.last_reliable);
	poll_all({ host, client });

	CHECK_EQ(host->get_packet_peer(), 2);
	CHECK_EQ(host->get_packet_mode(), MultiplayerPeer::TRANSFER_MODE_RELIABLE);
	CHECK_EQ(take_text(host), "hello");
	CHECK_EQ(client->get_packet_peer(), 1);
	CHECK_EQ(client->get_packet_mode(), MultiplayerPeer::TRANSFER_MODE_UNRELIABLE_ORDERED);
	CHECK_EQ(take_text(client), "welcome");
	CHECK_EQ(client->get_available_packet_count(), 0);
}

TEST_CASE("[Photon] The first packets can come before the news of who joined") {
	FakePhoton photon;
	const Ref<PhotonMultiplayerPeer> host = make_host("den");
	poll_all({ host });
	const Ref<PhotonMultiplayerPeer> client = make_client("den");
	// The client is in the room after three polls, and hears of it on the fourth.
	client->poll();
	client->poll();
	client->poll();
	host->poll();
	CHECK_EQ(send_text(host, 2, "early"), OK);
	client->poll();
	CHECK_EQ(client->get_connection_status(), MultiplayerPeer::CONNECTION_CONNECTED);
	CHECK_EQ(take_text(client), "early");

	const Ref<PhotonMultiplayerPeer> second = make_client("den");
	poll_all({ second });
	photon.forget_joins();
	CHECK_EQ(send_text(second, 1, "me first"), OK);
	SIGNAL_WATCH(host.ptr(), "peer_connected");
	host->poll();
	SIGNAL_CHECK("peer_connected", once(3));
	CHECK_EQ(take_text(host), "me first");
	SIGNAL_UNWATCH(host.ptr(), "peer_connected");
}

TEST_CASE("[Photon] A host can answer a player who came before the room was open") {
	FakePhoton photon;
	const Ref<PhotonMultiplayerPeer> host = make_host("den");
	// The room is open after three polls, and the host hears of it on the fourth.
	host->poll();
	host->poll();
	host->poll();
	const Ref<PhotonMultiplayerPeer> client = make_client("den");
	const Ref<PhotonMultiplayerPeer> quitter = make_client("den");
	poll_all({ client, quitter });
	CHECK_EQ(send_text(client, 1, "early"), OK);
	quitter->close();
	const PackedByteArray welcome = String("welcome").to_utf8_buffer();
	host->connect("peer_connected", Callable(host.ptr(), "put_packet").bind(welcome).unbind(1), Object::CONNECT_ONE_SHOT);
	SIGNAL_WATCH(host.ptr(), "peer_connected");
	SIGNAL_WATCH(host.ptr(), "peer_disconnected");
	host->poll();
	SIGNAL_CHECK("peer_connected", once(2));
	SIGNAL_CHECK_FALSE("peer_disconnected");
	CHECK_EQ(take_text(host), "early");
	client->poll();
	CHECK_EQ(take_text(client), "welcome");
	SIGNAL_UNWATCH(host.ptr(), "peer_connected");
	SIGNAL_UNWATCH(host.ptr(), "peer_disconnected");
}

TEST_CASE("[Photon] The host picks who hears a packet") {
	FakePhoton photon;
	const Ref<PhotonMultiplayerPeer> host = make_host("den");
	poll_all({ host });
	CHECK_EQ(send_text(host, 0, "nobody is here"), OK);
	CHECK_EQ(photon.sent, 0);

	const Ref<PhotonMultiplayerPeer> second = make_client("den");
	poll_all({ host, second });
	const Ref<PhotonMultiplayerPeer> third = make_client("den");
	poll_all({ host, second, third });
	CHECK_EQ(send_text(host, 0, "all"), OK);
	CHECK_EQ(send_text(host, 3, "one"), OK);
	CHECK_EQ(send_text(host, -3, "but one"), OK);
	poll_all({ second, third });
	CHECK_EQ(take_text(second), "all");
	CHECK_EQ(take_text(second), "but one");
	CHECK(take_text(second).is_empty());
	CHECK_EQ(take_text(third), "all");
	CHECK_EQ(take_text(third), "one");
	CHECK(take_text(third).is_empty());

	// Clients talk to the host alone.
	CHECK_EQ(send_text(second, 0, "to the host"), OK);
	const int sent = photon.sent;
	CHECK_EQ(send_text(second, -1, "to nobody"), OK);
	CHECK_EQ(photon.sent, sent);
	poll_all({ host, third });
	CHECK_EQ(take_text(host), "to the host");
	CHECK(take_text(third).is_empty());
}

TEST_CASE("[Photon] A packet that cannot go is an error") {
	FakePhoton photon;
	const Ref<PhotonMultiplayerPeer> host = make_host("den");
	MUTE_ERROR_PRINTING;
	CHECK_EQ(send_text(host, 0, "too soon"), ERR_UNCONFIGURED);
	poll_all({ host });
	const Ref<PhotonMultiplayerPeer> client = make_client("den");
	poll_all({ host, client });
	CHECK_EQ(send_text(host, 9, "stranger"), ERR_INVALID_PARAMETER);
	CHECK_EQ(send_text(host, 2, ""), ERR_INVALID_PARAMETER);
	CHECK_EQ(send_text(host, 2, String("x").repeat(host->get_max_packet_size() + 1)), ERR_INVALID_PARAMETER);
	host->set_transfer_channel(256);
	CHECK_EQ(send_text(host, 2, "channel"), ERR_INVALID_PARAMETER);
	host->set_transfer_channel(0);
	photon.refusing_data = true;
	CHECK_EQ(send_text(host, 0, "refused"), ERR_CONNECTION_ERROR);
	photon.losing_data = true;
	client->poll();
	CHECK_EQ(client->get_available_packet_count(), 0);
	UNMUTE_ERROR_PRINTING;
}

TEST_CASE("[Photon] The host drops a client") {
	FakePhoton photon;
	const Ref<PhotonMultiplayerPeer> host = make_host("den");
	poll_all({ host });
	const Ref<PhotonMultiplayerPeer> client = make_client("den");
	poll_all({ host, client });
	SIGNAL_WATCH(host.ptr(), "peer_disconnected");
	SIGNAL_WATCH(client.ptr(), "peer_disconnected");

	CHECK_EQ(send_text(client, 1, "still here"), OK);
	host->disconnect_peer(2);
	SIGNAL_CHECK_FALSE("peer_disconnected");
	host->poll();
	SIGNAL_CHECK("peer_disconnected", once(2));
	CHECK_EQ(host->get_available_packet_count(), 0);
	client->poll();
	SIGNAL_CHECK("peer_disconnected", once(1));
	CHECK_EQ(client->get_connection_status(), MultiplayerPeer::CONNECTION_DISCONNECTED);
	// The client leaves the room now, and the host does not hear of it twice.
	host->poll();
	SIGNAL_CHECK_FALSE("peer_disconnected");
	SIGNAL_UNWATCH(host.ptr(), "peer_disconnected");
	SIGNAL_UNWATCH(client.ptr(), "peer_disconnected");
}

TEST_CASE("[Photon] Each side learns that the other left") {
	FakePhoton photon;
	const Ref<PhotonMultiplayerPeer> host = make_host("den");
	poll_all({ host });
	const Ref<PhotonMultiplayerPeer> second = make_client("den");
	poll_all({ host, second });
	const Ref<PhotonMultiplayerPeer> third = make_client("den");
	poll_all({ host, second, third });
	SIGNAL_WATCH(host.ptr(), "peer_disconnected");
	SIGNAL_WATCH(third.ptr(), "peer_disconnected");

	second->close();
	CHECK_EQ(second->get_connection_status(), MultiplayerPeer::CONNECTION_DISCONNECTED);
	poll_all({ third });
	SIGNAL_CHECK_FALSE("peer_disconnected");
	poll_all({ host });
	SIGNAL_CHECK("peer_disconnected", once(2));

	host->close();
	poll_all({ third });
	SIGNAL_CHECK("peer_disconnected", once(1));
	CHECK_EQ(third->get_connection_status(), MultiplayerPeer::CONNECTION_DISCONNECTED);
	CHECK(photon.rooms.is_empty());
	SIGNAL_UNWATCH(host.ptr(), "peer_disconnected");
	SIGNAL_UNWATCH(third.ptr(), "peer_disconnected");
}

TEST_CASE("[Photon] The last packets of a host can still be read") {
	FakePhoton photon;
	const Ref<PhotonMultiplayerPeer> host = make_host("den");
	poll_all({ host });
	const Ref<PhotonMultiplayerPeer> client = make_client("den");
	poll_all({ host, client });
	SIGNAL_WATCH(client.ptr(), "peer_disconnected");
	CHECK_EQ(send_text(host, 2, "goodbye"), OK);
	host->close();
	client->poll();
	SIGNAL_CHECK_FALSE("peer_disconnected");
	CHECK_EQ(client->get_connection_status(), MultiplayerPeer::CONNECTION_CONNECTED);
	CHECK_EQ(take_text(client), "goodbye");
	client->poll();
	SIGNAL_CHECK("peer_disconnected", once(1));
	CHECK_EQ(client->get_connection_status(), MultiplayerPeer::CONNECTION_DISCONNECTED);
	SIGNAL_UNWATCH(client.ptr(), "peer_disconnected");
}

TEST_CASE("[Photon] A room that does not open leaves the peer closed") {
	FakePhoton photon;
	const Ref<PhotonMultiplayerPeer> host = make_host("den", 1);
	poll_all({ host });
	const Ref<PhotonMultiplayerPeer> client = make_client("den");
	poll_all({ host, client });
	MUTE_ERROR_PRINTING;
	const Ref<PhotonMultiplayerPeer> same_name = make_host("den");
	const Ref<PhotonMultiplayerPeer> no_room = make_client("attic");
	const Ref<PhotonMultiplayerPeer> no_seat = make_client("den");
	poll_all({ same_name, no_room, no_seat });
	CHECK_EQ(same_name->get_connection_status(), MultiplayerPeer::CONNECTION_DISCONNECTED);
	CHECK_EQ(no_room->get_connection_status(), MultiplayerPeer::CONNECTION_DISCONNECTED);
	CHECK_EQ(no_seat->get_connection_status(), MultiplayerPeer::CONNECTION_DISCONNECTED);

	photon.connect_problem = "the App ID is wrong";
	const Ref<PhotonMultiplayerPeer> stranger = make_host("cellar");
	poll_all({ stranger });
	CHECK_EQ(stranger->get_connection_status(), MultiplayerPeer::CONNECTION_DISCONNECTED);
	photon.connect_problem = "";

	// The client stays in the room when its host goes, so somebody who joins now finds no host.
	host->close();
	const Ref<PhotonMultiplayerPeer> late = make_client("den");
	poll_all({ late });
	CHECK_EQ(late->get_connection_status(), MultiplayerPeer::CONNECTION_DISCONNECTED);
	UNMUTE_ERROR_PRINTING;
}

TEST_CASE("[Photon] A host that refuses new peers closes the room") {
	FakePhoton photon;
	const Ref<PhotonMultiplayerPeer> host = make_host("den");
	host->set_refuse_new_connections(true);
	poll_all({ host });
	CHECK_FALSE(photon.rooms["den"].open);
	host->set_refuse_new_connections(false);
	CHECK(photon.rooms["den"].open);

	// One client is already on the way in when the host stops taking peers.
	const Ref<PhotonMultiplayerPeer> client = make_client("den");
	poll_all({ client });
	host->set_refuse_new_connections(true);
	SIGNAL_WATCH(host.ptr(), "peer_connected");
	poll_all({ host, client });
	SIGNAL_CHECK_FALSE("peer_connected");
	CHECK_EQ(client->get_connection_status(), MultiplayerPeer::CONNECTION_DISCONNECTED);
	SIGNAL_UNWATCH(host.ptr(), "peer_connected");

	// The next room starts open.
	host->close();
	CHECK_EQ(host->create_room("attic"), OK);
	poll_all({ host });
	CHECK(photon.rooms["attic"].open);
}

TEST_CASE("[Photon] Everybody learns that the connection is gone") {
	FakePhoton photon;
	const Ref<PhotonMultiplayerPeer> host = make_host("den");
	poll_all({ host });
	const Ref<PhotonMultiplayerPeer> client = make_client("den");
	poll_all({ host, client });
	photon.cut_off();
	poll_all({ host, client });
	CHECK_EQ(host->get_connection_status(), MultiplayerPeer::CONNECTION_DISCONNECTED);
	CHECK_EQ(client->get_connection_status(), MultiplayerPeer::CONNECTION_DISCONNECTED);
}

} // namespace TestPhoton
