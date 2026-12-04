/**************************************************************************/
/*  jolt_cone_twist_joint_spatial.cpp                                          */

#include "jolt_cone_twist_joint_spatial.h"

#include "../misc/jolt_type_conversions.h"
#include "../objects/jolt_body_spatial.h"
#include "../spaces/jolt_space_spatial.h"

#include <Jolt/Physics/Constraints/SwingTwistConstraint.h>

namespace {

constexpr double CONE_TWIST_DEFAULT_BIAS = 0.3;
constexpr double CONE_TWIST_DEFAULT_SOFTNESS = 0.8;
constexpr double CONE_TWIST_DEFAULT_RELAXATION = 1.0;

} // namespace

JPH::Constraint *JoltConeTwistJoint3D::_build_swing_twist(JPH::Body *in_jolt_body_a, JPH::Body *in_jolt_body_b, const Transform3D &in_shifted_ref_a, const Transform3D &in_shifted_ref_b, float in_swing_limit_span, float in_twist_limit_span) const {
	JPH::SwingTwistConstraintSettings constraint_settings;

	const bool twist_span_valid = in_twist_limit_span >= 0 && in_twist_limit_span <= JPH::JPH_PI;
	const bool swing_span_valid = in_swing_limit_span >= 0 && in_swing_limit_span <= JPH::JPH_PI;

	if (twist_limit_enabled && twist_span_valid) {
		constraint_settings.mTwistMinAngle = -in_twist_limit_span;
		constraint_settings.mTwistMaxAngle = in_twist_limit_span;
	} else {
		constraint_settings.mTwistMinAngle = -JPH::JPH_PI;
		constraint_settings.mTwistMaxAngle = JPH::JPH_PI;
	}

	if (swing_limit_enabled && swing_span_valid) {
		constraint_settings.mNormalHalfConeAngle = in_swing_limit_span;
		constraint_settings.mPlaneHalfConeAngle = in_swing_limit_span;
	} else {
		constraint_settings.mNormalHalfConeAngle = JPH::JPH_PI;
		constraint_settings.mPlaneHalfConeAngle = JPH::JPH_PI;

		if (!swing_span_valid) {
			constraint_settings.mTwistMinAngle = -JPH::JPH_PI;
			constraint_settings.mTwistMaxAngle = JPH::JPH_PI;
		}
	}

	constraint_settings.mSpace = JPH::EConstraintSpace::LocalToBodyCOM;
	constraint_settings.mPosition1 = to_jolt_r(in_shifted_ref_a.origin);
	constraint_settings.mTwistAxis1 = to_jolt(in_shifted_ref_a.basis.get_column(Vector3::AXIS_X));
	constraint_settings.mPlaneAxis1 = to_jolt(in_shifted_ref_a.basis.get_column(Vector3::AXIS_Z));
	constraint_settings.mPosition2 = to_jolt_r(in_shifted_ref_b.origin);
	constraint_settings.mTwistAxis2 = to_jolt(in_shifted_ref_b.basis.get_column(Vector3::AXIS_X));
	constraint_settings.mPlaneAxis2 = to_jolt(in_shifted_ref_b.basis.get_column(Vector3::AXIS_Z));

	if (in_jolt_body_a == nullptr) {
		return constraint_settings.Create(JPH::Body::sFixedToWorld, *in_jolt_body_b);
	} else if (in_jolt_body_b == nullptr) {
		return constraint_settings.Create(*in_jolt_body_a, JPH::Body::sFixedToWorld);
	} else {
		return constraint_settings.Create(*in_jolt_body_a, *in_jolt_body_b);
	}
}

void JoltConeTwistJoint3D::_update_swing_motor_state() {
	if (JPH::SwingTwistConstraint *constraint = static_cast<JPH::SwingTwistConstraint *>(jolt_ref.GetPtr())) {
		constraint->SetSwingMotorState(swing_motor_enabled ? JPH::EMotorState::Velocity : JPH::EMotorState::Off);
	}
}

void JoltConeTwistJoint3D::_update_twist_motor_state() {
	if (JPH::SwingTwistConstraint *constraint = static_cast<JPH::SwingTwistConstraint *>(jolt_ref.GetPtr())) {
		constraint->SetTwistMotorState(twist_motor_enabled ? JPH::EMotorState::Velocity : JPH::EMotorState::Off);
	}
}

void JoltConeTwistJoint3D::_update_motor_velocity() {
	if (JPH::SwingTwistConstraint *constraint = static_cast<JPH::SwingTwistConstraint *>(jolt_ref.GetPtr())) {
		// We flip the direction since Jolt is CCW but Orblit is CW.
		constraint->SetTargetAngularVelocityCS({ (float)-twist_motor_target_speed, (float)-swing_motor_target_speed_y, (float)-swing_motor_target_speed_z });
	}
}

void JoltConeTwistJoint3D::_update_swing_motor_limit() {
	if (JPH::SwingTwistConstraint *constraint = static_cast<JPH::SwingTwistConstraint *>(jolt_ref.GetPtr())) {
		JPH::MotorSettings &motor_settings = constraint->GetSwingMotorSettings();
		motor_settings.mMinTorqueLimit = (float)-swing_motor_max_torque;
		motor_settings.mMaxTorqueLimit = (float)swing_motor_max_torque;
	}
}

void JoltConeTwistJoint3D::_update_twist_motor_limit() {
	if (JPH::SwingTwistConstraint *constraint = static_cast<JPH::SwingTwistConstraint *>(jolt_ref.GetPtr())) {
		JPH::MotorSettings &motor_settings = constraint->GetTwistMotorSettings();
		motor_settings.mMinTorqueLimit = (float)-twist_motor_max_torque;
		motor_settings.mMaxTorqueLimit = (float)twist_motor_max_torque;
	}
}

void JoltConeTwistJoint3D::_limits_changed() {
	rebuild();
	_wake_up_bodies();
}

void JoltConeTwistJoint3D::_swing_motor_state_changed() {
	_update_swing_motor_state();
	_wake_up_bodies();
}

void JoltConeTwistJoint3D::_twist_motor_state_changed() {
	_update_twist_motor_state();
	_wake_up_bodies();
}

void JoltConeTwistJoint3D::_motor_velocity_changed() {
	_update_motor_velocity();
	_wake_up_bodies();
}

void JoltConeTwistJoint3D::_swing_motor_limit_changed() {
	_update_swing_motor_limit();
	_wake_up_bodies();
}

void JoltConeTwistJoint3D::_twist_motor_limit_changed() {
	_update_twist_motor_limit();
	_wake_up_bodies();
}

JoltConeTwistJoint3D::JoltConeTwistJoint3D(const JoltJoint3D &in_old_joint, JoltBody3D *in_body_a, JoltBody3D *in_body_b, const Transform3D &in_local_ref_a, const Transform3D &in_local_ref_b) :
		JoltJoint3D(in_old_joint, in_body_a, in_body_b, in_local_ref_a, in_local_ref_b) {
	rebuild();
}

double JoltConeTwistJoint3D::get_param(PS3DE::ConeTwistJointParam in_param) const {
	switch (in_param) {
		case PS3DE::CONE_TWIST_JOINT_SWING_SPAN: {
			return swing_limit_span;
		}
		case PS3DE::CONE_TWIST_JOINT_TWIST_SPAN: {
			return twist_limit_span;
		}
		case PS3DE::CONE_TWIST_JOINT_BIAS: {
			return CONE_TWIST_DEFAULT_BIAS;
		}
		case PS3DE::CONE_TWIST_JOINT_SOFTNESS: {
			return CONE_TWIST_DEFAULT_SOFTNESS;
		}
		case PS3DE::CONE_TWIST_JOINT_RELAXATION: {
			return CONE_TWIST_DEFAULT_RELAXATION;
		}
		default: {
			RETURN_VALUE_AFTER_ERROR_MSG(0.0, vformat("Unhandled cone twist joint parameter: '%d'. This should not happen. Please report this.", in_param));
		}
	}
}

void JoltConeTwistJoint3D::set_param(PS3DE::ConeTwistJointParam in_param, double in_value) {
	switch (in_param) {
		case PS3DE::CONE_TWIST_JOINT_SWING_SPAN: {
			swing_limit_span = in_value;
			_limits_changed();
		} break;
		case PS3DE::CONE_TWIST_JOINT_TWIST_SPAN: {
			twist_limit_span = in_value;
			_limits_changed();
		} break;
		case PS3DE::CONE_TWIST_JOINT_BIAS: {
			if (!Math::is_equal_approx(in_value, CONE_TWIST_DEFAULT_BIAS)) {
				PRINT_WARNING(vformat("Cone twist joint bias is not supported when using Jolt Physics. Any such value will be ignored. This joint connects %s.", _bodies_to_string()));
			}
		} break;
		case PS3DE::CONE_TWIST_JOINT_SOFTNESS: {
			if (!Math::is_equal_approx(in_value, CONE_TWIST_DEFAULT_SOFTNESS)) {
				PRINT_WARNING(vformat("Cone twist joint softness is not supported when using Jolt Physics. Any such value will be ignored. This joint connects %s.", _bodies_to_string()));
			}
		} break;
		case PS3DE::CONE_TWIST_JOINT_RELAXATION: {
			if (!Math::is_equal_approx(in_value, CONE_TWIST_DEFAULT_RELAXATION)) {
				PRINT_WARNING(vformat("Cone twist joint relaxation is not supported when using Jolt Physics. Any such value will be ignored. This joint connects %s.", _bodies_to_string()));
			}
		} break;
		default: {
			RETURN_AFTER_ERROR_MSG(vformat("Unhandled cone twist joint parameter: '%d'. This should not happen. Please report this.", in_param));
		} break;
	}
}

double JoltConeTwistJoint3D::get_jolt_param(JoltParameter in_param) const {
	switch (in_param) {
		case JoltPhysicsSystem3D::CONE_TWIST_JOINT_SWING_MOTOR_TARGET_VELOCITY_Y: {
			return swing_motor_target_speed_y;
		}
		case JoltPhysicsSystem3D::CONE_TWIST_JOINT_SWING_MOTOR_TARGET_VELOCITY_Z: {
			return swing_motor_target_speed_z;
		}
		case JoltPhysicsSystem3D::CONE_TWIST_JOINT_TWIST_MOTOR_TARGET_VELOCITY: {
			return twist_motor_target_speed;
		}
		case JoltPhysicsSystem3D::CONE_TWIST_JOINT_SWING_MOTOR_MAX_TORQUE: {
			return swing_motor_max_torque;
		}
		case JoltPhysicsSystem3D::CONE_TWIST_JOINT_TWIST_MOTOR_MAX_TORQUE: {
			return twist_motor_max_torque;
		}
		default: {
			RETURN_VALUE_AFTER_ERROR_MSG(0.0, vformat("Unhandled parameter: '%d'. This should not happen. Please report this.", in_param));
		}
	}
}

void JoltConeTwistJoint3D::set_jolt_param(JoltParameter in_param, double in_value) {
	switch (in_param) {
		case JoltPhysicsSystem3D::CONE_TWIST_JOINT_SWING_MOTOR_TARGET_VELOCITY_Y: {
			swing_motor_target_speed_y = in_value;
			_motor_velocity_changed();
		} break;
		case JoltPhysicsSystem3D::CONE_TWIST_JOINT_SWING_MOTOR_TARGET_VELOCITY_Z: {
			swing_motor_target_speed_z = in_value;
			_motor_velocity_changed();
		} break;
		case JoltPhysicsSystem3D::CONE_TWIST_JOINT_TWIST_MOTOR_TARGET_VELOCITY: {
			twist_motor_target_speed = in_value;
			_motor_velocity_changed();
		} break;
		case JoltPhysicsSystem3D::CONE_TWIST_JOINT_SWING_MOTOR_MAX_TORQUE: {
			swing_motor_max_torque = in_value;
			_swing_motor_limit_changed();
		} break;
		case JoltPhysicsSystem3D::CONE_TWIST_JOINT_TWIST_MOTOR_MAX_TORQUE: {
			twist_motor_max_torque = in_value;
			_twist_motor_limit_changed();
		} break;
		default: {
			RETURN_AFTER_ERROR_MSG(vformat("Unhandled parameter: '%d'. This should not happen. Please report this.", in_param));
		} break;
	}
}

bool JoltConeTwistJoint3D::get_jolt_flag(JoltFlag p_flag) const {
	switch (p_flag) {
		case JoltPhysicsSystem3D::CONE_TWIST_JOINT_FLAG_USE_SWING_LIMIT: {
			return swing_limit_enabled;
		}
		case JoltPhysicsSystem3D::CONE_TWIST_JOINT_FLAG_USE_TWIST_LIMIT: {
			return twist_limit_enabled;
		}
		case JoltPhysicsSystem3D::CONE_TWIST_JOINT_FLAG_ENABLE_SWING_MOTOR: {
			return swing_motor_enabled;
		}
		case JoltPhysicsSystem3D::CONE_TWIST_JOINT_FLAG_ENABLE_TWIST_MOTOR: {
			return twist_motor_enabled;
		}
		default: {
			RETURN_VALUE_AFTER_ERROR_MSG(false, vformat("Unhandled flag: '%d'. This should not happen. Please report this.", p_flag));
		}
	}
}

void JoltConeTwistJoint3D::set_jolt_flag(JoltFlag p_flag, bool in_enabled) {
	switch (p_flag) {
		case JoltPhysicsSystem3D::CONE_TWIST_JOINT_FLAG_USE_SWING_LIMIT: {
			swing_limit_enabled = in_enabled;
			_limits_changed();
		} break;
		case JoltPhysicsSystem3D::CONE_TWIST_JOINT_FLAG_USE_TWIST_LIMIT: {
			twist_limit_enabled = in_enabled;
			_limits_changed();
		} break;
		case JoltPhysicsSystem3D::CONE_TWIST_JOINT_FLAG_ENABLE_SWING_MOTOR: {
			swing_motor_enabled = in_enabled;
			_swing_motor_state_changed();
		} break;
		case JoltPhysicsSystem3D::CONE_TWIST_JOINT_FLAG_ENABLE_TWIST_MOTOR: {
			twist_motor_enabled = in_enabled;
			_twist_motor_state_changed();
		} break;
		default: {
			RETURN_AFTER_ERROR_MSG(vformat("Unhandled flag: '%d'. This should not happen. Please report this.", p_flag));
		} break;
	}
}

float JoltConeTwistJoint3D::get_applied_force() const {
	JPH::SwingTwistConstraint *constraint = static_cast<JPH::SwingTwistConstraint *>(jolt_ref.GetPtr());
	RETURN_VALUE_IF_NULL(constraint, 0.0f);

	JoltSpace3D *space = get_space();
	RETURN_VALUE_IF_NULL(space, 0.0f);

	const float last_step = space->get_last_step();
	if (unlikely(last_step == 0.0f)) {
		return 0.0f;
	}

	return constraint->GetTotalLambdaPosition().Length() / last_step;
}

float JoltConeTwistJoint3D::get_applied_torque() const {
	JPH::SwingTwistConstraint *constraint = static_cast<JPH::SwingTwistConstraint *>(jolt_ref.GetPtr());
	RETURN_VALUE_IF_NULL(constraint, 0.0f);

	JoltSpace3D *space = get_space();
	RETURN_VALUE_IF_NULL(space, 0.0f);

	const float last_step = space->get_last_step();
	if (unlikely(last_step == 0.0f)) {
		return 0.0f;
	}

	const JPH::Vec3 swing_twist_lambda = JPH::Vec3(constraint->GetTotalLambdaTwist(), constraint->GetTotalLambdaSwingY(), constraint->GetTotalLambdaSwingZ());

	// Note that the motor lambda is in a different space than the swing twist lambda, and since the two forces can cancel each other it is
	// technically incorrect to just add them. The bodies themselves have moved, so we can't transform one into the space of the other anymore.
	const float total_lambda = swing_twist_lambda.Length() + constraint->GetTotalLambdaMotor().Length();

	return total_lambda / last_step;
}

void JoltConeTwistJoint3D::rebuild() {
	destroy();

	JoltSpace3D *space = get_space();
	if (space == nullptr) {
		return;
	}

	JPH::Body *jolt_body_a = body_a != nullptr ? body_a->get_jolt_body() : nullptr;
	JPH::Body *jolt_body_b = body_b != nullptr ? body_b->get_jolt_body() : nullptr;
	RETURN_IF(jolt_body_a == nullptr && jolt_body_b == nullptr);

	Transform3D shifted_ref_a;
	Transform3D shifted_ref_b;

	_shift_reference_frames(Vector3(), Vector3(), shifted_ref_a, shifted_ref_b);

	jolt_ref = _build_swing_twist(jolt_body_a, jolt_body_b, shifted_ref_a, shifted_ref_b, (float)swing_limit_span, (float)twist_limit_span);

	space->add_joint(this);

	_update_joint();

	_update_swing_motor_state();
	_update_twist_motor_state();
	_update_motor_velocity();
	_update_swing_motor_limit();
	_update_twist_motor_limit();
}
