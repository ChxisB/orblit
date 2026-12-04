/**************************************************************************/
/*  jolt_generic_6dof_joint_spatial.cpp                                        */

#include "jolt_generic_6dof_joint_spatial.h"

#include "../misc/jolt_type_conversions.h"
#include "../objects/jolt_body_spatial.h"
#include "../spaces/jolt_space_spatial.h"

#include <Jolt/Physics/Constraints/SixDOFConstraint.h>

namespace {

constexpr double G6DOF_DEFAULT_LINEAR_LIMIT_SOFTNESS = 0.7;
constexpr double G6DOF_DEFAULT_LINEAR_RESTITUTION = 0.5;
constexpr double G6DOF_DEFAULT_LINEAR_DAMPING = 1.0;

constexpr double G6DOF_DEFAULT_ANGULAR_LIMIT_SOFTNESS = 0.5;
constexpr double G6DOF_DEFAULT_ANGULAR_DAMPING = 1.0;
constexpr double G6DOF_DEFAULT_ANGULAR_RESTITUTION = 0.0;
constexpr double G6DOF_DEFAULT_ANGULAR_FORCE_LIMIT = 0.0;
constexpr double G6DOF_DEFAULT_ANGULAR_ERP = 0.5;

} // namespace

JPH::Constraint *JoltGeneric6DOFJoint3D::_build_6dof(JPH::Body *in_jolt_body_a, JPH::Body *in_jolt_body_b, const Transform3D &in_shifted_ref_a, const Transform3D &in_shifted_ref_b) const {
	JPH::SixDOFConstraintSettings constraint_settings;

	for (int axis = 0; axis < AXIS_COUNT; ++axis) {
		double lower = limit_lower[axis];
		double upper = limit_upper[axis];

		if (axis >= AXIS_ANGULAR_X && axis <= AXIS_ANGULAR_Z) {
			const double temp = lower;
			lower = -upper;
			upper = -temp;
		}

		if (!limit_enabled[axis] || lower > upper) {
			constraint_settings.MakeFreeAxis((JoltAxis)axis);
		} else {
			constraint_settings.SetLimitedAxis((JoltAxis)axis, (float)lower, (float)upper);
		}
	}

	constraint_settings.mSpace = JPH::EConstraintSpace::LocalToBodyCOM;
	constraint_settings.mPosition1 = to_jolt_r(in_shifted_ref_a.origin);
	constraint_settings.mAxisX1 = to_jolt(in_shifted_ref_a.basis.get_column(Vector3::AXIS_X));
	constraint_settings.mAxisY1 = to_jolt(in_shifted_ref_a.basis.get_column(Vector3::AXIS_Y));
	constraint_settings.mPosition2 = to_jolt_r(in_shifted_ref_b.origin);
	constraint_settings.mAxisX2 = to_jolt(in_shifted_ref_b.basis.get_column(Vector3::AXIS_X));
	constraint_settings.mAxisY2 = to_jolt(in_shifted_ref_b.basis.get_column(Vector3::AXIS_Y));
	constraint_settings.mSwingType = JPH::ESwingType::Pyramid;

	if (in_jolt_body_a == nullptr) {
		return constraint_settings.Create(JPH::Body::sFixedToWorld, *in_jolt_body_b);
	} else if (in_jolt_body_b == nullptr) {
		return constraint_settings.Create(*in_jolt_body_a, JPH::Body::sFixedToWorld);
	} else {
		return constraint_settings.Create(*in_jolt_body_a, *in_jolt_body_b);
	}
}

void JoltGeneric6DOFJoint3D::_update_limit_spring_parameters(int in_axis) {
	JPH::SixDOFConstraint *constraint = static_cast<JPH::SixDOFConstraint *>(jolt_ref.GetPtr());
	if (unlikely(constraint == nullptr)) {
		return;
	}

	JPH::SpringSettings settings = constraint->GetLimitsSpringSettings((JoltAxis)in_axis);

	settings.mMode = JPH::ESpringMode::FrequencyAndDamping;

	if (limit_spring_enabled[in_axis]) {
		settings.mFrequency = (float)limit_spring_frequency[in_axis];
		settings.mDamping = (float)limit_spring_damping[in_axis];
	} else {
		settings.mFrequency = 0.0f;
		settings.mDamping = 0.0f;
	}

	constraint->SetLimitsSpringSettings((JoltAxis)in_axis, settings);
}

void JoltGeneric6DOFJoint3D::_update_motor_state(int in_axis) {
	if (JPH::SixDOFConstraint *constraint = static_cast<JPH::SixDOFConstraint *>(jolt_ref.GetPtr())) {
		if (motor_enabled[in_axis] && spring_enabled[in_axis]) {
			constraint->SetMotorState((JoltAxis)in_axis, JPH::EMotorState::PositionAndVelocity);
		} else if (motor_enabled[in_axis]) {
			constraint->SetMotorState((JoltAxis)in_axis, JPH::EMotorState::Velocity);
		} else if (spring_enabled[in_axis]) {
			constraint->SetMotorState((JoltAxis)in_axis, JPH::EMotorState::Position);
		} else {
			constraint->SetMotorState((JoltAxis)in_axis, JPH::EMotorState::Off);
		}
	}
}

void JoltGeneric6DOFJoint3D::_update_motor_velocity(int in_axis) {
	JPH::SixDOFConstraint *constraint = static_cast<JPH::SixDOFConstraint *>(jolt_ref.GetPtr());
	if (unlikely(constraint == nullptr)) {
		return;
	}

	if (in_axis >= AXIS_LINEAR_X && in_axis <= AXIS_LINEAR_Z) {
		constraint->SetTargetVelocityCS(JPH::Vec3(
				(float)motor_speed[AXIS_LINEAR_X],
				(float)motor_speed[AXIS_LINEAR_Y],
				(float)motor_speed[AXIS_LINEAR_Z]));
	} else {
		// We flip the direction since Jolt is CCW but Orblit is CW.
		constraint->SetTargetAngularVelocityCS(JPH::Vec3(
				(float)-motor_speed[AXIS_ANGULAR_X],
				(float)-motor_speed[AXIS_ANGULAR_Y],
				(float)-motor_speed[AXIS_ANGULAR_Z]));
	}
}

void JoltGeneric6DOFJoint3D::_update_drive_limit(int in_axis) {
	JPH::SixDOFConstraint *constraint = static_cast<JPH::SixDOFConstraint *>(jolt_ref.GetPtr());
	if (unlikely(constraint == nullptr)) {
		return;
	}

	JPH::MotorSettings &motor_settings = constraint->GetMotorSettings((JoltAxis)in_axis);

	const float limit = (float)drive_limit[in_axis];

	if (in_axis >= AXIS_LINEAR_X && in_axis <= AXIS_LINEAR_Z) {
		motor_settings.SetForceLimit(limit);
	} else {
		motor_settings.SetTorqueLimit(limit);
	}
}

void JoltGeneric6DOFJoint3D::_update_spring_parameters(int in_axis) {
	JPH::SixDOFConstraint *constraint = static_cast<JPH::SixDOFConstraint *>(jolt_ref.GetPtr());
	if (unlikely(constraint == nullptr)) {
		return;
	}

	JPH::MotorSettings &motor_settings = constraint->GetMotorSettings((JoltAxis)in_axis);

	if (spring_use_frequency[in_axis]) {
		motor_settings.mSpringSettings.mMode = JPH::ESpringMode::FrequencyAndDamping;
		motor_settings.mSpringSettings.mFrequency = (float)spring_frequency[in_axis];
	} else {
		motor_settings.mSpringSettings.mMode = JPH::ESpringMode::StiffnessAndDamping;
		motor_settings.mSpringSettings.mStiffness = (float)spring_stiffness[in_axis];
	}

	motor_settings.mSpringSettings.mDamping = (float)spring_damping[in_axis];
}

void JoltGeneric6DOFJoint3D::_update_spring_equilibrium(int in_axis) {
	JPH::SixDOFConstraint *constraint = static_cast<JPH::SixDOFConstraint *>(jolt_ref.GetPtr());
	if (unlikely(constraint == nullptr)) {
		return;
	}

	if (in_axis >= AXIS_LINEAR_X && in_axis <= AXIS_LINEAR_Z) {
		const Vector3 target_position = Vector3(
				(float)spring_equilibrium[AXIS_LINEAR_X],
				(float)spring_equilibrium[AXIS_LINEAR_Y],
				(float)spring_equilibrium[AXIS_LINEAR_Z]);

		constraint->SetTargetPositionCS(to_jolt(target_position));
	} else {
		// We flip the direction since Jolt is CCW but Orblit is CW.
		const Basis target_orientation = Basis::from_euler(
				Vector3((float)-spring_equilibrium[AXIS_ANGULAR_X],
						(float)-spring_equilibrium[AXIS_ANGULAR_Y],
						(float)-spring_equilibrium[AXIS_ANGULAR_Z]),
				EulerOrder::ZYX);

		constraint->SetTargetOrientationCS(to_jolt(target_orientation));
	}
}

void JoltGeneric6DOFJoint3D::_update_angular_target_rotation() {
	if (!has_angular_target_rotation) {
		return;
	}

	JPH::SixDOFConstraint *constraint = static_cast<JPH::SixDOFConstraint *>(jolt_ref.GetPtr());
	if (unlikely(constraint == nullptr)) {
		return;
	}

	const JPH::Quat target_orientation = to_jolt(angular_target_rotation);
	constraint->SetTargetOrientationBS(target_orientation);
}

void JoltGeneric6DOFJoint3D::_limits_changed() {
	rebuild();
	_wake_up_bodies();
}

void JoltGeneric6DOFJoint3D::_limit_spring_parameters_changed(int in_axis) {
	_update_limit_spring_parameters(in_axis);
	_wake_up_bodies();
}

void JoltGeneric6DOFJoint3D::_motor_state_changed(int in_axis) {
	_update_motor_state(in_axis);
	_update_drive_limit(in_axis);
	_wake_up_bodies();
}

void JoltGeneric6DOFJoint3D::_motor_speed_changed(int in_axis) {
	_update_motor_velocity(in_axis);
	_wake_up_bodies();
}

void JoltGeneric6DOFJoint3D::_spring_state_changed(int in_axis) {
	_update_motor_state(in_axis);
	_wake_up_bodies();
}

void JoltGeneric6DOFJoint3D::_spring_parameters_changed(int in_axis) {
	_update_spring_parameters(in_axis);
	_wake_up_bodies();
}

void JoltGeneric6DOFJoint3D::_spring_equilibrium_changed(int in_axis) {
	_update_spring_equilibrium(in_axis);
	_wake_up_bodies();
}

void JoltGeneric6DOFJoint3D::_drive_limit_changed(int in_axis) {
	_update_drive_limit(in_axis);
	_wake_up_bodies();
}

JoltGeneric6DOFJoint3D::JoltGeneric6DOFJoint3D(const JoltJoint3D &in_old_joint, JoltBody3D *in_body_a, JoltBody3D *in_body_b, const Transform3D &in_local_ref_a, const Transform3D &in_local_ref_b) :
		JoltJoint3D(in_old_joint, in_body_a, in_body_b, in_local_ref_a, in_local_ref_b) {
	rebuild();
}

double JoltGeneric6DOFJoint3D::get_param(Axis in_axis, Param in_param) const {
	const int axis_lin = AXES_LINEAR + (int)in_axis;
	const int axis_ang = AXES_ANGULAR + (int)in_axis;

	switch ((int)in_param) {
		case PS3DE::G6DOF_JOINT_LINEAR_LOWER_LIMIT: {
			return limit_lower[axis_lin];
		}
		case PS3DE::G6DOF_JOINT_LINEAR_UPPER_LIMIT: {
			return limit_upper[axis_lin];
		}
		case PS3DE::G6DOF_JOINT_LINEAR_LIMIT_SOFTNESS: {
			return G6DOF_DEFAULT_LINEAR_LIMIT_SOFTNESS;
		}
		case PS3DE::G6DOF_JOINT_LINEAR_RESTITUTION: {
			return G6DOF_DEFAULT_LINEAR_RESTITUTION;
		}
		case PS3DE::G6DOF_JOINT_LINEAR_DAMPING: {
			return G6DOF_DEFAULT_LINEAR_DAMPING;
		}
		case PS3DE::G6DOF_JOINT_LINEAR_MOTOR_TARGET_VELOCITY: {
			return motor_speed[axis_lin];
		}
		case PS3DE::G6DOF_JOINT_LINEAR_SPRING_STIFFNESS: { // JoltPhysicsSystem3D::G6DOF_JOINT_LINEAR_SPRING_STIFFNESS
			return spring_stiffness[axis_lin];
		}
		case PS3DE::G6DOF_JOINT_LINEAR_SPRING_DAMPING: { // G6DOF_JOINT_LINEAR_SPRING_DAMPING::G6DOF_JOINT_LINEAR_SPRING_STIFFNESS
			return spring_damping[axis_lin];
		}
		case PS3DE::G6DOF_JOINT_LINEAR_SPRING_EQUILIBRIUM_POINT: { // JoltPhysicsSystem3D::G6DOF_JOINT_LINEAR_SPRING_EQUILIBRIUM_POINT
			return spring_equilibrium[axis_lin];
		}
		case PS3DE::G6DOF_JOINT_LINEAR_DRIVE_FORCE_LIMIT: {
			return drive_limit[axis_lin];
		}
		case PS3DE::G6DOF_JOINT_ANGULAR_LOWER_LIMIT: {
			return limit_lower[axis_ang];
		}
		case PS3DE::G6DOF_JOINT_ANGULAR_UPPER_LIMIT: {
			return limit_upper[axis_ang];
		}
		case PS3DE::G6DOF_JOINT_ANGULAR_LIMIT_SOFTNESS: {
			return G6DOF_DEFAULT_ANGULAR_LIMIT_SOFTNESS;
		}
		case PS3DE::G6DOF_JOINT_ANGULAR_DAMPING: {
			return G6DOF_DEFAULT_ANGULAR_DAMPING;
		}
		case PS3DE::G6DOF_JOINT_ANGULAR_RESTITUTION: {
			return G6DOF_DEFAULT_ANGULAR_RESTITUTION;
		}
		case PS3DE::G6DOF_JOINT_ANGULAR_FORCE_LIMIT: {
			return G6DOF_DEFAULT_ANGULAR_FORCE_LIMIT;
		}
		case PS3DE::G6DOF_JOINT_ANGULAR_ERP: {
			return G6DOF_DEFAULT_ANGULAR_ERP;
		}
		case PS3DE::G6DOF_JOINT_ANGULAR_MOTOR_TARGET_VELOCITY: {
			return motor_speed[axis_ang];
		}
		case PS3DE::G6DOF_JOINT_ANGULAR_SPRING_STIFFNESS: { // JoltPhysicsSystem3D::G6DOF_JOINT_ANGULAR_SPRING_STIFFNESS
			return spring_stiffness[axis_ang];
		}
		case PS3DE::G6DOF_JOINT_ANGULAR_SPRING_DAMPING: { // JoltPhysicsSystem3D::G6DOF_JOINT_ANGULAR_SPRING_DAMPING
			return spring_damping[axis_ang];
		}
		case PS3DE::G6DOF_JOINT_ANGULAR_SPRING_EQUILIBRIUM_POINT: { // JoltPhysicsSystem3D::G6DOF_JOINT_ANGULAR_SPRING_EQUILIBRIUM_POINT
			return spring_equilibrium[axis_ang];
		}
		case PS3DE::G6DOF_JOINT_ANGULAR_DRIVE_TORQUE_LIMIT: {
			return drive_limit[axis_ang];
		}
		default: {
			RETURN_VALUE_AFTER_ERROR_MSG(0.0, vformat("Unhandled parameter: '%d'. This should not happen. Please report this.", in_param));
		}
	}
}

void JoltGeneric6DOFJoint3D::set_param(Axis in_axis, Param in_param, double in_value) {
	const int axis_lin = AXES_LINEAR + (int)in_axis;
	const int axis_ang = AXES_ANGULAR + (int)in_axis;

	switch ((int)in_param) {
		case PS3DE::G6DOF_JOINT_LINEAR_LOWER_LIMIT: {
			limit_lower[axis_lin] = in_value;
			_limits_changed();
		} break;
		case PS3DE::G6DOF_JOINT_LINEAR_UPPER_LIMIT: {
			limit_upper[axis_lin] = in_value;
			_limits_changed();
		} break;
		case PS3DE::G6DOF_JOINT_LINEAR_LIMIT_SOFTNESS: {
			if (!Math::is_equal_approx(in_value, G6DOF_DEFAULT_LINEAR_LIMIT_SOFTNESS)) {
				PRINT_WARNING(vformat("6DOF joint linear limit softness is not supported when using Jolt Physics. Any such value will be ignored. This joint connects %s.", _bodies_to_string()));
			}
		} break;
		case PS3DE::G6DOF_JOINT_LINEAR_RESTITUTION: {
			if (!Math::is_equal_approx(in_value, G6DOF_DEFAULT_LINEAR_RESTITUTION)) {
				PRINT_WARNING(vformat("6DOF joint linear restitution is not supported when using Jolt Physics. Any such value will be ignored. This joint connects %s.", _bodies_to_string()));
			}
		} break;
		case PS3DE::G6DOF_JOINT_LINEAR_DAMPING: {
			if (!Math::is_equal_approx(in_value, G6DOF_DEFAULT_LINEAR_DAMPING)) {
				PRINT_WARNING(vformat("6DOF joint linear damping is not supported when using Jolt Physics. Any such value will be ignored. This joint connects %s.", _bodies_to_string()));
			}
		} break;
		case PS3DE::G6DOF_JOINT_LINEAR_MOTOR_TARGET_VELOCITY: {
			motor_speed[axis_lin] = in_value;
			_motor_speed_changed(axis_lin);
		} break;
		case PS3DE::G6DOF_JOINT_LINEAR_SPRING_STIFFNESS: { // JoltPhysicsSystem3D::G6DOF_JOINT_LINEAR_SPRING_STIFFNESS
			spring_stiffness[axis_lin] = in_value;
			_spring_parameters_changed(axis_lin);
		} break;
		case PS3DE::G6DOF_JOINT_LINEAR_SPRING_DAMPING: { // JoltPhysicsSystem3D::G6DOF_JOINT_LINEAR_SPRING_DAMPING
			spring_damping[axis_lin] = in_value;
			_spring_parameters_changed(axis_lin);
		} break;
		case PS3DE::G6DOF_JOINT_LINEAR_SPRING_EQUILIBRIUM_POINT: { // JoltPhysicsSystem3D::G6DOF_JOINT_LINEAR_SPRING_EQUILIBRIUM_POINT
			spring_equilibrium[axis_lin] = in_value;
			_spring_equilibrium_changed(axis_lin);
		} break;
		case PS3DE::G6DOF_JOINT_LINEAR_DRIVE_FORCE_LIMIT: {
			drive_limit[axis_lin] = in_value;
			_drive_limit_changed(axis_lin);
		} break;
		case PS3DE::G6DOF_JOINT_ANGULAR_LOWER_LIMIT: {
			limit_lower[axis_ang] = in_value;
			_limits_changed();
		} break;
		case PS3DE::G6DOF_JOINT_ANGULAR_UPPER_LIMIT: {
			limit_upper[axis_ang] = in_value;
			_limits_changed();
		} break;
		case PS3DE::G6DOF_JOINT_ANGULAR_LIMIT_SOFTNESS: {
			if (!Math::is_equal_approx(in_value, G6DOF_DEFAULT_ANGULAR_LIMIT_SOFTNESS)) {
				PRINT_WARNING(vformat("6DOF joint angular limit softness is not supported when using Jolt Physics. Any such value will be ignored. This joint connects %s.", _bodies_to_string()));
			}
		} break;
		case PS3DE::G6DOF_JOINT_ANGULAR_DAMPING: {
			if (!Math::is_equal_approx(in_value, G6DOF_DEFAULT_ANGULAR_DAMPING)) {
				PRINT_WARNING(vformat("6DOF joint angular damping is not supported when using Jolt Physics. Any such value will be ignored. This joint connects %s.", _bodies_to_string()));
			}
		} break;
		case PS3DE::G6DOF_JOINT_ANGULAR_RESTITUTION: {
			if (!Math::is_equal_approx(in_value, G6DOF_DEFAULT_ANGULAR_RESTITUTION)) {
				PRINT_WARNING(vformat("6DOF joint angular restitution is not supported when using Jolt Physics. Any such value will be ignored. This joint connects %s.", _bodies_to_string()));
			}
		} break;
		case PS3DE::G6DOF_JOINT_ANGULAR_FORCE_LIMIT: {
			if (!Math::is_equal_approx(in_value, G6DOF_DEFAULT_ANGULAR_FORCE_LIMIT)) {
				PRINT_WARNING(vformat("6DOF joint angular force limit is not supported when using Jolt Physics. Any such value will be ignored. This joint connects %s.", _bodies_to_string()));
			}
		} break;
		case PS3DE::G6DOF_JOINT_ANGULAR_ERP: {
			if (!Math::is_equal_approx(in_value, G6DOF_DEFAULT_ANGULAR_ERP)) {
				PRINT_WARNING(vformat("6DOF joint angular ERP is not supported when using Jolt Physics. Any such value will be ignored. This joint connects %s.", _bodies_to_string()));
			}
		} break;
		case PS3DE::G6DOF_JOINT_ANGULAR_MOTOR_TARGET_VELOCITY: {
			motor_speed[axis_ang] = in_value;
			_motor_speed_changed(axis_ang);
		} break;
		case PS3DE::G6DOF_JOINT_ANGULAR_SPRING_STIFFNESS: { // JoltPhysicsSystem3D::G6DOF_JOINT_ANGULAR_SPRING_STIFFNESS
			spring_stiffness[axis_ang] = in_value;
			_spring_parameters_changed(axis_ang);
		} break;
		case PS3DE::G6DOF_JOINT_ANGULAR_SPRING_DAMPING: { // JoltPhysicsSystem3D::G6DOF_JOINT_ANGULAR_SPRING_DAMPING
			spring_damping[axis_ang] = in_value;
			_spring_parameters_changed(axis_ang);
		} break;
		case PS3DE::G6DOF_JOINT_ANGULAR_SPRING_EQUILIBRIUM_POINT: { // JoltPhysicsSystem3D::G6DOF_JOINT_ANGULAR_SPRING_EQUILIBRIUM_POINT
			spring_equilibrium[axis_ang] = in_value;
			has_angular_target_rotation = false;
			_spring_equilibrium_changed(axis_ang);
		} break;
		case PS3DE::G6DOF_JOINT_ANGULAR_DRIVE_TORQUE_LIMIT: {
			drive_limit[axis_ang] = in_value;
			_drive_limit_changed(axis_ang);
		} break;
		default: {
			RETURN_AFTER_ERROR_MSG(vformat("Unhandled parameter: '%d'. This should not happen. Please report this.", in_param));
		} break;
	}
}

bool JoltGeneric6DOFJoint3D::get_flag(Axis in_axis, Flag p_flag) const {
	const int axis_lin = AXES_LINEAR + (int)in_axis;
	const int axis_ang = AXES_ANGULAR + (int)in_axis;

	switch ((int)p_flag) {
		case PS3DE::G6DOF_JOINT_FLAG_ENABLE_LINEAR_LIMIT: {
			return limit_enabled[axis_lin];
		}
		case PS3DE::G6DOF_JOINT_FLAG_ENABLE_ANGULAR_LIMIT: {
			return limit_enabled[axis_ang];
		}
		case PS3DE::G6DOF_JOINT_FLAG_ENABLE_ANGULAR_SPRING: { // JoltPhysicsSystem3D::G6DOF_JOINT_FLAG_ENABLE_ANGULAR_SPRING
			return spring_enabled[axis_ang];
		}
		case PS3DE::G6DOF_JOINT_FLAG_ENABLE_LINEAR_SPRING: { // JoltPhysicsSystem3D::G6DOF_JOINT_FLAG_ENABLE_LINEAR_SPRING
			return spring_enabled[axis_lin];
		}
		case PS3DE::G6DOF_JOINT_FLAG_ENABLE_ANGULAR_MOTOR: {
			return motor_enabled[axis_ang];
		}
		case PS3DE::G6DOF_JOINT_FLAG_ENABLE_LINEAR_MOTOR: {
			return motor_enabled[axis_lin];
		}
		default: {
			RETURN_VALUE_AFTER_ERROR_MSG(false, vformat("Unhandled flag: '%d'. This should not happen. Please report this.", p_flag));
		}
	}
}

void JoltGeneric6DOFJoint3D::set_flag(Axis in_axis, Flag p_flag, bool in_enabled) {
	const int axis_lin = AXES_LINEAR + (int)in_axis;
	const int axis_ang = AXES_ANGULAR + (int)in_axis;

	switch ((int)p_flag) {
		case PS3DE::G6DOF_JOINT_FLAG_ENABLE_LINEAR_LIMIT: {
			limit_enabled[axis_lin] = in_enabled;
			_limits_changed();
		} break;
		case PS3DE::G6DOF_JOINT_FLAG_ENABLE_ANGULAR_LIMIT: {
			limit_enabled[axis_ang] = in_enabled;
			_limits_changed();
		} break;
		case PS3DE::G6DOF_JOINT_FLAG_ENABLE_ANGULAR_SPRING: { // JoltPhysicsSystem3D::G6DOF_JOINT_FLAG_ENABLE_ANGULAR_SPRING
			spring_enabled[axis_ang] = in_enabled;
			_spring_state_changed(axis_ang);
		} break;
		case PS3DE::G6DOF_JOINT_FLAG_ENABLE_LINEAR_SPRING: { // JoltPhysicsSystem3D::G6DOF_JOINT_FLAG_ENABLE_LINEAR_SPRING
			spring_enabled[axis_lin] = in_enabled;
			_spring_state_changed(axis_lin);
		} break;
		case PS3DE::G6DOF_JOINT_FLAG_ENABLE_ANGULAR_MOTOR: {
			motor_enabled[axis_ang] = in_enabled;
			_motor_state_changed(axis_ang);
		} break;
		case PS3DE::G6DOF_JOINT_FLAG_ENABLE_LINEAR_MOTOR: {
			motor_enabled[axis_lin] = in_enabled;
			_motor_state_changed(axis_lin);
		} break;
		default: {
			RETURN_AFTER_ERROR_MSG(vformat("Unhandled flag: '%d'. This should not happen. Please report this.", p_flag));
		} break;
	}
}

void JoltGeneric6DOFJoint3D::set_angular_target_rotation(const Quaternion &in_target_rotation) {
	RETURN_IF_MSG(!in_target_rotation.is_finite() || in_target_rotation.length_squared() <= CMP_EPSILON, "Angular target rotation must be a finite, non-zero quaternion.");

	angular_target_rotation = in_target_rotation.normalized();
	has_angular_target_rotation = true;
	_update_angular_target_rotation();
	_wake_up_bodies();
}

Quaternion JoltGeneric6DOFJoint3D::get_angular_target_rotation() const {
	if (has_angular_target_rotation) {
		return angular_target_rotation;
	}

	const JPH::SixDOFConstraint *constraint = static_cast<const JPH::SixDOFConstraint *>(jolt_ref.GetPtr());
	if (unlikely(constraint == nullptr)) {
		return Quaternion();
	}

	const Basis target_orientation_cs = Basis::from_euler(
			Vector3(static_cast<real_t>(-spring_equilibrium[AXIS_ANGULAR_X]),
					static_cast<real_t>(-spring_equilibrium[AXIS_ANGULAR_Y]),
					static_cast<real_t>(-spring_equilibrium[AXIS_ANGULAR_Z])),
			EulerOrder::ZYX);
	const Basis constraint_to_body_1 = to_orblit(constraint->GetConstraintToBody1Matrix()).basis;
	const Basis constraint_to_body_2 = to_orblit(constraint->GetConstraintToBody2Matrix()).basis;

	return (constraint_to_body_1 * target_orientation_cs * constraint_to_body_2.inverse()).get_quaternion();
}

double JoltGeneric6DOFJoint3D::get_jolt_param(Axis in_axis, JoltParam in_param) const {
	const int axis_lin = AXES_LINEAR + (int)in_axis;
	const int axis_ang = AXES_ANGULAR + (int)in_axis;

	switch ((int)in_param) {
		case JoltPhysicsSystem3D::G6DOF_JOINT_LINEAR_SPRING_FREQUENCY: {
			return spring_frequency[axis_lin];
		}
		case JoltPhysicsSystem3D::G6DOF_JOINT_LINEAR_LIMIT_SPRING_FREQUENCY: {
			return limit_spring_frequency[axis_lin];
		}
		case JoltPhysicsSystem3D::G6DOF_JOINT_LINEAR_LIMIT_SPRING_DAMPING: {
			return limit_spring_damping[axis_lin];
		}
		case JoltPhysicsSystem3D::G6DOF_JOINT_ANGULAR_SPRING_FREQUENCY: {
			return spring_frequency[axis_ang];
		}
		default: {
			RETURN_VALUE_AFTER_ERROR_MSG(0.0, vformat("Unhandled parameter: '%d'. This should not happen. Please report this.", in_param));
		}
	}
}

void JoltGeneric6DOFJoint3D::set_jolt_param(Axis in_axis, JoltParam in_param, double in_value) {
	const int axis_lin = AXES_LINEAR + (int)in_axis;
	const int axis_ang = AXES_ANGULAR + (int)in_axis;

	switch ((int)in_param) {
		case JoltPhysicsSystem3D::G6DOF_JOINT_LINEAR_SPRING_FREQUENCY: {
			spring_frequency[axis_lin] = in_value;
			_spring_parameters_changed(axis_lin);
		} break;
		case JoltPhysicsSystem3D::G6DOF_JOINT_LINEAR_LIMIT_SPRING_FREQUENCY: {
			limit_spring_frequency[axis_lin] = in_value;
			_limit_spring_parameters_changed(axis_lin);
		} break;
		case JoltPhysicsSystem3D::G6DOF_JOINT_LINEAR_LIMIT_SPRING_DAMPING: {
			limit_spring_damping[axis_lin] = in_value;
			_limit_spring_parameters_changed(axis_lin);
		} break;
		case JoltPhysicsSystem3D::G6DOF_JOINT_ANGULAR_SPRING_FREQUENCY: {
			spring_frequency[axis_ang] = in_value;
			_spring_parameters_changed(axis_ang);
		} break;
		default: {
			RETURN_AFTER_ERROR_MSG(vformat("Unhandled parameter: '%d'. This should not happen. Please report this.", in_param));
		} break;
	}
}

bool JoltGeneric6DOFJoint3D::get_jolt_flag(Axis in_axis, JoltFlag p_flag) const {
	const int axis_lin = AXES_LINEAR + (int)in_axis;
	const int axis_ang = AXES_ANGULAR + (int)in_axis;

	switch ((int)p_flag) {
		case JoltPhysicsSystem3D::G6DOF_JOINT_FLAG_ENABLE_LINEAR_LIMIT_SPRING: {
			return limit_spring_enabled[axis_lin];
		}
		case JoltPhysicsSystem3D::G6DOF_JOINT_FLAG_ENABLE_LINEAR_SPRING_FREQUENCY: {
			return spring_use_frequency[axis_lin];
		}
		case JoltPhysicsSystem3D::G6DOF_JOINT_FLAG_ENABLE_ANGULAR_SPRING_FREQUENCY: {
			return spring_use_frequency[axis_ang];
		}
		default: {
			RETURN_VALUE_AFTER_ERROR_MSG(false, vformat("Unhandled flag: '%d'. This should not happen. Please report this.", p_flag));
		}
	}
}

void JoltGeneric6DOFJoint3D::set_jolt_flag(Axis in_axis, JoltFlag p_flag, bool in_enabled) {
	const int axis_lin = AXES_LINEAR + (int)in_axis;
	const int axis_ang = AXES_ANGULAR + (int)in_axis;

	switch ((int)p_flag) {
		case JoltPhysicsSystem3D::G6DOF_JOINT_FLAG_ENABLE_LINEAR_LIMIT_SPRING: {
			limit_spring_enabled[axis_lin] = in_enabled;
			_limit_spring_parameters_changed(axis_lin);
		} break;
		case JoltPhysicsSystem3D::G6DOF_JOINT_FLAG_ENABLE_LINEAR_SPRING_FREQUENCY: {
			spring_use_frequency[axis_lin] = in_enabled;
			_spring_parameters_changed(axis_lin);
		} break;
		case JoltPhysicsSystem3D::G6DOF_JOINT_FLAG_ENABLE_ANGULAR_SPRING_FREQUENCY: {
			spring_use_frequency[axis_ang] = in_enabled;
			_spring_parameters_changed(axis_ang);
		} break;
		default: {
			RETURN_AFTER_ERROR_MSG(vformat("Unhandled flag: '%d'. This should not happen. Please report this.", p_flag));
		} break;
	}
}

float JoltGeneric6DOFJoint3D::get_applied_force() const {
	JPH::SixDOFConstraint *constraint = static_cast<JPH::SixDOFConstraint *>(jolt_ref.GetPtr());
	RETURN_VALUE_IF_NULL(constraint, 0.0f);

	JoltSpace3D *space = get_space();
	RETURN_VALUE_IF_NULL(space, 0.0f);

	const float last_step = space->get_last_step();
	if (unlikely(last_step == 0.0f)) {
		return 0.0f;
	}

	const JPH::Vec3 total_lambda = constraint->GetTotalLambdaPosition() + constraint->GetTotalLambdaMotorTranslation();

	return total_lambda.Length() / last_step;
}

float JoltGeneric6DOFJoint3D::get_applied_torque() const {
	JPH::SixDOFConstraint *constraint = static_cast<JPH::SixDOFConstraint *>(jolt_ref.GetPtr());
	RETURN_VALUE_IF_NULL(constraint, 0.0f);

	JoltSpace3D *space = get_space();
	RETURN_VALUE_IF_NULL(space, 0.0f);

	const float last_step = space->get_last_step();
	if (unlikely(last_step == 0.0f)) {
		return 0.0f;
	}

	const JPH::Vec3 total_lambda = constraint->GetTotalLambdaRotation() + constraint->GetTotalLambdaMotorRotation();

	return total_lambda.Length() / last_step;
}

void JoltGeneric6DOFJoint3D::rebuild() {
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

	jolt_ref = _build_6dof(jolt_body_a, jolt_body_b, shifted_ref_a, shifted_ref_b);

	space->add_joint(this);

	_update_joint();

	_update_limit_spring_parameters(AXIS_LINEAR_X);
	_update_limit_spring_parameters(AXIS_LINEAR_Y);
	_update_limit_spring_parameters(AXIS_LINEAR_Z);

	for (int axis = 0; axis < AXIS_COUNT; ++axis) {
		_update_motor_state(axis);
		_update_motor_velocity(axis);
		_update_drive_limit(axis);
		_update_spring_parameters(axis);
		_update_spring_equilibrium(axis);
	}

	_update_angular_target_rotation();
}
