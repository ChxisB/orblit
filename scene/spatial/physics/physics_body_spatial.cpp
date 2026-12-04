/**************************************************************************/
/*  physics_body_spatial.cpp                                                   */

#include "physics_body_spatial.h"

#include "core/object/class_registry.h"
#include "scene/stage/stage.h"

void PhysicsBody3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("move_and_collide", "motion", "test_only", "safe_margin", "recovery_as_collision", "max_collisions"), &PhysicsBody3D::_move, DEFVAL(false), DEFVAL(0.001), DEFVAL(false), DEFVAL(1));
	ClassRegistry::bind_method(D_METHOD("test_move", "from", "motion", "collision", "safe_margin", "recovery_as_collision", "max_collisions"), &PhysicsBody3D::test_move, DEFVAL(Variant()), DEFVAL(0.001), DEFVAL(false), DEFVAL(1));
	ClassRegistry::bind_method(D_METHOD("get_gravity"), &PhysicsBody3D::get_gravity);

	ClassRegistry::bind_method(D_METHOD("set_axis_lock", "axis", "lock"), &PhysicsBody3D::set_axis_lock);
	ClassRegistry::bind_method(D_METHOD("get_axis_lock", "axis"), &PhysicsBody3D::get_axis_lock);

	ClassRegistry::bind_method(D_METHOD("get_collision_exceptions"), &PhysicsBody3D::get_collision_exceptions);
	ClassRegistry::bind_method(D_METHOD("add_collision_exception_with", "body"), &PhysicsBody3D::add_collision_exception_with);
	ClassRegistry::bind_method(D_METHOD("remove_collision_exception_with", "body"), &PhysicsBody3D::remove_collision_exception_with);

	ADD_GROUP("Axis Lock", "axis_lock_");
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "axis_lock_linear_x"), "set_axis_lock", "get_axis_lock", PS3DE::BODY_AXIS_LINEAR_X);
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "axis_lock_linear_y"), "set_axis_lock", "get_axis_lock", PS3DE::BODY_AXIS_LINEAR_Y);
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "axis_lock_linear_z"), "set_axis_lock", "get_axis_lock", PS3DE::BODY_AXIS_LINEAR_Z);
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "axis_lock_angular_x"), "set_axis_lock", "get_axis_lock", PS3DE::BODY_AXIS_ANGULAR_X);
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "axis_lock_angular_y"), "set_axis_lock", "get_axis_lock", PS3DE::BODY_AXIS_ANGULAR_Y);
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "axis_lock_angular_z"), "set_axis_lock", "get_axis_lock", PS3DE::BODY_AXIS_ANGULAR_Z);
}

PhysicsBody3D::PhysicsBody3D(PS3DE::BodyMode in_mode) :
		CollisionObject3D(PhysicsSystem3D::get_singleton()->body_create(), false) {
	_define_ancestry(AncestralClass::PHYSICS_BODY_3D);
	set_body_mode(in_mode);
}

TypedArray<PhysicsBody3D> PhysicsBody3D::get_collision_exceptions() {
	List<RID> exceptions;
	PhysicsSystem3D::get_singleton()->body_get_collision_exceptions(get_rid(), &exceptions);
	Array ret;
	for (const RID &body : exceptions) {
		ObjectID instance_id = PhysicsSystem3D::get_singleton()->body_get_object_instance_id(body);
		Object *obj = ObjectRegistry::get_instance(instance_id);
		PhysicsBody3D *physics_body = Object::cast_to<PhysicsBody3D>(obj);
		ret.append(physics_body);
	}
	return ret;
}

void PhysicsBody3D::add_collision_exception_with(RequiredParam<Entity> in_node_arg) {
	EXTRACT_PARAM_OR_FAIL(node, in_node_arg);
	CollisionObject3D *collision_object = Object::cast_to<CollisionObject3D>(node);
	RETURN_IF_NULL_MSG(collision_object, "Collision exception only works between two nodes that inherit from CollisionObject3D (such as Area3D or PhysicsBody3D).");
	PhysicsSystem3D::get_singleton()->body_add_collision_exception(get_rid(), collision_object->get_rid());
}

void PhysicsBody3D::remove_collision_exception_with(RequiredParam<Entity> in_node_arg) {
	EXTRACT_PARAM_OR_FAIL(node, in_node_arg);
	CollisionObject3D *collision_object = Object::cast_to<CollisionObject3D>(node);
	RETURN_IF_NULL_MSG(collision_object, "Collision exception only works between two nodes that inherit from CollisionObject3D (such as Area3D or PhysicsBody3D).");
	PhysicsSystem3D::get_singleton()->body_remove_collision_exception(get_rid(), collision_object->get_rid());
}

Ref<KinematicCollision3D> PhysicsBody3D::_move(const Vector3 &in_motion, bool in_test_only, real_t in_margin, bool in_recovery_as_collision, int in_max_collisions) {
	PS3DT::MotionParameters parameters(get_global_transform(), in_motion, in_margin);
	parameters.max_collisions = in_max_collisions;
	parameters.recovery_as_collision = in_recovery_as_collision;

	PS3DT::MotionResult result;

	if (move_and_collide(parameters, result, in_test_only)) {
		// Create a new instance when the cached reference is invalid or still in use in script.
		if (motion_cache.is_null() || motion_cache->get_reference_count() > 1) {
			motion_cache.instantiate();
			motion_cache->owner_id = get_instance_id();
		}

		motion_cache->result = result;

		return motion_cache;
	}

	return Ref<KinematicCollision3D>();
}

bool PhysicsBody3D::move_and_collide(const PS3DT::MotionParameters &in_parameters, PS3DT::MotionResult &out_result, bool in_test_only, bool in_cancel_sliding) {
	bool colliding = PhysicsSystem3D::get_singleton()->body_test_motion(get_rid(), in_parameters, &out_result);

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

			if (out_result.collisions[0].depth > in_parameters.margin + precision) {
				in_cancel_sliding = false;
			}
		}

		if (in_cancel_sliding) {
			// When motion is null, recovery is the resulting motion.
			Vector3 motion_normal;
			if (motion_length > CMP_EPSILON) {
				motion_normal = in_parameters.motion / motion_length;
			}

			// Check depth of recovery.
			real_t projected_length = out_result.travel.dot(motion_normal);
			Vector3 recovery = out_result.travel - motion_normal * projected_length;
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

	for (int i = 0; i < 3; i++) {
		if (locked_axis & (1 << i)) {
			out_result.travel[i] = 0;
		}
	}

	if (!in_test_only) {
		Transform3D gt = in_parameters.from;
		gt.origin += out_result.travel;
		set_global_transform(gt);
	}

	return colliding;
}

bool PhysicsBody3D::test_move(const Transform3D &in_from, const Vector3 &in_motion, const Ref<KinematicCollision3D> &out_collision, real_t in_margin, bool in_recovery_as_collision, int in_max_collisions) {
	RETURN_VALUE_IF(!is_inside_stage(), false);

	PS3DT::MotionResult *r = nullptr;
	PS3DT::MotionResult temp_result;
	if (out_collision.is_valid()) {
		r = &out_collision->result;
	} else {
		r = &temp_result;
	}

	PS3DT::MotionParameters parameters(in_from, in_motion, in_margin);
	parameters.recovery_as_collision = in_recovery_as_collision;
	parameters.max_collisions = in_max_collisions;

	return PhysicsSystem3D::get_singleton()->body_test_motion(get_rid(), parameters, r);
}

Vector3 PhysicsBody3D::get_gravity() const {
	PhysicsDirectBodyState3D *state = PhysicsSystem3D::get_singleton()->body_get_direct_state(get_rid());
	RETURN_VALUE_IF_NULL(state, Vector3());
	return state->get_total_gravity();
}

void PhysicsBody3D::set_axis_lock(PS3DE::BodyAxis in_axis, bool in_lock) {
	if (in_lock) {
		locked_axis |= in_axis;
	} else {
		locked_axis &= (~in_axis);
	}
	PhysicsSystem3D::get_singleton()->body_set_axis_lock(get_rid(), in_axis, in_lock);
}

bool PhysicsBody3D::get_axis_lock(PS3DE::BodyAxis in_axis) const {
	return (locked_axis & in_axis);
}

Vector3 PhysicsBody3D::get_linear_velocity() const {
	return Vector3();
}

Vector3 PhysicsBody3D::get_angular_velocity() const {
	return Vector3();
}

real_t PhysicsBody3D::get_inverse_mass() const {
	return 0;
}

PackedStringArray PhysicsBody3D::get_configuration_warnings() const {
	PackedStringArray warnings = CollisionObject3D::get_configuration_warnings();

	if (Stage::is_fti_enabled_in_project() && !is_physics_interpolated()) {
		warnings.push_back(RTR("PhysicsBody3D will not work correctly on a non-interpolated branch of the SceneTree.\nCheck the node's inherited physics_interpolation_mode."));
	}

	return warnings;
}

///////////////////////////////////////

//so, if you pass 45 as limit, avoid numerical precision errors when angle is 45.

///////////////////////////////////////

///////////////////////////////////////
