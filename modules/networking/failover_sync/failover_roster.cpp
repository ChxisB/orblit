/**************************************************************************/
/*  failover_roster.cpp                                                   */

#include "failover_roster.h"

FailoverRoster::FailoverRoster(int in_players) {
	count = CLAMP(in_players, 1, FailoverConfig::MAX_PLAYERS);
	for (int i = 0; i < count; i++) {
		order[i] = uint8_t(i);
	}
}

Error FailoverRoster::parse(int in_epoch_arg, const uint8_t *in_order_arg, int in_count, int in_players, FailoverRoster &out_roster) {
	const bool size_ok = in_count >= 1 && in_count <= in_players && in_players <= FailoverConfig::MAX_PLAYERS;
	if (!size_ok || in_epoch_arg < 0 || in_epoch_arg > FailoverConfig::MAX_EPOCH) {
		return ERR_INVALID_PARAMETER;
	}
	uint32_t seen = 0;
	for (int i = 0; i < in_count; i++) {
		if (in_order_arg[i] >= in_players) {
			return ERR_INVALID_PARAMETER;
		}
		const uint32_t bit = uint32_t(1) << in_order_arg[i];
		if ((seen & bit) != 0) {
			return ERR_INVALID_PARAMETER;
		}
		seen |= bit;
	}
	FailoverRoster roster(1);
	roster.epoch = in_epoch_arg;
	roster.count = in_count;
	memcpy(roster.order, in_order_arg, size_t(in_count));
	out_roster = roster;
	return OK;
}

bool FailoverRoster::outranks(int in_epoch_arg, int in_seat, int in_other_epoch, int in_other_seat) {
	return in_epoch_arg > in_other_epoch || (in_epoch_arg == in_other_epoch && in_seat < in_other_seat);
}

int FailoverRoster::get_seat(int in_position) const {
	return in_position >= 0 && in_position < count ? order[in_position] : -1;
}

int FailoverRoster::find_position(int in_seat) const {
	for (int i = 0; i < count; i++) {
		if (order[i] == in_seat) {
			return i;
		}
	}
	return -1;
}

bool FailoverRoster::can_claim(int in_epoch_arg, int in_seat, bool in_authority_silent) const {
	const int jump = in_epoch_arg - epoch;
	if (jump < 1 || jump > FailoverConfig::MAX_EPOCH_JUMP || in_epoch_arg > FailoverConfig::MAX_EPOCH) {
		return false;
	}
	const int position = find_position(in_seat);
	if (position < 1 || position > 2 * jump) {
		return false;
	}
	return jump == 1 || in_authority_silent;
}

FailoverRoster FailoverRoster::promoted(int in_seat, int in_epoch_arg) const {
	FailoverRoster next = *this;
	const int position = find_position(in_seat);
	if (position < 0) {
		return next;
	}
	next.epoch = in_epoch_arg;
	int out = 0;
	for (int i = position; i < count; i++) {
		next.order[out++] = order[i];
	}
	for (int i = 0; i < position; i++) {
		next.order[out++] = order[i];
	}
	return next;
}

FailoverRoster FailoverRoster::demoted(int in_seat) const {
	FailoverRoster next = *this;
	const int position = find_position(in_seat);
	if (position < 0) {
		return next;
	}
	for (int i = position; i + 1 < count; i++) {
		next.order[i] = order[i + 1];
	}
	next.order[count - 1] = uint8_t(in_seat);
	return next;
}

FailoverRoster FailoverRoster::removed(int in_seat) const {
	FailoverRoster next = *this;
	const int position = find_position(in_seat);
	if (position < 0 || count == 1) {
		return next;
	}
	for (int i = position; i + 1 < count; i++) {
		next.order[i] = order[i + 1];
	}
	next.count = count - 1;
	return next;
}
