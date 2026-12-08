/**************************************************************************/
/*  swarm_anchor.cpp                                                      */

#include "swarm_anchor.h"

#include "core/config/engine.h"
#include "core/object/class_registry.h"
#include "scene/stage/stage.h"

void SwarmAnchor::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_template", "template"), &SwarmAnchor::set_template);
	ClassRegistry::bind_method(D_METHOD("get_template"), &SwarmAnchor::get_template);
	ClassRegistry::bind_method(D_METHOD("get_mote"), &SwarmAnchor::get_mote);
	ClassRegistry::bind_method(D_METHOD("get_swarm"), &SwarmAnchor::get_swarm);

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "template", PROPERTY_HINT_RESOURCE_TYPE, "SwarmTemplate"), "set_template", "get_template");
}

void SwarmAnchor::_make_mote() {
	if (Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	swarm = get_stage()->get_swarm();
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
		(void)swarm->destroy_mote(mote);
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
