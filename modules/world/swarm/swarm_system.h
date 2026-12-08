/**************************************************************************/
/*  swarm_system.h                                                        */

#pragma once

#include "command_buffer.h"
#include "swarm_query.h"

#include "core/object/orblit_virtual.gen.h"
#include "core/object/ref_counted.h"
#include "core/variant/dictionary.h"

// Work done on every table a query matches. The schedule calls `run` once for each table that has motes.
// A system changes values in the span directly. It records creating, destroying, adding and removing in
// `in_commands`, which the schedule applies after the system has seen every table.
//
// A native class overrides `run`. A script or a native extension overrides `_run` instead, and gets the
// span as a Dictionary of packed arrays that the default `run` copies in and out.
class SwarmSystem : public RefCounted {
	ORBLIT_CLASS(SwarmSystem, RefCounted);

	ORBLIT_VIRTUAL2(_run, Dictionary, double)

protected:
	static void register_members();

public:
	virtual void run(const SwarmSpan &in_span, double in_delta_arg, CommandBuffer &in_commands);
};
