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
	explicit FailoverRoster(int in_players);

	// Reads a roster from a message. Gives ERR_INVALID_PARAMETER for a seat out
	// of range or listed twice, an empty list or an epoch out of range.
	static Error parse(int in_epoch_arg, const uint8_t *in_order_arg, int in_count, int in_players, FailoverRoster &out_roster);

	// True when authority A is the newer one. A higher epoch wins, and two
	// claims on one epoch go to the lower seat, so every peer picks the same.
	static bool outranks(int in_epoch_arg, int in_seat, int in_other_epoch, int in_other_seat);

	int get_epoch() const { return epoch; }
	int get_count() const { return count; }
	// The seat at a place in the order, or -1 past the end.
	int get_seat(int in_position) const;
	int get_host() const { return order[0]; }
	int get_shadow() const { return get_seat(1); }
	int get_standby() const { return get_seat(2); }
	// The place of a seat, or -1 when the seat is not in the match.
	int find_position(int in_seat) const;
	bool has_seat(int in_seat) const { return find_position(in_seat) >= 0; }
	const uint8_t *get_order() const { return order; }

	// Whether `in_seat` may claim `in_epoch_arg`. Only a seat that could have been
	// promoted may. The next epoch takes the shadow or the standby. After `k`
	// missed failovers the first `2k` seats may, but only when this peer has
	// heard nothing from its own authority. A jump past `MAX_EPOCH_JUMP` is never allowed.
	bool can_claim(int in_epoch_arg, int in_seat, bool in_authority_silent) const;
	// The roster after `in_seat` took over at `in_epoch_arg`. The seats it passed
	// are gone from the front, so they go to the end in their order.
	FailoverRoster promoted(int in_seat, int in_epoch_arg) const;
	// The roster with `in_seat` moved to the end, for a shadow that went quiet.
	FailoverRoster demoted(int in_seat) const;
	// The roster without `in_seat`. The last seat cannot leave.
	FailoverRoster removed(int in_seat) const;
};
