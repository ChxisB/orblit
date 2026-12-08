/**************************************************************************/
/*  test_failover_mesh.h                                                  */

#pragma once

#include "test_failover_script.h"

namespace TestFailoverMesh {

using TestFailoverScript::SLOT_TICKS;
using TestFailoverScript::SyncPeer;

constexpr int PEERS = 3;
constexpr int BASE_PORT = 48744;
constexpr int BASE_ID = 101;
// A crash gives no notice, so the survivors only see the packets stop.
constexpr int PUMP_LIMIT = 6000;
// The value of `ENetConnection.EVENT_CONNECT`.
constexpr int EVENT_CONNECT = 1;

// Three peers joined each to each other over real sockets, with no server in
// the middle. Seat 0 hosts, seat 1 shadows and seat 2 stands by. A peer that
// is not polled any more is a peer that crashed: its sockets stay open and
// nothing arrives from it.
struct Mesh {
	SyncPeer peers[PEERS];
	Ref<MultiplayerPeer> links[PEERS];
	bool alive[PEERS] = { true, true, true };

	static int get_id(int in_seat) { return BASE_ID + in_seat; }

	static Ref<RefCounted> make_connection() {
		return Object::cast_to<RefCounted>(ClassRegistry::instantiate("ENetConnection"));
	}

	static bool has_connected(const Ref<RefCounted> &in_connection) {
		const Array event = in_connection->call("service", 0);
		return int(event[0]) == EVENT_CONNECT;
	}

	// Joins two seats with a connection of their own. Each side keeps its end,
	// which it needs to add the other as a mesh peer.
	static bool join(int in_port_arg, Ref<RefCounted> &out_low, Ref<RefCounted> &out_high) {
		out_low = make_connection();
		out_high = make_connection();
		if (int(out_low->call("create_host_bound", "127.0.0.1", in_port_arg, 1)) != OK || int(out_high->call("create_host", 1)) != OK) {
			return false;
		}
		if (out_high->call("connect_to_host", "127.0.0.1", in_port_arg, 0).get_type() != Variant::OBJECT) {
			return false;
		}
		bool low_up = false;
		bool high_up = false;
		for (int i = 0; i < 400 && !(low_up && high_up); i++) {
			// Both sides keep running, because the server hears of the connection only from the client's next answer.
			const bool low_event = has_connected(out_low);
			const bool high_event = has_connected(out_high);
			low_up = low_up || low_event;
			high_up = high_up || high_event;
			OS::get_singleton()->delay_usec(2000);
		}
		return low_up && high_up;
	}

	// Opens the mesh, and gives whether every pair is joined.
	bool open() {
		Ref<RefCounted> hosts[PEERS][PEERS];
		int port = BASE_PORT;
		for (int low = 0; low < PEERS; low++) {
			for (int high = low + 1; high < PEERS; high++) {
				if (!join(port++, hosts[low][high], hosts[high][low])) {
					return false;
				}
			}
		}
		for (int seat = 0; seat < PEERS; seat++) {
			peers[seat].make(seat);
			links[seat] = Object::cast_to<MultiplayerPeer>(ClassRegistry::instantiate("ENetMultiplayerPeer"));
			if (int(links[seat]->call("create_mesh", get_id(seat))) != OK) {
				return false;
			}
			peers[seat].multiplayer->set_multiplayer_peer(links[seat]);
		}
		for (int seat = 0; seat < PEERS; seat++) {
			for (int other = 0; other < PEERS; other++) {
				if (other != seat && int(links[seat]->call("add_mesh_peer", get_id(other), hosts[seat][other])) != OK) {
					return false;
				}
			}
		}
		return true;
	}

	void begin() {
		PackedInt32Array players;
		for (int seat = 0; seat < PEERS; seat++) {
			players.push_back(get_id(seat));
		}
		for (int seat = 0; seat < PEERS; seat++) {
			peers[seat].begin(players);
		}
	}

	FailoverSync *get_sync(int in_seat) const { return peers[in_seat].sync; }

	// Steps every peer that is alive until `in_done`, or until the limit.
	bool pump(const std::function<bool()> &in_done) {
		for (int i = 0; i < PUMP_LIMIT && !in_done(); i++) {
			for (int seat = 0; seat < PEERS; seat++) {
				if (alive[seat]) {
					peers[seat].multiplayer->poll();
					peers[seat].tick();
				}
			}
			OS::get_singleton()->delay_usec(1000);
		}
		return in_done();
	}

	// Opens the mesh, starts the match and runs it until both followers hold a state.
	bool start_match() {
		if (!open()) {
			return false;
		}
		begin();
		return pump([&]() { return get_sync(1)->has_state() && get_sync(2)->has_state() && get_sync(2)->get_confirmed_tick() >= 60; });
	}

	void free_all() {
		for (int seat = 0; seat < PEERS; seat++) {
			peers[seat].free_all();
		}
	}
};

TEST_CASE("[FailoverSync][Mesh] The match passes to the shadow when the host goes silent") {
	const int objects_before = ObjectRegistry::get_object_count();
	{
		Mesh mesh;
		REQUIRE(mesh.start_match());
		CHECK_EQ(mesh.get_sync(0)->get_role(), FailoverSync::ROLE_HOST);
		CHECK_EQ(mesh.get_sync(1)->get_role(), FailoverSync::ROLE_SHADOW);
		CHECK_EQ(mesh.get_sync(2)->get_role(), FailoverSync::ROLE_STANDBY);
		CHECK_EQ(mesh.get_sync(2)->get_authority(), Mesh::get_id(0));
		CHECK_EQ(mesh.get_sync(1)->get_audit_tick(), -1);

		// The host crashes. Nothing says so. Its seat just goes quiet.
		const int64_t known_tick = mesh.get_sync(1)->get_confirmed_tick();
		const uint64_t silent_since = OS::get_singleton()->get_ticks_msec();
		mesh.alive[0] = false;
		REQUIRE(mesh.pump([&]() { return mesh.get_sync(1)->get_role() == FailoverSync::ROLE_HOST; }));
		const uint64_t waited = OS::get_singleton()->get_ticks_msec() - silent_since;
		CHECK_GE(waited, uint64_t(100));
		CHECK_LT(waited, uint64_t(1500));

		// The standby agrees, takes the place of the shadow, and the match carries on.
		REQUIRE(mesh.pump([&]() { return mesh.get_sync(2)->get_role() == FailoverSync::ROLE_SHADOW && mesh.get_sync(2)->get_confirmed_tick() > known_tick + 60; }));
		CHECK_EQ(mesh.get_sync(1)->get_epoch(), 1);
		CHECK_EQ(mesh.get_sync(2)->get_epoch(), 1);
		CHECK_EQ(mesh.get_sync(1)->get_authority(), Mesh::get_id(1));
		CHECK_EQ(mesh.get_sync(2)->get_authority(), Mesh::get_id(1));
		CHECK_EQ(mesh.peers[1].rules->authority_events, 1);
		CHECK_EQ(mesh.peers[2].rules->authority_events, 1);
		CHECK_EQ(mesh.peers[1].rules->last_epoch, 1);
		CHECK_GE(mesh.get_sync(1)->get_tick(), known_tick);
		CHECK_EQ(mesh.get_sync(1)->get_state(SLOT_TICKS), mesh.get_sync(1)->get_tick());
		CHECK_EQ(mesh.get_sync(2)->get_state(SLOT_TICKS), mesh.get_sync(2)->get_tick());
		CHECK_EQ(mesh.get_sync(2)->get_audit_tick(), -1);

		// The old host comes back and finds that the match moved on without it.
		mesh.alive[0] = true;
		REQUIRE(mesh.pump([&]() { return mesh.get_sync(0)->get_epoch() == 1 && mesh.get_sync(0)->get_role() != FailoverSync::ROLE_HOST; }));
		CHECK_EQ(mesh.get_sync(0)->get_authority(), Mesh::get_id(1));
		CHECK_EQ(mesh.get_sync(1)->get_role(), FailoverSync::ROLE_HOST);

		mesh.free_all();
	}
	CHECK_EQ(ObjectRegistry::get_object_count(), objects_before);
}

TEST_CASE("[FailoverSync][Mesh] The match passes to the standby when the host and the shadow go silent together") {
	const int objects_before = ObjectRegistry::get_object_count();
	{
		Mesh mesh;
		REQUIRE(mesh.start_match());
		const int64_t known_tick = mesh.get_sync(2)->get_confirmed_tick();
		const uint64_t silent_since = OS::get_singleton()->get_ticks_msec();
		mesh.alive[0] = false;
		mesh.alive[1] = false;

		REQUIRE(mesh.pump([&]() { return mesh.get_sync(2)->get_role() == FailoverSync::ROLE_HOST; }));
		const uint64_t waited = OS::get_singleton()->get_ticks_msec() - silent_since;
		// The standby is slower than the shadow, because it must be sure nobody else is left.
		CHECK_GE(waited, uint64_t(400));
		CHECK_LT(waited, uint64_t(4000));
		CHECK_GE(mesh.get_sync(2)->get_epoch(), 1);
		CHECK_EQ(mesh.get_sync(2)->get_authority(), Mesh::get_id(2));
		CHECK_EQ(mesh.peers[2].rules->authority_events, 1);

		const int64_t taken_at = mesh.get_sync(2)->get_tick();
		CHECK_GE(taken_at, known_tick);
		REQUIRE(mesh.pump([&]() { return mesh.get_sync(2)->get_tick() > taken_at + 30; }));
		CHECK_EQ(mesh.get_sync(2)->get_state(SLOT_TICKS), mesh.get_sync(2)->get_tick());
		CHECK_EQ(mesh.get_sync(2)->get_role(), FailoverSync::ROLE_HOST);

		mesh.free_all();
	}
	CHECK_EQ(ObjectRegistry::get_object_count(), objects_before);
}

} // namespace TestFailoverMesh
