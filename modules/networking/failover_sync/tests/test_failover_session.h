/**************************************************************************/
/*  test_failover_session.h                                               */

#pragma once

#include "../failover_session.h"
#include "test_failover_game.h"
#include "test_failover_harness.h"

#include "tests/test_macros.h"

namespace TestFailoverSession {

using TestFailoverGame::SLOT_COUNT;
using TestFailoverGame::SLOT_SUM;
using TestFailoverGame::ToyGame;
using TestFailoverHarness::link_of;
using TestFailoverHarness::Match;

// Only seat 1 changes what it presses, so a player that predicts the rest has nothing to miss.
int64_t one_mover(int in_seat, int64_t in_frame_arg) {
	return in_seat == 1 ? TestFailoverHarness::slow_input(in_seat, in_frame_arg) : in_seat * 3 - 2;
}

class NullLink final : public RollbackLink {
public:
	int sent = 0;

	virtual void send(int, const uint8_t *, int) override { sent++; }
};

// Keeps the newest packet sent to each seat, so a test can read what a peer would get.
class CaptureLink final : public RollbackLink {
public:
	LocalVector<uint8_t> last[FailoverConfig::MAX_PLAYERS];

	virtual void send(int in_player, const uint8_t *in_data_arg, int in_size_arg) override {
		last[in_player].clear();
		for (int i = 0; i < in_size_arg; i++) {
			last[in_player].push_back(in_data_arg[i]);
		}
	}

	FailoverReader read_last(int in_seat) const { return FailoverReader(last[in_seat].ptr(), int(last[in_seat].size())); }
};

FailoverWriter input_bytes(int in_sender, int in_authority, const FailoverInputPacket &in_body, int in_epoch_arg = 0) {
	FailoverWriter writer;
	FailoverHeader header;
	header.type = FailoverMessageType::INPUT;
	header.sender = in_sender;
	header.epoch = in_epoch_arg;
	header.authority = in_authority;
	FailoverWire::write_header(writer, header);
	FailoverWire::write_input(writer, in_body);
	return writer;
}

FailoverWriter state_bytes(int in_sender, int in_epoch_arg, const FailoverStatePacket &in_body) {
	FailoverWriter writer;
	FailoverHeader header;
	header.type = FailoverMessageType::STATE;
	header.sender = in_sender;
	header.epoch = in_epoch_arg;
	header.authority = in_sender;
	FailoverWire::write_header(writer, header);
	FailoverWire::write_state(writer, in_body);
	return writer;
}

void give(Match &out_match, int in_to, int in_from, const FailoverWriter &in_bytes_arg) {
	out_match.get(in_to).receive(in_from, in_bytes_arg.get_data(), in_bytes_arg.get_size(), out_match.now_ms);
}

TEST_CASE("[Failover][Session] The roster order gives each peer its role") {
	Match match(4);
	CHECK(match.get(0).get_role() == FailoverSession::Role::HOST);
	CHECK(match.get(1).get_role() == FailoverSession::Role::SHADOW);
	CHECK(match.get(2).get_role() == FailoverSession::Role::STANDBY);
	CHECK(match.get(3).get_role() == FailoverSession::Role::PLAYER);
	CHECK(match.get(3).get_epoch() == 0);
	CHECK(match.get(3).get_authority() == 0);
	CHECK(match.get(0).has_state());
	CHECK_FALSE(match.get(1).has_state());
}

TEST_CASE("[Failover][Session] A start value is the first state of a host and of a player") {
	ToyGame game;
	NullLink link;
	FailoverConfig config;
	config.slots = SLOT_COUNT;
	config.local_player = 0;
	FailoverSession host(config, game, link);
	config.local_player = 1;
	FailoverSession player(config, game, link);
	CHECK(host.set_start_value(SLOT_SUM, 40) == OK);
	CHECK(player.set_start_value(SLOT_SUM, 40) == OK);
	CHECK(host.set_start_value(SLOT_COUNT, 1) == ERR_INVALID_PARAMETER);
	CHECK(host.get_state()[SLOT_SUM] == 40);
	CHECK(player.get_state()[SLOT_SUM] == 40);
	host.advance(0, 0);
	player.advance(0, 0);
	CHECK(host.set_start_value(SLOT_SUM, 1) == ERR_UNAVAILABLE);
	CHECK(player.set_start_value(SLOT_SUM, 1) == ERR_UNAVAILABLE);
	CHECK(link.sent > 0);
}

TEST_CASE("[Failover][Session] Players agree with the host on every state they get, with no delay") {
	Match match(3);
	for (int i = 0; i < 600; i++) {
		match.step_frame();
		for (int seat = 1; seat < 3; seat++) {
			if (match.get(seat).has_state()) {
				CHECK(match.matches_host(seat));
			}
		}
	}
	for (int seat = 1; seat < 3; seat++) {
		const FailoverSession::Counters &counters = match.get(seat).get_counters();
		CHECK(counters.syncs == 1);
		CHECK(counters.states_applied > 500);
		CHECK(counters.bad_packets == 0);
		CHECK(counters.forged == 0);
	}
}

TEST_CASE("[Failover][Session] Players agree with the host after 5000 ticks on a link with delay, jitter and loss") {
	Match match(3, link_of(80, 10, 3));
	for (int i = 0; i < 5000; i++) {
		match.step_frame();
		for (int seat = 1; seat < 3; seat++) {
			if (match.get(seat).has_state()) {
				REQUIRE(match.matches_host(seat));
			}
		}
	}
	CHECK(match.get(0).get_tick() == 5000);
	for (int seat = 1; seat < 3; seat++) {
		const FailoverSession::Counters &counters = match.get(seat).get_counters();
		CHECK(counters.states_applied > 3500);
		CHECK(counters.bad_packets == 0);
		CHECK(counters.forged == 0);
	}
}

TEST_CASE("[Failover][Session] A player's run ahead equals the host's state when nobody else changes") {
	for (const int latency : { 0, 80 }) {
		Match match(3, link_of(latency));
		match.input_rule = one_mover;
		match.watch(1);
		match.run(900);
		const Match::Verdict verdict = match.judge_marks(300);
		CHECK(verdict.compared > 400);
		CHECK(verdict.wrong == 0);
		const FailoverSession::Counters &counters = match.get(1).get_counters();
		CHECK(counters.predictions_missed * 10 < counters.states_applied);
	}
}

TEST_CASE("[Failover][Session] A player on a slow link steers ahead until the host has its inputs in time") {
	Match match(3, link_of(200));
	match.input_rule = one_mover;
	match.watch(1);
	match.run(900);
	const Match::Verdict verdict = match.judge_marks(400);
	CHECK(verdict.compared > 300);
	CHECK(verdict.wrong == 0);
}

TEST_CASE("[Failover][Session] A player whose seat changes often still misses some and recovers") {
	Match match(3, link_of(80));
	match.run(900);
	const FailoverSession::Counters &counters = match.get(1).get_counters();
	CHECK(counters.predictions_missed > 0);
	CHECK(counters.predictions_missed < counters.states_applied);
	CHECK(match.matches_host(1));
}

TEST_CASE("[Failover][Session] A state that is old or against a baseline the player lacks is ignored") {
	Match match(3);
	FailoverStatePacket packet;
	packet.tick = 5;
	packet.change_indices.push_back(3);
	packet.change_values.push_back(9);
	const FailoverWriter first = state_bytes(0, 0, packet);
	give(match, 2, 0, first);
	give(match, 2, 0, first);
	CHECK(match.get(2).get_counters().states_applied == 1);
	CHECK(match.get(2).get_counters().ignored == 1);
	CHECK(match.get(2).get_confirmed_tick() == 5);

	FailoverStatePacket against_unknown;
	against_unknown.tick = 9;
	against_unknown.base_tick = 7;
	give(match, 2, 0, state_bytes(0, 0, against_unknown));
	CHECK(match.get(2).get_counters().ignored == 2);
	CHECK(match.get(2).get_confirmed_tick() == 5);
}

TEST_CASE("[Failover][Session] A forged seat, a forged authority and a far input change nothing") {
	Match honest(3, link_of(40));
	Match attacked(3, link_of(40));
	honest.run(100);
	attacked.run(100);

	FailoverInputPacket loud;
	loud.first_tick = attacked.get(0).get_tick() + 3;
	loud.values.push_back(1000);
	// Seat 2's link says it is seat 1.
	give(attacked, 0, 2, input_bytes(1, 0, loud));
	CHECK(attacked.get(0).get_counters().forged == 1);

	// Seat 1's link says the state is from the host.
	FailoverStatePacket state;
	state.tick = attacked.get(2).get_confirmed_tick() + 1;
	give(attacked, 2, 1, state_bytes(0, 0, state));
	CHECK(attacked.get(2).get_counters().forged == 1);

	// Seat 1 speaks as the host of the same epoch.
	give(attacked, 2, 1, state_bytes(1, 0, state));
	CHECK(attacked.get(2).get_counters().forged == 2);

	// Seat 1 claims an epoch far past the limit.
	give(attacked, 2, 1, state_bytes(1, FailoverConfig::MAX_EPOCH_JUMP + 5, state));
	CHECK(attacked.get(2).get_counters().forged == 3);

	// Seat 1 signs an input for a tick too far ahead, and acks a state that never was.
	FailoverInputPacket ahead;
	ahead.ack_tick = 40000;
	ahead.first_tick = attacked.get(0).get_tick() + 5000;
	ahead.values.push_back(1000);
	give(attacked, 0, 1, input_bytes(1, 0, ahead));
	CHECK(attacked.get(0).get_counters().rejected_inputs == 1);

	const uint8_t garbage[5] = { FailoverWire::MAGIC, 1, 9, 9, 9 };
	attacked.get(0).receive(1, garbage, 5, attacked.now_ms);
	attacked.get(0).receive(1, garbage, 0, attacked.now_ms);
	attacked.get(0).receive(1, nullptr, 0, attacked.now_ms);
	CHECK(attacked.get(0).get_counters().bad_packets == 3);

	honest.run(200);
	attacked.run(200);
	CHECK(attacked.get(0).get_hash() == honest.get(0).get_hash());
	for (int seat = 1; seat < 3; seat++) {
		CHECK(attacked.get(seat).get_confirmed_tick() == honest.get(seat).get_confirmed_tick());
		CHECK(attacked.get(seat).get_confirmed_hash() == honest.get(seat).get_confirmed_hash());
		CHECK(attacked.matches_host(seat));
	}
}

TEST_CASE("[Failover][Session] An input for another host, another epoch or a peer that is no host is ignored") {
	Match match(3);
	match.run(20);
	FailoverInputPacket packet;
	packet.first_tick = match.get(0).get_tick();
	packet.values.push_back(1000);
	const int host_before = match.get(0).get_counters().ignored;
	const int player_before = match.get(2).get_counters().ignored;

	give(match, 0, 1, input_bytes(1, 2, packet));
	CHECK(match.get(0).get_counters().ignored == host_before + 1);
	give(match, 0, 1, input_bytes(1, 0, packet, 1));
	CHECK(match.get(0).get_counters().ignored == host_before + 2);
	// Seat 2 is named as the authority, but it is not the host.
	give(match, 2, 1, input_bytes(1, 2, packet));
	CHECK(match.get(2).get_counters().ignored == player_before + 1);
}

TEST_CASE("[Failover][Session] A host takes only an ack for a state it sent") {
	ToyGame game;
	CaptureLink link;
	FailoverConfig config;
	config.slots = SLOT_COUNT;
	FailoverSession host(config, game, link);
	for (int i = 0; i < 5; i++) {
		host.advance(0, 0);
	}
	FailoverInputPacket ack;
	ack.ack_tick = 3;
	FailoverWriter bytes = input_bytes(1, 0, ack);
	host.receive(1, bytes.get_data(), bytes.get_size(), 0);
	host.advance(0, 0);
	FailoverHeader header;
	FailoverStatePacket state;
	FailoverReader reader = link.read_last(1);
	REQUIRE(FailoverWire::read_header(reader, config, header) == OK);
	REQUIRE(FailoverWire::read_state(reader, config, state) == OK);
	CHECK(state.base_tick == 3);

	// An ack for a tick the host has not made yet must not become a baseline later.
	ack.ack_tick = host.get_tick() + 10;
	bytes = input_bytes(1, 0, ack);
	host.receive(1, bytes.get_data(), bytes.get_size(), 0);
	for (int i = 0; i < 20; i++) {
		host.advance(0, 0);
	}
	reader = link.read_last(1);
	REQUIRE(FailoverWire::read_header(reader, config, header) == OK);
	REQUIRE(FailoverWire::read_state(reader, config, state) == OK);
	CHECK(state.base_tick == 3);
}

TEST_CASE("[Failover][Session] A prediction miss re-runs at most MAX_RESIM ticks") {
	Match match(3);
	FailoverStatePacket first;
	first.tick = 5;
	first.change_indices.push_back(SLOT_SUM);
	first.change_values.push_back(9);
	give(match, 2, 0, state_bytes(0, 0, first));
	for (int i = 0; i < 100; i++) {
		match.get(2).advance(match.now_ms, 0);
	}
	REQUIRE(match.get(2).get_tick() > 6 + FailoverConfig::MAX_RESIM);

	FailoverStatePacket second;
	second.tick = 6;
	second.base_tick = 5;
	second.change_indices.push_back(SLOT_SUM);
	second.change_values.push_back(77);
	give(match, 2, 0, state_bytes(0, 0, second));
	CHECK(match.get(2).get_counters().predictions_missed == 1);
	CHECK(match.get(2).get_tick() == 6 + FailoverConfig::MAX_RESIM);
}

TEST_CASE("[Failover][Session] A player sends no input from before its first state") {
	ToyGame game;
	CaptureLink link;
	FailoverConfig config;
	config.slots = SLOT_COUNT;
	config.local_player = 1;
	FailoverSession player(config, game, link);
	FailoverStatePacket first;
	first.tick = 50;
	const FailoverWriter bytes = state_bytes(0, 0, first);
	player.receive(0, bytes.get_data(), bytes.get_size(), 0);
	player.advance(0, 7);

	FailoverHeader header;
	FailoverInputPacket sent;
	FailoverReader reader = link.read_last(0);
	REQUIRE(FailoverWire::read_header(reader, config, header) == OK);
	REQUIRE(header.type == FailoverMessageType::INPUT);
	REQUIRE(FailoverWire::read_input(reader, sent) == OK);
	CHECK(sent.first_tick == 50);
	CHECK(int(sent.values.size()) == config.lead_ticks + 1);
}

TEST_CASE("[Failover][Session] A host that has heard no player for a while stops sending") {
	Match match(3);
	match.run(60);
	match.crash(1);
	match.crash(2);
	const int before = match.sent[0];
	match.run(3);
	CHECK(match.sent[0] > before);
	CHECK_FALSE(match.get(0).is_cut_off(match.now_ms));
	match.run(20);
	const int quiet = match.sent[0];
	CHECK(match.get(0).is_cut_off(match.now_ms));
	match.run(20);
	CHECK(match.sent[0] == quiet);
}

TEST_CASE("[Failover][Session] Only a host can be cut off") {
	Match match(3);
	match.run(60);
	match.block(0, 2);
	match.block(1, 2);
	match.run(20);
	CHECK_FALSE(match.get(2).is_cut_off(match.now_ms));
}

TEST_CASE("[Failover][Session] A host that never heard a player keeps sending, so a player can find it") {
	Match match(3);
	match.crash(1);
	match.crash(2);
	match.run(100);
	// A state for each seat on every frame, and a roster now and then.
	CHECK(match.sent[0] >= 200);
	CHECK_FALSE(match.get(0).is_cut_off(match.now_ms));
}

TEST_CASE("[Failover][Session] A host with one player still heard keeps sending") {
	Match match(3);
	match.run(60);
	match.crash(2);
	const int before = match.sent[0];
	match.run(100);
	CHECK(match.sent[0] >= before + 200);
	CHECK_FALSE(match.get(0).is_cut_off(match.now_ms));
}

} // namespace TestFailoverSession
