/**************************************************************************/
/*  test_photon_session.h                                                 */

#pragma once

#include "fake_photon.h"

#include "tests/signal_watcher.h"
#include "tests/test_macros.h"

#include "modules/modules_enabled.gen.h"

#ifdef MODULE_NETWORK_SESSION_ENABLED

#include "modules/networking/network_session/network_session.h"

namespace TestPhoton {

NetworkSession *make_session() {
	NetworkSession *session = heap_new(NetworkSession);
	CHECK_EQ(session->set_transport("Photon"), OK);
	return session;
}

// Runs every session often enough to enter a room, say hello and share the lobby.
void poll_sessions(std::initializer_list<NetworkSession *> in_sessions) {
	for (int i = 0; i < 12; i++) {
		for (NetworkSession *session : in_sessions) {
			session->poll();
		}
	}
}

TEST_CASE("[Photon] The project puts its sessions on Photon") {
	FakePhoton photon;
	ProjectSettings *settings = ProjectSettings::get_singleton();
	const Variant old_transport = settings->get_setting("network/session/transport");
	settings->set_setting("network/session/transport", "Photon");
	NetworkSession *host = heap_new(NetworkSession);
	NetworkSession *client = heap_new(NetworkSession);
	settings->set_setting("network/session/transport", old_transport);
	CHECK(NetworkSession::get_transports().has("Photon"));

	REQUIRE_EQ(host->host_room("den", 4, "Ana"), OK);
	CHECK_EQ(host->get_state(), NetworkSession::STATE_CONNECTING);
	CHECK(host->is_host());
	CHECK(host->get_player_ids().is_empty());
	CHECK_EQ(host->set_ready(true), ERR_UNCONFIGURED);
	CHECK_EQ(host->start(), ERR_UNCONFIGURED);
	poll_sessions({ host });
	CHECK_EQ(host->get_state(), NetworkSession::STATE_LOBBY);
	CHECK_EQ(host->get_player_name(1), "Ana");

	REQUIRE_EQ(client->join_room("den", "Bo"), OK);
	poll_sessions({ host, client });
	CHECK_EQ(client->get_state(), NetworkSession::STATE_LOBBY);
	CHECK_FALSE(client->is_host());
	CHECK_EQ(client->get_player_ids(), Vector<int>({ 1, 2 }));
	CHECK_EQ(host->get_player_name(2), "Bo");

	CHECK_EQ(host->set_ready(true), OK);
	CHECK_EQ(client->set_ready(true), OK);
	poll_sessions({ host, client });
	CHECK_EQ(host->start(), OK);
	poll_sessions({ host, client });
	CHECK_EQ(client->get_state(), NetworkSession::STATE_PLAYING);
	heap_delete(client);
	heap_delete(host);
}

TEST_CASE("[Photon] A session without a room is told no") {
	FakePhoton photon;
	NetworkSession *session = make_session();
	CHECK_EQ(session->host(48611, 4, "Ana"), ERR_UNAVAILABLE);
	CHECK_EQ(session->join("127.0.0.1", 48611, "Ana"), ERR_UNAVAILABLE);
	CHECK_EQ(session->host_room("", 4, "Ana"), ERR_INVALID_PARAMETER);
	CHECK_EQ(session->host_room("den", 0, "Ana"), ERR_INVALID_PARAMETER);
	CHECK_EQ(session->host_room("den", NetworkLobby::MAX_PLAYERS + 1, "Ana"), ERR_INVALID_PARAMETER);
	CHECK_EQ(session->join_room("", "Ana"), ERR_INVALID_PARAMETER);
	CHECK_EQ(session->get_state(), NetworkSession::STATE_IDLE);
	CHECK_EQ(session->host_room("den", 4, "Ana"), OK);
	CHECK_EQ(session->host_room("den", 4, "Ana"), ERR_ALREADY_IN_USE);
	CHECK_EQ(session->join_room("den", "Ana"), ERR_ALREADY_IN_USE);
	heap_delete(session);
}

TEST_CASE("[Photon] A full match says so") {
	FakePhoton photon;
	NetworkSession *host = make_session();
	NetworkSession *late = make_session();
	SIGNAL_WATCH(late, "failed");
	REQUIRE_EQ(host->host_room("den", 1, "Ana"), OK);
	// The room is open after three polls, and the host hears of it on the fourth,
	// together with the hello of a player who came in between.
	host->poll();
	host->poll();
	host->poll();
	REQUIRE_EQ(late->join_room("den", "Bo"), OK);
	poll_sessions({ late });
	CHECK_EQ(host->get_state(), NetworkSession::STATE_CONNECTING);
	poll_sessions({ host, late });
	SIGNAL_CHECK("failed", once("The match is full."));
	CHECK_EQ(late->get_state(), NetworkSession::STATE_IDLE);
	CHECK_EQ(host->get_player_ids(), Vector<int>({ 1 }));
	SIGNAL_UNWATCH(late, "failed");
	heap_delete(late);
	heap_delete(host);
}

// As when the stage runs the multiplayer of a session, and the session itself is paused.
TEST_CASE("[Photon] A room can open before its session is polled") {
	FakePhoton photon;
	NetworkSession *host = make_session();
	NetworkSession *guest = make_session();
	NetworkSession *late = make_session();
	SIGNAL_WATCH(late, "failed");
	REQUIRE_EQ(host->host_room("den", 2, "Ana"), OK);
	for (int i = 0; i < 3; i++) {
		host->get_scene_multiplayer()->poll();
	}
	REQUIRE_EQ(guest->join_room("den", "Bo"), OK);
	poll_sessions({ guest });
	REQUIRE_EQ(late->join_room("den", "Cy"), OK);
	poll_sessions({ late });
	for (int i = 0; i < 12; i++) {
		host->get_scene_multiplayer()->poll();
		poll_sessions({ guest, late });
	}
	CHECK_EQ(host->get_state(), NetworkSession::STATE_LOBBY);
	CHECK_EQ(host->get_player_ids(), Vector<int>({ 1, 2 }));
	CHECK_EQ(guest->get_player_ids(), Vector<int>({ 1, 2 }));
	SIGNAL_CHECK("failed", once("The match is full."));
	SIGNAL_UNWATCH(late, "failed");
	heap_delete(late);
	heap_delete(guest);
	heap_delete(host);
}

TEST_CASE("[Photon] A session outlives a peer that is taken away") {
	FakePhoton photon;
	NetworkSession *host = make_session();
	REQUIRE_EQ(host->host_room("den", 4, "Ana"), OK);
	host->get_scene_multiplayer()->set_multiplayer_peer(Ref<MultiplayerPeer>());
	host->poll();
	host->leave();
	CHECK_EQ(host->get_state(), NetworkSession::STATE_IDLE);
	heap_delete(host);
}

TEST_CASE("[Photon] A session says why it ended") {
	FakePhoton photon;
	NetworkSession *host = make_session();
	NetworkSession *other = make_session();
	REQUIRE_EQ(host->host_room("den", 4, "Ana"), OK);
	poll_sessions({ host });
	SIGNAL_WATCH(host, "failed");
	SIGNAL_WATCH(other, "failed");

	MUTE_ERROR_PRINTING;
	REQUIRE_EQ(other->host_room("den", 4, "Bo"), OK);
	poll_sessions({ other });
	SIGNAL_CHECK("failed", once("Could not open the room."));
	CHECK_FALSE(other->is_host());
	REQUIRE_EQ(other->join_room("attic", "Bo"), OK);
	poll_sessions({ other });
	SIGNAL_CHECK("failed", once("Could not reach the host."));

	REQUIRE_EQ(other->join_room("den", "Bo"), OK);
	poll_sessions({ host, other });
	CHECK_EQ(other->get_state(), NetworkSession::STATE_LOBBY);
	photon.cut_off();
	poll_sessions({ host });
	SIGNAL_CHECK("failed", once("The connection to the room was lost."));
	UNMUTE_ERROR_PRINTING;
	poll_sessions({ other });
	SIGNAL_CHECK("failed", once("The host left the match."));
	CHECK_EQ(host->get_state(), NetworkSession::STATE_IDLE);
	CHECK_EQ(other->get_state(), NetworkSession::STATE_IDLE);

	SIGNAL_UNWATCH(host, "failed");
	SIGNAL_UNWATCH(other, "failed");
	heap_delete(other);
	heap_delete(host);
}

TEST_CASE("[Photon] A host can leave as its room opens") {
	FakePhoton photon;
	const int before = ObjectRegistry::get_object_count();
	NetworkSession *host = make_session();
	REQUIRE_EQ(host->host_room("den", 4, "Ana"), OK);
	host->connect("state_changed", Callable(host, "leave").unbind(1), Object::CONNECT_ONE_SHOT);
	poll_sessions({ host });
	CHECK_EQ(host->get_state(), NetworkSession::STATE_IDLE);
	CHECK(photon.rooms.is_empty());
	CHECK_EQ(host->host_room("den", 4, "Ana"), OK);
	heap_delete(host);
	CHECK_EQ(ObjectRegistry::get_object_count(), before);
}

} // namespace TestPhoton

#endif // MODULE_NETWORK_SESSION_ENABLED
