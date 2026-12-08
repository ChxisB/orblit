/**************************************************************************/
/*  swarm_motion_system.h                                                 */

#pragma once

#include "swarm_source.h"
#include "swarm_system.h"

// Moves motes in native code. Each run adds velocity times the frame time to a position, on every worker
// thread. It is the loop a game with many moving things would otherwise write in a script.
//
// Both sources are written "Component.field". The position is a Vector2, a Vector3, or a Transform3D whose
// origin moves. The velocity is a Vector2 for a Vector2 position and a Vector3 for the others. A schedule
// reads the sources when a script adds the system and runs a copy, so a later change does nothing and one
// system can be added under two names.
class SwarmMotionSystem final : public SwarmSystem {
	ORBLIT_CLASS(SwarmMotionSystem, SwarmSystem);

	String position_source;
	String velocity_source;
	// Found on the copy a schedule runs. Until then the system runs nothing.
	SwarmSource position;
	SwarmSource velocity;

	// What is wrong with the sources, or an empty string when `position` and `velocity` are filled in.
	[[nodiscard]] String _read_sources(const SwarmWorld &in_world);

protected:
	static void register_members();

public:
	void set_position_source(const String &in_source) { position_source = in_source; }
	[[nodiscard]] String get_position_source() const { return position_source; }
	void set_velocity_source(const String &in_source) { velocity_source = in_source; }
	[[nodiscard]] String get_velocity_source() const { return velocity_source; }

	void run(const SwarmSpan &in_span, double in_delta_arg, CommandBuffer &in_commands) override;
	[[nodiscard]] bool describe(const SwarmWorld &in_world, SwarmSystemDesc &out_desc_arg) const override;
};
