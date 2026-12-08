/**************************************************************************/
/*  swarm_anchor.h                                                        */

#pragma once

#include "swarm_template.h"

#include "scene/stage/entity.h"

// Ties a scene node to a mote. The mote is made when the anchor enters a stage, from the template if it has
// one and with no components if it does not, and it is destroyed when the anchor leaves. A mote that a
// system destroyed earlier is left alone. The template is read when the anchor enters, so a new one takes
// effect the next time. A stage that is only an editor makes no mote.
//
// The anchor does not copy values between the node and the mote. A system reads the mote through
// `get_mote()` and the world the stage owns.
class SwarmAnchor final : public Entity {
	ORBLIT_CLASS(SwarmAnchor, Entity);

	Ref<SwarmTemplate> mote_template;
	// Kept so the mote is destroyed in the world that made it, even when the stage is already going away.
	Ref<SwarmWorld> swarm;
	MoteId mote;

	void _make_mote();
	void _spawn_mote();
	void _destroy_mote();

protected:
	void _notification(int in_what);
	static void register_members();

public:
	void set_template(const Ref<SwarmTemplate> &in_template) { mote_template = in_template; }
	[[nodiscard]] Ref<SwarmTemplate> get_template() const { return mote_template; }
	// The id of the mote while the anchor is in a stage, and 0 otherwise.
	[[nodiscard]] int64_t get_mote() const { return int64_t(mote.get_bits()); }
	[[nodiscard]] Ref<SwarmWorld> get_swarm() const { return swarm; }
};
