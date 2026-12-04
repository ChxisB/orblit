/**************************************************************************/
/*  virtual_camera.cpp                                                    */

#pragma once

#include "virtual_camera.h"

#include "camera_groups.h"
#include "smoothing.h"

#include "core/config/engine.h"
#include "core/object/class_registry.h"
#include "scene/stage/stage.h"

namespace {
// Unique across every shot, so two shots never tie.
uint64_t next_stamp() {
	static uint64_t last = 0;
	return ++last;
}
} // namespace

VirtualCamera3D::VirtualCamera3D() {
	add_to_group(CameraGroups::shots());
	set_run_priority(CameraOrder::SHOT);
	stamp = next_stamp();
}

void VirtualCamera3D::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ENTER_STAGE: {
			leaving = false;
			has_stepped = false;
			_announce_rank();
		} break;

		case NOTIFICATION_START: {
			_resolve_targets();
			_update_frame();
		} break;

		case NOTIFICATION_EXIT_STAGE: {
			// The group still lists this shot while the notification runs, so the shot excludes itself.
			leaving = true;
			_announce_rank();
		} break;

		case NOTIFICATION_FRAME: {
			step(float(get_frame_delta()));
		} break;
	}
}

void VirtualCamera3D::_resolve_targets() {
	follow.resolve(this, follow_path);
	look.resolve(this, look_path);
}

// A shot with nothing to follow has no work to do, so it stays out of the frame loop.
void VirtualCamera3D::_update_frame() {
	const bool wants_frame = !follow_path.is_empty() || !look_path.is_empty();
	set_frame_enabled(wants_frame && is_inside_stage() && !Engine::get_singleton()->is_editor_hint());
}

void VirtualCamera3D::_announce_rank() const {
	if (is_inside_stage()) {
		get_stage()->call_group(CameraGroups::directors(), CACHED_NAME("reselect"));
	}
}

void VirtualCamera3D::step(float in_delta_arg) {
	if (!enabled) {
		return;
	}
	if (const Entity3D *chased = follow.get()) {
		const Vector3 goal = chased->get_global_position() + follow_offset;
		const Vector3 here = get_global_position();
		set_global_position(has_stepped ? here.lerp(goal, smooth_factor(follow_speed, in_delta_arg)) : goal);
	}
	if (const Entity3D *aimed = look.get()) {
		// Slerp needs a pure rotation, and a scaled shot or parent would give it one that is not.
		const Basis current = get_global_basis().orthonormalized();
		const Basis goal = look_goal(current, get_global_position(), aimed->get_global_position());
		set_global_basis(has_stepped ? current.slerp(goal, smooth_factor(look_speed, in_delta_arg)) : goal);
	}
	has_stepped = true;
}

void VirtualCamera3D::set_priority(int in_priority) {
	priority = in_priority;
	_announce_rank();
}

void VirtualCamera3D::set_enabled(bool in_enabled) {
	if (!in_enabled && !enabled) {
		return;
	}
	if (in_enabled) {
		stamp = next_stamp();
		// A shot that was off has not tracked its targets, so it lands on them instead of gliding from where it stopped.
		has_stepped = has_stepped && enabled;
	}
	enabled = in_enabled;
	_announce_rank();
}

void VirtualCamera3D::set_follow_target(const EntityPath &in_path) {
	follow_path = in_path;
	if (is_ready()) {
		_resolve_targets();
		_update_frame();
	}
}

void VirtualCamera3D::set_look_target(const EntityPath &in_path) {
	look_path = in_path;
	if (is_ready()) {
		_resolve_targets();
		_update_frame();
	}
}

void VirtualCamera3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("step", "delta"), &VirtualCamera3D::step);

	ClassRegistry::bind_method(D_METHOD("set_priority", "priority"), &VirtualCamera3D::set_priority);
	ClassRegistry::bind_method(D_METHOD("get_priority"), &VirtualCamera3D::get_priority);
	ClassRegistry::bind_method(D_METHOD("set_enabled", "enabled"), &VirtualCamera3D::set_enabled);
	ClassRegistry::bind_method(D_METHOD("is_enabled"), &VirtualCamera3D::is_enabled);
	ClassRegistry::bind_method(D_METHOD("set_fov", "fov"), &VirtualCamera3D::set_fov);
	ClassRegistry::bind_method(D_METHOD("get_fov"), &VirtualCamera3D::get_fov);

	ClassRegistry::bind_method(D_METHOD("set_blend_time", "seconds"), &VirtualCamera3D::set_blend_time);
	ClassRegistry::bind_method(D_METHOD("get_blend_time"), &VirtualCamera3D::get_blend_time);
	ClassRegistry::bind_method(D_METHOD("set_blend_transition", "transition"), &VirtualCamera3D::set_blend_transition);
	ClassRegistry::bind_method(D_METHOD("get_blend_transition"), &VirtualCamera3D::get_blend_transition);
	ClassRegistry::bind_method(D_METHOD("set_blend_ease", "ease"), &VirtualCamera3D::set_blend_ease);
	ClassRegistry::bind_method(D_METHOD("get_blend_ease"), &VirtualCamera3D::get_blend_ease);

	ClassRegistry::bind_method(D_METHOD("set_follow_target", "path"), &VirtualCamera3D::set_follow_target);
	ClassRegistry::bind_method(D_METHOD("get_follow_target"), &VirtualCamera3D::get_follow_target);
	ClassRegistry::bind_method(D_METHOD("set_follow_offset", "offset"), &VirtualCamera3D::set_follow_offset);
	ClassRegistry::bind_method(D_METHOD("get_follow_offset"), &VirtualCamera3D::get_follow_offset);
	ClassRegistry::bind_method(D_METHOD("set_follow_speed", "speed"), &VirtualCamera3D::set_follow_speed);
	ClassRegistry::bind_method(D_METHOD("get_follow_speed"), &VirtualCamera3D::get_follow_speed);

	ClassRegistry::bind_method(D_METHOD("set_look_target", "path"), &VirtualCamera3D::set_look_target);
	ClassRegistry::bind_method(D_METHOD("get_look_target"), &VirtualCamera3D::get_look_target);
	ClassRegistry::bind_method(D_METHOD("set_look_speed", "speed"), &VirtualCamera3D::set_look_speed);
	ClassRegistry::bind_method(D_METHOD("get_look_speed"), &VirtualCamera3D::get_look_speed);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "priority"), "set_priority", "get_priority");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "enabled"), "set_enabled", "is_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "fov", PROPERTY_HINT_RANGE, "1,179,0.1,degrees"), "set_fov", "get_fov");

	ADD_GROUP("Blend", "blend_");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "blend_time", PROPERTY_HINT_RANGE, "0,10,0.01,or_greater,suffix:s"), "set_blend_time", "get_blend_time");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "blend_transition", PROPERTY_HINT_ENUM, "Linear,Sine,Quint,Quart,Quad,Expo,Elastic,Cubic,Circ,Bounce,Back,Spring"), "set_blend_transition", "get_blend_transition");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "blend_ease", PROPERTY_HINT_ENUM, "In,Out,InOut,OutIn"), "set_blend_ease", "get_blend_ease");

	ADD_GROUP("Follow", "follow_");
	ADD_PROPERTY(PropertyInfo(Variant::ENTITY_PATH, "follow_target", PROPERTY_HINT_ENTITY_PATH_VALID_TYPES, "Entity3D"), "set_follow_target", "get_follow_target");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "follow_offset", PROPERTY_HINT_RANGE, "-100,100,0.01,or_less,or_greater,suffix:m"), "set_follow_offset", "get_follow_offset");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "follow_speed", PROPERTY_HINT_RANGE, "0,30,0.1,or_greater"), "set_follow_speed", "get_follow_speed");

	ADD_GROUP("Look", "look_");
	ADD_PROPERTY(PropertyInfo(Variant::ENTITY_PATH, "look_target", PROPERTY_HINT_ENTITY_PATH_VALID_TYPES, "Entity3D"), "set_look_target", "get_look_target");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "look_speed", PROPERTY_HINT_RANGE, "0,30,0.1,or_greater"), "set_look_speed", "get_look_speed");
}
