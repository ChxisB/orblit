/**************************************************************************/
/*  test_network_session.h                                                */

#pragma once

#include "../network_lobby.h"
#include "../network_session.h"
#include "../network_transport.h"

#include "core/config/project_settings.h"
#include "core/os/os.h"
#include "tests/signal_watcher.h"
#include "tests/test_macros.h"

namespace TestNetworkSession {

constexpr int PORT = 48611;

// `Array({ inner })` reads as a copy of `inner`, so one nested array needs this.
Array wrap(const Array &in_inner) {
	Array outer;
	outer.push_back(in_inner);
	return outer;
}

// Polls both sessions until `in_done` holds, for two seconds at most.
template <typename Done>
bool wait_until(NetworkSession *in_first, NetworkSession *in_second, Done in_done) {
	for (int i = 0; i < 400 && !in_done(); i++) {
		in_first->poll();
		in_second->poll();
		OS::get_singleton()->delay_usec(5000);
	}
	return in_done();
}

TEST_CASE("[NetworkLobby] A name is cleaned and cut") {
	CHECK_EQ(NetworkLobby::clean_name("  Ana  "), "Ana");
	CHECK_EQ(NetworkLobby::clean_name("A\nb"), "Ab");
	CHECK_EQ(NetworkLobby::clean_name(String("x").repeat(40)).length(), NetworkLobby::MAX_NAME_LENGTH);
	CHECK(NetworkLobby::clean_name(" \t\n ").is_empty());
}

TEST_CASE("[NetworkLobby] Players join, get ready and leave") {
	NetworkLobby lobby;
	CHECK_FALSE(lobby.can_start());
	CHECK_FALSE(lobby.can_add_player(0));
	CHECK_FALSE(lobby.can_add_player(-3));

	lobby.add_player(7, "Ana");
	lobby.add_player(3, "  ");
	lobby.add_player(7, "Twin");
	CHECK_EQ(lobby.get_player_count(), 2);
	CHECK_EQ(lobby.get_player(7).name, "Ana");
	CHECK_EQ(lobby.get_player(3).name, "Player 3");
	CHECK_EQ(lobby.get_ids(), Vector<int>({ 3, 7 }));

	CHECK_FALSE(lobby.can_start());
	lobby.set_ready(3, true);
	CHECK_FALSE(lobby.can_start());
	lobby.set_ready(7, true);
	CHECK(lobby.can_start());

	lobby.remove_player(3);
	CHECK_EQ(lobby.get_player_count(), 1);
	CHECK_FALSE(lobby.has_player(3));
}

TEST_CASE("[NetworkLobby] A started lobby is closed") {
	NetworkLobby lobby;
	lobby.add_player(1, "Ana");
	lobby.start();
	CHECK_FALSE(lobby.is_started());

	lobby.set_ready(1, true);
	lobby.start();
	CHECK(lobby.is_started());
	CHECK_FALSE(lobby.can_add_player(2));

	lobby.set_ready(1, false);
	CHECK(lobby.get_player(1).ready);
}

TEST_CASE("[NetworkLobby] The lobby is full at the limit") {
	NetworkLobby lobby;
	for (int id = 1; id <= NetworkLobby::MAX_PLAYERS; id++) {
		lobby.add_player(id, "p");
	}
	CHECK_EQ(lobby.get_player_count(), NetworkLobby::MAX_PLAYERS);
	CHECK_FALSE(lobby.can_add_player(NetworkLobby::MAX_PLAYERS + 1));
}

TEST_CASE("[NetworkLobby] A lobby survives the wire format") {
	NetworkLobby lobby;
	lobby.add_player(1, "Ana");
	lobby.add_player(9, "Bo");
	lobby.set_ready(9, true);

	NetworkLobby copy;
	REQUIRE(NetworkLobby::from_variant(lobby.to_variant(), copy));
	CHECK_EQ(copy.get_ids(), lobby.get_ids());
	CHECK_EQ(copy.get_player(9).name, "Bo");
	CHECK(copy.get_player(9).ready);
	CHECK_FALSE(copy.get_player(1).ready);
	CHECK_EQ(copy.to_variant(), lobby.to_variant());
}

TEST_CASE("[NetworkLobby] A lobby from the network is checked") {
	NetworkLobby target;
	target.add_player(5, "Keep");

	const auto reads = [&target](const Variant &in_value) {
		return NetworkLobby::from_variant(in_value, target);
	};
	const auto lobby_with = [](const Array &in_rows) {
		Dictionary data;
		data["players"] = in_rows;
		data["started"] = false;
		return Variant(data);
	};

	CHECK_FALSE(reads(Variant()));
	CHECK_FALSE(reads(Dictionary()));
	CHECK_FALSE(reads(lobby_with(wrap(Array({ 1, "Ana" })))));
	CHECK_FALSE(reads(lobby_with(wrap(Array({ "1", "Ana", false })))));
	CHECK_FALSE(reads(lobby_with(wrap(Array({ 0, "Ana", false })))));
	CHECK_FALSE(reads(lobby_with(wrap(Array({ 1, "", false })))));
	CHECK_FALSE(reads(lobby_with(wrap(Array({ 1, "  Ana", false })))));
	CHECK_FALSE(reads(lobby_with(Array({ Array({ 1, "Ana", false }), Array({ 1, "Bo", false }) }))));

	Array too_many;
	for (int id = 1; id <= NetworkLobby::MAX_PLAYERS + 1; id++) {
		too_many.push_back(Array({ id, "p", false }));
	}
	CHECK_FALSE(reads(lobby_with(too_many)));

	CHECK(target.has_player(5));
	CHECK(reads(lobby_with(wrap(Array({ 1, "Ana", true })))));
	CHECK_FALSE(target.has_player(5));
	CHECK(target.get_player(1).ready);
}

TEST_CASE("[NetworkLobby] Changes come in a fixed order") {
	NetworkLobby before;
	before.add_player(1, "Ana");
	before.add_player(2, "Bo");
	NetworkLobby after = before;
	after.remove_player(1);
	after.add_player(3, "Cy");
	after.set_ready(2, true);
	after.set_ready(3, true);

	const Vector<NetworkLobby::Change> changes = before.changes_to(after);
	REQUIRE_EQ(changes.size(), 3);
	CHECK_EQ(changes[0].kind, NetworkLobby::CHANGE_LEFT);
	CHECK_EQ(changes[0].id, 1);
	CHECK_EQ(changes[1].kind, NetworkLobby::CHANGE_JOINED);
	CHECK_EQ(changes[1].id, 3);
	CHECK_EQ(changes[2].kind, NetworkLobby::CHANGE_READY);
	CHECK_EQ(changes[2].id, 2);
	CHECK(before.changes_to(before).is_empty());
}

TEST_CASE("[NetworkSession] Transports are found by name") {
	CHECK_EQ(NetworkTransport::find_class("ENet"), StringName("ENetTransport"));
	CHECK_EQ(NetworkTransport::find_class("WebSocket"), StringName("WebSocketTransport"));
	CHECK_EQ(NetworkTransport::find_class("Photon"), StringName("PhotonTransport"));
	CHECK(NetworkTransport::find_class("").is_empty());
	CHECK(NetworkTransport::find_class("Nope").is_empty());
	// A class that is not a transport is not one by its name alone.
	CHECK(NetworkTransport::find_class("Network").is_empty());

	const Vector<String> names = NetworkSession::get_transports();
	CHECK(names.has("ENet"));
	CHECK(names.has("WebSocket"));
}

TEST_CASE("[NetworkSession] The project picks the first transport") {
	ProjectSettings *settings = ProjectSettings::get_singleton();
	const Variant old_transport = settings->get_setting("network/session/transport");
	const auto transport_of_new_session = [settings](const String &in_setting) {
		settings->set_setting("network/session/transport", in_setting);
		NetworkSession *session = heap_new(NetworkSession);
		const String transport = session->get_transport();
		heap_delete(session);
		return transport;
	};
	CHECK_EQ(transport_of_new_session("WebSocket"), "WebSocket");
	MUTE_ERROR_PRINTING;
	CHECK_EQ(transport_of_new_session("Nope"), "ENet");
	UNMUTE_ERROR_PRINTING;
	settings->set_setting("network/session/transport", old_transport);
}

TEST_CASE("[NetworkSession] Settings are checked") {
	NetworkSession *session = heap_new(NetworkSession);
	CHECK_EQ(session->get_state(), NetworkSession::STATE_IDLE);
	CHECK_EQ(session->get_transport(), "ENet");
	CHECK_EQ(session->set_transport("Nope"), ERR_INVALID_PARAMETER);
	CHECK_EQ(session->set_transport("WebSocket"), OK);
	CHECK_EQ(session->get_transport(), "WebSocket");
	CHECK_EQ(session->set_transport("ENet"), OK);

	CHECK_EQ(session->host(-1, 4, "Ana"), ERR_INVALID_PARAMETER);
	CHECK_EQ(session->host(PORT, 0, "Ana"), ERR_INVALID_PARAMETER);
	CHECK_EQ(session->host(PORT, NetworkLobby::MAX_PLAYERS + 1, "Ana"), ERR_INVALID_PARAMETER);
	CHECK_EQ(session->join("", PORT, "Ana"), ERR_INVALID_PARAMETER);
	CHECK_EQ(session->join("127.0.0.1", 0, "Ana"), ERR_INVALID_PARAMETER);
	CHECK_EQ(session->host_room("den", 4, "Ana"), ERR_UNAVAILABLE);
	CHECK_EQ(session->join_room("den", "Ana"), ERR_UNAVAILABLE);
	CHECK_EQ(session->set_ready(true), ERR_UNCONFIGURED);
	CHECK_EQ(session->start(), ERR_UNAUTHORIZED);
	CHECK_EQ(session->get_local_id(), 0);
	CHECK_EQ(session->get_state(), NetworkSession::STATE_IDLE);

	CHECK_EQ(session->host(PORT, 4, "Ana"), OK);
	CHECK_EQ(session->host(PORT, 4, "Ana"), ERR_ALREADY_IN_USE);
	CHECK_EQ(session->set_transport("WebSocket"), ERR_ALREADY_IN_USE);
	CHECK_EQ(session->set_dedicated(true), ERR_ALREADY_IN_USE);
	session->leave();
	CHECK_EQ(session->get_state(), NetworkSession::STATE_IDLE);
	heap_delete(session);
}

TEST_CASE("[NetworkSession] The host has its place by the time the lobby is announced") {
	NetworkSession *session = heap_new(NetworkSession);
	// A lobby screen may ready up as soon as it hears the state has changed.
	session->connect("state_changed", Callable(session, "set_ready").bind(true).unbind(1), Object::CONNECT_ONE_SHOT);
	CHECK_EQ(session->host(PORT, 4, "Ana"), OK);
	CHECK(session->is_player_ready(1));
	heap_delete(session);
}

TEST_CASE("[NetworkSession] A match runs from the lobby to the start") {
	NetworkSession *host = heap_new(NetworkSession);
	NetworkSession *client = heap_new(NetworkSession);
	SIGNAL_WATCH(host, "player_joined");
	SIGNAL_WATCH(host, "player_ready_changed");
	SIGNAL_WATCH(host, "match_started");
	SIGNAL_WATCH(host, "player_left");

	REQUIRE_EQ(host->host(PORT, 4, "Ana"), OK);
	CHECK_EQ(host->get_state(), NetworkSession::STATE_LOBBY);
	CHECK(host->is_host());
	CHECK_EQ(host->get_player_ids(), Vector<int>({ 1 }));
	SIGNAL_CHECK("player_joined", wrap(Array({ 1, "Ana" })));

	REQUIRE_EQ(client->join("127.0.0.1", PORT, "Bo"), OK);
	CHECK_EQ(client->get_state(), NetworkSession::STATE_CONNECTING);
	REQUIRE(wait_until(host, client, [&]() { return client->get_state() == NetworkSession::STATE_LOBBY; }));
	const int client_id = client->get_local_id();
	CHECK_FALSE(client->is_host());
	CHECK_EQ(client->get_player_ids(), Vector<int>({ 1, client_id }));
	CHECK_EQ(client->get_player_name(1), "Ana");
	CHECK_EQ(client->get_player_name(client_id), "Bo");
	SIGNAL_CHECK("player_joined", wrap(Array({ client_id, "Bo" })));

	CHECK_EQ(host->start(), ERR_BUSY);
	CHECK_EQ(host->set_ready(true), OK);
	CHECK_EQ(client->set_ready(true), OK);
	REQUIRE(wait_until(host, client, [&]() { return host->is_player_ready(client_id) && client->is_player_ready(1); }));
	SIGNAL_CHECK("player_ready_changed", Array({ Array({ 1, true }), Array({ client_id, true }) }));
	CHECK_EQ(client->start(), ERR_UNAUTHORIZED);

	CHECK_EQ(host->start(), OK);
	REQUIRE(wait_until(host, client, [&]() { return client->get_state() == NetworkSession::STATE_PLAYING; }));
	CHECK_EQ(host->get_state(), NetworkSession::STATE_PLAYING);
	SIGNAL_CHECK("match_started", wrap(Array()));
	CHECK_EQ(host->start(), ERR_UNCONFIGURED);

	client->leave();
	CHECK_EQ(client->get_state(), NetworkSession::STATE_IDLE);
	REQUIRE(wait_until(host, client, [&]() { return host->get_player_ids().size() == 1; }));
	SIGNAL_CHECK("player_left", wrap(Array({ client_id })));

	SIGNAL_UNWATCH(host, "player_joined");
	SIGNAL_UNWATCH(host, "player_ready_changed");
	SIGNAL_UNWATCH(host, "match_started");
	SIGNAL_UNWATCH(host, "player_left");
	heap_delete(client);
	heap_delete(host);
}

TEST_CASE("[NetworkSession] A full or started match refuses a new peer") {
	NetworkSession *host = heap_new(NetworkSession);
	NetworkSession *first = heap_new(NetworkSession);
	NetworkSession *late = heap_new(NetworkSession);
	SIGNAL_WATCH(late, "failed");

	REQUIRE_EQ(host->host(PORT, 2, "Ana"), OK);
	REQUIRE_EQ(first->join("127.0.0.1", PORT, "Bo"), OK);
	REQUIRE(wait_until(host, first, [&]() { return first->get_state() == NetworkSession::STATE_LOBBY; }));

	REQUIRE_EQ(late->join("127.0.0.1", PORT, "Cy"), OK);
	REQUIRE(wait_until(host, late, [&]() { return late->get_state() == NetworkSession::STATE_IDLE; }));
	SIGNAL_CHECK("failed", wrap(Array({ "The match is full." })));
	CHECK_EQ(host->get_player_ids().size(), 2);

	CHECK_EQ(host->set_ready(true), OK);
	CHECK_EQ(first->set_ready(true), OK);
	REQUIRE(wait_until(host, first, [&]() { return host->is_player_ready(first->get_local_id()); }));
	REQUIRE_EQ(host->start(), OK);

	heap_delete(first);
	REQUIRE(wait_until(host, late, [&]() { return host->get_player_ids().size() == 1; }));
	REQUIRE_EQ(late->join("127.0.0.1", PORT, "Cy"), OK);
	REQUIRE(wait_until(host, late, [&]() { return late->get_state() == NetworkSession::STATE_IDLE; }));
	SIGNAL_CHECK("failed", wrap(Array({ "The match has already started." })));

	SIGNAL_UNWATCH(late, "failed");
	heap_delete(late);
	heap_delete(host);
}

TEST_CASE("[NetworkSession] A dedicated host takes no place") {
	NetworkSession *host = heap_new(NetworkSession);
	NetworkSession *client = heap_new(NetworkSession);
	REQUIRE_EQ(host->set_dedicated(true), OK);
	CHECK(host->is_dedicated());
	REQUIRE_EQ(host->host(PORT, 4, "ignored"), OK);
	CHECK(host->get_player_ids().is_empty());
	CHECK_EQ(host->set_ready(true), ERR_UNAUTHORIZED);
	CHECK_EQ(host->start(), ERR_BUSY);

	REQUIRE_EQ(client->join("127.0.0.1", PORT, ""), OK);
	REQUIRE(wait_until(host, client, [&]() { return client->get_state() == NetworkSession::STATE_LOBBY; }));
	const int client_id = client->get_local_id();
	CHECK_EQ(host->get_player_ids(), Vector<int>({ client_id }));
	CHECK_EQ(host->get_player_name(client_id), vformat("Player %d", client_id));

	CHECK_EQ(client->set_ready(true), OK);
	REQUIRE(wait_until(host, client, [&]() { return host->is_player_ready(client_id); }));
	CHECK_EQ(host->start(), OK);
	REQUIRE(wait_until(host, client, [&]() { return client->get_state() == NetworkSession::STATE_PLAYING; }));

	heap_delete(client);
	heap_delete(host);
}

TEST_CASE("[NetworkSession] A client learns that the host left") {
	NetworkSession *host = heap_new(NetworkSession);
	NetworkSession *client = heap_new(NetworkSession);
	SIGNAL_WATCH(client, "failed");
	REQUIRE_EQ(host->host(PORT, 4, "Ana"), OK);
	REQUIRE_EQ(client->join("127.0.0.1", PORT, "Bo"), OK);
	REQUIRE(wait_until(host, client, [&]() { return client->get_state() == NetworkSession::STATE_LOBBY; }));

	host->leave();
	REQUIRE(wait_until(host, client, [&]() { return client->get_state() == NetworkSession::STATE_IDLE; }));
	SIGNAL_CHECK("failed", wrap(Array({ "The host left the match." })));
	CHECK(client->get_player_ids().is_empty());

	SIGNAL_UNWATCH(client, "failed");
	heap_delete(client);
	heap_delete(host);
}

TEST_CASE("[NetworkSession] A host can leave when a player joins or leaves") {
	NetworkSession *host = heap_new(NetworkSession);
	NetworkSession *client = heap_new(NetworkSession);
	REQUIRE_EQ(host->host(PORT, 4, "Ana"), OK);
	host->connect("player_joined", Callable(host, "leave").unbind(2), Object::CONNECT_ONE_SHOT);
	REQUIRE_EQ(client->join("127.0.0.1", PORT, "Bo"), OK);
	REQUIRE(wait_until(host, client, [&]() { return host->get_state() == NetworkSession::STATE_IDLE; }));
	client->leave();

	REQUIRE_EQ(host->host(PORT, 4, "Ana"), OK);
	REQUIRE_EQ(client->join("127.0.0.1", PORT, "Bo"), OK);
	REQUIRE(wait_until(host, client, [&]() { return client->get_state() == NetworkSession::STATE_LOBBY; }));
	host->connect("player_left", Callable(host, "leave").unbind(1), Object::CONNECT_ONE_SHOT);
	client->leave();
	REQUIRE(wait_until(host, client, [&]() { return host->get_state() == NetworkSession::STATE_IDLE; }));
	CHECK(host->get_player_ids().is_empty());

	heap_delete(client);
	heap_delete(host);
}

TEST_CASE("[NetworkSession] Hosting and leaving again leaks nothing") {
	const int before = ObjectRegistry::get_object_count();
	for (int round = 0; round < 3; round++) {
		NetworkSession *host = heap_new(NetworkSession);
		NetworkSession *client = heap_new(NetworkSession);
		REQUIRE_EQ(host->host(PORT, 4, "Ana"), OK);
		REQUIRE_EQ(client->join("127.0.0.1", PORT, "Bo"), OK);
		REQUIRE(wait_until(host, client, [&]() { return client->get_state() == NetworkSession::STATE_LOBBY; }));
		client->leave();
		host->leave();
		heap_delete(client);
		heap_delete(host);
	}
	CHECK_EQ(ObjectRegistry::get_object_count(), before);
}

} // namespace TestNetworkSession
