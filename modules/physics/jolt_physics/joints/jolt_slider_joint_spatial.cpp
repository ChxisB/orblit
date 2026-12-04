/**************************************************************************/
/*  jolt_slider_joint_spatial.cpp                                              */

#include "jolt_slider_joint_spatial.h"

#include "../misc/jolt_type_conversions.h"
#include "../objects/jolt_body_spatial.h"
#include "../spaces/jolt_space_spatial.h"

#include <Jolt/Physics/Constraints/FixedConstraint.h>
#include <Jolt/Physics/Constraints/SliderConstraint.h>

namespace {

constexpr double SLIDER_DEFAULT_LINEAR_LIMIT_SOFTNESS = 1.0;
constexpr double SLIDER_DEFAULT_LINEAR_LIMIT_RESTITUTION = 0.7;
constexpr double SLIDER_DEFAULT_LINEAR_LIMIT_DAMPING = 1.0;

constexpr double SLIDER_DEFAULT_LINEAR_MOTION_SOFTNESS = 1.0;
constexpr double SLIDER_DEFAULT_LINEAR_MOTION_RESTITUTION = 0.7;
constexpr double SLIDER_DEFAULT_LINEAR_MOTION_DAMPING = 0.0;

constexpr double SLIDER_DEFAULT_LINEAR_ORTHO_SOFTNESS = 1.0;
constexpr double SLIDER_DEFAULT_LINEAR_ORTHO_RESTITUTION = 0.7;
constexpr double SLIDER_DEFAULT_LINEAR_ORTHO_DAMPING = 1.0;

constexpr double SLIDER_DEFAULT_ANGULAR_LIMIT_UPPER = 0.0;
constexpr double SLIDER_DEFAULT_ANGULAR_LIMIT_LOWER = 0.0;
constexpr double SLIDER_DEFAULT_ANGULAR_LIMIT_SOFTNESS = 1.0;
constexpr double SLIDER_DEFAULT_ANGULAR_LIMIT_RESTITUTION = 0.7;
constexpr double SLIDER_DEFAULT_ANGULAR_LIMIT_DAMPING = 0.0;

constexpr double SLIDER_DEFAULT_ANGULAR_MOTION_SOFTNESS = 1.0;
constexpr double SLIDER_DEFAULT_ANGULAR_MOTION_RESTITUTION = 0.7;
constexpr double SLIDER_DEFAULT_ANGULAR_MOTION_DAMPING = 1.0;

constexpr double SLIDER_DEFAULT_ANGULAR_ORTHO_SOFTNESS = 1.0;
constexpr double SLIDER_DEFAULT_ANGULAR_ORTHO_RESTITUTION = 0.7;
constexpr double SLIDER_DEFAULT_ANGULAR_ORTHO_DAMPING = 1.0;

} // namespace

JPH::Constraint *JoltSliderJoint3D::_build_slider(JPH::Body *in_jolt_body_a, JPH::Body *in_jolt_body_b, const Transform3D &in_shifted_ref_a, const Transform3D &in_shifted_ref_b, float in_limit) const {
	JPH::SliderConstraintSettings constraint_settings;

	constraint_settings.mSpace = JPH::EConstraintSpace::LocalToBodyCOM;
	constraint_settings.mAutoDetectPoint = false;
	constraint_settings.mPoint1 = to_jolt_r(in_shifted_ref_a.origin);
	constraint_settings.mSliderAxis1 = to_jolt(in_shifted_ref_a.basis.get_column(Vector3::AXIS_X));
	constraint_settings.mNormalAxis1 = to_jolt(in_shifted_ref_a.basis.get_column(Vector3::AXIS_Z));
	constraint_settings.mPoint2 = to_jolt_r(in_shifted_ref_b.origin);
	constraint_settings.mSliderAxis2 = to_jolt(in_shifted_ref_b.basis.get_column(Vector3::AXIS_X));
	constraint_settings.mNormalAxis2 = to_jolt(in_shifted_ref_b.basis.get_column(Vector3::AXIS_Z));
	constraint_settings.mLimitsMin = -in_limit;
	constraint_settings.mLimitsMax = in_limit;

	if (limit_spring_enabled) {
		constraint_settings.mLimitsSpringSettings.mFrequency = (float)limit_spring_frequency;
		constraint_settings.mLimitsSpringSettings.mDamping = (float)limit_spring_damping;
	}

	if (in_jolt_body_a == nullptr) {
		return constraint_settings.Create(JPH::Body::sFixedToWorld, *in_jolt_body_b);
	} else if (in_jolt_body_b == nullptr) {
		return constraint_settings.Create(*in_jolt_body_a, JPH::Body::sFixedToWorld);
	} else {
		return constraint_settings.Create(*in_jolt_body_a, *in_jolt_body_b);
	}
}

JPH::Constraint *JoltSliderJoint3D::_build_fixed(JPH::Body *in_jolt_body_a, JPH::Body *in_jolt_body_b, const Transform3D &in_shifted_ref_a, const Transform3D &in_shifted_ref_b) const {
	JPH::FixedConstraintSettings constraint_settings;

	constraint_settings.mSpace = JPH::EConstraintSpace::LocalToBodyCOM;
	constraint_settings.mAutoDetectPoint = false;
	constraint_settings.mPoint1 = to_jolt_r(in_shifted_ref_a.origin);
	constraint_settings.mAxisX1 = to_jolt(in_shifted_ref_a.basis.get_column(Vector3::AXIS_X));
	constraint_settings.mAxisY1 = to_jolt(in_shifted_ref_a.basis.get_column(Vector3::AXIS_Y));
	constraint_settings.mPoint2 = to_jolt_r(in_shifted_ref_b.origin);
	constraint_settings.mAxisX2 = to_jolt(in_shifted_ref_b.basis.get_column(Vector3::AXIS_X));
	constraint_settings.mAxisY2 = to_jolt(in_shifted_ref_b.basis.get_column(Vector3::AXIS_Y));

	if (in_jolt_body_a == nullptr) {
		return constraint_settings.Create(JPH::Body::sFixedToWorld, *in_jolt_body_b);
	} else if (in_jolt_body_b == nullptr) {
		return constraint_settings.Create(*in_jolt_body_a, JPH::Body::sFixedToWorld);
	} else {
		return constraint_settings.Create(*in_jolt_body_a, *in_jolt_body_b);
	}
}

void JoltSliderJoint3D::_update_motor_state() {
	if (unlikely(_is_fixed())) {
		return;
	}

	if (JPH::SliderConstraint *constraint = static_cast<JPH::SliderConstraint *>(jolt_ref.GetPtr())) {
		constraint->SetMotorState(motor_enabled ? JPH::EMotorState::Velocity : JPH::EMotorState::Off);
	}
}

void JoltSliderJoint3D::_update_motor_velocity() {
	if (unlikely(_is_fixed())) {
		return;
	}

	if (JPH::SliderConstraint *constraint = static_cast<JPH::SliderConstraint *>(jolt_ref.GetPtr())) {
		constraint->SetTargetVelocity((float)motor_target_speed);
	}
}

void JoltSliderJoint3D::_update_motor_limit() {
	if (unlikely(_is_fixed())) {
		return;
	}

	if (JPH::SliderConstraint *constraint = static_cast<JPH::SliderConstraint *>(jolt_ref.GetPtr())) {
		JPH::MotorSettings &motor_settings = constraint->GetMotorSettings();
		motor_settings.mMinForceLimit = (float)-motor_max_force;
		motor_settings.mMaxForceLimit = (float)motor_max_force;
	}
}

void JoltSliderJoint3D::_limits_changed() {
	rebuild();
	_wake_up_bodies();
}

void JoltSliderJoint3D::_limit_spring_changed() {
	rebuild();
	_wake_up_bodies();
}

void JoltSliderJoint3D::_motor_state_changed() {
	_update_motor_state();
	_wake_up_bodies();
}

void JoltSliderJoint3D::_motor_speed_changed() {
	_update_motor_velocity();
	_wake_up_bodies();
}

void JoltSliderJoint3D::_motor_limit_changed() {
	_update_motor_limit();
	_wake_up_bodies();
}

JoltSliderJoint3D::JoltSliderJoint3D(const JoltJoint3D &in_old_joint, JoltBody3D *in_body_a, JoltBody3D *in_body_b, const Transform3D &in_local_ref_a, const Transform3D &in_local_ref_b) :
		JoltJoint3D(in_old_joint, in_body_a, in_body_b, in_local_ref_a, in_local_ref_b) {
	rebuild();
}

double JoltSliderJoint3D::get_param(PS3DE::SliderJointParam in_param) const {
	switch (in_param) {
		case PS3DE::SLIDER_JOINT_LINEAR_LIMIT_UPPER: {
			return limit_upper;
		}
		case PS3DE::SLIDER_JOINT_LINEAR_LIMIT_LOWER: {
			return limit_lower;
		}
		case PS3DE::SLIDER_JOINT_LINEAR_LIMIT_SOFTNESS: {
			return SLIDER_DEFAULT_LINEAR_LIMIT_SOFTNESS;
		}
		case PS3DE::SLIDER_JOINT_LINEAR_LIMIT_RESTITUTION: {
			return SLIDER_DEFAULT_LINEAR_LIMIT_RESTITUTION;
		}
		case PS3DE::SLIDER_JOINT_LINEAR_LIMIT_DAMPING: {
			return SLIDER_DEFAULT_LINEAR_LIMIT_DAMPING;
		}
		case PS3DE::SLIDER_JOINT_LINEAR_MOTION_SOFTNESS: {
			return SLIDER_DEFAULT_LINEAR_MOTION_SOFTNESS;
		}
		case PS3DE::SLIDER_JOINT_LINEAR_MOTION_RESTITUTION: {
			return SLIDER_DEFAULT_LINEAR_MOTION_RESTITUTION;
		}
		case PS3DE::SLIDER_JOINT_LINEAR_MOTION_DAMPING: {
			return SLIDER_DEFAULT_LINEAR_MOTION_DAMPING;
		}
		case PS3DE::SLIDER_JOINT_LINEAR_ORTHOGONAL_SOFTNESS: {
			return SLIDER_DEFAULT_LINEAR_ORTHO_SOFTNESS;
		}
		case PS3DE::SLIDER_JOINT_LINEAR_ORTHOGONAL_RESTITUTION: {
			return SLIDER_DEFAULT_LINEAR_ORTHO_RESTITUTION;
		}
		case PS3DE::SLIDER_JOINT_LINEAR_ORTHOGONAL_DAMPING: {
			return SLIDER_DEFAULT_LINEAR_ORTHO_DAMPING;
		}
		case PS3DE::SLIDER_JOINT_ANGULAR_LIMIT_UPPER: {
			return SLIDER_DEFAULT_ANGULAR_LIMIT_UPPER;
		}
		case PS3DE::SLIDER_JOINT_ANGULAR_LIMIT_LOWER: {
			return SLIDER_DEFAULT_ANGULAR_LIMIT_LOWER;
		}
		case PS3DE::SLIDER_JOINT_ANGULAR_LIMIT_SOFTNESS: {
			return SLIDER_DEFAULT_ANGULAR_LIMIT_SOFTNESS;
		}
		case PS3DE::SLIDER_JOINT_ANGULAR_LIMIT_RESTITUTION: {
			return SLIDER_DEFAULT_ANGULAR_LIMIT_RESTITUTION;
		}
		case PS3DE::SLIDER_JOINT_ANGULAR_LIMIT_DAMPING: {
			return SLIDER_DEFAULT_ANGULAR_LIMIT_DAMPING;
		}
		case PS3DE::SLIDER_JOINT_ANGULAR_MOTION_SOFTNESS: {
			return SLIDER_DEFAULT_ANGULAR_MOTION_SOFTNESS;
		}
		case PS3DE::SLIDER_JOINT_ANGULAR_MOTION_RESTITUTION: {
			return SLIDER_DEFAULT_ANGULAR_MOTION_RESTITUTION;
		}
		case PS3DE::SLIDER_JOINT_ANGULAR_MOTION_DAMPING: {
			return SLIDER_DEFAULT_ANGULAR_MOTION_DAMPING;
		}
		case PS3DE::SLIDER_JOINT_ANGULAR_ORTHOGONAL_SOFTNESS: {
			return SLIDER_DEFAULT_ANGULAR_ORTHO_SOFTNESS;
		}
		case PS3DE::SLIDER_JOINT_ANGULAR_ORTHOGONAL_RESTITUTION: {
			return SLIDER_DEFAULT_ANGULAR_ORTHO_RESTITUTION;
		}
		case PS3DE::SLIDER_JOINT_ANGULAR_ORTHOGONAL_DAMPING: {
			return SLIDER_DEFAULT_ANGULAR_ORTHO_DAMPING;
		}
		default: {
			RETURN_VALUE_AFTER_ERROR_MSG(0.0, vformat("Unhandled slider joint parameter: '%d'. This should not happen. Please report this.", in_param));
		}
	}
}

void JoltSliderJoint3D::set_param(PS3DE::SliderJointParam in_param, double in_value) {
	switch (in_param) {
		case PS3DE::SLIDER_JOINT_LINEAR_LIMIT_UPPER: {
			limit_upper = in_value;
			_limits_changed();
		} break;
		case PS3DE::SLIDER_JOINT_LINEAR_LIMIT_LOWER: {
			limit_lower = in_value;
			_limits_changed();
		} break;
		case PS3DE::SLIDER_JOINT_LINEAR_LIMIT_SOFTNESS: {
			if (!Math::is_equal_approx(in_value, SLIDER_DEFAULT_LINEAR_LIMIT_SOFTNESS)) {
				PRINT_WARNING(vformat("Slider joint linear limit softness is not supported when using Jolt Physics. Any such value will be ignored. This joint connects %s.", _bodies_to_string()));
			}
		} break;
		case PS3DE::SLIDER_JOINT_LINEAR_LIMIT_RESTITUTION: {
			if (!Math::is_equal_approx(in_value, SLIDER_DEFAULT_LINEAR_LIMIT_RESTITUTION)) {
				PRINT_WARNING(vformat("Slider joint linear limit restitution is not supported when using Jolt Physics. Any such value will be ignored. This joint connects %s.", _bodies_to_string()));
			}
		} break;
		case PS3DE::SLIDER_JOINT_LINEAR_LIMIT_DAMPING: {
			if (!Math::is_equal_approx(in_value, SLIDER_DEFAULT_LINEAR_LIMIT_DAMPING)) {
				PRINT_WARNING(vformat("Slider joint linear limit damping is not supported when using Jolt Physics. Any such value will be ignored. This joint connects %s.", _bodies_to_string()));
			}
		} break;
		case PS3DE::SLIDER_JOINT_LINEAR_MOTION_SOFTNESS: {
			if (!Math::is_equal_approx(in_value, SLIDER_DEFAULT_LINEAR_MOTION_SOFTNESS)) {
				PRINT_WARNING(vformat("Slider joint linear motion softness is not supported when using Jolt Physics. Any such value will be ignored. This joint connects %s.", _bodies_to_string()));
			}
		} break;
		case PS3DE::SLIDER_JOINT_LINEAR_MOTION_RESTITUTION: {
			if (!Math::is_equal_approx(in_value, SLIDER_DEFAULT_LINEAR_MOTION_RESTITUTION)) {
				PRINT_WARNING(vformat("Slider joint linear motion restitution is not supported when using Jolt Physics. Any such value will be ignored. This joint connects %s.", _bodies_to_string()));
			}
		} break;
		case PS3DE::SLIDER_JOINT_LINEAR_MOTION_DAMPING: {
			if (!Math::is_equal_approx(in_value, SLIDER_DEFAULT_LINEAR_MOTION_DAMPING)) {
				PRINT_WARNING(vformat("Slider joint linear motion damping is not supported when using Jolt Physics. Any such value will be ignored. This joint connects %s.", _bodies_to_string()));
			}
		} break;
		case PS3DE::SLIDER_JOINT_LINEAR_ORTHOGONAL_SOFTNESS: {
			if (!Math::is_equal_approx(in_value, SLIDER_DEFAULT_LINEAR_ORTHO_SOFTNESS)) {
				PRINT_WARNING(vformat("Slider joint linear ortho softness is not supported when using Jolt Physics. Any such value will be ignored. This joint connects %s.", _bodies_to_string()));
			}
		} break;
		case PS3DE::SLIDER_JOINT_LINEAR_ORTHOGONAL_RESTITUTION: {
			if (!Math::is_equal_approx(in_value, SLIDER_DEFAULT_LINEAR_ORTHO_RESTITUTION)) {
				PRINT_WARNING(vformat("Slider joint linear ortho restitution is not supported when using Jolt Physics. Any such value will be ignored. This joint connects %s.", _bodies_to_string()));
			}
		} break;
		case PS3DE::SLIDER_JOINT_LINEAR_ORTHOGONAL_DAMPING: {
			if (!Math::is_equal_approx(in_value, SLIDER_DEFAULT_LINEAR_ORTHO_DAMPING)) {
				PRINT_WARNING(vformat("Slider joint linear ortho damping is not supported when using Jolt Physics. Any such value will be ignored. This joint connects %s.", _bodies_to_string()));
			}
		} break;
		case PS3DE::SLIDER_JOINT_ANGULAR_LIMIT_UPPER: {
			if (!Math::is_equal_approx(in_value, SLIDER_DEFAULT_ANGULAR_LIMIT_UPPER)) {
				PRINT_WARNING(vformat("Slider joint angular limits are not supported when using Jolt Physics. Any such value will be ignored. Try using Generic6DOFJoint3D instead. This joint connects %s.", _bodies_to_string()));
			}
		} break;
		case PS3DE::SLIDER_JOINT_ANGULAR_LIMIT_LOWER: {
			if (!Math::is_equal_approx(in_value, SLIDER_DEFAULT_ANGULAR_LIMIT_LOWER)) {
				PRINT_WARNING(vformat("Slider joint angular limits are not supported when using Jolt Physics. Any such value will be ignored. Try using Generic6DOFJoint3D instead. This joint connects %s.", _bodies_to_string()));
			}
		} break;
		case PS3DE::SLIDER_JOINT_ANGULAR_LIMIT_SOFTNESS: {
			if (!Math::is_equal_approx(in_value, SLIDER_DEFAULT_ANGULAR_LIMIT_SOFTNESS)) {
				PRINT_WARNING(vformat("Slider joint angular limit softness is not supported when using Jolt Physics. Any such value will be ignored. This joint connects %s.", _bodies_to_string()));
			}
		} break;
		case PS3DE::SLIDER_JOINT_ANGULAR_LIMIT_RESTITUTION: {
			if (!Math::is_equal_approx(in_value, SLIDER_DEFAULT_ANGULAR_LIMIT_RESTITUTION)) {
				PRINT_WARNING(vformat("Slider joint angular limit restitution is not supported when using Jolt Physics. Any such value will be ignored. This joint connects %s.", _bodies_to_string()));
			}
		} break;
		case PS3DE::SLIDER_JOINT_ANGULAR_LIMIT_DAMPING: {
			if (!Math::is_equal_approx(in_value, SLIDER_DEFAULT_ANGULAR_LIMIT_DAMPING)) {
				PRINT_WARNING(vformat("Slider joint angular limit damping is not supported when using Jolt Physics. Any such value will be ignored. This joint connects %s.", _bodies_to_string()));
			}
		} break;
		case PS3DE::SLIDER_JOINT_ANGULAR_MOTION_SOFTNESS: {
			if (!Math::is_equal_approx(in_value, SLIDER_DEFAULT_ANGULAR_MOTION_SOFTNESS)) {
				PRINT_WARNING(vformat("Slider joint angular motion softness is not supported when using Jolt Physics. Any such value will be ignored. This joint connects %s.", _bodies_to_string()));
			}
		} break;
		case PS3DE::SLIDER_JOINT_ANGULAR_MOTION_RESTITUTION: {
			if (!Math::is_equal_approx(in_value, SLIDER_DEFAULT_ANGULAR_MOTION_RESTITUTION)) {
				PRINT_WARNING(vformat("Slider joint angular motion restitution is not supported when using Jolt Physics. Any such value will be ignored. This joint connects %s.", _bodies_to_string()));
			}
		} break;
		case PS3DE::SLIDER_JOINT_ANGULAR_MOTION_DAMPING: {
			if (!Math::is_equal_approx(in_value, SLIDER_DEFAULT_ANGULAR_MOTION_DAMPING)) {
				PRINT_WARNING(vformat("Slider joint angular motion damping is not supported when using Jolt Physics. Any such value will be ignored. This joint connects %s.", _bodies_to_string()));
			}
		} break;
		case PS3DE::SLIDER_JOINT_ANGULAR_ORTHOGONAL_SOFTNESS: {
			if (!Math::is_equal_approx(in_value, SLIDER_DEFAULT_ANGULAR_ORTHO_SOFTNESS)) {
				PRINT_WARNING(vformat("Slider joint angular ortho softness is not supported when using Jolt Physics. Any such value will be ignored. This joint connects %s.", _bodies_to_string()));
			}
		} break;
		case PS3DE::SLIDER_JOINT_ANGULAR_ORTHOGONAL_RESTITUTION: {
			if (!Math::is_equal_approx(in_value, SLIDER_DEFAULT_ANGULAR_ORTHO_RESTITUTION)) {
				PRINT_WARNING(vformat("Slider joint angular ortho restitution is not supported when using Jolt Physics. Any such value will be ignored. This joint connects %s.", _bodies_to_string()));
			}
		} break;
		case PS3DE::SLIDER_JOINT_ANGULAR_ORTHOGONAL_DAMPING: {
			if (!Math::is_equal_approx(in_value, SLIDER_DEFAULT_ANGULAR_ORTHO_DAMPING)) {
				PRINT_WARNING(vformat("Slider joint angular ortho damping is not supported when using Jolt Physics. Any such value will be ignored. This joint connects %s.", _bodies_to_string()));
			}
		} break;
		default: {
			RETURN_AFTER_ERROR_MSG(vformat("Unhandled slider joint parameter: '%d'. This should not happen. Please report this.", in_param));
		} break;
	}
}

double JoltSliderJoint3D::get_jolt_param(JoltParameter in_param) const {
	switch (in_param) {
		case JoltPhysicsSystem3D::SLIDER_JOINT_LIMIT_SPRING_FREQUENCY: {
			return limit_spring_frequency;
		}
		case JoltPhysicsSystem3D::SLIDER_JOINT_LIMIT_SPRING_DAMPING: {
			return limit_spring_damping;
		}
		case JoltPhysicsSystem3D::SLIDER_JOINT_MOTOR_TARGET_VELOCITY: {
			return motor_target_speed;
		}
		case JoltPhysicsSystem3D::SLIDER_JOINT_MOTOR_MAX_FORCE: {
			return motor_max_force;
		}
		default: {
			RETURN_VALUE_AFTER_ERROR_MSG(0.0, vformat("Unhandled parameter: '%d'. This should not happen. Please report this.", in_param));
		}
	}
}

void JoltSliderJoint3D::set_jolt_param(JoltParameter in_param, double in_value) {
	switch (in_param) {
		case JoltPhysicsSystem3D::SLIDER_JOINT_LIMIT_SPRING_FREQUENCY: {
			limit_spring_frequency = in_value;
			_limit_spring_changed();
		} break;
		case JoltPhysicsSystem3D::SLIDER_JOINT_LIMIT_SPRING_DAMPING: {
			limit_spring_damping = in_value;
			_limit_spring_changed();
		} break;
		case JoltPhysicsSystem3D::SLIDER_JOINT_MOTOR_TARGET_VELOCITY: {
			motor_target_speed = in_value;
			_motor_speed_changed();
		} break;
		case JoltPhysicsSystem3D::SLIDER_JOINT_MOTOR_MAX_FORCE: {
			motor_max_force = in_value;
			_motor_limit_changed();
		} break;
		default: {
			RETURN_AFTER_ERROR_MSG(vformat("Unhandled parameter: '%d'. This should not happen. Please report this.", in_param));
		} break;
	}
}

bool JoltSliderJoint3D::get_jolt_flag(JoltFlag p_flag) const {
	switch (p_flag) {
		case JoltPhysicsSystem3D::SLIDER_JOINT_FLAG_USE_LIMIT: {
			return limits_enabled;
		}
		case JoltPhysicsSystem3D::SLIDER_JOINT_FLAG_USE_LIMIT_SPRING: {
			return limit_spring_enabled;
		}
		case JoltPhysicsSystem3D::SLIDER_JOINT_FLAG_ENABLE_MOTOR: {
			return motor_enabled;
		}
		default: {
			RETURN_VALUE_AFTER_ERROR_MSG(false, vformat("Unhandled flag: '%d'. This should not happen. Please report this.", p_flag));
		}
	}
}

void JoltSliderJoint3D::set_jolt_flag(JoltFlag p_flag, bool in_enabled) {
	switch (p_flag) {
		case JoltPhysicsSystem3D::SLIDER_JOINT_FLAG_USE_LIMIT: {
			limits_enabled = in_enabled;
			_limits_changed();
		} break;
		case JoltPhysicsSystem3D::SLIDER_JOINT_FLAG_USE_LIMIT_SPRING: {
			limit_spring_enabled = in_enabled;
			_limit_spring_changed();
		} break;
		case JoltPhysicsSystem3D::SLIDER_JOINT_FLAG_ENABLE_MOTOR: {
			motor_enabled = in_enabled;
			_motor_state_changed();
		} break;
		default: {
			RETURN_AFTER_ERROR_MSG(vformat("Unhandled flag: '%d'. This should not happen. Please report this.", p_flag));
		} break;
	}
}

float JoltSliderJoint3D::get_applied_force() const {
	RETURN_VALUE_IF_NULL(jolt_ref, 0.0f);

	JoltSpace3D *space = get_space();
	RETURN_VALUE_IF_NULL(space, 0.0f);

	const float last_step = space->get_last_step();
	if (unlikely(last_step == 0.0f)) {
		return 0.0f;
	}

	if (_is_fixed()) {
		JPH::FixedConstraint *constraint = static_cast<JPH::FixedConstraint *>(jolt_ref.GetPtr());
		return constraint->GetTotalLambdaPosition().Length() / last_step;
	} else {
		JPH::SliderConstraint *constraint = static_cast<JPH::SliderConstraint *>(jolt_ref.GetPtr());
		const JPH::Vec3 total_lambda = JPH::Vec3(constraint->GetTotalLambdaPosition()[0], constraint->GetTotalLambdaPosition()[1], constraint->GetTotalLambdaPositionLimits() + constraint->GetTotalLambdaMotor());
		return total_lambda.Length() / last_step;
	}
}

float JoltSliderJoint3D::get_applied_torque() const {
	RETURN_VALUE_IF_NULL(jolt_ref, 0.0f);

	JoltSpace3D *space = get_space();
	RETURN_VALUE_IF_NULL(space, 0.0f);

	const float last_step = space->get_last_step();
	if (unlikely(last_step == 0.0f)) {
		return 0.0f;
	}

	if (_is_fixed()) {
		JPH::FixedConstraint *constraint = static_cast<JPH::FixedConstraint *>(jolt_ref.GetPtr());
		return constraint->GetTotalLambdaRotation().Length() / last_step;
	} else {
		JPH::SliderConstraint *constraint = static_cast<JPH::SliderConstraint *>(jolt_ref.GetPtr());
		return constraint->GetTotalLambdaRotation().Length() / last_step;
	}
}

void JoltSliderJoint3D::rebuild() {
	destroy();

	JoltSpace3D *space = get_space();
	if (space == nullptr) {
		return;
	}

	JPH::Body *jolt_body_a = body_a != nullptr ? body_a->get_jolt_body() : nullptr;
	JPH::Body *jolt_body_b = body_b != nullptr ? body_b->get_jolt_body() : nullptr;
	RETURN_IF(jolt_body_a == nullptr && jolt_body_b == nullptr);

	float ref_shift = 0.0f;
	float limit = FLT_MAX;

	if (limits_enabled && limit_lower <= limit_upper) {
		const double limit_midpoint = (limit_lower + limit_upper) / 2.0f;

		ref_shift = float(-limit_midpoint);
		limit = float(limit_upper - limit_midpoint);
	}

	Transform3D shifted_ref_a;
	Transform3D shifted_ref_b;

	_shift_reference_frames(Vector3(ref_shift, 0.0f, 0.0f), Vector3(), shifted_ref_a, shifted_ref_b);

	if (_is_fixed()) {
		jolt_ref = _build_fixed(jolt_body_a, jolt_body_b, shifted_ref_a, shifted_ref_b);
	} else {
		jolt_ref = _build_slider(jolt_body_a, jolt_body_b, shifted_ref_a, shifted_ref_b, limit);
	}

	space->add_joint(this);

	_update_joint();

	_update_motor_state();
	_update_motor_velocity();
	_update_motor_limit();
}
