/**************************************************************************/
/*  jolt_body_spatial.cpp                                                      */

#include "jolt_body_spatial.h"

#include "../joints/jolt_joint_spatial.h"
#include "../jolt_project_settings.h"
#include "../misc/jolt_math_funcs.h"
#include "../misc/jolt_type_conversions.h"
#include "../shapes/jolt_shape_spatial.h"
#include "../spaces/jolt_broad_phase_layer.h"
#include "../spaces/jolt_space_spatial.h"
#include "jolt_area_spatial.h"
#include "jolt_group_filter.h"
#include "jolt_physics_direct_body_state_spatial.h"
#include "jolt_soft_body_spatial.h"

#include "systems/physics_spatial/physics_system_spatial_constants.h"

JPH::BroadPhaseLayer JoltBody3D::_get_broad_phase_layer() const {
	switch (mode) {
		case PS3DE::BODY_MODE_STATIC: {
			return _is_big() ? JoltBroadPhaseLayer::BODY_STATIC_BIG : JoltBroadPhaseLayer::BODY_STATIC;
		}
		case PS3DE::BODY_MODE_KINEMATIC:
		case PS3DE::BODY_MODE_RIGID:
		case PS3DE::BODY_MODE_RIGID_LINEAR: {
			return JoltBroadPhaseLayer::BODY_DYNAMIC;
		}
		default: {
			RETURN_VALUE_AFTER_ERROR_MSG(JoltBroadPhaseLayer::BODY_STATIC, vformat("Unhandled body mode: '%d'. This should not happen. Please report this.", mode));
		}
	}
}

JPH::ObjectLayer JoltBody3D::_get_object_layer() const {
	RETURN_VALUE_IF_NULL(space, 0);

	if (jolt_shape == nullptr || jolt_shape->GetType() == JPH::EShapeType::Empty) {
		// No point doing collision checks against a shapeless object.
		return space->map_to_object_layer(_get_broad_phase_layer(), 0, 0);
	}

	return space->map_to_object_layer(_get_broad_phase_layer(), collision_layer, collision_mask);
}

JPH::EMotionType JoltBody3D::_get_motion_type() const {
	switch (mode) {
		case PS3DE::BODY_MODE_STATIC: {
			return JPH::EMotionType::Static;
		}
		case PS3DE::BODY_MODE_KINEMATIC: {
			return JPH::EMotionType::Kinematic;
		}
		case PS3DE::BODY_MODE_RIGID:
		case PS3DE::BODY_MODE_RIGID_LINEAR: {
			return JPH::EMotionType::Dynamic;
		}
		default: {
			RETURN_VALUE_AFTER_ERROR_MSG(JPH::EMotionType::Static, vformat("Unhandled body mode: '%d'. This should not happen. Please report this.", mode));
		}
	}
}

void JoltBody3D::_add_to_space() {
	jolt_shape = build_shapes(true);

	JPH::CollisionGroup::GroupID group_id = 0;
	JPH::CollisionGroup::SubGroupID sub_group_id = 0;
	JoltGroupFilter::encode_object(this, group_id, sub_group_id);

	jolt_settings->mUserData = reinterpret_cast<JPH::uint64>(this);
	jolt_settings->mObjectLayer = _get_object_layer();
	jolt_settings->mCollisionGroup = JPH::CollisionGroup(nullptr, group_id, sub_group_id);
	jolt_settings->mMotionType = _get_motion_type();
	jolt_settings->mAllowedDOFs = _calculate_allowed_dofs();
	jolt_settings->mAllowDynamicOrKinematic = true;
	jolt_settings->mCollideKinematicVsNonDynamic = reports_all_kinematic_contacts();
	jolt_settings->mUseManifoldReduction = !reports_contacts();
	jolt_settings->mAllowSleeping = is_sleep_actually_allowed();
	jolt_settings->mLinearDamping = 0.0f;
	jolt_settings->mAngularDamping = 0.0f;
	jolt_settings->mMaxLinearVelocity = JoltProjectSettings::max_linear_velocity;
	jolt_settings->mMaxAngularVelocity = JoltProjectSettings::max_angular_velocity;

	if (JoltProjectSettings::use_enhanced_internal_edge_removal_for_bodies) {
		jolt_settings->mEnhancedInternalEdgeRemoval = true;
	}

	jolt_settings->mOverrideMassProperties = JPH::EOverrideMassProperties::MassAndInertiaProvided;
	jolt_settings->mMassPropertiesOverride = _calculate_mass_properties();

	jolt_settings->SetShape(jolt_shape);

	JPH::Body *new_jolt_body = space->add_object(*this, *jolt_settings, sleep_initially);
	if (new_jolt_body == nullptr) {
		return;
	}

	jolt_body = new_jolt_body;

	delete jolt_settings;
	jolt_settings = nullptr;
}

void JoltBody3D::_enqueue_call_queries() {
	// This method will be called from the body activation listener on multiple threads during the simulation step.

	if (space != nullptr) {
		space->enqueue_call_queries(&call_queries_element);
	}
}

void JoltBody3D::_dequeue_call_queries() {
	if (space != nullptr) {
		space->dequeue_call_queries(&call_queries_element);
	}
}

void JoltBody3D::_integrate_forces(float in_step_arg) {
	if (custom_integrator) {
		return;
	}

	JPH::MotionProperties &motion_properties = *jolt_body->GetMotionPropertiesUnchecked();

	// Jolt applies damping differently from Orblit Physics, where Orblit Physics applies damping before integrating
	// forces whereas Jolt does it after integrating forces. The way Orblit Physics does it seems to yield more
	// consistent results across different update frequencies when using high (>1) damping values, so we apply the
	// damping ourselves instead, before any force integration happens.
	JPH::Vec3 linear_velocity = motion_properties.GetLinearVelocity();
	linear_velocity *= MAX(1.0f - total_linear_damp * in_step_arg, 0.0f);
	motion_properties.SetLinearVelocity(linear_velocity);

	JPH::Vec3 angular_velocity = motion_properties.GetAngularVelocity();
	angular_velocity *= MAX(1.0f - total_angular_damp * in_step_arg, 0.0f);
	motion_properties.SetAngularVelocity(angular_velocity);

	jolt_body->AddForce(to_jolt(total_gravity / motion_properties.GetInverseMass() + constant_force));
	jolt_body->AddTorque(to_jolt(constant_torque));
}

void JoltBody3D::_move_kinematic(float in_step_arg) {
	jolt_body->SetLinearVelocity(JPH::Vec3::sZero());
	jolt_body->SetAngularVelocity(JPH::Vec3::sZero());

	const JPH::RVec3 current_position = jolt_body->GetPosition();
	const JPH::Quat current_rotation = jolt_body->GetRotation();

	const JPH::RVec3 new_position = to_jolt_r(kinematic_transform.origin);
	const JPH::Quat new_rotation = to_jolt(kinematic_transform.basis);

	if (new_position == current_position && new_rotation == current_rotation) {
		return;
	}

	jolt_body->MoveKinematic(new_position, new_rotation, in_step_arg);
}

JPH::EAllowedDOFs JoltBody3D::_calculate_allowed_dofs() const {
	if (is_static()) {
		return JPH::EAllowedDOFs::All;
	}

	JPH::EAllowedDOFs allowed_dofs = JPH::EAllowedDOFs::All;

	if (is_axis_locked(PS3DE::BODY_AXIS_LINEAR_X)) {
		allowed_dofs &= ~JPH::EAllowedDOFs::TranslationX;
	}

	if (is_axis_locked(PS3DE::BODY_AXIS_LINEAR_Y)) {
		allowed_dofs &= ~JPH::EAllowedDOFs::TranslationY;
	}

	if (is_axis_locked(PS3DE::BODY_AXIS_LINEAR_Z)) {
		allowed_dofs &= ~JPH::EAllowedDOFs::TranslationZ;
	}

	if (is_axis_locked(PS3DE::BODY_AXIS_ANGULAR_X) || is_rigid_linear()) {
		allowed_dofs &= ~JPH::EAllowedDOFs::RotationX;
	}

	if (is_axis_locked(PS3DE::BODY_AXIS_ANGULAR_Y) || is_rigid_linear()) {
		allowed_dofs &= ~JPH::EAllowedDOFs::RotationY;
	}

	if (is_axis_locked(PS3DE::BODY_AXIS_ANGULAR_Z) || is_rigid_linear()) {
		allowed_dofs &= ~JPH::EAllowedDOFs::RotationZ;
	}

	RETURN_VALUE_IF_MSG(allowed_dofs == JPH::EAllowedDOFs::None, JPH::EAllowedDOFs::All, vformat("Invalid axis locks for '%s'. Locking all axes is not supported when using Jolt Physics. All axes will be unlocked. Considering freezing the body instead.", to_string()));

	return allowed_dofs;
}

JPH::MassProperties JoltBody3D::_calculate_mass_properties(const JPH::Shape &in_shape) const {
	const bool calculate_mass = mass <= 0;
	const bool calculate_inertia = inertia.x <= 0 || inertia.y <= 0 || inertia.z <= 0;

	JPH::MassProperties mass_properties = in_shape.GetMassProperties();

	if (calculate_mass && calculate_inertia) {
		// Use the mass properties calculated by the shape
	} else if (calculate_inertia) {
		mass_properties.ScaleToMass(mass);
	} else {
		mass_properties.mMass = mass;
	}

	if (inertia.x > 0) {
		mass_properties.mInertia(0, 0) = (float)inertia.x;
		mass_properties.mInertia(0, 1) = 0;
		mass_properties.mInertia(0, 2) = 0;
		mass_properties.mInertia(1, 0) = 0;
		mass_properties.mInertia(2, 0) = 0;
	}

	if (inertia.y > 0) {
		mass_properties.mInertia(1, 1) = (float)inertia.y;
		mass_properties.mInertia(1, 0) = 0;
		mass_properties.mInertia(1, 2) = 0;
		mass_properties.mInertia(0, 1) = 0;
		mass_properties.mInertia(2, 1) = 0;
	}

	if (inertia.z > 0) {
		mass_properties.mInertia(2, 2) = (float)inertia.z;
		mass_properties.mInertia(2, 0) = 0;
		mass_properties.mInertia(2, 1) = 0;
		mass_properties.mInertia(0, 2) = 0;
		mass_properties.mInertia(1, 2) = 0;
	}

	mass_properties.mInertia(3, 3) = 1.0f;

	return mass_properties;
}

JPH::MassProperties JoltBody3D::_calculate_mass_properties() const {
	return _calculate_mass_properties(*jolt_shape);
}

void JoltBody3D::_on_wake_up() {
	// This method will be called from the body activation listener on multiple threads during the simulation step.

	if (_should_call_queries()) {
		_enqueue_call_queries();
	}
}

void JoltBody3D::_update_mass_properties() {
	if (in_space()) {
		jolt_body->GetMotionPropertiesUnchecked()->SetMassProperties(_calculate_allowed_dofs(), _calculate_mass_properties());
	}
}

bool JoltBody3D::_needs_update_environmental_properties() const {
	if (unlikely(!in_space())) {
		return false;
	}

	return has_point_gravity || space->get_default_area_changed_count() != default_area_changed_count;
}

void JoltBody3D::_update_environmental_properties() {
	if (unlikely(!in_space())) {
		return;
	}

	total_gravity = Vector3();
	total_linear_damp = 0.0f;
	total_angular_damp = 0.0f;

	const Vector3 position = to_orblit(jolt_body->GetPosition());

	bool gravity_done = false;
	bool linear_damp_done = linear_damp_mode == PS3DE::BODY_DAMP_MODE_REPLACE;
	bool angular_damp_done = angular_damp_mode == PS3DE::BODY_DAMP_MODE_REPLACE;

	for (const JoltArea3D *area : areas) {
		if (!gravity_done) {
			gravity_done = JoltArea3D::apply_override(total_gravity, area->get_gravity_mode(), [&]() {
				return area->compute_gravity(position);
			});
		}

		if (!linear_damp_done) {
			linear_damp_done = JoltArea3D::apply_override(total_linear_damp, area->get_linear_damp_mode(), [&]() {
				return area->get_linear_damp();
			});
		}

		if (!angular_damp_done) {
			angular_damp_done = JoltArea3D::apply_override(total_angular_damp, area->get_angular_damp_mode(), [&]() {
				return area->get_angular_damp();
			});
		}

		if (gravity_done && linear_damp_done && angular_damp_done) {
			break;
		}
	}

	if (!gravity_done) {
		total_gravity += space->get_default_area()->compute_gravity(position);
	}

	if (!linear_damp_done) {
		total_linear_damp += space->get_default_area()->get_linear_damp();
	}

	if (!angular_damp_done) {
		total_angular_damp += space->get_default_area()->get_angular_damp();
	}

	total_gravity *= jolt_body->GetMotionPropertiesUnchecked()->GetGravityFactor();

	switch (linear_damp_mode) {
		case PS3DE::BODY_DAMP_MODE_COMBINE: {
			total_linear_damp += linear_damp;
		} break;
		case PS3DE::BODY_DAMP_MODE_REPLACE: {
			total_linear_damp = linear_damp;
		} break;
	}

	switch (angular_damp_mode) {
		case PS3DE::BODY_DAMP_MODE_COMBINE: {
			total_angular_damp += angular_damp;
		} break;
		case PS3DE::BODY_DAMP_MODE_REPLACE: {
			total_angular_damp = angular_damp;
		} break;
	}

	default_area_changed_count = space->get_default_area_changed_count();
}

void JoltBody3D::_update_kinematic_transform() {
	if (is_kinematic()) {
		kinematic_transform = get_transform_unscaled();
	}
}

void JoltBody3D::_update_joint_constraints() {
	for (JoltJoint3D *joint : joints) {
		joint->rebuild();
	}
}

void JoltBody3D::_update_possible_kinematic_contacts() {
	const bool value = reports_all_kinematic_contacts();

	if (!in_space()) {
		jolt_settings->mCollideKinematicVsNonDynamic = value;
	} else {
		jolt_body->SetCollideKinematicVsNonDynamic(value);
	}
}

void JoltBody3D::_update_sleep_allowed() {
	const bool value = is_sleep_actually_allowed();

	if (!in_space()) {
		jolt_settings->mAllowSleeping = value;
	} else {
		jolt_body->SetAllowSleeping(value);
	}
}

void JoltBody3D::_destroy_joint_constraints() {
	for (JoltJoint3D *joint : joints) {
		joint->destroy();
	}
}

void JoltBody3D::_clear_areas() {
	if (!in_space()) {
		return;
	}

	areas.clear();
	_areas_changed();
}

void JoltBody3D::_update_group_filter() {
	JPH::GroupFilter *group_filter = !exceptions.is_empty() ? JoltGroupFilter::instance : nullptr;

	if (!in_space()) {
		jolt_settings->mCollisionGroup.SetGroupFilter(group_filter);
	} else {
		jolt_body->GetCollisionGroup().SetGroupFilter(group_filter);
	}
}

void JoltBody3D::_mode_changed() {
	_update_object_layer();
	_update_kinematic_transform();
	_update_mass_properties();
	_update_sleep_allowed();
	wake_up();
}

void JoltBody3D::_shapes_committed() {
	JoltShapedObject3D::_shapes_committed();

	_update_mass_properties();
	_update_joint_constraints();
	wake_up();
}

void JoltBody3D::_space_changing() {
	JoltShapedObject3D::_space_changing();

	sleep_initially = is_sleeping();

	_destroy_joint_constraints();
	_clear_areas();
	_dequeue_call_queries();
}

void JoltBody3D::_space_changed() {
	JoltShapedObject3D::_space_changed();

	_update_kinematic_transform();
	_update_group_filter();
	_update_joint_constraints();
	_update_sleep_allowed();
	_update_environmental_properties();
}

void JoltBody3D::_areas_changed() {
	has_point_gravity = false;
	for (JoltArea3D *area : areas) {
		if (area->is_point_gravity()) {
			has_point_gravity = true;
			break;
		}
	}

	Vector3 previous_total_gravity = total_gravity;
	_update_environmental_properties();

	if (!total_gravity.is_equal_approx(previous_total_gravity)) {
		wake_up();
	}
}

void JoltBody3D::_joints_changed() {
	wake_up();
}

void JoltBody3D::_transform_changed() {
	wake_up();
}

void JoltBody3D::_motion_changed() {
	wake_up();
}

void JoltBody3D::_exceptions_changed() {
	_update_group_filter();
}

void JoltBody3D::_axis_lock_changed() {
	_update_mass_properties();
	wake_up();
}

void JoltBody3D::_contact_reporting_changed() {
	_update_possible_kinematic_contacts();
	_update_sleep_allowed();
	wake_up();
}

void JoltBody3D::_sleep_allowed_changed() {
	_update_sleep_allowed();
	wake_up();
}

JoltBody3D::JoltBody3D() :
		JoltShapedObject3D(OBJECT_TYPE_BODY),
		call_queries_element(this) {
}

JoltBody3D::~JoltBody3D() {
	if (direct_state != nullptr) {
		heap_delete(direct_state);
		direct_state = nullptr;
	}
}

void JoltBody3D::set_transform(Transform3D in_transform) {
	JOLT_ENSURE_SCALE_NOT_ZERO(in_transform, vformat("An invalid transform was passed to physics body '%s'.", to_string()));

	Vector3 new_scale;
	JoltMath::decompose(in_transform, new_scale);

	// Ideally we would do an exact comparison here, but due to floating-point precision this would be invalidated very often.
	if (!scale.is_equal_approx(new_scale)) {
		scale = new_scale;
		_shapes_changed();
	}

	if (!in_space()) {
		jolt_settings->mPosition = to_jolt_r(in_transform.origin);
		jolt_settings->mRotation = to_jolt(in_transform.basis);
	} else if (is_kinematic()) {
		kinematic_transform = in_transform;
	} else {
		space->get_body_iface().SetPositionAndRotation(jolt_body->GetID(), to_jolt_r(in_transform.origin), to_jolt(in_transform.basis), JPH::EActivation::DontActivate);
	}

	_transform_changed();
}

Variant JoltBody3D::get_state(PS3DE::BodyState in_state_arg) const {
	switch (in_state_arg) {
		case PS3DE::BODY_STATE_TRANSFORM: {
			return get_transform_scaled();
		}
		case PS3DE::BODY_STATE_LINEAR_VELOCITY: {
			return get_linear_velocity();
		}
		case PS3DE::BODY_STATE_ANGULAR_VELOCITY: {
			return get_angular_velocity();
		}
		case PS3DE::BODY_STATE_SLEEPING: {
			return is_sleeping();
		}
		case PS3DE::BODY_STATE_CAN_SLEEP: {
			return is_sleep_allowed();
		}
		default: {
			RETURN_VALUE_AFTER_ERROR_MSG(Variant(), vformat("Unhandled body state: '%d'. This should not happen. Please report this.", in_state_arg));
		}
	}
}

void JoltBody3D::set_state(PS3DE::BodyState in_state_arg, const Variant &in_value) {
	switch (in_state_arg) {
		case PS3DE::BODY_STATE_TRANSFORM: {
			set_transform(in_value);
		} break;
		case PS3DE::BODY_STATE_LINEAR_VELOCITY: {
			set_linear_velocity(in_value);
		} break;
		case PS3DE::BODY_STATE_ANGULAR_VELOCITY: {
			set_angular_velocity(in_value);
		} break;
		case PS3DE::BODY_STATE_SLEEPING: {
			set_is_sleeping(in_value);
		} break;
		case PS3DE::BODY_STATE_CAN_SLEEP: {
			set_is_sleep_allowed(in_value);
		} break;
		default: {
			RETURN_AFTER_ERROR_MSG(vformat("Unhandled body state: '%d'. This should not happen. Please report this.", in_state_arg));
		} break;
	}
}

Variant JoltBody3D::get_param(PS3DE::BodyParameter in_param) const {
	switch (in_param) {
		case PS3DE::BODY_PARAM_BOUNCE: {
			return get_bounce();
		}
		case PS3DE::BODY_PARAM_FRICTION: {
			return get_friction();
		}
		case PS3DE::BODY_PARAM_MASS: {
			return get_mass();
		}
		case PS3DE::BODY_PARAM_INERTIA: {
			return get_inertia();
		}
		case PS3DE::BODY_PARAM_CENTER_OF_MASS: {
			return get_center_of_mass_custom();
		}
		case PS3DE::BODY_PARAM_GRAVITY_SCALE: {
			return get_gravity_scale();
		}
		case PS3DE::BODY_PARAM_LINEAR_DAMP_MODE: {
			return get_linear_damp_mode();
		}
		case PS3DE::BODY_PARAM_ANGULAR_DAMP_MODE: {
			return get_angular_damp_mode();
		}
		case PS3DE::BODY_PARAM_LINEAR_DAMP: {
			return get_linear_damp();
		}
		case PS3DE::BODY_PARAM_ANGULAR_DAMP: {
			return get_angular_damp();
		}
		default: {
			RETURN_VALUE_AFTER_ERROR_MSG(Variant(), vformat("Unhandled body parameter: '%d'. This should not happen. Please report this.", in_param));
		}
	}
}

void JoltBody3D::set_param(PS3DE::BodyParameter in_param, const Variant &in_value) {
	switch (in_param) {
		case PS3DE::BODY_PARAM_BOUNCE: {
			set_bounce(in_value);
		} break;
		case PS3DE::BODY_PARAM_FRICTION: {
			set_friction(in_value);
		} break;
		case PS3DE::BODY_PARAM_MASS: {
			set_mass(in_value);
		} break;
		case PS3DE::BODY_PARAM_INERTIA: {
			set_inertia(in_value);
		} break;
		case PS3DE::BODY_PARAM_CENTER_OF_MASS: {
			set_center_of_mass_custom(in_value);
		} break;
		case PS3DE::BODY_PARAM_GRAVITY_SCALE: {
			set_gravity_scale(in_value);
		} break;
		case PS3DE::BODY_PARAM_LINEAR_DAMP_MODE: {
			set_linear_damp_mode((DampMode)(int)in_value);
		} break;
		case PS3DE::BODY_PARAM_ANGULAR_DAMP_MODE: {
			set_angular_damp_mode((DampMode)(int)in_value);
		} break;
		case PS3DE::BODY_PARAM_LINEAR_DAMP: {
			set_linear_damp(in_value);
		} break;
		case PS3DE::BODY_PARAM_ANGULAR_DAMP: {
			set_angular_damp(in_value);
		} break;
		default: {
			RETURN_AFTER_ERROR_MSG(vformat("Unhandled body parameter: '%d'. This should not happen. Please report this.", in_param));
		} break;
	}
}

void JoltBody3D::set_custom_integrator(bool in_enabled) {
	if (custom_integrator == in_enabled) {
		return;
	}

	custom_integrator = in_enabled;

	if (in_space()) {
		jolt_body->ResetForce();
		jolt_body->ResetTorque();
	}

	_motion_changed();
}

bool JoltBody3D::is_sleeping() const {
	if (!in_space()) {
		return sleep_initially;
	} else {
		return !jolt_body->IsActive();
	}
}

bool JoltBody3D::is_sleep_actually_allowed() const {
	return sleep_allowed && !(is_kinematic() && reports_contacts());
}

void JoltBody3D::set_is_sleeping(bool in_enabled) {
	if (!in_space()) {
		sleep_initially = in_enabled;
	} else {
		space->set_is_object_sleeping(jolt_body->GetID(), in_enabled);
	}
}

void JoltBody3D::set_is_sleep_allowed(bool in_enabled) {
	if (sleep_allowed == in_enabled) {
		return;
	}

	sleep_allowed = in_enabled;

	_sleep_allowed_changed();
}

Basis JoltBody3D::get_principal_inertia_axes() const {
	RETURN_VALUE_IF_MSG(!in_space(), Basis(), vformat("Failed to retrieve principal inertia axes of '%s'. Doing so without a physics space is not supported when using Jolt Physics. If this relates to a node, try adding the node to a scene tree first.", to_string()));

	if (unlikely(is_static() || is_kinematic())) {
		return Basis();
	}

	return to_orblit(jolt_body->GetRotation() * jolt_body->GetMotionPropertiesUnchecked()->GetInertiaRotation());
}

Vector3 JoltBody3D::get_inverse_inertia() const {
	RETURN_VALUE_IF_MSG(!in_space(), Vector3(), vformat("Failed to retrieve inverse inertia of '%s'. Doing so without a physics space is not supported when using Jolt Physics. If this relates to a node, try adding the node to a scene tree first.", to_string()));

	if (unlikely(is_static() || is_kinematic())) {
		return Vector3();
	}

	return to_orblit(jolt_body->GetMotionPropertiesUnchecked()->GetLocalSpaceInverseInertia().GetDiagonal3());
}

Basis JoltBody3D::get_inverse_inertia_tensor() const {
	RETURN_VALUE_IF_MSG(!in_space(), Basis(), vformat("Failed to retrieve inverse inertia tensor of '%s'. Doing so without a physics space is not supported when using Jolt Physics. If this relates to a node, try adding the node to a scene tree first.", to_string()));

	if (unlikely(is_static() || is_kinematic())) {
		return Basis();
	}

	return to_orblit(jolt_body->GetInverseInertia()).basis;
}

void JoltBody3D::set_linear_velocity(const Vector3 &in_velocity) {
	if (is_static() || is_kinematic()) {
		linear_surface_velocity = in_velocity;
	} else {
		if (!in_space()) {
			jolt_settings->mLinearVelocity = to_jolt(in_velocity);
		} else {
			jolt_body->GetMotionPropertiesUnchecked()->SetLinearVelocityClamped(to_jolt(in_velocity));
		}
	}

	_motion_changed();
}

void JoltBody3D::set_angular_velocity(const Vector3 &in_velocity) {
	if (is_static() || is_kinematic()) {
		angular_surface_velocity = in_velocity;
	} else {
		if (!in_space()) {
			jolt_settings->mAngularVelocity = to_jolt(in_velocity);
		} else {
			jolt_body->GetMotionPropertiesUnchecked()->SetAngularVelocityClamped(to_jolt(in_velocity));
		}
	}

	_motion_changed();
}

void JoltBody3D::set_axis_velocity(const Vector3 &in_axis_velocity) {
	const Vector3 axis = in_axis_velocity.normalized();

	if (!in_space()) {
		Vector3 linear_velocity = to_orblit(jolt_settings->mLinearVelocity);
		linear_velocity -= axis * axis.dot(linear_velocity);
		linear_velocity += in_axis_velocity;
		jolt_settings->mLinearVelocity = to_jolt(linear_velocity);
	} else {
		Vector3 linear_velocity = get_linear_velocity();
		linear_velocity -= axis * axis.dot(linear_velocity);
		linear_velocity += in_axis_velocity;
		set_linear_velocity(linear_velocity);
	}

	_motion_changed();
}

Vector3 JoltBody3D::get_velocity_at_position(const Vector3 &in_position) const {
	if (unlikely(!in_space())) {
		return Vector3();
	}

	const JPH::MotionProperties &motion_properties = *jolt_body->GetMotionPropertiesUnchecked();
	const Vector3 total_linear_velocity = to_orblit(motion_properties.GetLinearVelocity()) + linear_surface_velocity;
	const Vector3 total_angular_velocity = to_orblit(motion_properties.GetAngularVelocity()) + angular_surface_velocity;
	const Vector3 com_to_pos = in_position - to_orblit(jolt_body->GetCenterOfMassPosition());

	return total_linear_velocity + total_angular_velocity.cross(com_to_pos);
}

void JoltBody3D::set_center_of_mass_custom(const Vector3 &in_center_of_mass) {
	if (custom_center_of_mass && in_center_of_mass == center_of_mass_custom) {
		return;
	}

	custom_center_of_mass = true;
	center_of_mass_custom = in_center_of_mass;

	_shapes_changed();
}

void JoltBody3D::set_max_contacts_reported(int in_count) {
	RETURN_IF_BAD_INDEX(in_count, PS3DC::MAX_CONTACTS_REPORTED_3D_MAX);

	if (unlikely((int)contacts.size() == in_count)) {
		return;
	}

	contacts.resize(in_count);
	contact_count = MIN(contact_count, in_count);

	const bool use_manifold_reduction = !reports_contacts();

	if (!in_space()) {
		jolt_settings->mUseManifoldReduction = use_manifold_reduction;
	} else {
		space->get_body_iface().SetUseManifoldReduction(jolt_body->GetID(), use_manifold_reduction);
	}

	_contact_reporting_changed();
}

bool JoltBody3D::reports_all_kinematic_contacts() const {
	return reports_contacts() && JoltProjectSettings::generate_all_kinematic_contacts;
}

void JoltBody3D::add_contact(const JoltBody3D *in_collider, float in_depth, int in_shape_index, int in_collider_shape_index, const Vector3 &in_normal, const Vector3 &in_position, const Vector3 &in_collider_position, const Vector3 &in_velocity, const Vector3 &in_collider_velocity, const Vector3 &in_impulse) {
	const int max_contacts = get_max_contacts_reported();

	if (max_contacts == 0) {
		return;
	}

	Contact *contact = nullptr;

	if (contact_count < max_contacts) {
		contact = &contacts[contact_count++];
	} else {
		Contact *shallowest_contact = &contacts[0];

		for (int i = 1; i < (int)contacts.size(); i++) {
			Contact &other_contact = contacts[i];
			if (other_contact.depth < shallowest_contact->depth) {
				shallowest_contact = &other_contact;
			}
		}

		if (shallowest_contact->depth < in_depth) {
			contact = shallowest_contact;
		}
	}

	if (contact != nullptr) {
		contact->normal = in_normal;
		contact->position = in_position;
		contact->collider_position = in_collider_position;
		contact->velocity = in_velocity;
		contact->collider_velocity = in_collider_velocity;
		contact->impulse = in_impulse;
		contact->collider_id = in_collider->get_instance_id();
		contact->collider_rid = in_collider->get_rid();
		contact->shape_index = in_shape_index;
		contact->collider_shape_index = in_collider_shape_index;
	}
}

void JoltBody3D::reset_mass_properties() {
	if (custom_center_of_mass) {
		custom_center_of_mass = false;
		center_of_mass_custom.zero();

		_shapes_changed();
	}

	inertia.zero();

	_update_mass_properties();
}

void JoltBody3D::apply_force(const Vector3 &in_force, const Vector3 &in_position) {
	RETURN_IF_MSG(!in_space(), vformat("Failed to apply force to '%s'. Doing so without a physics space is not supported when using Jolt Physics. If this relates to a node, try adding the node to a scene tree first.", to_string()));

	if (unlikely(!is_rigid()) || custom_integrator || in_force == Vector3()) {
		return;
	}

	jolt_body->AddForce(to_jolt(in_force), jolt_body->GetPosition() + to_jolt(in_position));

	_motion_changed();
}

void JoltBody3D::apply_central_force(const Vector3 &in_force) {
	RETURN_IF_MSG(!in_space(), vformat("Failed to apply central force to '%s'. Doing so without a physics space is not supported when using Jolt Physics. If this relates to a node, try adding the node to a scene tree first.", to_string()));

	if (unlikely(!is_rigid()) || custom_integrator || in_force == Vector3()) {
		return;
	}

	jolt_body->AddForce(to_jolt(in_force));

	_motion_changed();
}

void JoltBody3D::apply_impulse(const Vector3 &in_impulse, const Vector3 &in_position) {
	RETURN_IF_MSG(!in_space(), vformat("Failed to apply impulse to '%s'. Doing so without a physics space is not supported when using Jolt Physics. If this relates to a node, try adding the node to a scene tree first.", to_string()));

	if (unlikely(!is_rigid()) || in_impulse == Vector3()) {
		return;
	}

	jolt_body->AddImpulse(to_jolt(in_impulse), jolt_body->GetPosition() + to_jolt(in_position));

	_motion_changed();
}

void JoltBody3D::apply_central_impulse(const Vector3 &in_impulse) {
	RETURN_IF_MSG(!in_space(), vformat("Failed to apply central impulse to '%s'. Doing so without a physics space is not supported when using Jolt Physics. If this relates to a node, try adding the node to a scene tree first.", to_string()));

	if (unlikely(!is_rigid()) || in_impulse == Vector3()) {
		return;
	}

	jolt_body->AddImpulse(to_jolt(in_impulse));

	_motion_changed();
}

void JoltBody3D::apply_torque(const Vector3 &in_torque) {
	RETURN_IF_MSG(!in_space(), vformat("Failed to apply torque to '%s'. Doing so without a physics space is not supported when using Jolt Physics. If this relates to a node, try adding the node to a scene tree first.", to_string()));

	if (unlikely(!is_rigid()) || custom_integrator || in_torque == Vector3()) {
		return;
	}

	jolt_body->AddTorque(to_jolt(in_torque));

	_motion_changed();
}

void JoltBody3D::apply_torque_impulse(const Vector3 &in_impulse) {
	RETURN_IF_MSG(!in_space(), vformat("Failed to apply torque impulse to '%s'. Doing so without a physics space is not supported when using Jolt Physics. If this relates to a node, try adding the node to a scene tree first.", to_string()));

	if (unlikely(!is_rigid()) || in_impulse == Vector3()) {
		return;
	}

	jolt_body->AddAngularImpulse(to_jolt(in_impulse));

	_motion_changed();
}

void JoltBody3D::add_constant_central_force(const Vector3 &in_force) {
	if (in_force == Vector3()) {
		return;
	}

	constant_force += in_force;

	_motion_changed();
}

void JoltBody3D::add_constant_force(const Vector3 &in_force, const Vector3 &in_position) {
	if (in_force == Vector3()) {
		return;
	}

	constant_force += in_force;
	constant_torque += (in_position - get_center_of_mass_relative()).cross(in_force);

	_motion_changed();
}

void JoltBody3D::add_constant_torque(const Vector3 &in_torque) {
	if (in_torque == Vector3()) {
		return;
	}

	constant_torque += in_torque;

	_motion_changed();
}

Vector3 JoltBody3D::get_constant_force() const {
	return constant_force;
}

void JoltBody3D::set_constant_force(const Vector3 &in_force) {
	if (constant_force == in_force) {
		return;
	}

	constant_force = in_force;

	_motion_changed();
}

Vector3 JoltBody3D::get_constant_torque() const {
	return constant_torque;
}

void JoltBody3D::set_constant_torque(const Vector3 &in_torque) {
	if (constant_torque == in_torque) {
		return;
	}

	constant_torque = in_torque;

	_motion_changed();
}

void JoltBody3D::add_collision_exception(const RID &in_excepted_body) {
	exceptions.push_back(in_excepted_body);

	_exceptions_changed();
}

void JoltBody3D::remove_collision_exception(const RID &in_excepted_body) {
	exceptions.erase(in_excepted_body);

	_exceptions_changed();
}

bool JoltBody3D::has_collision_exception(const RID &in_excepted_body) const {
	return exceptions.find(in_excepted_body) >= 0;
}

void JoltBody3D::add_area(JoltArea3D *in_area) {
	int i = 0;
	for (; i < (int)areas.size(); i++) {
		if (in_area->get_priority() > areas[i]->get_priority()) {
			break;
		}
	}

	areas.insert(i, in_area);

	_areas_changed();
}

void JoltBody3D::remove_area(JoltArea3D *in_area) {
	areas.erase(in_area);

	_areas_changed();
}

void JoltBody3D::update_area(JoltArea3D *in_area, bool in_priority_changed) {
	if (in_priority_changed) {
		areas.erase(in_area);
		add_area(in_area);
	} else {
		_areas_changed();
	}
}

void JoltBody3D::add_joint(JoltJoint3D *in_joint) {
	joints.push_back(in_joint);

	_joints_changed();
}

void JoltBody3D::remove_joint(JoltJoint3D *in_joint) {
	joints.erase(in_joint);

	_joints_changed();
}

void JoltBody3D::call_queries() {
	if (!custom_integration_callback.is_null()) {
		const Variant direct_state_variant = get_direct_state();
		const Variant *args[2] = { &direct_state_variant, &custom_integration_userdata };
		const int argc = custom_integration_userdata.get_type() != Variant::NIL ? 2 : 1;

		Callable::CallError ce;
		Variant ret;
		custom_integration_callback.callp(args, argc, ret, ce);

		if (unlikely(ce.error != Callable::CallError::CALL_OK)) {
			if (ce.error == Callable::CallError::CALL_ERROR_INSTANCE_IS_NULL) {
				// Orblit Physics effectively silences this error by virtue of doing a `Callable::is_valid` check before the call, so we silently ignore this for compatibility.
				// There's no point in trying to call this callback again though, so we clear it.
				custom_integration_callback = Callable();
			} else {
				PRINT_ERROR_ONCE(vformat("Failed to call force integration callback for '%s'. It returned the following error: '%s'.", to_string(), Variant::get_callable_error_text(custom_integration_callback, args, argc, ce)));
			}
		}
	}

	if (!state_sync_callback.is_null()) {
		const Variant direct_state_variant = get_direct_state();
		const Variant *args[1] = { &direct_state_variant };

		Callable::CallError ce;
		Variant ret;
		state_sync_callback.callp(args, 1, ret, ce);

		if (unlikely(ce.error != Callable::CallError::CALL_OK)) {
			if (ce.error == Callable::CallError::CALL_ERROR_INSTANCE_IS_NULL) {
				// Orblit Physics effectively silences this error by virtue of doing a `Callable::is_valid` check before the call, so we silently ignore this for compatibility.
				// There's no point in trying to call this callback again though, so we clear it.
				state_sync_callback = Callable();
			} else {
				PRINT_ERROR_ONCE(vformat("Failed to call state synchronization callback for '%s'. It returned the following error: '%s'.", to_string(), Variant::get_callable_error_text(state_sync_callback, args, 1, ce)));
			}
		}
	}
}

void JoltBody3D::pre_step(float in_step_arg) {
	JoltObject3D::pre_step(in_step_arg);

	switch (mode) {
		case PS3DE::BODY_MODE_STATIC: {
			// Will never happen.
		} break;
		case PS3DE::BODY_MODE_RIGID:
		case PS3DE::BODY_MODE_RIGID_LINEAR: {
			if (_needs_update_environmental_properties()) {
				_update_environmental_properties();
			}

			_integrate_forces(in_step_arg);
		} break;

		case PS3DE::BODY_MODE_KINEMATIC: {
			if (_needs_update_environmental_properties()) {
				_update_environmental_properties();
			}

			_move_kinematic(in_step_arg);
		} break;
	}

	if (_should_call_queries()) {
		_enqueue_call_queries();
	}

	contact_count = 0;
}

JoltPhysicsDirectBodyState3D *JoltBody3D::get_direct_state() {
	if (direct_state == nullptr) {
		direct_state = heap_new(JoltPhysicsDirectBodyState3D(this));
	}

	return direct_state;
}

void JoltBody3D::set_mode(PS3DE::BodyMode in_mode) {
	if (in_mode == mode) {
		return;
	}

	mode = in_mode;

	if (!in_space()) {
		_mode_changed();
		return;
	}

	const JPH::EMotionType motion_type = _get_motion_type();

	if (motion_type == JPH::EMotionType::Static) {
		put_to_sleep();
	}

	jolt_body->SetMotionType(motion_type);

	if (motion_type != JPH::EMotionType::Static) {
		wake_up();
	}

	if (motion_type == JPH::EMotionType::Kinematic) {
		jolt_body->SetLinearVelocity(JPH::Vec3::sZero());
		jolt_body->SetAngularVelocity(JPH::Vec3::sZero());
	}

	linear_surface_velocity = Vector3();
	angular_surface_velocity = Vector3();

	_mode_changed();
}

bool JoltBody3D::is_ccd_enabled() const {
	if (!in_space()) {
		return jolt_settings->mMotionQuality == JPH::EMotionQuality::LinearCast;
	} else {
		return !is_static() && jolt_body->GetMotionProperties()->GetMotionQuality() == JPH::EMotionQuality::LinearCast;
	}
}

void JoltBody3D::set_ccd_enabled(bool in_enabled) {
	const JPH::EMotionQuality motion_quality = in_enabled ? JPH::EMotionQuality::LinearCast : JPH::EMotionQuality::Discrete;

	if (!in_space()) {
		jolt_settings->mMotionQuality = motion_quality;
	} else {
		space->get_body_iface().SetMotionQuality(jolt_body->GetID(), motion_quality);
	}
}

void JoltBody3D::set_mass(float in_mass) {
	if (in_mass != mass) {
		mass = in_mass;
		_update_mass_properties();
	}
}

void JoltBody3D::set_inertia(const Vector3 &in_inertia) {
	if (in_inertia != inertia) {
		inertia = in_inertia;
		_update_mass_properties();
	}
}

float JoltBody3D::get_bounce() const {
	if (!in_space()) {
		return jolt_settings->mRestitution;
	} else {
		return jolt_body->GetRestitution();
	}
}

void JoltBody3D::set_bounce(float in_bounce) {
	if (!in_space()) {
		jolt_settings->mRestitution = in_bounce;
	} else {
		jolt_body->SetRestitution(in_bounce);
	}
}

float JoltBody3D::get_friction() const {
	if (!in_space()) {
		return jolt_settings->mFriction;
	} else {
		return jolt_body->GetFriction();
	}
}

void JoltBody3D::set_friction(float in_friction) {
	if (!in_space()) {
		jolt_settings->mFriction = in_friction;
	} else {
		jolt_body->SetFriction(in_friction);
	}
}

float JoltBody3D::get_gravity_scale() const {
	if (!in_space()) {
		return jolt_settings->mGravityFactor;
	} else {
		return jolt_body->GetMotionPropertiesUnchecked()->GetGravityFactor();
	}
}

void JoltBody3D::set_gravity_scale(float in_scale) {
	if (!in_space()) {
		jolt_settings->mGravityFactor = in_scale;
	} else {
		jolt_body->GetMotionPropertiesUnchecked()->SetGravityFactor(in_scale);
		_update_environmental_properties();
	}
}

void JoltBody3D::set_linear_damp(float in_damp) {
	in_damp = MAX(0.0f, in_damp);

	if (in_damp == linear_damp) {
		return;
	}

	linear_damp = in_damp;

	_update_environmental_properties();
}

void JoltBody3D::set_angular_damp(float in_damp) {
	in_damp = MAX(0.0f, in_damp);

	if (in_damp == angular_damp) {
		return;
	}

	angular_damp = in_damp;

	_update_environmental_properties();
}

void JoltBody3D::set_linear_damp_mode(DampMode in_mode) {
	if (in_mode == linear_damp_mode) {
		return;
	}

	linear_damp_mode = in_mode;

	_update_environmental_properties();
}

void JoltBody3D::set_angular_damp_mode(DampMode in_mode) {
	if (in_mode == angular_damp_mode) {
		return;
	}

	angular_damp_mode = in_mode;

	_update_environmental_properties();
}

bool JoltBody3D::is_axis_locked(PS3DE::BodyAxis in_axis) const {
	return (locked_axes & (uint32_t)in_axis) != 0;
}

void JoltBody3D::set_axis_lock(PS3DE::BodyAxis in_axis, bool in_enabled) {
	const uint32_t previous_locked_axes = locked_axes;

	if (in_enabled) {
		locked_axes |= (uint32_t)in_axis;
	} else {
		locked_axes &= ~(uint32_t)in_axis;
	}

	if (previous_locked_axes != locked_axes) {
		_axis_lock_changed();
	}
}

bool JoltBody3D::can_interact_with(const JoltBody3D &in_other) const {
	return (can_collide_with(in_other) || in_other.can_collide_with(*this)) && !has_collision_exception(in_other.get_rid()) && !in_other.has_collision_exception(rid);
}

bool JoltBody3D::can_interact_with(const JoltSoftBody3D &in_other) const {
	return in_other.can_interact_with(*this);
}

bool JoltBody3D::can_interact_with(const JoltArea3D &in_other) const {
	return in_other.can_interact_with(*this);
}
