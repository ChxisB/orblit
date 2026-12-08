/**************************************************************************/
/*  swarm_system.h                                                        */

#pragma once

#include "command_buffer.h"
#include "swarm_query.h"

#include "core/object/ref_counted.h"

// Work done on every table a query matches. The schedule calls `run` once for each table that has motes.
// A system changes values in the span directly. It records creating, destroying, adding and removing in
// `in_commands`, which the schedule applies after the system has seen every table.
class SwarmSystem : public RefCounted {
	ORBLIT_SOFTCLASS(SwarmSystem, RefCounted);

public:
	virtual void run(const SwarmSpan &in_span, double in_delta_arg, CommandBuffer &in_commands) = 0;
};
