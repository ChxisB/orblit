/**************************************************************************/
/*  failover_audit.cpp                                                    */

#include "failover_audit.h"

void FailoverAudit::audit(FailoverRunner &out_core, const FailoverStatePacket &in_packet, const int64_t *in_envelope) {
	// The block ends at the tick of the packet, one entry of `players` values for each tick.
	const int64_t first_tick = in_packet.tick - in_packet.applied_ticks + 1;
	const int64_t from = out_core.get_tick();
	if (from >= in_packet.tick || from + 1 < first_tick) {
		return;
	}
	for (int64_t tick = from + 1; tick <= in_packet.tick; tick++) {
		out_core.step_with(in_packet.applied.ptr() + (tick - first_tick) * players);
	}
	for (int slot = 0; slot < out_core.get_envelope_size(); slot++) {
		if (out_core.get_envelope()[slot] != in_envelope[slot]) {
			count++;
			if (first.tick < 0) {
				first.tick = in_packet.tick;
				first.slot = slot;
			}
			return;
		}
	}
}
