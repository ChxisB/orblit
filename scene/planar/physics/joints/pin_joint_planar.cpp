/**************************************************************************/
/*  pin_joint_planar.cpp                                                      */

#include "pin_joint_planar.h"

#include "core/config/engine.h"
#include "core/object/class_registry.h"
#include "scene/planar/physics/physics_body_planar.h"
#include "systems/physics_planar/physics_system_planar.h"

void PinJoint2D::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_DRAW: {
			if (!is_inside_stage()) {
				break;
			}

			if (!Engine::get_singleton()->is_editor_hint() && !PhysicsSystem2D::get_singleton()->debug_is_enabled()) {
				break;
			}

			draw_line(Point2(-10, 0), Point2(+10, 0), Color(0.7, 0.6, 0.0, 0.5), 3);
			draw_line(Point2(0, -10), Point2(0, +10), Color(0.7, 0.6, 0.0, 0.5), 3);
		} break;
	}
}

void PinJoint2D::_configure_joint(RID in_joint, PhysicsBody2D *body_a, PhysicsBody2D *body_b) {
	PhysicsSystem2D::get_singleton()->joint_make_pin(in_joint, get_global_position(), body_a->get_rid(), body_b ? body_b->get_rid() : RID());
	PhysicsSystem2D::get_singleton()->pin_joint_set_param(in_joint, PS2DE::PIN_JOINT_SOFTNESS, softness);
	PhysicsSystem2D::get_singleton()->pin_joint_set_param(in_joint, PS2DE::PIN_JOINT_LIMIT_UPPER, angular_limit_upper);
	PhysicsSystem2D::get_singleton()->pin_joint_set_param(in_joint, PS2DE::PIN_JOINT_LIMIT_LOWER, angular_limit_lower);
	PhysicsSystem2D::get_singleton()->pin_joint_set_param(in_joint, PS2DE::PIN_JOINT_MOTOR_TARGET_VELOCITY, motor_target_velocity);
	PhysicsSystem2D::get_singleton()->pin_joint_set_flag(in_joint, PS2DE::PIN_JOINT_FLAG_MOTOR_ENABLED, motor_enabled);
	PhysicsSystem2D::get_singleton()->pin_joint_set_flag(in_joint, PS2DE::PIN_JOINT_FLAG_ANGULAR_LIMIT_ENABLED, angular_limit_enabled);
}

void PinJoint2D::set_softness(real_t in_softness) {
	if (softness == in_softness) {
		return;
	}
	softness = in_softness;
	queue_redraw();
	if (is_configured()) {
		PhysicsSystem2D::get_singleton()->pin_joint_set_param(get_rid(), PS2DE::PIN_JOINT_SOFTNESS, in_softness);
	}
}

real_t PinJoint2D::get_softness() const {
	return softness;
}

void PinJoint2D::set_angular_limit_lower(real_t in_angular_limit_lower) {
	if (angular_limit_lower == in_angular_limit_lower) {
		return;
	}
	angular_limit_lower = in_angular_limit_lower;
	queue_redraw();
	if (is_configured()) {
		PhysicsSystem2D::get_singleton()->pin_joint_set_param(get_rid(), PS2DE::PIN_JOINT_LIMIT_LOWER, in_angular_limit_lower);
	}
}

real_t PinJoint2D::get_angular_limit_lower() const {
	return angular_limit_lower;
}

void PinJoint2D::set_angular_limit_upper(real_t in_angular_limit_upper) {
	if (angular_limit_upper == in_angular_limit_upper) {
		return;
	}
	angular_limit_upper = in_angular_limit_upper;
	queue_redraw();
	if (is_configured()) {
		PhysicsSystem2D::get_singleton()->pin_joint_set_param(get_rid(), PS2DE::PIN_JOINT_LIMIT_UPPER, in_angular_limit_upper);
	}
}

real_t PinJoint2D::get_angular_limit_upper() const {
	return angular_limit_upper;
}

void PinJoint2D::set_motor_target_velocity(real_t in_motor_target_velocity) {
	if (motor_target_velocity == in_motor_target_velocity) {
		return;
	}
	motor_target_velocity = in_motor_target_velocity;
	queue_redraw();
	if (is_configured()) {
		PhysicsSystem2D::get_singleton()->pin_joint_set_param(get_rid(), PS2DE::PIN_JOINT_MOTOR_TARGET_VELOCITY, motor_target_velocity);
	}
}

real_t PinJoint2D::get_motor_target_velocity() const {
	return motor_target_velocity;
}

void PinJoint2D::set_motor_enabled(bool in_motor_enabled) {
	if (motor_enabled == in_motor_enabled) {
		return;
	}
	motor_enabled = in_motor_enabled;
	queue_redraw();
	if (is_configured()) {
		PhysicsSystem2D::get_singleton()->pin_joint_set_flag(get_rid(), PS2DE::PIN_JOINT_FLAG_MOTOR_ENABLED, motor_enabled);
	}
}

bool PinJoint2D::is_motor_enabled() const {
	return motor_enabled;
}

void PinJoint2D::set_angular_limit_enabled(bool in_angular_limit_enabled) {
	if (angular_limit_enabled == in_angular_limit_enabled) {
		return;
	}
	angular_limit_enabled = in_angular_limit_enabled;
	queue_redraw();
	if (is_configured()) {
		PhysicsSystem2D::get_singleton()->pin_joint_set_flag(get_rid(), PS2DE::PIN_JOINT_FLAG_ANGULAR_LIMIT_ENABLED, angular_limit_enabled);
	}
}

bool PinJoint2D::is_angular_limit_enabled() const {
	return angular_limit_enabled;
}

void PinJoint2D::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_softness", "softness"), &PinJoint2D::set_softness);
	ClassRegistry::bind_method(D_METHOD("get_softness"), &PinJoint2D::get_softness);
	ClassRegistry::bind_method(D_METHOD("set_angular_limit_lower", "angular_limit_lower"), &PinJoint2D::set_angular_limit_lower);
	ClassRegistry::bind_method(D_METHOD("get_angular_limit_lower"), &PinJoint2D::get_angular_limit_lower);
	ClassRegistry::bind_method(D_METHOD("set_angular_limit_upper", "angular_limit_upper"), &PinJoint2D::set_angular_limit_upper);
	ClassRegistry::bind_method(D_METHOD("get_angular_limit_upper"), &PinJoint2D::get_angular_limit_upper);
	ClassRegistry::bind_method(D_METHOD("set_motor_target_velocity", "motor_target_velocity"), &PinJoint2D::set_motor_target_velocity);
	ClassRegistry::bind_method(D_METHOD("get_motor_target_velocity"), &PinJoint2D::get_motor_target_velocity);
	ClassRegistry::bind_method(D_METHOD("set_motor_enabled", "enabled"), &PinJoint2D::set_motor_enabled);
	ClassRegistry::bind_method(D_METHOD("is_motor_enabled"), &PinJoint2D::is_motor_enabled);
	ClassRegistry::bind_method(D_METHOD("set_angular_limit_enabled", "enabled"), &PinJoint2D::set_angular_limit_enabled);
	ClassRegistry::bind_method(D_METHOD("is_angular_limit_enabled"), &PinJoint2D::is_angular_limit_enabled);

	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "softness", PROPERTY_HINT_RANGE, "0.00,16,0.01,exp"), "set_softness", "get_softness");
	ADD_GROUP("Angular Limit", "angular_limit_");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "angular_limit_enabled", PROPERTY_HINT_GROUP_ENABLE), "set_angular_limit_enabled", "is_angular_limit_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "angular_limit_lower", PROPERTY_HINT_RANGE, "-180,180,0.1,radians_as_degrees"), "set_angular_limit_lower", "get_angular_limit_lower");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "angular_limit_upper", PROPERTY_HINT_RANGE, "-180,180,0.1,radians_as_degrees"), "set_angular_limit_upper", "get_angular_limit_upper");
	ADD_GROUP("Motor", "motor_");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "motor_enabled", PROPERTY_HINT_GROUP_ENABLE), "set_motor_enabled", "is_motor_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "motor_target_velocity", PROPERTY_HINT_RANGE, U"-200,200,0.01,or_greater,or_less,radians_as_degrees,suffix:\u00B0/s"), "set_motor_target_velocity", "get_motor_target_velocity");
}

PinJoint2D::PinJoint2D() {
}
