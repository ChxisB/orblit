/**************************************************************************/
/*  physics_body_planar.cpp                                                   */

#include "physics_body_planar.h"

#include "core/object/class_registry.h"
#include "scene/stage/stage.h"
#include "systems/physics_planar/direct_states/physics_direct_body_state_planar.h"
#include "systems/physics_planar/physics_system_planar.h"

void PhysicsBody2D::register_members() {
	ClassRegistry::bind_method(D_METHOD("move_and_collide", "motion", "test_only", "safe_margin", "recovery_as_collision"), &PhysicsBody2D::_move, DEFVAL(false), DEFVAL(0.08), DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("test_move", "from", "motion", "collision", "safe_margin", "recovery_as_collision"), &PhysicsBody2D::test_move, DEFVAL(Variant()), DEFVAL(0.08), DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("get_gravity"), &PhysicsBody2D::get_gravity);

	ClassRegistry::bind_method(D_METHOD("get_collision_exceptions"), &PhysicsBody2D::get_collision_exceptions);
	ClassRegistry::bind_method(D_METHOD("add_collision_exception_with", "body"), &PhysicsBody2D::add_collision_exception_with);
	ClassRegistry::bind_method(D_METHOD("remove_collision_exception_with", "body"), &PhysicsBody2D::remove_collision_exception_with);
}

PhysicsBody2D::PhysicsBody2D(PS2DE::BodyMode in_mode) :
		CollisionObject2D(PhysicsSystem2D::get_singleton()->body_create(), false) {
	set_body_mode(in_mode);
	set_pickable(false);
}

Ref<KinematicCollision2D> PhysicsBody2D::_move(const Vector2 &in_motion, bool in_test_only, real_t in_margin, bool in_recovery_as_collision) {
	PS2DT::MotionParameters parameters(get_global_transform(), in_motion, in_margin);
	parameters.recovery_as_collision = in_recovery_as_collision;

	PS2DT::MotionResult result;

	if (move_and_collide(parameters, result, in_test_only)) {
		// Create a new instance when the cached reference is invalid or still in use in script.
		if (motion_cache.is_null() || motion_cache->get_reference_count() > 1) {
			motion_cache.instantiate();
			motion_cache->owner_id = get_instance_id();
		}

		motion_cache->result = result;
		return motion_cache;
	}

	return Ref<KinematicCollision2D>();
}

bool PhysicsBody2D::move_and_collide(const PS2DT::MotionParameters &in_parameters, PS2DT::MotionResult &out_result, bool in_test_only, bool in_cancel_sliding) {
	if (is_only_update_transform_changes_enabled()) {
		PRINT_ERROR("Move functions do not work together with 'sync to physics' option. See the documentation for details.");
	}

	bool colliding = PhysicsSystem2D::get_singleton()->body_test_motion(get_rid(), in_parameters, &out_result);

	// Restore direction of motion to be along original motion,
	// in order to avoid sliding due to recovery,
	// but only if collision depth is low enough to avoid tunneling.
	if (in_cancel_sliding) {
		real_t motion_length = in_parameters.motion.length();
		real_t precision = 0.001;

		if (colliding) {
			// Can't just use margin as a threshold because collision depth is calculated on unsafe motion,
			// so even in normal resting cases the depth can be a bit more than the margin.
			precision += motion_length * (out_result.collision_unsafe_fraction - out_result.collision_safe_fraction);

			if (out_result.collision_depth > in_parameters.margin + precision) {
				in_cancel_sliding = false;
			}
		}

		if (in_cancel_sliding) {
			// When motion is null, recovery is the resulting motion.
			Vector2 motion_normal;
			if (motion_length > CMP_EPSILON) {
				motion_normal = in_parameters.motion / motion_length;
			}

			// Check depth of recovery.
			real_t projected_length = out_result.travel.dot(motion_normal);
			Vector2 recovery = out_result.travel - motion_normal * projected_length;
			real_t recovery_length = recovery.length();
			// Fixes cases where canceling slide causes the motion to go too deep into the ground,
			// because we're only taking rest information into account and not general recovery.
			if (recovery_length < in_parameters.margin + precision) {
				// Apply adjustment to motion.
				out_result.travel = motion_normal * projected_length;
				out_result.remainder = in_parameters.motion - out_result.travel;
			}
		}
	}

	if (!in_test_only) {
		Transform2D gt = in_parameters.from;
		gt.columns[2] += out_result.travel;
		set_global_transform(gt);
	}

	return colliding;
}

bool PhysicsBody2D::test_move(const Transform2D &in_from, const Vector2 &in_motion, const Ref<KinematicCollision2D> &out_collision, real_t in_margin, bool in_recovery_as_collision) {
	RETURN_VALUE_IF(!is_inside_stage(), false);

	PS2DT::MotionResult *r = nullptr;
	PS2DT::MotionResult temp_result;
	if (out_collision.is_valid()) {
		r = &out_collision->result;
	} else {
		r = &temp_result;
	}

	PS2DT::MotionParameters parameters(in_from, in_motion, in_margin);
	parameters.recovery_as_collision = in_recovery_as_collision;

	return PhysicsSystem2D::get_singleton()->body_test_motion(get_rid(), parameters, r);
}

Vector2 PhysicsBody2D::get_gravity() const {
	PhysicsDirectBodyState2D *state = PhysicsSystem2D::get_singleton()->body_get_direct_state(get_rid());
	RETURN_VALUE_IF_NULL(state, Vector2());
	return state->get_total_gravity();
}

TypedArray<PhysicsBody2D> PhysicsBody2D::get_collision_exceptions() {
	List<RID> exceptions;
	PhysicsSystem2D::get_singleton()->body_get_collision_exceptions(get_rid(), &exceptions);
	Array ret;
	for (const RID &body : exceptions) {
		ObjectID instance_id = PhysicsSystem2D::get_singleton()->body_get_object_instance_id(body);
		Object *obj = ObjectRegistry::get_instance(instance_id);
		PhysicsBody2D *physics_body = Object::cast_to<PhysicsBody2D>(obj);
		ret.append(physics_body);
	}
	return ret;
}

void PhysicsBody2D::add_collision_exception_with(RequiredParam<Entity> in_node_arg) {
	EXTRACT_PARAM_OR_FAIL(node, in_node_arg);
	PhysicsBody2D *physics_body = Object::cast_to<PhysicsBody2D>(node);
	RETURN_IF_NULL_MSG(physics_body, "Collision exception only works between two nodes that inherit from PhysicsBody2D.");
	PhysicsSystem2D::get_singleton()->body_add_collision_exception(get_rid(), physics_body->get_rid());
}

void PhysicsBody2D::remove_collision_exception_with(RequiredParam<Entity> in_node_arg) {
	EXTRACT_PARAM_OR_FAIL(node, in_node_arg);
	PhysicsBody2D *physics_body = Object::cast_to<PhysicsBody2D>(node);
	RETURN_IF_NULL_MSG(physics_body, "Collision exception only works between two nodes that inherit from PhysicsBody2D.");
	PhysicsSystem2D::get_singleton()->body_remove_collision_exception(get_rid(), physics_body->get_rid());
}

PackedStringArray PhysicsBody2D::get_configuration_warnings() const {
	PackedStringArray warnings = CollisionObject2D::get_configuration_warnings();

	if (Stage::is_fti_enabled_in_project() && !is_physics_interpolated()) {
		warnings.push_back(RTR("PhysicsBody2D will not work correctly on a non-interpolated branch of the SceneTree.\nCheck the node's inherited physics_interpolation_mode."));
	}

	return warnings;
}
