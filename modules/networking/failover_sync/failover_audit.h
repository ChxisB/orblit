/**************************************************************************/
/*  failover_audit.h                                                      */

#pragma once

#include "failover_runner.h"
#include "failover_wire.h"

// The shadow's check of the host. The host says which inputs each tick ran
// with. The shadow runs those ticks on its own copy of the game and compares
// the result with the host's state. A state that the inputs do not explain
// comes from a host that is wrong or cheating. The first difference is kept,
// because later ones may only follow from it.
class FailoverAudit final {
public:
	struct Finding {
		// The tick of the host state that differed, or -1 when none did.
		int64_t tick = -1;
		// The first index of the envelope that differed. The first values are the inputs of each seat, then the state.
		int slot = -1;
	};

private:
	int players;
	Finding first;
	int64_t count = 0;

public:
	explicit FailoverAudit(int in_players) :
			players(in_players) {}

	// Runs `out_core` on to the tick of `in_packet` with the inputs the host
	// applied, and compares it with `in_envelope`, the host's state at that
	// tick. Does nothing when the packet lacks the inputs for a tick that
	// `out_core` has not run, or when `out_core` is already at that tick or past it.
	// `out_core` is left as the replay made it, so the caller adopts the host's state after.
	void audit(FailoverRunner &out_core, const FailoverStatePacket &in_packet, const int64_t *in_envelope);

	const Finding &get_first() const { return first; }
	// How many host states differed.
	int64_t get_count() const { return count; }
};
