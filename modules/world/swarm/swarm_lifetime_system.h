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
	void set_remaining_source(const String &p_source) { remaining_source = p_source; }
	[[nodiscard]] String get_remaining_source() const { return remaining_source; }

	void run(const SwarmSpan &p_span, double p_delta, CommandBuffer &p_commands) override;
	[[nodiscard]] bool describe(const SwarmWorld &p_world, SwarmSystemDesc &r_desc) const override;
};
