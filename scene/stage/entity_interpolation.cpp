/**************************************************************************/
/*  entity_interpolation.cpp                                              */

#include "scene/stage/entity.h"
#include "scene/stage/stage.h"

// A node's own mode wins. Only an inheriting node takes what it is handed.
static bool entity_interpolation_for_mode(Entity::PhysicsInterpolationMode in_mode, bool in_inherited) {
	switch (in_mode) {
		case Entity::PHYSICS_INTERPOLATION_MODE_OFF:
			return false;
		case Entity::PHYSICS_INTERPOLATION_MODE_ON:
			return true;
		default:
			return in_inherited;
	}
}

bool Entity::_inherited_physics_interpolation() const {
	// A root interpolates unless told otherwise.
	return !data.parent || data.parent->is_physics_interpolated();
}

void Entity::_propagate_physics_interpolated(bool in_interpolated) {
	const bool interpolated = entity_interpolation_for_mode(data.physics_interpolation_mode, in_interpolated);
	// Descendants follow this node, so an unchanged node ends the walk.
	if (data.physics_interpolated == interpolated) {
		return;
	}
	data.physics_interpolated = interpolated;

	// Derived classes tell their server objects about the change here.
	_physics_interpolated_changed();
	update_configuration_warnings();

	_visit_children_blocked([interpolated](Entity *in_child) {
		in_child->_propagate_physics_interpolated(interpolated);
	});
}

void Entity::_propagate_physics_interpolation_reset_requested(bool in_requested) {
	if (is_physics_interpolated()) {
		data.physics_interpolation_reset_requested = in_requested;
	}

	_visit_children_blocked([in_requested](Entity *in_child) {
		in_child->_propagate_physics_interpolation_reset_requested(in_requested);
	});
}

void Entity::_physics_interpolated_changed() {}

void Entity::set_physics_interpolation_mode(PhysicsInterpolationMode in_mode) {
	RETURN_IF_WRONG_THREAD
	if (data.physics_interpolation_mode == in_mode) {
		return;
	}
	data.physics_interpolation_mode = in_mode;

	// Outside a stage the parent is not consulted until the node enters.
	const bool inherited = !is_inside_stage() || _inherited_physics_interpolation();
	_propagate_physics_interpolated(entity_interpolation_for_mode(in_mode, inherited));

	// Switching it on mid-flight would blend from a stale transform.
	if (is_physics_interpolated() && is_inside_stage()) {
		propagate_notification(NOTIFICATION_RESET_PHYSICS_INTERPOLATION);
	}
}

bool Entity::is_physics_interpolated_and_enabled() const {
	return Stage::is_fti_enabled() && is_physics_interpolated();
}

void Entity::reset_physics_interpolation() {
	if (!Stage::is_fti_enabled() || !is_inside_stage()) {
		return;
	}
	propagate_notification(NOTIFICATION_RESET_PHYSICS_INTERPOLATION);

	// An explicit reset means the caller owns the ordering. A deferred automatic reset would undo it.
	_propagate_physics_interpolation_reset_requested(false);
}
