/**************************************************************************/
/*  damped_spring_joint_planar.cpp                                            */

#include "damped_spring_joint_planar.h"

#include "core/config/engine.h"
#include "core/object/class_registry.h"
#include "scene/planar/physics/physics_body_planar.h"
#include "scene/stage/stage.h"
#include "systems/physics_planar/physics_system_planar.h"

void DampedSpringJoint2D::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_DRAW: {
			if (!is_inside_stage()) {
				break;
			}

			if (!Engine::get_singleton()->is_editor_hint() && !PhysicsSystem2D::get_singleton()->debug_is_enabled()) {
				break;
			}

			draw_line(Point2(-10, 0), Point2(+10, 0), Color(0.7, 0.6, 0.0, 0.5), 3);
			draw_line(Point2(-10, length), Point2(+10, length), Color(0.7, 0.6, 0.0, 0.5), 3);
			draw_line(Point2(0, 0), Point2(0, length), Color(0.7, 0.6, 0.0, 0.5), 3);
		} break;
	}
}

void DampedSpringJoint2D::_configure_joint(RID in_joint, PhysicsBody2D *body_a, PhysicsBody2D *body_b) {
	Transform2D gt = get_global_transform();
	Vector2 anchor_A = gt.get_origin();
	Vector2 anchor_B = gt.xform(Vector2(0, length));

	PhysicsSystem2D::get_singleton()->joint_make_damped_spring(in_joint, anchor_A, anchor_B, body_a->get_rid(), body_b->get_rid());
	if (rest_length) {
		PhysicsSystem2D::get_singleton()->damped_spring_joint_set_param(in_joint, PS2DE::DAMPED_SPRING_REST_LENGTH, rest_length);
	}
	PhysicsSystem2D::get_singleton()->damped_spring_joint_set_param(in_joint, PS2DE::DAMPED_SPRING_STIFFNESS, stiffness);
	PhysicsSystem2D::get_singleton()->damped_spring_joint_set_param(in_joint, PS2DE::DAMPED_SPRING_DAMPING, damping);
}

void DampedSpringJoint2D::set_length(real_t in_length_arg) {
	length = in_length_arg;
	queue_redraw();
}

real_t DampedSpringJoint2D::get_length() const {
	return length;
}

void DampedSpringJoint2D::set_rest_length(real_t in_rest_length) {
	rest_length = in_rest_length;
	queue_redraw();
	if (is_configured()) {
		PhysicsSystem2D::get_singleton()->damped_spring_joint_set_param(get_rid(), PS2DE::DAMPED_SPRING_REST_LENGTH, in_rest_length ? in_rest_length : length);
	}
}

real_t DampedSpringJoint2D::get_rest_length() const {
	return rest_length;
}

void DampedSpringJoint2D::set_stiffness(real_t in_stiffness) {
	stiffness = in_stiffness;
	queue_redraw();
	if (is_configured()) {
		PhysicsSystem2D::get_singleton()->damped_spring_joint_set_param(get_rid(), PS2DE::DAMPED_SPRING_STIFFNESS, in_stiffness);
	}
}

real_t DampedSpringJoint2D::get_stiffness() const {
	return stiffness;
}

void DampedSpringJoint2D::set_damping(real_t in_damping) {
	damping = in_damping;
	queue_redraw();
	if (is_configured()) {
		PhysicsSystem2D::get_singleton()->damped_spring_joint_set_param(get_rid(), PS2DE::DAMPED_SPRING_DAMPING, in_damping);
	}
}

real_t DampedSpringJoint2D::get_damping() const {
	return damping;
}

void DampedSpringJoint2D::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_length", "length"), &DampedSpringJoint2D::set_length);
	ClassRegistry::bind_method(D_METHOD("get_length"), &DampedSpringJoint2D::get_length);
	ClassRegistry::bind_method(D_METHOD("set_rest_length", "rest_length"), &DampedSpringJoint2D::set_rest_length);
	ClassRegistry::bind_method(D_METHOD("get_rest_length"), &DampedSpringJoint2D::get_rest_length);
	ClassRegistry::bind_method(D_METHOD("set_stiffness", "stiffness"), &DampedSpringJoint2D::set_stiffness);
	ClassRegistry::bind_method(D_METHOD("get_stiffness"), &DampedSpringJoint2D::get_stiffness);
	ClassRegistry::bind_method(D_METHOD("set_damping", "damping"), &DampedSpringJoint2D::set_damping);
	ClassRegistry::bind_method(D_METHOD("get_damping"), &DampedSpringJoint2D::get_damping);

	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "length", PROPERTY_HINT_RANGE, "1,65535,1,exp,suffix:px"), "set_length", "get_length");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "rest_length", PROPERTY_HINT_RANGE, "0,65535,1,exp,suffix:px"), "set_rest_length", "get_rest_length");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "stiffness", PROPERTY_HINT_RANGE, "0.1,64,0.1,exp"), "set_stiffness", "get_stiffness");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "damping", PROPERTY_HINT_RANGE, "0.01,16,0.01,exp"), "set_damping", "get_damping");
}

DampedSpringJoint2D::DampedSpringJoint2D() {
}
