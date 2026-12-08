/**************************************************************************/
/*  swarm_lifetime_system.h                                               */

#pragma once

#include "swarm_source.h"
#include "swarm_system.h"

// Ends motes in native code. Each run takes the frame time off a float field, on every worker thread, and
// destroys the mote when the field reaches zero. It suits shots, sparks and anything else that expires.
//
// The source is written "Component.field". A schedule reads it when a script adds the system and runs a
// copy, so a later change does nothing.
class SwarmLifetimeSystem final : public SwarmSystem {
	ORBLIT_CLASS(SwarmLifetimeSystem, SwarmSystem);

	String remaining_source;
	// Found on the copy a schedule runs. Until then the system runs nothing.
	SwarmSource remaining;

protected:
	static void register_members();

public:
	void set_remaining_source(const String &in_source) { remaining_source = in_source; }
	[[nodiscard]] String get_remaining_source() const { return remaining_source; }

	void run(const SwarmSpan &in_span, double in_delta_arg, CommandBuffer &in_commands) override;
	[[nodiscard]] bool describe(const SwarmWorld &in_world, SwarmSystemDesc &out_desc_arg) const override;
};
