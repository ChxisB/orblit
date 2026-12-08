/**************************************************************************/
/*  swarm_anchor.cpp                                                      */

#include "swarm_anchor.h"

#include "core/config/engine.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "scene/stage/stage.h"

void SwarmAnchor::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_template", "template"), &SwarmAnchor::set_template);
	ClassRegistry::bind_method(D_METHOD("get_template"), &SwarmAnchor::get_template);
	ClassRegistry::bind_method(D_METHOD("get_mote"), &SwarmAnchor::get_mote);
	ClassRegistry::bind_method(D_METHOD("get_swarm"), &SwarmAnchor::get_swarm);

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "template", PROPERTY_HINT_RESOURCE_TYPE, "SwarmTemplate"), "set_template", "get_template");
}

// A system can free an anchor while the world is locked, and the world refuses the change then. The mote
// goes at the end of the frame, so it does not stay in the world with nothing to own it.
static void destroy_mote_after_pass(const Ref<SwarmWorld> &in_world, int64_t in_bits_arg) {
	const MoteId mote = MoteId::from_bits(uint64_t(in_bits_arg));
	if (in_world->is_alive(mote)) {
		(void)in_world->destroy_mote(mote);
	}
}

void SwarmAnchor::_make_mote() {
	if (Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	swarm = get_stage()->get_swarm();
	if (swarm->is_locked()) {
		member_callable(this, &SwarmAnchor::_spawn_mote).call_deferred();
		return;
	}
	_spawn_mote();
}

// Runs at once or at the end of the frame, so the anchor may have left the stage or spawned already.
void SwarmAnchor::_spawn_mote() {
	if (swarm.is_null() || mote.is_valid()) {
		return;
	}
	if (mote_template.is_null()) {
		mote = swarm->create_mote(ComponentSet());
		return;
	}
	LocalVector<MoteId> made;
	if (mote_template->spawn(*swarm.ptr(), 1, made)) {
		mote = made[0];
	}
}

void SwarmAnchor::_destroy_mote() {
	if (swarm.is_valid() && swarm->is_alive(mote)) {
		if (swarm->is_locked()) {
			static_callable(&destroy_mote_after_pass).bind(swarm, int64_t(mote.get_bits())).call_deferred();
		} else {
			(void)swarm->destroy_mote(mote);
		}
	}
	swarm.unref();
	mote = MoteId();
}

void SwarmAnchor::_notification(int in_what) {
	if (in_what == NOTIFICATION_ENTER_STAGE) {
		_make_mote();
	} else if (in_what == NOTIFICATION_EXIT_STAGE) {
		_destroy_mote();
	}
}
