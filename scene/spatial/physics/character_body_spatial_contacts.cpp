/**************************************************************************/
/*  character_body_spatial_contacts.cpp                                   */

#include "core/object/class_registry.h"
#include "scene/spatial/physics/character_body_spatial.h"

PS3DT::MotionParameters CharacterBody3D::_floor_probe() const {
	// Snap by at least the margin so the floor state stays consistent.
	PS3DT::MotionParameters probe(get_global_transform(), -up_direction * MAX(floor_snap_length, margin), margin);
	probe.max_collisions = 4;
	probe.recovery_as_collision = true; // Also report collisions generated only from recovery.
	probe.collide_separation_ray = true;
	return probe;
}

void CharacterBody3D::apply_floor_snap() {
	if (collision_state.floor) {
		return;
	}
	PS3DT::MotionParameters probe = _floor_probe();
	PS3DT::MotionResult result;
	if (!move_and_collide(probe, result, true, false)) {
		return;
	}
	CollisionState found;
	_set_collision_direction(result, found, { true, false, false });
	if (!found.floor) {
		return;
	}
	// Move along the up axis only. Getting the body unstuck may push it
	// sideways, and earlier moves have already freed it.
	if (result.travel.length() > margin) {
		probe.from.origin += up_direction * up_direction.dot(result.travel);
	}
	set_global_transform(probe.from);
}

void CharacterBody3D::_snap_on_floor(bool in_was_on_floor, bool in_rising) {
	if (in_was_on_floor && !in_rising) {
		apply_floor_snap();
	}
}

bool CharacterBody3D::_on_floor_if_snapped(bool in_was_on_floor, bool in_rising) {
	if (up_direction == Vector3() || collision_state.floor || !in_was_on_floor || in_rising) {
		return false;
	}
	PS3DT::MotionResult result;
	if (!move_and_collide(_floor_probe(), result, true, false)) {
		return false;
	}
	CollisionState found;
	_set_collision_direction(result, found, {}); // Only look.
	return found.floor;
}

void CharacterBody3D::_set_collision_direction(const PS3DT::MotionResult &in_result, CollisionState &r_found, CollisionState in_apply) {
	r_found = CollisionState();
	const bool was_on_wall = collision_state.wall;
	const Vector3 previous_wall_normal = wall_normal;
	real_t floor_depth = -1.0;
	real_t wall_depth = -1.0;
	Vector3 wall_normal_sum;
	Vector3 counted_normal; // Walls that share a normal count once.
	int wall_count = 0;

	for (int i = in_result.collision_count - 1; i >= 0; i--) {
		const PS3DT::MotionCollision &collision = in_result.collisions[i];
		if (motion_mode == MOTION_MODE_GROUNDED && _take_floor_or_ceiling(collision, in_apply, r_found, floor_depth)) {
			continue;
		}
		r_found.wall = true;
		if (in_apply.wall && collision.depth > wall_depth) {
			wall_depth = collision.depth;
			_take_wall(collision);
		}
		if (!collision.normal.is_equal_approx(counted_normal)) {
			counted_normal = collision.normal;
			wall_normal_sum += collision.normal;
			wall_count++;
		}
	}

	// Walls that lean against each other can carry the body like a floor.
	if (motion_mode != MOTION_MODE_GROUNDED || r_found.floor || wall_count < 2) {
		return;
	}
	wall_normal_sum.normalize();
	if (!_is_floor_angle(Math::acos(wall_normal_sum.dot(up_direction)))) {
		return;
	}
	r_found.floor = true;
	r_found.wall = false;
	if (in_apply.floor) {
		collision_state.floor = true;
		floor_normal = wall_normal_sum;
	}
	if (in_apply.wall) {
		collision_state.wall = was_on_wall;
		wall_normal = previous_wall_normal;
	}
}

bool CharacterBody3D::_take_floor_or_ceiling(const PS3DT::MotionCollision &in_collision, CollisionState in_apply, CollisionState &r_found, real_t &r_floor_depth) {
	if (_is_floor_angle(in_collision.get_angle(up_direction))) {
		r_found.floor = true;
		if (in_apply.floor && in_collision.depth > r_floor_depth) {
			collision_state.floor = true;
			floor_normal = in_collision.normal;
			r_floor_depth = in_collision.depth;
			_set_platform_data(in_collision);
		}
		return true;
	}
	if (!_is_floor_angle(in_collision.get_angle(-up_direction))) {
		return false;
	}
	r_found.ceiling = true;
	if (in_apply.ceiling) {
		platform_ceiling_velocity = in_collision.collider_velocity;
		ceiling_normal = in_collision.normal;
		collision_state.ceiling = true;
	}
	return true;
}

void CharacterBody3D::_take_wall(const PS3DT::MotionCollision &in_collision) {
	collision_state.wall = true;
	wall_normal = in_collision.normal;
	// Another character is never a platform to ride.
	if (ObjectRegistry::get_instance<CharacterBody3D>(in_collision.collider_id) == nullptr) {
		_set_platform_data(in_collision);
	}
}

void CharacterBody3D::_set_platform_data(const PS3DT::MotionCollision &in_collision) {
	PhysicsDirectBodyState3D *state = PhysicsSystem3D::get_singleton()->body_get_direct_state(in_collision.collider);
	if (state == nullptr) {
		return;
	}
	platform_rid = in_collision.collider;
	platform_object_id = in_collision.collider_id;
	platform_velocity = in_collision.collider_velocity;
	platform_angular_velocity = in_collision.collider_angular_velocity;
	platform_layer = state->get_collision_layer();
}
