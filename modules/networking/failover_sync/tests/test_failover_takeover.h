/**************************************************************************/
/*  test_failover_takeover.h                                              */

#pragma once

#include "../failover_session.h"
#include "test_failover_game.h"
#include "test_failover_harness.h"
#include "test_failover_session.h"

#include "tests/test_macros.h"

namespace TestFailoverTakeover {

using TestFailoverGame::SLOT_SUM;
using TestFailoverHarness::link_of;
using TestFailoverHarness::Match;
using TestFailoverSession::give;
using TestFailoverSession::state_bytes;

using Role = FailoverSession::Role;

// Frames of 16 ms. The match settles in the first second.
constexpr int SETTLE_FRAMES = 120;

FailoverWriter bare_bytes(FailoverMessageType in_type_arg, int in_sender, int in_epoch_arg) {
	FailoverWriter writer;
	FailoverHeader header;
	header.type = in_type_arg;
	header.sender = in_sender;
	header.epoch = in_epoch_arg;
	header.authority = in_sender;
	FailoverWire::write_header(writer, header);
	return writer;
}

// A state packet from a seat that claims `in_epoch_arg`, with nothing in it but a tick.
FailoverWriter claim_bytes(int in_sender, int in_epoch_arg) {
	FailoverStatePacket packet;
	packet.tick = 500;
	return state_bytes(in_sender, in_epoch_arg, packet);
}

FailoverWriter roster_bytes(int in_sender, int in_epoch_arg, const FailoverRoster &in_roster) {
	FailoverWriter writer = bare_bytes(FailoverMessageType::ROSTER, in_sender, in_epoch_arg);
	FailoverWire::write_roster(writer, in_roster);
	return writer;
}

TEST_CASE("[Failover][Takeover] The shadow takes over a crashed host and the standby follows it") {
	for (const int latency : { 0, 80 }) {
		Match match(4, link_of(latency));
		match.run(SETTLE_FRAMES);
		match.crash(0);
		const int64_t crashed_at = match.now_ms;
		int frames = 0;
		while (match.get(1).get_role() != Role::HOST && frames < 120) {
			match.step_frame();
			frames++;
		}
		CHECK(match.get(1).get_role() == Role::HOST);
		// Detection is 170 ms of silence, plus a vote that is at most one report old.
		CHECK(match.now_ms - crashed_at <= 400 + latency);
		match.run(120);
		for (int seat = 2; seat < 4; seat++) {
			CHECK(match.get(seat).get_authority() == 1);
			CHECK(match.get(seat).get_epoch() == 1);
			CHECK(match.get(seat).get_counters().syncs == 1);
			CHECK(match.matches_host(seat));
		}
		CHECK(match.get(2).get_role() == Role::SHADOW);
		CHECK(match.get(1).get_counters().takeovers == 1);
		CHECK(match.get(2).get_counters().takeovers == 0);
		CHECK(match.get(1).get_roster().get_seat(1) == 2);
	}
}

TEST_CASE("[Failover][Takeover] The new host does not run the match again from a reload") {
	Match match(3);
	match.run(SETTLE_FRAMES);
	const int64_t tick_before = match.get(1).get_tick();
	match.crash(0);
	int64_t most_steps = 0;
	for (int i = 0; i < 60; i++) {
		const int64_t before = match.get_game(1).steps;
		match.step_frame();
		most_steps = MAX(most_steps, match.get_game(1).steps - before);
	}
	CHECK(match.get(1).get_role() == Role::HOST);
	// The tick never went back by more than the age of the newest state it got.
	CHECK(match.get(1).get_tick() > tick_before);
	CHECK(match.get(1).get_counters().syncs == 1);
	// Catching up is bounded, so one frame never stalls on a long replay.
	CHECK(most_steps <= FailoverConfig::MAX_RESIM + 2);
}

TEST_CASE("[Failover][Takeover] A silent shadow is not enough, the players must agree") {
	Match match(3);
	match.run(SETTLE_FRAMES);
	// Seat 1 hears nothing from the host, but seat 2 hears all of it.
	match.block(0, 1);
	match.run(120);
	CHECK(match.get(0).get_role() == Role::HOST);
	CHECK(match.get(1).get_role() == Role::SHADOW);
	CHECK(match.get(1).get_counters().takeovers == 0);
	CHECK(match.get(1).get_epoch() == 0);
}

TEST_CASE("[Failover][Takeover] A host that two players cannot hear is replaced") {
	Match match(4);
	match.run(SETTLE_FRAMES);
	match.block(0, 1);
	match.block(0, 2);
	match.block(0, 3);
	match.run(120);
	CHECK(match.get(1).get_role() == Role::HOST);
	CHECK(match.get(1).get_epoch() == 1);
}

TEST_CASE("[Failover][Takeover] A host that has lost every player stops sending before the shadow acts") {
	Match match(4);
	match.run(SETTLE_FRAMES);
	match.block(1, 0);
	match.block(2, 0);
	match.block(3, 0);
	const int before = match.sent[0];
	match.run(60);
	// The host stopped sending states, so a takeover is not a split.
	const int sent_after = match.sent[0] - before;
	CHECK(sent_after < 60 * 3);
	CHECK(match.get(0).is_cut_off(match.now_ms));
}

TEST_CASE("[Failover][Takeover] The standby takes over when the host and the shadow crash together") {
	for (const int gap_frames : { 0, 5 }) {
		Match match(4);
		match.run(SETTLE_FRAMES);
		match.crash(0);
		match.run(gap_frames);
		match.crash(1);
		const int64_t crashed_at = match.now_ms;
		int frames = 0;
		while (match.get(2).get_role() != Role::HOST && frames < 200) {
			match.step_frame();
			frames++;
		}
		CHECK(match.get(2).get_role() == Role::HOST);
		CHECK(match.get(2).get_epoch() == 1);
		// The slow path waits 500 ms, less a frame or two for when the last packet came.
		CHECK(match.now_ms - crashed_at >= 500 - 32);
		CHECK(match.now_ms - crashed_at <= 900);
		match.run(120);
		CHECK(match.get(3).get_authority() == 2);
		CHECK(match.matches_host(3));
	}
}

TEST_CASE("[Failover][Takeover] With three seats the standby takes over on its own silence") {
	// No player is left to ask, because the standby is the only one.
	Match match(3);
	match.run(SETTLE_FRAMES);
	match.crash(0);
	match.crash(1);
	const int64_t crashed_at = match.now_ms;
	int frames = 0;
	while (match.get(2).get_role() != Role::HOST && frames < 200) {
		match.step_frame();
		frames++;
	}
	CHECK(match.get(2).get_role() == Role::HOST);
	CHECK(match.get(2).get_epoch() == 1);
	CHECK(match.now_ms - crashed_at >= 500 - 32);
	CHECK(match.now_ms - crashed_at <= 900);
}

TEST_CASE("[Failover][Takeover] A hand-off gives the match to the shadow at once") {
	Match match(3);
	match.run(SETTLE_FRAMES);
	CHECK(match.get(0).hand_off() == OK);
	CHECK(match.get(0).get_role() != Role::HOST);
	match.run(30);
	CHECK(match.get(1).get_role() == Role::HOST);
	CHECK(match.get(1).get_epoch() == 1);
	CHECK(match.get(0).get_authority() == 1);
	CHECK(match.get(2).get_authority() == 1);
	CHECK(match.matches_host(0));
	CHECK(match.matches_host(2));
	// A peer that is not the host cannot give the match away.
	CHECK(match.get(2).hand_off() == ERR_UNAVAILABLE);
}

TEST_CASE("[Failover][Takeover] With two seats the shadow takes over on its own silence") {
	Match match(2);
	match.run(SETTLE_FRAMES);
	match.crash(0);
	match.run(200);
	CHECK(match.get(1).get_role() == Role::HOST);
	CHECK(match.get(1).get_epoch() == 1);
}

TEST_CASE("[Failover][Takeover] A host that cheats is caught by the shadow, tick by tick") {
	Match match(3, link_of(0));
	match.get_game(0).cheat_tick = 100;
	match.run(SETTLE_FRAMES + 60);
	const FailoverAudit &audit = match.get(1).get_audit();
	CHECK(audit.get_count() >= 1);
	CHECK(audit.get_first().tick == 101);
	CHECK(audit.get_first().slot == 3 + SLOT_SUM);
	// The standby does not check. Only the shadow does.
	CHECK(match.get(2).get_audit().get_count() == 0);
}

TEST_CASE("[Failover][Takeover] An honest host is never accused") {
	Match match(3, link_of(80, 10, 3));
	match.run(3000);
	CHECK(match.get(1).get_audit().get_count() == 0);
}

TEST_CASE("[Failover][Takeover] A claim from a seat that was not due is not believed") {
	Match match(4);
	match.run(SETTLE_FRAMES);
	FailoverStatePacket packet;
	packet.tick = 500;
	FailoverWriter bytes;
	FailoverHeader header;
	header.type = FailoverMessageType::STATE;
	header.sender = 3;
	header.epoch = 1;
	header.authority = 3;
	FailoverWire::write_header(bytes, header);
	FailoverWire::write_state(bytes, packet);
	// Seat 3 is neither the shadow nor the standby, and the host is not silent.
	match.get(2).receive(3, bytes.get_data(), bytes.get_size(), match.now_ms);
	CHECK(match.get(2).get_authority() == 0);
	CHECK(match.get(2).get_counters().forged == 1);
}

TEST_CASE("[Failover][Takeover] A host that comes back steps down when a newer epoch is heard") {
	Match match(3);
	match.run(SETTLE_FRAMES);
	// Seat 0 can hear no one and no one can hear seat 0, for a while.
	match.block(0, 1);
	match.block(0, 2);
	match.block(1, 0);
	match.block(2, 0);
	match.run(120);
	CHECK(match.get(1).get_role() == Role::HOST);
	match.unblock(0, 1);
	match.unblock(0, 2);
	match.unblock(1, 0);
	match.unblock(2, 0);
	match.run(120);
	CHECK(match.get(0).get_authority() == 1);
	CHECK(match.get(0).get_epoch() == 1);
	CHECK(match.get(0).get_role() != Role::HOST);
	CHECK(match.matches_host(0));
	CHECK(match.matches_host(2));
}

TEST_CASE("[Failover][Takeover] After a takeover the match goes on and the players agree with the new host") {
	Match match(4, link_of(40, 5, 2));
	match.run(SETTLE_FRAMES);
	match.crash(0);
	match.run(900);
	CHECK(match.get(1).get_role() == Role::HOST);
	for (int seat = 2; seat < 4; seat++) {
		CHECK(match.matches_host(seat));
		CHECK(match.get(seat).get_counters().bad_packets == 0);
	}
}

TEST_CASE("[Failover][Takeover] The host drops a player that is silent for good and keeps the rest in line") {
	Match match(4);
	match.run(SETTLE_FRAMES);
	match.crash(3);
	match.run(180);
	CHECK(match.get(0).get_roster().get_count() == 3);
	CHECK(match.get(0).get_roster().find_position(3) < 0);
	CHECK(match.get(1).get_roster().get_count() == 3);
	CHECK(match.get(2).get_roster().get_count() == 3);
}

TEST_CASE("[Failover][Takeover] A shadow that goes silent is swapped for the next seat") {
	Match match(4);
	match.run(SETTLE_FRAMES);
	match.crash(1);
	match.run(60);
	CHECK(match.get(0).get_roster().get_seat(1) == 2);
	CHECK(match.get(0).get_roster().get_seat(3) == 1);
	CHECK(match.get(2).get_role() == Role::SHADOW);
	CHECK(match.get(2).get_roster().get_seat(1) == 2);
}

TEST_CASE("[Failover][Takeover] The standby waits 100 ms longer when the shadow went quiet first") {
	Match match(4);
	match.run(SETTLE_FRAMES);
	match.crash(1);
	match.run(5);
	match.crash(0);
	const int64_t crashed_at = match.now_ms;
	int frames = 0;
	while (match.get(2).get_role() != Role::HOST && frames < 200) {
		match.step_frame();
		frames++;
	}
	CHECK(match.get(2).get_role() == Role::HOST);
	CHECK(match.now_ms - crashed_at >= 600 - 32);
}

TEST_CASE("[Failover][Takeover] The standby holds back while the players still hear the shadow") {
	Match match(4);
	match.run(SETTLE_FRAMES);
	match.crash(0);
	// The standby cannot hear the shadow and the shadow cannot hear the players,
	// so nothing is decided. Seat 3 hears the shadow, and says so.
	match.block(1, 2);
	match.block(2, 1);
	match.block(3, 1);
	match.run(60);
	CHECK(match.get(1).get_counters().takeovers == 0);
	CHECK(match.get(2).get_counters().takeovers == 0);
	CHECK(match.get(2).get_role() == Role::STANDBY);
}

TEST_CASE("[Failover][Takeover] The new host picks up at the tick the old host would have reached") {
	Match match(3);
	match.run(SETTLE_FRAMES);
	const int64_t last_tick = match.get(0).get_tick();
	match.crash(0);
	int frames = 0;
	while (match.get(1).get_role() != Role::HOST && frames < 120) {
		match.step_frame();
		frames++;
	}
	REQUIRE(match.get(1).get_role() == Role::HOST);
	// One tick for each frame since the crash, and no tick lost to the time it took to see it.
	CHECK(match.get(1).get_tick() >= last_tick + frames);
}

TEST_CASE("[Failover][Takeover] A shadow that never got a state does not take over") {
	Match match(3);
	match.block(0, 1);
	match.run(SETTLE_FRAMES);
	match.crash(0);
	match.run(120);
	CHECK(match.get(1).get_role() == Role::SHADOW);
	CHECK(match.get(1).get_counters().takeovers == 0);
}

TEST_CASE("[Failover][Takeover] A seat that hosted before can host again from a clean start") {
	Match match(3);
	match.run(SETTLE_FRAMES);
	for (int hop = 0; hop < 3; hop++) {
		const int host = hop % 3;
		REQUIRE(match.get(host).hand_off() == OK);
		match.run(30);
	}
	CHECK(match.get(0).get_role() == Role::HOST);
	CHECK(match.get(0).get_epoch() == 3);
	CHECK(match.get(0).get_counters().takeovers == 1);
	match.run(120);
	CHECK(match.matches_host(1));
	CHECK(match.matches_host(2));
}

TEST_CASE("[Failover][Takeover] A late takeover replays at most a bounded number of ticks in one frame") {
	Match match(3);
	match.run(SETTLE_FRAMES);
	match.crash(0);
	// The only voter cannot reach the shadow for 1.2 s, so nothing is decided until then.
	match.block(2, 1);
	match.run(75);
	match.unblock(2, 1);
	int64_t most_steps = 0;
	for (int i = 0; i < 60; i++) {
		const int64_t before = match.get_game(1).steps;
		match.step_frame();
		most_steps = MAX(most_steps, match.get_game(1).steps - before);
	}
	CHECK(match.get(1).get_role() == Role::HOST);
	CHECK(most_steps <= FailoverConfig::MAX_RESIM + 2);
}

TEST_CASE("[Failover][Takeover] A hand-off from anyone but the host, or to anyone but a synced shadow, is ignored") {
	Match match(4);
	match.run(SETTLE_FRAMES);
	give(match, 1, 2, bare_bytes(FailoverMessageType::HANDOFF, 2, 0));
	CHECK(match.get(1).get_role() == Role::SHADOW);
	CHECK(match.get(1).get_counters().ignored == 1);
	give(match, 2, 0, bare_bytes(FailoverMessageType::HANDOFF, 0, 0));
	CHECK(match.get(2).get_role() == Role::STANDBY);
	CHECK(match.get(2).get_counters().ignored == 1);
	FailoverWriter extra = bare_bytes(FailoverMessageType::HANDOFF, 0, 0);
	extra.put_u8(1);
	give(match, 1, 0, extra);
	CHECK(match.get(1).get_counters().bad_packets == 1);
	CHECK(match.get(1).get_counters().takeovers == 0);

	Match fresh(4);
	give(fresh, 1, 0, bare_bytes(FailoverMessageType::HANDOFF, 0, 0));
	CHECK(fresh.get(1).get_role() == Role::SHADOW);
	CHECK(fresh.get(1).get_counters().takeovers == 0);
}

TEST_CASE("[Failover][Takeover] A roster is taken only from the host, for its own epoch and its own seat") {
	const FailoverRoster demoted = FailoverRoster(4).demoted(1);
	Match match(4);
	give(match, 3, 0, roster_bytes(0, 0, demoted));
	CHECK(match.get(3).get_roster().get_seat(1) == 2);

	Match other(4);
	give(other, 3, 2, roster_bytes(2, 0, demoted));
	CHECK(other.get(3).get_roster().get_seat(1) == 1);
	CHECK(other.get(3).get_counters().ignored == 1);
	// The packet says epoch 0 but its roster is for epoch 1.
	give(other, 3, 0, roster_bytes(0, 0, FailoverRoster(4).promoted(0, 1)));
	CHECK(other.get(3).get_epoch() == 0);
	CHECK(other.get(3).get_counters().ignored == 2);
	// The host names another seat as the host.
	give(other, 3, 0, roster_bytes(0, 0, FailoverRoster(4).promoted(1, 0)));
	CHECK(other.get(3).get_authority() == 0);
	CHECK(other.get(3).get_counters().ignored == 3);
	// A seat that names itself the host at the current epoch is not the host.
	give(other, 3, 2, roster_bytes(2, 0, FailoverRoster(4).promoted(2, 0)));
	CHECK(other.get(3).get_authority() == 0);
	CHECK(other.get(3).get_counters().ignored == 4);
	// The packet says epoch 1 but the host is at epoch 0.
	give(other, 3, 0, roster_bytes(0, 1, demoted));
	CHECK(other.get(3).get_roster().get_seat(1) == 1);
	CHECK(other.get(3).get_counters().ignored == 5);
}

TEST_CASE("[Failover][Takeover] A claim that skips epochs is believed only after the host went silent") {
	Match match(4);
	match.run(SETTLE_FRAMES);
	give(match, 3, 1, claim_bytes(1, 2));
	CHECK(match.get(3).get_authority() == 0);
	CHECK(match.get(3).get_counters().forged == 1);
}

TEST_CASE("[Failover][Takeover] Rival claims for one epoch end with the lowest credible seat") {
	Match match(4);
	match.run(SETTLE_FRAMES);
	give(match, 3, 2, claim_bytes(2, 1));
	CHECK(match.get(3).get_authority() == 2);
	give(match, 3, 1, claim_bytes(1, 1));
	CHECK(match.get(3).get_authority() == 1);
	CHECK(match.get(3).get_roster().get_seat(1) == 2);
	// A late copy of the claim it already passed over is old news, not a forgery.
	give(match, 3, 2, claim_bytes(2, 1));
	CHECK(match.get(3).get_authority() == 1);
	CHECK(match.get(3).get_counters().ignored == 1);
	CHECK(match.get(3).get_counters().forged == 0);
	// Seat 0 was the host, so it cannot claim the epoch that replaced it.
	give(match, 3, 0, claim_bytes(0, 1));
	CHECK(match.get(3).get_authority() == 1);
	CHECK(match.get(3).get_counters().forged == 1);
}

TEST_CASE("[Failover][Takeover] A host that lost every player keeps every seat") {
	Match match(4);
	match.run(SETTLE_FRAMES);
	match.block(1, 0);
	match.block(2, 0);
	match.block(3, 0);
	// Longer than `player_timeout_ms`.
	match.run(200);
	CHECK(match.get(0).get_roster().get_count() == 4);
}

TEST_CASE("[Failover][Takeover] Two seats that fall silent together keep their places") {
	Match match(4);
	match.run(SETTLE_FRAMES);
	match.crash(1);
	match.crash(2);
	// Past `shadow_swap_ms` and short of `player_timeout_ms`.
	match.run(60);
	CHECK(match.get(0).get_roster().get_seat(1) == 1);
	CHECK(match.get(0).get_roster().get_seat(2) == 2);
}

} // namespace TestFailoverTakeover
