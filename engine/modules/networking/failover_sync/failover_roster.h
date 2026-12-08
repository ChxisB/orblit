/**************************************************************************/
/*  failover_roster.h                                                     */

#pragma once

#include "failover_config.h"

// Who hosts, who shadows and who stands by, and which authority is the newest.
// The order lists the seats in the order they take over. The first seat is the
// host, the second the shadow and the third the standby. A roster does not
// change. A change makes a new one.
class FailoverRoster final {
	int epoch = 0;
	int count = 0;
	uint8_t order[FailoverConfig::MAX_PLAYERS] = {};

public:
	// The first roster of a match: seat 0 hosts and every seat follows in order.
	explicit FailoverRoster(int p_players);

	// Reads a roster from a message. Gives ERR_INVALID_PARAMETER for a seat out
	// of range or listed twice, an empty list or an epoch out of range.
	static Error parse(int p_epoch, const uint8_t *p_order, int p_count, int p_players, FailoverRoster &r_roster);

	// True when authority A is the newer one. A higher epoch wins, and two
	// claims on one epoch go to the lower seat, so every peer picks the same.
	static bool outranks(int p_epoch, int p_seat, int p_other_epoch, int p_other_seat);

	int get_epoch() const { return epoch; }
	int get_count() const { return count; }
	// The seat at a place in the order, or -1 past the end.
	int get_seat(int p_position) const;
	int get_host() const { return order[0]; }
	int get_shadow() const { return get_seat(1); }
	int get_standby() const { return get_seat(2); }
	// The place of a seat, or -1 when the seat is not in the match.
	int find_position(int p_seat) const;
	bool has_seat(int p_seat) const { return find_position(p_seat) >= 0; }
	const uint8_t *get_order() const { return order; }

	// Whether `p_seat` may claim `p_epoch`. Only a seat that could have been
	// promoted may. The next epoch takes the shadow or the standby. After `k`
	// missed failovers the first `2k` seats may, but only when this peer has
	// heard nothing from its own authority. A jump past `MAX_EPOCH_JUMP` is never allowed.
	bool can_claim(int p_epoch, int p_seat, bool p_authority_silent) const;
	// The roster after `p_seat` took over at `p_epoch`. The seats it passed
	// are gone from the front, so they go to the end in their order.
	FailoverRoster promoted(int p_seat, int p_epoch) const;
	// The roster with `p_seat` moved to the end, for a shadow that went quiet.
	FailoverRoster demoted(int p_seat) const;
	// The roster without `p_seat`. The last seat cannot leave.
	FailoverRoster removed(int p_seat) const;
};
