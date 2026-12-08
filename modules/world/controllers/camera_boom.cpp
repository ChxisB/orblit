/**************************************************************************/
/*  camera_boom.cpp                                                       */

#include "camera_boom.h"

#include "boom_math.h"

#include "core/object/class_registry.h"
#include "scene/spatial/physics/collision_object_spatial.h"
#include "systems/physics_spatial/direct_states/physics_direct_space_state_spatial.h"

CameraBoom3D::CameraBoom3D() {
	probe.instantiate();
	probe->set_radius(probe_radius);
	sweep.shape_rid = probe->get_rid();
	sweep.collision_mask = mask;
}

void CameraBoom3D::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ENTER_STAGE: {
			_collect_excluded();
			// The first follow lands on the goal. It does not ease out from zero.
			has_followed = false;
		} break;
	}
}

// A player body that hits its own camera collapses the arm at every distance.
void CameraBoom3D::_collect_excluded() {
	sweep.exclude.clear();
	for (Entity *ancestor = get_parent(); ancestor != nullptr; ancestor = ancestor->get_parent()) {
		if (const CollisionObject3D *body = Object::cast_to<CollisionObject3D>(ancestor)) {
			sweep.exclude.insert(body->get_rid());
		}
	}
}

Entity3D *CameraBoom3D::get_held() const {
	for (int i = 0; i < get_child_count(); i++) {
		if (Entity3D *child = Object::cast_to<Entity3D>(get_child(i))) {
			return child;
		}
	}
	return nullptr;
}

// How far along the path the probe gets before it meets something, less the margin.
float CameraBoom3D::_get_reach(const Vector3 &in_pivot, const Vector3 &in_target) const {
	const float path = in_pivot.distance_to(in_target);
	real_t safe = 1;
	real_t unsafe = 1;
	sweep.transform = Transform3D(Basis(), in_pivot);
	sweep.motion = in_target - in_pivot;
	get_world_3d()->get_direct_space_state()->cast_motion(sweep, safe, unsafe);
	if (safe >= 1) {
		return path;
	}
	return MAX(float(safe) * path - margin, 0.0f);
}

// The shake is a turn on the held node, added to whatever turn the node already has.
// shortcut: the swap subtracts Euler angles, which is exact only for the small turns a shake makes. Keep the shake under about 10 degrees.
void CameraBoom3D::_shake_held(float in_delta_arg) {
	trauma = CameraTrauma::step(trauma, in_delta_arg);
	Entity3D *camera = get_held();
	if (camera == nullptr) {
		return;
	}
	const Vector3 shake = shake_angle > 0.0f ? CameraTrauma::shake(shake_angle, trauma) : Vector3();
	if (shake != applied_shake) {
		camera->set_rotation(camera->get_rotation() - applied_shake + shake);
		applied_shake = shake;
	}
}

void CameraBoom3D::follow(float in_delta_arg) {
	if (!is_inside_stage()) {
		return;
	}
	const Vector3 pivot = get_global_position();
	trailing_pivot = has_followed ? trail_pivot(trailing_pivot, pivot, camera_lag, in_delta_arg) : pivot;
	shoulder_side = has_followed ? ease_side(shoulder_side, swap_shoulder, shoulder_swap_speed, in_delta_arg) : (swap_shoulder ? -1.0f : 1.0f);
	// The sweep still starts at the real pivot, so a trailing camera does not start inside a wall behind the player.
	const Vector3 target = boom_target(pivot, get_global_basis(), Vector2(shoulder_offset.x * shoulder_side, shoulder_offset.y), length) + (trailing_pivot - pivot);
	const Vector3 path = target - pivot;
	if (path.length_squared() <= CMP_EPSILON2) {
		hit_length = 0.0f;
	} else {
		const float goal = _get_reach(pivot, target);
		hit_length = has_followed ? ease_length(hit_length, goal, ease_speed, in_delta_arg) : goal;
	}
	has_followed = true;

	if (Entity3D *camera = get_held()) {
		camera->set_global_position(pivot + path.normalized() * hit_length);
	}
	_shake_held(in_delta_arg);
}

void CameraBoom3D::set_probe_radius(float in_radius) {
	probe_radius = MAX(in_radius, 0.0f);
	probe->set_radius(probe_radius);
}

void CameraBoom3D::set_mask(uint32_t in_mask_arg) {
	mask = in_mask_arg;
	sweep.collision_mask = mask;
}

void CameraBoom3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("add_trauma", "amount"), &CameraBoom3D::add_trauma);
	ClassRegistry::bind_method(D_METHOD("get_hit_length"), &CameraBoom3D::get_hit_length);

	ClassRegistry::bind_method(D_METHOD("set_length", "length"), &CameraBoom3D::set_length);
	ClassRegistry::bind_method(D_METHOD("get_length"), &CameraBoom3D::get_length);
	ClassRegistry::bind_method(D_METHOD("set_shoulder_offset", "offset"), &CameraBoom3D::set_shoulder_offset);
	ClassRegistry::bind_method(D_METHOD("get_shoulder_offset"), &CameraBoom3D::get_shoulder_offset);
	ClassRegistry::bind_method(D_METHOD("set_probe_radius", "radius"), &CameraBoom3D::set_probe_radius);
	ClassRegistry::bind_method(D_METHOD("get_probe_radius"), &CameraBoom3D::get_probe_radius);
	ClassRegistry::bind_method(D_METHOD("set_collision_mask", "mask"), &CameraBoom3D::set_mask);
	ClassRegistry::bind_method(D_METHOD("get_collision_mask"), &CameraBoom3D::get_mask);
	ClassRegistry::bind_method(D_METHOD("set_margin", "margin"), &CameraBoom3D::set_margin);
	ClassRegistry::bind_method(D_METHOD("get_margin"), &CameraBoom3D::get_margin);
	ClassRegistry::bind_method(D_METHOD("set_ease_speed", "speed"), &CameraBoom3D::set_ease_speed);
	ClassRegistry::bind_method(D_METHOD("get_ease_speed"), &CameraBoom3D::get_ease_speed);
	ClassRegistry::bind_method(D_METHOD("set_swap_shoulder", "swap"), &CameraBoom3D::set_swap_shoulder);
	ClassRegistry::bind_method(D_METHOD("is_swap_shoulder"), &CameraBoom3D::is_swap_shoulder);
	ClassRegistry::bind_method(D_METHOD("set_shoulder_swap_speed", "speed"), &CameraBoom3D::set_shoulder_swap_speed);
	ClassRegistry::bind_method(D_METHOD("get_shoulder_swap_speed"), &CameraBoom3D::get_shoulder_swap_speed);
	ClassRegistry::bind_method(D_METHOD("set_camera_lag", "lag"), &CameraBoom3D::set_camera_lag);
	ClassRegistry::bind_method(D_METHOD("get_camera_lag"), &CameraBoom3D::get_camera_lag);
	ClassRegistry::bind_method(D_METHOD("set_shake_angle", "angle"), &CameraBoom3D::set_shake_angle);
	ClassRegistry::bind_method(D_METHOD("get_shake_angle"), &CameraBoom3D::get_shake_angle);

	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "length", PROPERTY_HINT_RANGE, "0,20,0.1,or_greater,suffix:m"), "set_length", "get_length");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "shoulder_offset", PROPERTY_HINT_RANGE, "-3,3,0.05,or_less,or_greater,suffix:m"), "set_shoulder_offset", "get_shoulder_offset");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "probe_radius", PROPERTY_HINT_RANGE, "0,2,0.01,or_greater,suffix:m"), "set_probe_radius", "get_probe_radius");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "collision_mask", PROPERTY_HINT_LAYERS_3D_PHYSICS), "set_collision_mask", "get_collision_mask");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "margin", PROPERTY_HINT_RANGE, "0,1,0.01,or_greater,suffix:m"), "set_margin", "get_margin");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "ease_speed", PROPERTY_HINT_RANGE, "0,30,0.1,or_greater"), "set_ease_speed", "get_ease_speed");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "swap_shoulder"), "set_swap_shoulder", "is_swap_shoulder");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "shoulder_swap_speed", PROPERTY_HINT_RANGE, "0,30,0.1,or_greater"), "set_shoulder_swap_speed", "get_shoulder_swap_speed");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "camera_lag", PROPERTY_HINT_RANGE, "0,1,0.01,or_greater,suffix:s"), "set_camera_lag", "get_camera_lag");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "shake_angle", PROPERTY_HINT_RANGE, "0,10,0.1,radians_as_degrees"), "set_shake_angle", "get_shake_angle");
}
