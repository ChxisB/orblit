/**************************************************************************/
/*  test_failover_script.h                                                */

#pragma once

#include "../failover_sync.h"

#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "core/os/os.h"
#include "tests/test_macros.h"

#include <functional>

namespace TestFailoverScript {

constexpr int SLOTS = 4;
constexpr int SLOT_TICKS = 0;
constexpr int SLOT_SUM = 1;
constexpr int PORT = 48733;

// Plays a game on a `FailoverSync` the way a script would, through its methods and signals.
class SyncRules final : public Object {
	ORBLIT_CLASS(SyncRules, Object);

	FailoverSync *sync;
	int local_player;

public:
	int role_events = 0;
	int last_role = -1;
	int authority_events = 0;
	int last_authority = 0;
	int last_epoch = -1;
	int64_t stop_at = -1;
	int64_t read_after_stop = -1;

	SyncRules(FailoverSync *in_sync, int in_local_player) :
			sync(in_sync), local_player(in_local_player) {}

	void give_input() { sync->set_local_input(1 + local_player + sync->get_tick() % 3); }

	// Counts the ticks, and adds what each player pressed.
	void step(int64_t in_tick) {
		sync->set_state(SLOT_TICKS, sync->get_state(SLOT_TICKS) + 1);
		const int player_count = sync->get_players().size();
		for (int player = 0; player < player_count; player++) {
			sync->set_state(SLOT_SUM, sync->get_state(SLOT_SUM) + sync->get_input(player) * (in_tick + 1));
		}
		if (in_tick == stop_at) {
			sync->stop();
			// The session is still running this step, so the state stays readable until it returns.
			read_after_stop = sync->get_state(SLOT_TICKS);
		}
	}

	void on_role_changed(int in_role) {
		role_events++;
		last_role = in_role;
	}

	void on_authority_changed(int in_peer, int in_epoch_arg) {
		authority_events++;
		last_authority = in_peer;
		last_epoch = in_epoch_arg;
	}
};

// Joins a sync to a multiplayer, and the rules to the sync.
struct SyncPeer {
	Ref<SceneMultiplayer> multiplayer;
	FailoverSync *sync = nullptr;
	SyncRules *rules = nullptr;

	void make(int in_local_player) {
		multiplayer.instantiate();
		multiplayer->set_root_path(EntityPath("/root"));
		sync = heap_new(FailoverSync);
		rules = heap_new(SyncRules(sync, in_local_player));
		sync->connect("input_requested", member_callable(rules, &SyncRules::give_input));
		sync->connect("step_requested", member_callable(rules, &SyncRules::step));
		sync->connect("role_changed", member_callable(rules, &SyncRules::on_role_changed));
		sync->connect("authority_changed", member_callable(rules, &SyncRules::on_authority_changed));
	}

	void begin(const PackedInt32Array &in_players) {
		sync->use_multiplayer(multiplayer);
		sync->set_players(in_players);
		sync->set_slot_count(SLOTS);
		REQUIRE_EQ(sync->start(), OK);
	}

	void tick() { sync->notification(Entity::NOTIFICATION_INTERNAL_STEP); }

	void free_all() {
		sync->stop();
		multiplayer->set_multiplayer_peer(Ref<MultiplayerPeer>());
		heap_delete(rules);
		heap_delete(sync);
	}
};

TEST_CASE("[FailoverSync][Stage] Settings are checked before a start") {
	Ref<SceneMultiplayer> multiplayer;
	multiplayer.instantiate();
	multiplayer->set_root_path(EntityPath("/root"));
	FailoverSync *sync = heap_new(FailoverSync);

	CHECK_FALSE(sync->is_running());
	CHECK_EQ(sync->get_slot_count(), 64);
	CHECK_EQ(sync->get_role(), FailoverSync::ROLE_PLAYER);
	CHECK_EQ(sync->get_authority(), 0);
	CHECK_EQ(sync->get_epoch(), 0);
	CHECK_EQ(sync->get_tick(), 0);
	CHECK_EQ(sync->get_confirmed_tick(), -1);
	CHECK_EQ(sync->get_audit_tick(), -1);
	CHECK_EQ(sync->get_audit_slot(), -1);
	CHECK_FALSE(sync->has_state());
	CHECK_FALSE(sync->is_cut_off());

	MUTE_ERROR_PRINTING;
	CHECK_EQ(sync->hand_off(), ERR_UNCONFIGURED);
	CHECK_EQ(sync->start(), ERR_UNCONFIGURED);
	sync->use_multiplayer(multiplayer);
	// This peer, number 1, is not in the player list yet.
	CHECK_EQ(sync->start(), ERR_UNCONFIGURED);
	sync->set_players(PackedInt32Array({ 1 }));
	CHECK_EQ(sync->start(), ERR_INVALID_PARAMETER);
	sync->set_players(PackedInt32Array({ 1, 1 }));
	CHECK_EQ(sync->start(), ERR_INVALID_PARAMETER);
	sync->set_players(PackedInt32Array({ 1, 0 }));
	CHECK_EQ(sync->start(), ERR_INVALID_PARAMETER);
	sync->set_players(PackedInt32Array({ 1, 2 }));
	sync->set_slot_count(0);
	CHECK_EQ(sync->start(), ERR_INVALID_PARAMETER);
	sync->set_slot_count(8193);
	CHECK_EQ(sync->start(), ERR_INVALID_PARAMETER);
	UNMUTE_ERROR_PRINTING;

	heap_delete(sync);
}

TEST_CASE("[FailoverSync][Stage] A host with nobody to hear plays on and guards its state and settings") {
	SyncPeer host;
	host.make(0);
	// Peer 2 never connects, so the host sends to nobody and steps alone.
	host.begin(PackedInt32Array({ 1, 2 }));
	CHECK(host.sync->is_running());
	CHECK_EQ(host.sync->get_role(), FailoverSync::ROLE_HOST);
	CHECK_EQ(host.sync->get_authority(), 1);
	CHECK(host.sync->has_state());

	host.sync->set_state(SLOT_SUM, 7);
	CHECK_EQ(host.sync->get_state(SLOT_SUM), 7);
	for (int i = 0; i < 30; i++) {
		host.tick();
	}
	CHECK_EQ(host.sync->get_tick(), 30);
	CHECK_EQ(host.sync->get_state(SLOT_TICKS), 30);
	CHECK_EQ(host.sync->get_confirmed_tick(), 30);
	CHECK_FALSE(host.sync->is_cut_off());

	// Once the first tick has run, the state changes only inside a step.
	const int64_t sum = host.sync->get_state(SLOT_SUM);
	MUTE_ERROR_PRINTING;
	host.sync->set_state(SLOT_SUM, 1);
	CHECK_EQ(host.sync->get_input(0), 0);
	CHECK_EQ(host.sync->get_state(SLOTS), 0);
	CHECK_EQ(host.sync->start(), ERR_ALREADY_IN_USE);
	host.sync->set_players(PackedInt32Array({ 1, 2, 3 }));
	host.sync->set_slot_count(8);
	host.sync->use_multiplayer(Ref<SceneMultiplayer>());
	UNMUTE_ERROR_PRINTING;
	CHECK_EQ(host.sync->get_state(SLOT_SUM), sum);
	CHECK_EQ(host.sync->get_players(), PackedInt32Array({ 1, 2 }));
	CHECK_EQ(host.sync->get_slot_count(), SLOTS);

	host.sync->stop();
	CHECK_FALSE(host.sync->is_running());
	CHECK_EQ(host.sync->get_tick(), 0);
	host.free_all();
}

TEST_CASE("[FailoverSync][Stage] A step handler may stop the sync, and it stops when the step is over") {
	SyncPeer host;
	host.make(0);
	host.rules->stop_at = 4;
	host.begin(PackedInt32Array({ 1, 2 }));
	for (int i = 0; i < 10; i++) {
		host.tick();
	}
	CHECK_EQ(host.rules->read_after_stop, 5);
	CHECK_FALSE(host.sync->is_running());
	CHECK_EQ(host.sync->get_tick(), 0);

	// It can start again after that.
	host.rules->stop_at = -1;
	host.begin(PackedInt32Array({ 1, 2 }));
	host.tick();
	CHECK_EQ(host.sync->get_tick(), 1);
	host.free_all();
}

TEST_CASE("[FailoverSync][Stage] The match passes to the shadow over a real connection") {
	const int objects_before = ObjectRegistry::get_object_count();
	{
		SyncPeer host;
		SyncPeer guest;
		host.make(0);
		guest.make(1);

		Ref<MultiplayerPeer> host_peer = Object::cast_to<MultiplayerPeer>(ClassRegistry::instantiate("ENetMultiplayerPeer"));
		Ref<MultiplayerPeer> guest_peer = Object::cast_to<MultiplayerPeer>(ClassRegistry::instantiate("ENetMultiplayerPeer"));
		REQUIRE_EQ(int(host_peer->call("create_server", PORT, 2)), OK);
		REQUIRE_EQ(int(guest_peer->call("create_client", "127.0.0.1", PORT)), OK);
		host.multiplayer->set_multiplayer_peer(host_peer);
		guest.multiplayer->set_multiplayer_peer(guest_peer);

		bool connected = false;
		for (int i = 0; i < 400 && !connected; i++) {
			host.multiplayer->poll();
			guest.multiplayer->poll();
			connected = guest_peer->get_connection_status() == MultiplayerPeer::CONNECTION_CONNECTED && host.multiplayer->get_peer_ids().size() == 1;
			OS::get_singleton()->delay_usec(5000);
		}
		REQUIRE(connected);

		const int guest_id = guest.multiplayer->get_unique_id();
		const PackedInt32Array players({ 1, guest_id });
		host.begin(players);
		guest.begin(players);

		const auto pump = [&](int in_most, const std::function<bool()> &in_done) {
			for (int i = 0; i < in_most && !in_done(); i++) {
				host.multiplayer->poll();
				guest.multiplayer->poll();
				host.tick();
				guest.tick();
				OS::get_singleton()->delay_usec(1000);
			}
			return in_done();
		};

		REQUIRE(pump(3000, [&]() { return guest.sync->has_state() && guest.sync->get_confirmed_tick() >= 60; }));
		CHECK_EQ(host.sync->get_role(), FailoverSync::ROLE_HOST);
		CHECK_EQ(guest.sync->get_role(), FailoverSync::ROLE_SHADOW);
		CHECK_EQ(guest.sync->get_authority(), 1);
		CHECK_EQ(guest.sync->get_epoch(), 0);
		CHECK_EQ(guest.sync->get_audit_tick(), -1);

		const int64_t handed_at = host.sync->get_tick();
		CHECK_EQ(host.sync->hand_off(), OK);
		CHECK_EQ(host.sync->get_role(), FailoverSync::ROLE_SHADOW);
		CHECK_EQ(host.rules->role_events, 1);
		CHECK_EQ(host.rules->last_role, int(FailoverSync::ROLE_SHADOW));
		CHECK_EQ(host.sync->hand_off(), ERR_UNAVAILABLE);

		REQUIRE(pump(3000, [&]() { return guest.sync->get_role() == FailoverSync::ROLE_HOST && host.sync->get_confirmed_tick() > handed_at + 30; }));
		CHECK_EQ(guest.sync->get_epoch(), 1);
		CHECK_EQ(host.sync->get_epoch(), 1);
		CHECK_EQ(guest.sync->get_authority(), guest_id);
		CHECK_EQ(host.sync->get_authority(), guest_id);
		CHECK_EQ(guest.rules->authority_events, 1);
		CHECK_EQ(guest.rules->last_authority, guest_id);
		CHECK_EQ(guest.rules->last_epoch, 1);
		CHECK_EQ(host.rules->authority_events, 1);
		CHECK_EQ(host.rules->last_authority, guest_id);
		CHECK_EQ(guest.rules->role_events, 1);
		CHECK_EQ(guest.rules->last_role, int(FailoverSync::ROLE_HOST));

		// The match went on from where it was. It did not start again.
		CHECK_GE(guest.sync->get_tick(), handed_at);
		CHECK_EQ(guest.sync->get_state(SLOT_TICKS), guest.sync->get_tick());
		CHECK_EQ(host.sync->get_state(SLOT_TICKS), host.sync->get_tick());
		CHECK_EQ(host.sync->get_audit_tick(), -1);
		CHECK_EQ(guest.sync->get_audit_tick(), -1);

		host.free_all();
		guest.free_all();
	}
	CHECK_EQ(ObjectRegistry::get_object_count(), objects_before);
}

} // namespace TestFailoverScript
