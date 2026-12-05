/**************************************************************************/
/*  interactor.cpp                                                        */

#include "interactor.h"

#include "core/config/engine.h"
#include "core/input/input.h"
#include "core/input/input_map.h"
#include "core/object/class_registry.h"
#include "scene/spatial/physics/collision_object_spatial.h"
#include "systems/physics_spatial/direct_states/physics_direct_space_state_spatial.h"

namespace {
// The most interactables a nearby scan looks at. A bigger crowd than this is not one a player picks from.
constexpr int MAX_NEARBY = 32;
// How many areas a ray looks through before it gives up.
constexpr int MAX_RAY_SKIPS = 4;
} // namespace

Interactor3D::Interactor3D() {
	probe.instantiate();
	probe->set_radius(reach);
	shape_query.shape_rid = probe->get_rid();
	shape_query.collide_with_bodies = false;
	shape_query.collide_with_areas = true;
	ray_query.collide_with_areas = true;
}

Interactable3D *Interactor3D::get_target() const {
	return Object::cast_to<Interactable3D>(ObjectRegistry::get_instance(target_id));
}

String Interactor3D::get_prompt() const {
	const Interactable3D *target = get_target();
	return target != nullptr ? target->get_prompt() : String();
}

float Interactor3D::get_hold_progress() const {
	const Interactable3D *target = get_target();
	return target != nullptr ? hold.get_fraction(target->get_hold_time()) : 0.0f;
}

// A ray that starts inside the player's own body would stop at it.
void Interactor3D::_collect_excluded() {
	ray_query.exclude.clear();
	for (Entity *ancestor = get_parent(); ancestor != nullptr; ancestor = ancestor->get_parent()) {
		if (const CollisionObject3D *body = Object::cast_to<CollisionObject3D>(ancestor)) {
			ray_query.exclude.insert(body->get_rid());
		}
	}
	shape_query.exclude = ray_query.exclude;
}

void Interactor3D::_add_candidate(Interactable3D *in_interactable, float in_distance, float in_facing) {
	if (in_interactable == nullptr || !in_interactable->is_available()) {
		return;
	}
	InteractionCandidate candidate;
	candidate.distance = in_distance;
	candidate.facing = in_facing;
	candidate.rank = in_interactable->get_rank();
	candidate.max_distance = in_interactable->get_max_distance();
	candidate.is_current = in_interactable->get_instance_id() == target_id;
	found.push_back(in_interactable);
	candidates.push_back(candidate);
}

void Interactor3D::_find_by_ray(const Vector3 &in_origin, const Vector3 &in_forward) {
	ray_query.from = in_origin;
	ray_query.to = in_origin + in_forward * reach;
	PhysicsDirectSpaceState3D *space = get_world_3d()->get_direct_space_state();
	RID skipped[MAX_RAY_SKIPS];
	int skipped_count = 0;
	PS3DT::RayResult hit;
	while (skipped_count < MAX_RAY_SKIPS && space->intersect_ray(ray_query, hit)) {
		Object *collider = hit.get_collider();
		Interactable3D *interactable = Object::cast_to<Interactable3D>(collider);
		if (interactable != nullptr && interactable->is_available()) {
			_add_candidate(interactable, in_origin.distance_to(hit.position), 1.0f);
			break;
		}
		// A body is in the way. A trigger zone, or an interactable that cannot be used, is not.
		if (Object::cast_to<Area3D>(collider) == nullptr) {
			break;
		}
		ray_query.exclude.insert(hit.rid);
		skipped[skipped_count++] = hit.rid;
	}
	for (int i = 0; i < skipped_count; i++) {
		ray_query.exclude.erase(skipped[i]);
	}
}

void Interactor3D::_find_nearby(const Vector3 &in_origin, const Vector3 &in_forward) {
	shape_query.transform = Transform3D(Basis(), in_origin);
	PS3DT::ShapeResult results[MAX_NEARBY];
	const int count = get_world_3d()->get_direct_space_state()->intersect_shape(shape_query, results, MAX_NEARBY);
	for (int i = 0; i < count; i++) {
		Interactable3D *interactable = Object::cast_to<Interactable3D>(results[i].get_collider());
		if (interactable == nullptr) {
			continue;
		}
		const Vector3 offset = interactable->get_global_position() - in_origin;
		const float distance = offset.length();
		const float facing = distance > CMP_EPSILON ? offset.dot(in_forward) / distance : 1.0f;
		_add_candidate(interactable, distance, facing);
	}
}

void Interactor3D::rescan() {
	scan_clock = 0.0f;
	if (!is_inside_stage()) {
		return;
	}
	found.clear();
	candidates.clear();
	const Vector3 origin = get_global_position();
	const Vector3 forward = -get_global_basis().get_column(2);
	if (scan_mode == SCAN_RAY) {
		_find_by_ray(origin, forward);
	} else {
		_find_nearby(origin, forward);
	}
	const float min_facing = view_angle >= 360.0f ? -1.0f : float(Math::cos(Math::deg_to_rad(view_angle * 0.5f)));
	const int best = pick_interaction(candidates, min_facing);
	_set_target(best < 0 ? nullptr : found[best]);
}

void Interactor3D::_set_target(Interactable3D *in_target) {
	const ObjectID new_id = in_target != nullptr ? in_target->get_instance_id() : ObjectID();
	if (new_id == target_id) {
		return;
	}
	Interactable3D *previous = get_target();
	// A hold belongs to the target it began on.
	hold.cancel();
	_apply_hold(previous);
	if (previous != nullptr) {
		previous->notify_unfocused(this);
	}
	target_id = new_id;
	if (in_target != nullptr) {
		in_target->notify_focused(this);
	}
	emit_signal(CACHED_NAME("target_changed"), in_target);
}

void Interactor3D::_apply_hold(Interactable3D *in_target) {
	if (in_target == nullptr) {
		return;
	}
	switch (hold.get_outcome()) {
		case HoldTracker::PROGRESS: {
			in_target->notify_hold_progressed(this, hold.get_fraction(in_target->get_hold_time()));
		} break;
		case HoldTracker::CANCELLED: {
			in_target->notify_hold_cancelled(this);
		} break;
		case HoldTracker::FIRED: {
			_fire(in_target);
		} break;
		case HoldTracker::NONE: {
		} break;
	}
}

void Interactor3D::_fire(Interactable3D *in_target) {
	// A handler may free the target, so the signal reads it back by id.
	const ObjectID id = in_target->get_instance_id();
	in_target->use(this);
	emit_signal(CACHED_NAME("interacted"), ObjectRegistry::get_instance(id));
	// A spent target must not keep the prompt on screen.
	rescan();
}

void Interactor3D::press() {
	Interactable3D *target = get_target();
	if (target == nullptr) {
		return;
	}
	hold.press(target->get_hold_time());
	_apply_hold(target);
}

void Interactor3D::release() {
	hold.cancel();
	_apply_hold(get_target());
}

void Interactor3D::_poll_action() {
	if (!InputMap::get_singleton()->has_action(action)) {
		return;
	}
	const bool down = Input::get_singleton()->is_action_pressed(action);
	if (down == action_down) {
		return;
	}
	action_down = down;
	if (down) {
		press();
	} else {
		release();
	}
}

void Interactor3D::_advance_hold(float in_delta_arg) {
	if (!hold.is_active()) {
		return;
	}
	Interactable3D *target = get_target();
	if (target == nullptr || !target->is_available()) {
		hold.cancel();
	} else {
		hold.step(in_delta_arg, target->get_hold_time());
	}
	_apply_hold(target);
}

void Interactor3D::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ENTER_STAGE: {
			_collect_excluded();
			// The first step scans. It does not wait a full period.
			scan_clock = 1.0f / scan_rate;
			if (!Engine::get_singleton()->is_editor_hint()) {
				set_step_enabled(true);
			}
		} break;

		case NOTIFICATION_EXIT_STAGE: {
			set_step_enabled(false);
			_set_target(nullptr);
			action_down = false;
		} break;

		case NOTIFICATION_STEP: {
			tick(float(get_step_delta()));
		} break;
	}
}

void Interactor3D::tick(float in_delta_arg) {
	scan_clock += in_delta_arg;
	if (scan_clock >= 1.0f / scan_rate) {
		rescan();
	}
	_poll_action();
	_advance_hold(in_delta_arg);
}

void Interactor3D::set_action(const StringName &in_action_arg) {
	action = in_action_arg;
	update_configuration_warnings();
}

void Interactor3D::set_reach(float in_reach_arg) {
	reach = MAX(in_reach_arg, 0.1f);
	probe->set_radius(reach);
}

void Interactor3D::set_collision_mask(uint32_t in_mask_arg) {
	mask = in_mask_arg;
	ray_query.collision_mask = mask;
	shape_query.collision_mask = mask;
}

PackedStringArray Interactor3D::get_configuration_warnings() const {
	PackedStringArray warnings = Entity3D::get_configuration_warnings();
	if (!action.is_empty() && !InputMap::get_singleton()->has_action(action)) {
		warnings.push_back(RTR("The action is not in the Input Map. Add it, or leave Action empty and call press and release from a script."));
	}
	return warnings;
}

void Interactor3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("get_target"), &Interactor3D::get_target);
	ClassRegistry::bind_method(D_METHOD("get_prompt"), &Interactor3D::get_prompt);
	ClassRegistry::bind_method(D_METHOD("get_hold_progress"), &Interactor3D::get_hold_progress);
	ClassRegistry::bind_method(D_METHOD("press"), &Interactor3D::press);
	ClassRegistry::bind_method(D_METHOD("release"), &Interactor3D::release);
	ClassRegistry::bind_method(D_METHOD("rescan"), &Interactor3D::rescan);

	ClassRegistry::bind_method(D_METHOD("set_scan_mode", "mode"), &Interactor3D::set_scan_mode);
	ClassRegistry::bind_method(D_METHOD("get_scan_mode"), &Interactor3D::get_scan_mode);
	ClassRegistry::bind_method(D_METHOD("set_action", "action"), &Interactor3D::set_action);
	ClassRegistry::bind_method(D_METHOD("get_action"), &Interactor3D::get_action);
	ClassRegistry::bind_method(D_METHOD("set_reach", "reach"), &Interactor3D::set_reach);
	ClassRegistry::bind_method(D_METHOD("get_reach"), &Interactor3D::get_reach);
	ClassRegistry::bind_method(D_METHOD("set_view_angle", "degrees"), &Interactor3D::set_view_angle);
	ClassRegistry::bind_method(D_METHOD("get_view_angle"), &Interactor3D::get_view_angle);
	ClassRegistry::bind_method(D_METHOD("set_collision_mask", "mask"), &Interactor3D::set_collision_mask);
	ClassRegistry::bind_method(D_METHOD("get_collision_mask"), &Interactor3D::get_collision_mask);
	ClassRegistry::bind_method(D_METHOD("set_scan_rate", "hertz"), &Interactor3D::set_scan_rate);
	ClassRegistry::bind_method(D_METHOD("get_scan_rate"), &Interactor3D::get_scan_rate);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "scan_mode", PROPERTY_HINT_ENUM, "Ray,Nearby"), "set_scan_mode", "get_scan_mode");
	ADD_PROPERTY(PropertyInfo(Variant::STRING_NAME, "action"), "set_action", "get_action");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "reach", PROPERTY_HINT_RANGE, "0.1,50,0.1,or_greater,suffix:m"), "set_reach", "get_reach");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "view_angle", PROPERTY_HINT_RANGE, "1,360,1,degrees"), "set_view_angle", "get_view_angle");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "collision_mask", PROPERTY_HINT_LAYERS_3D_PHYSICS), "set_collision_mask", "get_collision_mask");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "scan_rate", PROPERTY_HINT_RANGE, "1,240,1,suffix:Hz"), "set_scan_rate", "get_scan_rate");

	const String target_type = Interactable3D::get_static_class_name();
	ADD_SIGNAL(MethodInfo("target_changed", PropertyInfo(Variant::OBJECT, "target", PROPERTY_HINT_RESOURCE_TYPE, target_type)));
	ADD_SIGNAL(MethodInfo("interacted", PropertyInfo(Variant::OBJECT, "target", PROPERTY_HINT_RESOURCE_TYPE, target_type)));

	BIND_ENUM_VALUE(SCAN_RAY);
	BIND_ENUM_VALUE(SCAN_NEARBY);
}
