/**************************************************************************/
/*  test_failover_audit.h                                                 */

#pragma once

#include "../failover_audit.h"
#include "test_failover_game.h"

#include "tests/test_macros.h"

namespace TestFailoverAudit {

using TestFailoverGame::SLOT_COUNT;
using TestFailoverGame::SLOT_STEPS;
using TestFailoverGame::SLOT_SUM;
using TestFailoverGame::ToyGame;

constexpr int PLAYERS = 3;

FailoverConfig audit_config() {
	FailoverConfig config;
	config.players = PLAYERS;
	config.slots = SLOT_COUNT;
	return config;
}

// A host and a shadow that start together. The host may cheat.
class Rig {
	ToyGame host_game;
	ToyGame shadow_game;
	FailoverRunner host;
	LocalVector<int64_t> applied_log;

public:
	FailoverRunner shadow;
	FailoverAudit audit{ PLAYERS };

	Rig() :
			host(audit_config(), host_game), shadow(audit_config(), shadow_game) {}

	void cheat_at(int64_t in_tick) { host_game.cheat_tick = in_tick; }

	// The host runs one tick with a varied input for every seat.
	void host_step() {
		const int64_t tick = host.get_tick();
		for (int seat = 0; seat < PLAYERS; seat++) {
			host.receive_input(seat, tick, (tick * 7 + seat * 13) % 5 - 2);
		}
		host.step();
		for (int seat = 0; seat < PLAYERS; seat++) {
			applied_log.push_back(host.get_applied()[seat]);
		}
	}

	// What the host sends for its newest tick, with the inputs of its last `in_ticks`.
	FailoverStatePacket packet_of(int in_ticks) const {
		FailoverStatePacket packet;
		packet.tick = host.get_tick();
		packet.applied_ticks = in_ticks;
		for (int64_t tick = packet.tick - in_ticks; tick < packet.tick; tick++) {
			for (int seat = 0; seat < PLAYERS; seat++) {
				packet.applied.push_back(applied_log[uint32_t(tick * PLAYERS + seat)]);
			}
		}
		return packet;
	}

	void audit_host(int in_ticks) { audit.audit(shadow, packet_of(in_ticks), host.get_envelope()); }

	// The shadow adopts the host's state, as the session does after a check.
	void adopt() { shadow.load_envelope(host.get_tick(), host.get_envelope()); }

	bool agree() const { return shadow.get_hash() == host.get_hash() && shadow.get_tick() == host.get_tick(); }
};

TEST_CASE("[Failover][Audit] A replay of what the host applied matches an honest host") {
	Rig rig;
	for (int i = 0; i < 40; i++) {
		rig.host_step();
		rig.audit_host(1);
		rig.adopt();
	}
	CHECK(rig.audit.get_count() == 0);
	CHECK(rig.audit.get_first().tick == -1);
}

TEST_CASE("[Failover][Audit] The replay runs every tick the shadow missed") {
	Rig rig;
	for (int i = 0; i < 6; i++) {
		rig.host_step();
	}
	rig.audit_host(6);
	CHECK(rig.audit.get_count() == 0);
	CHECK(rig.agree());
}

TEST_CASE("[Failover][Audit] A host state that the inputs do not explain is found at its tick and slot") {
	Rig rig;
	rig.cheat_at(10);
	for (int i = 0; i < 30; i++) {
		rig.host_step();
		rig.audit_host(1);
		rig.adopt();
	}
	CHECK(rig.audit.get_count() == 1);
	CHECK(rig.audit.get_first().tick == 11);
	CHECK(rig.audit.get_first().slot == PLAYERS + SLOT_SUM);
}

TEST_CASE("[Failover][Audit] Later differences are counted and the first one is kept") {
	Rig rig;
	rig.cheat_at(5);
	for (int i = 0; i < 6; i++) {
		rig.host_step();
		rig.audit_host(1);
		rig.adopt();
	}
	CHECK(rig.audit.get_first().tick == 6);
	rig.cheat_at(8);
	for (int i = 0; i < 6; i++) {
		rig.host_step();
		rig.audit_host(1);
		rig.adopt();
	}
	CHECK(rig.audit.get_count() == 2);
	CHECK(rig.audit.get_first().tick == 6);
}

TEST_CASE("[Failover][Audit] A packet that cannot be replayed changes nothing") {
	Rig rig;
	for (int i = 0; i < 5; i++) {
		rig.host_step();
	}
	// No inputs in the packet.
	rig.audit_host(0);
	CHECK(rig.shadow.get_tick() == 0);
	// The packet starts after the tick the shadow is at, so a gap is left.
	rig.audit_host(3);
	CHECK(rig.shadow.get_tick() == 0);
	CHECK(rig.audit.get_count() == 0);
	// The shadow is already at the tick of the packet.
	rig.adopt();
	rig.audit_host(1);
	CHECK(rig.shadow.get_tick() == 5);
	CHECK(rig.audit.get_count() == 0);
}

} // namespace TestFailoverAudit
