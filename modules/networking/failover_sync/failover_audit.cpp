/**************************************************************************/
/*  failover_audit.cpp                                                    */

#include "failover_audit.h"

void FailoverAudit::audit(FailoverRunner &r_core, const FailoverStatePacket &p_packet, const int64_t *p_envelope) {
	// The block ends at the tick of the packet, one entry of `players` values for each tick.
	const int64_t first_tick = p_packet.tick - p_packet.applied_ticks + 1;
	const int64_t from = r_core.get_tick();
	if (from >= p_packet.tick || from + 1 < first_tick) {
		return;
	}
	for (int64_t tick = from + 1; tick <= p_packet.tick; tick++) {
		r_core.step_with(p_packet.applied.ptr() + (tick - first_tick) * players);
	}
	for (int slot = 0; slot < r_core.get_envelope_size(); slot++) {
		if (r_core.get_envelope()[slot] != p_envelope[slot]) {
			count++;
			if (first.tick < 0) {
				first.tick = p_packet.tick;
				first.slot = slot;
			}
			return;
		}
	}
}
