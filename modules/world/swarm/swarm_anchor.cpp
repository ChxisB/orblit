/**************************************************************************/
/*  swarm_anchor.cpp                                                      */

#include "swarm_anchor.h"

#include "swarm_bulk.h"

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
static void destroy_mote_after_pass(const Ref<SwarmWorld> &p_world, int64_t p_bits) {
	const MoteId mote = MoteId::from_bits(uint64_t(p_bits));
	if (p_world->is_alive(mote)) {
		(void)p_world->destroy_mote(mote);
	}
}

void SwarmAnchor::_make_mote() {
	if (Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	swarm = get_stage()->get_swarm();
	if (swarm->is_locked()) {
		callable_mp(this, &SwarmAnchor::_spawn_mote).call_deferred();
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
			callable_mp_static(&destroy_mote_after_pass).bind(swarm, int64_t(mote.get_bits())).call_deferred();
		} else {
			(void)swarm->destroy_mote(mote);
		}
	}
	swarm.unref();
	mote = MoteId();
}

void SwarmAnchor::_notification(int p_what) {
	if (p_what == NOTIFICATION_ENTER_STAGE) {
		_make_mote();
	} else if (p_what == NOTIFICATION_EXIT_STAGE) {
		_destroy_mote();
	}
}

bool SwarmAnchor::_find_mote_property(const StringName &p_name, MoteProperty &r_property) const {
	const String name = p_name;
	if (swarm.is_null() || !name.begins_with(MOTE_PREFIX) || !swarm->is_alive(mote)) {
		return false;
	}
	const String rest = name.substr(strlen(MOTE_PREFIX));
	const int slash = rest.find_char('/');
	r_property.component = swarm->find_component(slash < 0 ? rest : rest.substr(0, slash));
	if (r_property.component == INVALID_COMPONENT || !swarm->has_component(mote, r_property.component)) {
		return false;
	}
	const SwarmComponent &info = swarm->get_component_info(r_property.component);
	if (info.is_tag()) {
		return slash < 0;
	}
	r_property.field = slash < 0 ? nullptr : info.find_field(rest.substr(slash + 1));
	return r_property.field != nullptr;
}

bool SwarmAnchor::_get(const StringName &p_name, Variant &r_ret) const {
	MoteProperty property;
	if (!_find_mote_property(p_name, property)) {
		return false;
	}
	if (!property.field) {
		r_ret = true;
		return true;
	}
	const uint8_t *value = swarm->get_component_data(mote, property.component);
	r_ret = SwarmBulk::read_field(property.field->type, value + property.field->offset);
	return true;
}

bool SwarmAnchor::_set(const StringName &p_name, const Variant &p_value) {
	MoteProperty property;
	if (!_find_mote_property(p_name, property) || !property.field) {
		return false;
	}
	uint8_t *value = swarm->get_component_data(mote, property.component);
	return SwarmBulk::write_field(property.field->type, p_value, value + property.field->offset);
}

void SwarmAnchor::_get_property_list(List<PropertyInfo> *p_list) const {
	if (swarm.is_null() || !swarm->is_alive(mote)) {
		return;
	}
	for (ComponentId id = 0; id < swarm->get_component_count(); id++) {
		if (!swarm->has_component(mote, id)) {
			continue;
		}
		const SwarmComponent &info = swarm->get_component_info(id);
		// A slash in the name would read as the start of a field, so such a component is not listed.
		if (String(info.name).contains_char('/')) {
			continue;
		}
		const String path = String(MOTE_PREFIX) + info.name;
		if (info.is_tag()) {
			p_list->push_back(PropertyInfo(Variant::BOOL, path, PROPERTY_HINT_NONE, "", PROPERTY_USAGE_EDITOR | PROPERTY_USAGE_READ_ONLY));
		}
		for (const SwarmField &field : info.fields) {
			p_list->push_back(PropertyInfo(SwarmBulk::get_held_type(field.type), path + "/" + field.name, PROPERTY_HINT_NONE, "", PROPERTY_USAGE_EDITOR));
		}
	}
}
