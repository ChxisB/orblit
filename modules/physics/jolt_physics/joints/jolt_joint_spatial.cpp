/**************************************************************************/
/*  jolt_joint_spatial.cpp                                                     */

#include "jolt_joint_spatial.h"

#include "../jolt_physics_system_spatial.h"
#include "../jolt_project_settings.h"
#include "../misc/jolt_type_conversions.h"
#include "../objects/jolt_body_spatial.h"
#include "../spaces/jolt_space_spatial.h"

void JoltJoint3D::_shift_reference_frames(const Vector3 &in_linear_shift, const Vector3 &in_angular_shift, Transform3D &out_shifted_ref_a, Transform3D &out_shifted_ref_b) {
	Vector3 origin_a = local_ref_a.origin;
	Vector3 origin_b = local_ref_b.origin;

	if (body_a != nullptr) {
		origin_a *= body_a->get_scale();
		origin_a -= to_orblit(body_a->get_jolt_shape()->GetCenterOfMass());
	}

	if (body_b != nullptr) {
		origin_b *= body_b->get_scale();
		origin_b -= to_orblit(body_b->get_jolt_shape()->GetCenterOfMass());
	}

	const Basis &basis_a = local_ref_a.basis;
	const Basis &basis_b = local_ref_b.basis;

	const Basis shifted_basis_a = basis_a * Basis::from_euler(in_angular_shift, EulerOrder::ZYX);
	const Vector3 shifted_origin_a = origin_a - basis_a.xform(in_linear_shift);

	out_shifted_ref_a = Transform3D(shifted_basis_a, shifted_origin_a);
	out_shifted_ref_b = Transform3D(basis_b, origin_b);
}

void JoltJoint3D::_wake_up_bodies() {
	if (body_a != nullptr) {
		body_a->wake_up();
	}

	if (body_b != nullptr) {
		body_b->wake_up();
	}
}

void JoltJoint3D::_update_enabled() {
	if (jolt_ref != nullptr) {
		jolt_ref->SetEnabled(enabled);
	}
}

void JoltJoint3D::_update_iterations() {
	if (jolt_ref != nullptr) {
		jolt_ref->SetNumVelocityStepsOverride((JPH::uint)velocity_iterations);
		jolt_ref->SetNumPositionStepsOverride((JPH::uint)position_iterations);
	}
}

void JoltJoint3D::_update_priority() {
	if (jolt_ref != nullptr) {
		jolt_ref->SetConstraintPriority((JPH::uint)solver_priority);
	}
}

void JoltJoint3D::_update_joint() {
	_update_enabled();
	_update_iterations();
	_update_priority();
}

void JoltJoint3D::_enabled_changed() {
	_update_enabled();
	_wake_up_bodies();
}

void JoltJoint3D::_iterations_changed() {
	_update_iterations();
	_wake_up_bodies();
}

String JoltJoint3D::_bodies_to_string() const {
	return vformat("'%s' and '%s'", body_a != nullptr ? body_a->to_string() : "<unknown>", body_b != nullptr ? body_b->to_string() : "<World>");
}

JoltJoint3D::JoltJoint3D(const JoltJoint3D &in_old_joint, JoltBody3D *in_body_a, JoltBody3D *in_body_b, const Transform3D &in_local_ref_a, const Transform3D &in_local_ref_b) :
		enabled(in_old_joint.enabled),
		collision_disabled(in_old_joint.collision_disabled),
		body_a(in_body_a),
		body_b(in_body_b),
		rid(in_old_joint.rid),
		local_ref_a(in_local_ref_a),
		local_ref_b(in_local_ref_b) {
	if (body_a != nullptr) {
		body_a->add_joint(this);
	}

	if (body_b != nullptr) {
		body_b->add_joint(this);
	}

	if (body_b == nullptr && JoltProjectSettings::joint_world_node == JOLT_JOINT_WORLD_NODE_A) {
		// The joint scene nodes will, when omitting one of the two body nodes, always pass in a
		// null `body_b` to indicate it being the "world node", regardless of which body node you
		// leave blank. So we need to correct for that if we wish to use the arguably more intuitive
		// alternative where `body_a` is the "world node" instead.

		SWAP(body_a, body_b);
		SWAP(local_ref_a, local_ref_b);
	}
}

JoltJoint3D::~JoltJoint3D() {
	if (body_a != nullptr) {
		body_a->remove_joint(this);
	}

	if (body_b != nullptr) {
		body_b->remove_joint(this);
	}

	destroy();
}

JoltSpace3D *JoltJoint3D::get_space() const {
	if (body_a != nullptr && body_b != nullptr) {
		JoltSpace3D *space_a = body_a->get_space();
		JoltSpace3D *space_b = body_b->get_space();

		if (space_a == nullptr || space_b == nullptr) {
			return nullptr;
		}

		RETURN_VALUE_IF_MSG(space_a != space_b, nullptr, vformat("Joint was found to connect bodies in different physics spaces. This joint will effectively be disabled. This joint connects %s.", _bodies_to_string()));

		return space_a;
	} else if (body_a != nullptr) {
		return body_a->get_space();
	} else if (body_b != nullptr) {
		return body_b->get_space();
	}

	return nullptr;
}

void JoltJoint3D::set_enabled(bool in_enabled) {
	if (enabled == in_enabled) {
		return;
	}

	enabled = in_enabled;

	_enabled_changed();
}

void JoltJoint3D::set_solver_priority(int in_priority) {
	in_priority = MAX(0, in_priority);

	if (solver_priority == in_priority) {
		return;
	}

	solver_priority = in_priority;

	_update_priority();
}

void JoltJoint3D::set_solver_velocity_iterations(int in_iterations) {
	if (velocity_iterations == in_iterations) {
		return;
	}

	velocity_iterations = in_iterations;

	_iterations_changed();
}

void JoltJoint3D::set_solver_position_iterations(int in_iterations) {
	if (position_iterations == in_iterations) {
		return;
	}

	position_iterations = in_iterations;

	_iterations_changed();
}

void JoltJoint3D::set_collision_disabled(bool in_disabled) {
	collision_disabled = in_disabled;

	if (body_a == nullptr || body_b == nullptr) {
		return;
	}

	JoltPhysicsSystem3D *physics_system = JoltPhysicsSystem3D::get_singleton();

	if (collision_disabled) {
		physics_system->body_add_collision_exception(body_a->get_rid(), body_b->get_rid());
		physics_system->body_add_collision_exception(body_b->get_rid(), body_a->get_rid());
	} else {
		physics_system->body_remove_collision_exception(body_a->get_rid(), body_b->get_rid());
		physics_system->body_remove_collision_exception(body_b->get_rid(), body_a->get_rid());
	}
}

void JoltJoint3D::destroy() {
	if (jolt_ref == nullptr) {
		return;
	}

	JoltSpace3D *space = get_space();

	if (space != nullptr) {
		space->remove_joint(this);
	}

	jolt_ref = nullptr;
}
