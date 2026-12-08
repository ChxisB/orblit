/**************************************************************************/
/*  swarm_system.h                                                        */

#pragma once

#include "command_buffer.h"
#include "swarm_query.h"

#include "core/object/orblit_virtual.gen.h"
#include "core/object/ref_counted.h"
#include "core/variant/dictionary.h"

struct SwarmSystemDesc;

// Work done on every table a query matches. The schedule calls `run` once for each table that has motes.
// A system changes values in the span directly. It records creating, destroying, adding and removing in
// `in_commands`, which the schedule applies after the system has seen every table.
//
// A native class overrides `run`. A script or a native extension overrides `_run` instead, and gets the
// span as a Dictionary of packed arrays that the default `run` copies in and out.
//
// A native class that knows its own columns overrides `describe` too, so a script adds it with no terms.
class SwarmSystem : public RefCounted {
	ORBLIT_CLASS(SwarmSystem, RefCounted);

	ORBLIT_VIRTUAL2(_run, Dictionary, double)

protected:
	static void register_members();

public:
	virtual void run(const SwarmSpan &in_span, double in_delta_arg, CommandBuffer &in_commands);
	// Adds what the system needs to `out_desc_arg`, which holds what the script asked for: its columns, whether it
	// is parallel, what it writes, and the system to run when that is not this one. The schedule calls it
	// when a script adds the system. False, with the reason printed, keeps the system out of the schedule.
	[[nodiscard]] virtual bool describe(const SwarmWorld &in_world, SwarmSystemDesc &out_desc_arg) const;
};
