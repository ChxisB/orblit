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
//
// While the mote lives, the anchor lists what it holds as properties named "mote/Component/field", typed
// from the component's schema, so the inspector of a running game shows and edits them. A tag is a bool
// that cannot be changed. None of them is saved with a scene.
class SwarmAnchor final : public Entity {
	ORBLIT_CLASS(SwarmAnchor, Entity);

	static constexpr const char *MOTE_PREFIX = "mote/";

	Ref<SwarmTemplate> mote_template;
	// Kept so the mote is destroyed in the world that made it, even when the stage is already going away.
	Ref<SwarmWorld> swarm;
	MoteId mote;

	// What a "mote/Component/field" property points at. `field` is nullptr for a tag.
	struct MoteProperty {
		ComponentId component = INVALID_COMPONENT;
		const SwarmField *field = nullptr;
	};

	void _make_mote();
	void _spawn_mote();
	void _destroy_mote();
	// False when the name is not such a property, or the live mote lacks the component or the field.
	[[nodiscard]] bool _find_mote_property(const StringName &in_name_arg, MoteProperty &out_property) const;

protected:
	void _notification(int in_what);
	bool _set(const StringName &in_name_arg, const Variant &in_value);
	bool _get(const StringName &in_name_arg, Variant &out_ret) const;
	void _get_property_list(List<PropertyInfo> *in_list_arg) const;
	static void register_members();

public:
	void set_template(const Ref<SwarmTemplate> &in_template) { mote_template = in_template; }
	[[nodiscard]] Ref<SwarmTemplate> get_template() const { return mote_template; }
	// The id of the mote while the anchor is in a stage, and 0 otherwise.
	[[nodiscard]] int64_t get_mote() const { return int64_t(mote.get_bits()); }
	[[nodiscard]] Ref<SwarmWorld> get_swarm() const { return swarm; }
};
