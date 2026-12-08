/**************************************************************************/
/*  swarm_debugger.h                                                      */

#pragma once

#include "core/variant/array.h"

class SwarmSchedule;

// Answers the editor's Swarm tab. The tab sends "swarm:snapshot" and the game replies with the same name.
class SwarmDebugger {
public:
	// The reply is [mote_count, parallel_enabled, tables, systems]. A table is [components, motes] and an
	// empty table is left out. A system is [name, phase, parallel, usec]. An empty array means the game has
	// no Swarm world.
	[[nodiscard]] static Array make_snapshot(const SwarmSchedule &in_schedule);

	static void initialize();
	static void deinitialize();
};
