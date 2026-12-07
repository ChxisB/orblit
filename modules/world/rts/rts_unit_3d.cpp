/**************************************************************************/
/*  rts_unit_3d.cpp                                                       */

#include "rts_unit_3d.h"

#include "rts_match.h"

#include "core/object/class_registry.h"
#include "scene/stage/stage.h"

namespace {
constexpr float DEFAULT_HEALTH = 100.0f;
constexpr float DEFAULT_RADIUS = 0.5f;
} // namespace

void RtsUnit3D::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ENTER_STAGE: {
			if (RtsMatch *match = RtsMatch::find_for(this)) {
				match_id = match->get_instance_id();
				match->register_unit(this);
			}
		} break;
		case NOTIFICATION_EXIT_STAGE: {
			if (RtsMatch *match = get_match()) {
				match->unregister_unit(this);
			}
			match_id = ObjectID();
		} break;
	}
}

RtsMatch *RtsUnit3D::get_match() const {
	return Object::cast_to<RtsMatch>(ObjectRegistry::get_instance(match_id));
}

float RtsUnit3D::get_radius() const {
	return definition.is_valid() ? definition->get_radius() : DEFAULT_RADIUS;
}

float RtsUnit3D::get_max_health() const {
	return definition.is_valid() ? definition->get_max_health() : DEFAULT_HEALTH;
}

float RtsUnit3D::get_sight_range() const {
	return definition.is_valid() ? definition->get_sight_range() : 0.0f;
}

void RtsUnit3D::take_damage(float in_amount) {
	if (!alive || !Math::is_finite(in_amount) || in_amount <= 0.0f) {
		return;
	}
	health = MAX(health - in_amount, 0.0f);
	emit_signal(CACHED_NAME("health_changed"), health, get_max_health());
	if (health <= 0.0f) {
		_die();
	}
}

// The match hears of the death while the unit is still whole, so a handler can read its team and place.
void RtsUnit3D::_die() {
	alive = false;
	emit_signal(CACHED_NAME("died"));
	if (RtsMatch *match = get_match()) {
		match->report_death(this);
	}
	if (is_inside_stage()) {
		get_stage()->queue_delete(this);
	}
}

void RtsUnit3D::set_definition(const Ref<RtsUnitDefinition> &in_definition) {
	definition = in_definition;
	health = get_max_health();
}

void RtsUnit3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("get_match"), &RtsUnit3D::get_match);
	ClassRegistry::bind_method(D_METHOD("get_radius"), &RtsUnit3D::get_radius);
	ClassRegistry::bind_method(D_METHOD("get_max_health"), &RtsUnit3D::get_max_health);
	ClassRegistry::bind_method(D_METHOD("get_health"), &RtsUnit3D::get_health);
	ClassRegistry::bind_method(D_METHOD("is_alive"), &RtsUnit3D::is_alive);
	ClassRegistry::bind_method(D_METHOD("take_damage", "amount"), &RtsUnit3D::take_damage);

	ClassRegistry::bind_method(D_METHOD("set_team", "team"), &RtsUnit3D::set_team);
	ClassRegistry::bind_method(D_METHOD("get_team"), &RtsUnit3D::get_team);
	ClassRegistry::bind_method(D_METHOD("set_definition", "definition"), &RtsUnit3D::set_definition);
	ClassRegistry::bind_method(D_METHOD("get_definition"), &RtsUnit3D::get_definition);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "team", PROPERTY_HINT_RANGE, "0,7,1"), "set_team", "get_team");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "definition", PROPERTY_HINT_RESOURCE_TYPE, "RtsUnitDefinition"), "set_definition", "get_definition");

	ADD_SIGNAL(MethodInfo("health_changed", PropertyInfo(Variant::FLOAT, "health"), PropertyInfo(Variant::FLOAT, "max_health")));
	ADD_SIGNAL(MethodInfo("died"));
}
