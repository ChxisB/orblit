/**************************************************************************/
/*  test_failover_sync.h                                                  */

#pragma once

#include "../failover_config.h"
#include "../failover_roster.h"

#include "tests/test_macros.h"

namespace TestFailoverSync {

TEST_CASE("[Failover][Config] A good config passes and a bad one is refused") {
	const FailoverConfig good;
	CHECK(FailoverConfig::validate(good) == OK);

	FailoverConfig config;
	config.players = 1;
	CHECK(FailoverConfig::validate(config) == ERR_INVALID_PARAMETER);
	config = FailoverConfig();
	config.players = FailoverConfig::MAX_PLAYERS + 1;
	CHECK(FailoverConfig::validate(config) == ERR_INVALID_PARAMETER);
	config = FailoverConfig();
	config.local_player = config.players;
	CHECK(FailoverConfig::validate(config) == ERR_INVALID_PARAMETER);
	config = FailoverConfig();
	config.slots = FailoverConfig::MAX_SLOTS + 1;
	CHECK(FailoverConfig::validate(config) == ERR_INVALID_PARAMETER);
	config = FailoverConfig();
	config.slots = 0;
	CHECK(FailoverConfig::validate(config) == ERR_INVALID_PARAMETER);
	config = FailoverConfig();
	config.tick_ms = 0;
	CHECK(FailoverConfig::validate(config) == ERR_INVALID_PARAMETER);
}

TEST_CASE("[Failover][Config] The first lead and the slack must be sensible") {
	FailoverConfig config;
	config.lead_ticks = 0;
	CHECK(FailoverConfig::validate(config) == ERR_INVALID_PARAMETER);
	config = FailoverConfig();
	config.lead_ticks = FailoverConfig::MAX_RESIM + 1;
	CHECK(FailoverConfig::validate(config) == ERR_INVALID_PARAMETER);
	config = FailoverConfig();
	config.slack_ticks = -1;
	CHECK(FailoverConfig::validate(config) == ERR_INVALID_PARAMETER);
	config = FailoverConfig();
	config.slack_ticks = config.lead_ticks + 1;
	CHECK(FailoverConfig::validate(config) == ERR_INVALID_PARAMETER);
}

TEST_CASE("[Failover][Config] The host must have time to speak before it cuts off") {
	FailoverConfig config;
	config.cutoff_margin_ms = config.detect_ms;
	CHECK(FailoverConfig::validate(config) == ERR_INVALID_PARAMETER);
	config = FailoverConfig();
	config.hearing_ms = config.report_fresh_ms + 1;
	CHECK(FailoverConfig::validate(config) == ERR_INVALID_PARAMETER);
	config = FailoverConfig();
	config.shadow_swap_ms = config.detect_ms;
	CHECK(FailoverConfig::validate(config) == ERR_INVALID_PARAMETER);
	config = FailoverConfig();
	config.player_timeout_ms = config.shadow_swap_ms;
	CHECK(FailoverConfig::validate(config) == ERR_INVALID_PARAMETER);
}

TEST_CASE("[Failover][Roster] A new roster is in seat order at epoch 0") {
	const FailoverRoster roster(4);
	CHECK(roster.get_epoch() == 0);
	CHECK(roster.get_count() == 4);
	CHECK(roster.get_host() == 0);
	CHECK(roster.get_shadow() == 1);
	CHECK(roster.get_standby() == 2);
	CHECK(roster.get_seat(4) == -1);
	CHECK(roster.find_position(3) == 3);
	CHECK(roster.find_position(9) == -1);
}

TEST_CASE("[Failover][Roster] A small match has no standby") {
	const FailoverRoster pair(2);
	CHECK(pair.get_shadow() == 1);
	CHECK(pair.get_standby() == -1);
}

TEST_CASE("[Failover][Roster] A newer epoch outranks and a tie goes to the lower seat") {
	CHECK(FailoverRoster::outranks(5, 2, 4, 0));
	CHECK_FALSE(FailoverRoster::outranks(4, 0, 5, 2));
	CHECK(FailoverRoster::outranks(5, 1, 5, 2));
	CHECK_FALSE(FailoverRoster::outranks(5, 2, 5, 1));
	CHECK_FALSE(FailoverRoster::outranks(5, 1, 5, 1));
}

TEST_CASE("[Failover][Roster] Only the shadow or the standby may claim the next epoch") {
	const FailoverRoster roster(4);
	CHECK_FALSE(roster.can_claim(1, 0, false));
	CHECK(roster.can_claim(1, 1, false));
	CHECK(roster.can_claim(1, 2, false));
	CHECK_FALSE(roster.can_claim(1, 3, false));
	CHECK_FALSE(roster.can_claim(1, 7, false));
}

TEST_CASE("[Failover][Roster] An old or repeated epoch is never a claim") {
	const FailoverRoster roster = FailoverRoster(4).promoted(1, 3);
	CHECK_FALSE(roster.can_claim(3, 2, true));
	CHECK_FALSE(roster.can_claim(2, 2, true));
	CHECK_FALSE(roster.can_claim(-1, 2, true));
}

TEST_CASE("[Failover][Roster] A claim after missed failovers needs silence from the authority") {
	const FailoverRoster roster(8);
	CHECK_FALSE(roster.can_claim(3, 4, false));
	CHECK(roster.can_claim(3, 4, true));
	CHECK(roster.can_claim(3, 6, true));
	CHECK_FALSE(roster.can_claim(3, 7, true));
	CHECK_FALSE(roster.can_claim(2, 5, true));
}

TEST_CASE("[Failover][Roster] A jump past the limit is never believed") {
	const FailoverRoster roster(16);
	CHECK(roster.can_claim(FailoverConfig::MAX_EPOCH_JUMP, 15, true));
	CHECK_FALSE(roster.can_claim(FailoverConfig::MAX_EPOCH_JUMP + 1, 15, true));
	const FailoverRoster late = FailoverRoster(3).promoted(1, FailoverConfig::MAX_EPOCH);
	CHECK_FALSE(late.can_claim(FailoverConfig::MAX_EPOCH + 1, 2, true));
}

TEST_CASE("[Failover][Roster] A promotion puts the claimant first and the passed seats last") {
	const FailoverRoster roster(4);
	const FailoverRoster by_shadow = roster.promoted(1, 1);
	CHECK(by_shadow.get_epoch() == 1);
	CHECK(by_shadow.get_host() == 1);
	CHECK(by_shadow.get_shadow() == 2);
	CHECK(by_shadow.get_standby() == 3);
	CHECK(by_shadow.get_seat(3) == 0);

	const FailoverRoster by_standby = roster.promoted(2, 1);
	CHECK(by_standby.get_host() == 2);
	CHECK(by_standby.get_shadow() == 3);
	CHECK(by_standby.get_standby() == 0);
	CHECK(by_standby.get_seat(3) == 1);
	CHECK(roster.get_host() == 0);
}

TEST_CASE("[Failover][Roster] Every peer derives the same roster from the same claim") {
	const FailoverRoster a = FailoverRoster(5).promoted(1, 1).promoted(2, 2);
	const FailoverRoster b = FailoverRoster(5).promoted(1, 1).promoted(2, 2);
	CHECK(memcmp(a.get_order(), b.get_order(), 5) == 0);
	CHECK(a.get_host() == 2);
	CHECK(a.get_seat(4) == 1);
}

TEST_CASE("[Failover][Roster] A demotion sends a seat to the end") {
	const FailoverRoster roster = FailoverRoster(4).demoted(1);
	CHECK(roster.get_host() == 0);
	CHECK(roster.get_shadow() == 2);
	CHECK(roster.get_standby() == 3);
	CHECK(roster.get_seat(3) == 1);
	CHECK(roster.get_epoch() == 0);
}

TEST_CASE("[Failover][Roster] A removal shrinks the roster and the last seat stays") {
	const FailoverRoster roster = FailoverRoster(3).removed(1);
	CHECK(roster.get_count() == 2);
	CHECK(roster.get_shadow() == 2);
	CHECK_FALSE(roster.has_seat(1));
	CHECK(roster.removed(5).get_count() == 2);
	const FailoverRoster alone = roster.removed(2);
	CHECK(alone.get_count() == 1);
	CHECK(alone.removed(0).get_count() == 1);
}

TEST_CASE("[Failover][Roster] Parsing refuses a bad roster") {
	FailoverRoster roster(3);
	const uint8_t good[] = { 2, 0, 1 };
	CHECK(FailoverRoster::parse(7, good, 3, 3, roster) == OK);
	CHECK(roster.get_epoch() == 7);
	CHECK(roster.get_host() == 2);

	const uint8_t twice[] = { 2, 2, 1 };
	CHECK(FailoverRoster::parse(7, twice, 3, 3, roster) == ERR_INVALID_PARAMETER);
	const uint8_t range[] = { 0, 1, 3 };
	CHECK(FailoverRoster::parse(7, range, 3, 3, roster) == ERR_INVALID_PARAMETER);
	// A seat byte far past the player count is refused before it is used as a shift.
	const uint8_t wild[] = { 0, 1, 200 };
	CHECK(FailoverRoster::parse(7, wild, 3, 3, roster) == ERR_INVALID_PARAMETER);
	CHECK(FailoverRoster::parse(7, good, 0, 3, roster) == ERR_INVALID_PARAMETER);
	CHECK(FailoverRoster::parse(7, good, 4, 3, roster) == ERR_INVALID_PARAMETER);
	CHECK(FailoverRoster::parse(-1, good, 3, 3, roster) == ERR_INVALID_PARAMETER);
	CHECK(FailoverRoster::parse(FailoverConfig::MAX_EPOCH + 1, good, 3, 3, roster) == ERR_INVALID_PARAMETER);
	CHECK(roster.get_epoch() == 7);
}

} // namespace TestFailoverSync
