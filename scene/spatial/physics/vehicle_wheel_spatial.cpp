/**************************************************************************/
/*  vehicle_wheel_spatial.cpp                                             */

#include "core/object/class_registry.h"
#include "scene/spatial/physics/vehicle_body_spatial.h"

// The wheel's basis with its axle along p_right, turned by the steering and then spun.
static Basis wheel_basis(const Vector3 &p_up, const Vector3 &p_right, real_t p_steering, real_t p_spin) {
	Basis frame;
	frame.set_columns(p_right, p_up, p_up.cross(p_right).normalized());
	return Basis(p_up, p_steering) * Basis(p_right, p_spin) * frame;
}

void VehicleWheel3D::Interpolation::step(const Pose &p_pose) {
	current = p_pose;
	if (!started || snap_queued) {
		started = true;
		snap_queued = false;
		pump();
	}
}

void VehicleWheel3D::Interpolation::rotate(real_t p_delta) {
	angle += p_delta;
	angle_delta = p_delta;

	// Kept within half a turn either way so that float precision does not wear away.
	double wrapped = Math::fmod(angle + Math::PI, Math::TAU);
	if (wrapped < 0) {
		wrapped += Math::TAU;
	}
	angle = wrapped - Math::PI;
}

void VehicleWheel3D::Interpolation::pump() {
	previous = current;
	angle_delta = 0;
}

bool VehicleWheel3D::Interpolation::blend(real_t p_fraction, Transform3D &r_transform) const {
	if (!started) {
		return false;
	}

	const Vector3 up = previous.up.lerp(current.up, p_fraction).normalized();
	const Vector3 right = previous.right.lerp(current.right, p_fraction).normalized();
	const real_t turn = Math::lerp(previous.steering, current.steering, p_fraction);
	const real_t spin = Math::lerp(angle - angle_delta, angle, p_fraction);

	r_transform.set_basis(wheel_basis(up, right, turn, spin));
	r_transform.set_origin(previous.origin.lerp(current.origin, p_fraction));
	return true;
}

void VehicleWheel3D::_attach(VehicleBody3D *p_body) {
	mount_point = get_transform().origin;
	mount_down = -get_transform().basis.get_column(Vector3::AXIS_Y).normalized();
	mount_axle = get_transform().basis.get_column(Vector3::AXIS_X).normalized();
	p_body->wheels.push_back(this);
}

void VehicleWheel3D::set_engine_force(real_t p_force) {
	engine_force = p_force;
	VehicleBody3D *vehicle = Object::cast_to<VehicleBody3D>(get_parent());
	// A parked car falls asleep, and a sleeping body takes no wheel forces.
	if (p_force != 0 && vehicle) {
		vehicle->set_sleeping(false);
	}
}

void VehicleWheel3D::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ENTER_STAGE: {
			VehicleBody3D *vehicle = Object::cast_to<VehicleBody3D>(get_parent());
			if (vehicle) {
				_attach(vehicle);
			}
		} break;

		case NOTIFICATION_EXIT_STAGE: {
			VehicleBody3D *vehicle = Object::cast_to<VehicleBody3D>(get_parent());
			if (vehicle) {
				vehicle->wheels.erase(this);
			}
		} break;
	}
}

// Moves the wheel's ray with the chassis and forgets the last contact.
void VehicleWheel3D::_aim(const Transform3D &p_chassis) {
	contact.touching = false;
	contact.ray_start = p_chassis.xform(mount_point);
	contact.down = p_chassis.get_basis().xform(mount_down).normalized();
	contact.axle = p_chassis.get_basis().xform(mount_axle).normalized();
}

// Uses the suspension length of the previous step, so call it before casting the ray.
void VehicleWheel3D::_place(const Transform3D &p_chassis, bool p_interpolated) {
	_aim(p_chassis);

	const Vector3 up = -contact.down;
	const Vector3 origin = contact.ray_start + contact.down * contact.suspension_length;
	if (p_interpolated) {
		interpolation.step({ up, contact.axle, origin, steering });
	}

	world_transform.set_basis(wheel_basis(up, contact.axle, steering, spin_angle));
	world_transform.set_origin(origin);
}

// Spins the wheel at the speed the ground passes under it, and winds it down in the air.
void VehicleWheel3D::_roll(PhysicsDirectBodyState3D *p_state, bool p_interpolated) {
	const real_t step = p_state->get_step();

	if (contact.touching) {
		const Transform3D chassis = p_state->get_transform();
		const Vector3 velocity = p_state->get_linear_velocity() +
				p_state->get_angular_velocity().cross(contact.ray_start - chassis.origin);

		Vector3 forward = chassis.basis.get_column(Vector3::AXIS_Z);
		if (steers) {
			forward = Basis(Vector3(0, 1, 0), steering).xform(forward);
		}
		forward -= contact.normal * forward.dot(contact.normal);
		forward.normalize();

		spin_delta = (forward.dot(velocity) * step) / radius;
	}

	spin_angle += spin_delta;
	if (p_interpolated) {
		interpolation.rotate(spin_delta);
	}
	rpm = ((spin_delta / step) * 60) / Math::TAU;
	spin_delta *= real_t(0.99);
}

PackedStringArray VehicleWheel3D::get_configuration_warnings() const {
	PackedStringArray warnings = Entity3D::get_configuration_warnings();

	if (!Object::cast_to<VehicleBody3D>(get_parent())) {
		warnings.push_back(RTR("VehicleWheel3D serves to provide a wheel system to a VehicleBody3D. Please use it as a child of a VehicleBody3D."));
	}

	return warnings;
}

void VehicleWheel3D::set_radius(real_t p_radius) {
	radius = p_radius;
	update_gizmos();
}

void VehicleWheel3D::set_suspension_rest_length(real_t p_length) {
	rest_length = p_length;
	update_gizmos();
}

void VehicleWheel3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_radius", "length"), &VehicleWheel3D::set_radius);
	ClassRegistry::bind_method(D_METHOD("get_radius"), &VehicleWheel3D::get_radius);

	ClassRegistry::bind_method(D_METHOD("set_suspension_rest_length", "length"), &VehicleWheel3D::set_suspension_rest_length);
	ClassRegistry::bind_method(D_METHOD("get_suspension_rest_length"), &VehicleWheel3D::get_suspension_rest_length);

	ClassRegistry::bind_method(D_METHOD("set_suspension_travel", "length"), &VehicleWheel3D::set_suspension_travel);
	ClassRegistry::bind_method(D_METHOD("get_suspension_travel"), &VehicleWheel3D::get_suspension_travel);

	ClassRegistry::bind_method(D_METHOD("set_suspension_stiffness", "length"), &VehicleWheel3D::set_suspension_stiffness);
	ClassRegistry::bind_method(D_METHOD("get_suspension_stiffness"), &VehicleWheel3D::get_suspension_stiffness);

	ClassRegistry::bind_method(D_METHOD("set_suspension_max_force", "length"), &VehicleWheel3D::set_suspension_max_force);
	ClassRegistry::bind_method(D_METHOD("get_suspension_max_force"), &VehicleWheel3D::get_suspension_max_force);

	ClassRegistry::bind_method(D_METHOD("set_damping_compression", "length"), &VehicleWheel3D::set_damping_compression);
	ClassRegistry::bind_method(D_METHOD("get_damping_compression"), &VehicleWheel3D::get_damping_compression);

	ClassRegistry::bind_method(D_METHOD("set_damping_relaxation", "length"), &VehicleWheel3D::set_damping_relaxation);
	ClassRegistry::bind_method(D_METHOD("get_damping_relaxation"), &VehicleWheel3D::get_damping_relaxation);

	ClassRegistry::bind_method(D_METHOD("set_use_as_traction", "enable"), &VehicleWheel3D::set_use_as_traction);
	ClassRegistry::bind_method(D_METHOD("is_used_as_traction"), &VehicleWheel3D::is_used_as_traction);

	ClassRegistry::bind_method(D_METHOD("set_use_as_steering", "enable"), &VehicleWheel3D::set_use_as_steering);
	ClassRegistry::bind_method(D_METHOD("is_used_as_steering"), &VehicleWheel3D::is_used_as_steering);

	ClassRegistry::bind_method(D_METHOD("set_friction_slip", "length"), &VehicleWheel3D::set_friction_slip);
	ClassRegistry::bind_method(D_METHOD("get_friction_slip"), &VehicleWheel3D::get_friction_slip);

	ClassRegistry::bind_method(D_METHOD("is_in_contact"), &VehicleWheel3D::is_in_contact);
	ClassRegistry::bind_method(D_METHOD("get_contact_body"), &VehicleWheel3D::get_contact_body);
	ClassRegistry::bind_method(D_METHOD("get_contact_point"), &VehicleWheel3D::get_contact_point);
	ClassRegistry::bind_method(D_METHOD("get_contact_normal"), &VehicleWheel3D::get_contact_normal);

	ClassRegistry::bind_method(D_METHOD("set_roll_influence", "roll_influence"), &VehicleWheel3D::set_roll_influence);
	ClassRegistry::bind_method(D_METHOD("get_roll_influence"), &VehicleWheel3D::get_roll_influence);

	ClassRegistry::bind_method(D_METHOD("get_skidinfo"), &VehicleWheel3D::get_skidinfo);

	ClassRegistry::bind_method(D_METHOD("get_rpm"), &VehicleWheel3D::get_rpm);

	ClassRegistry::bind_method(D_METHOD("set_engine_force", "engine_force"), &VehicleWheel3D::set_engine_force);
	ClassRegistry::bind_method(D_METHOD("get_engine_force"), &VehicleWheel3D::get_engine_force);

	ClassRegistry::bind_method(D_METHOD("set_brake", "brake"), &VehicleWheel3D::set_brake);
	ClassRegistry::bind_method(D_METHOD("get_brake"), &VehicleWheel3D::get_brake);

	ClassRegistry::bind_method(D_METHOD("set_steering", "steering"), &VehicleWheel3D::set_steering);
	ClassRegistry::bind_method(D_METHOD("get_steering"), &VehicleWheel3D::get_steering);

	ADD_GROUP("Per-Wheel Motion", "");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "engine_force", PROPERTY_HINT_RANGE, U"-1024,1024,0.01,or_less,or_greater,suffix:kg\u22C5m/s\u00B2 (N)"), "set_engine_force", "get_engine_force");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "brake", PROPERTY_HINT_RANGE, U"-128,128,0.01,or_less,or_greater,suffix:kg\u22C5m/s\u00B2 (N)"), "set_brake", "get_brake");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "steering", PROPERTY_HINT_RANGE, "-180,180,0.01,radians_as_degrees"), "set_steering", "get_steering");
	ADD_GROUP("VehicleBody3D Motion", "");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "use_as_traction"), "set_use_as_traction", "is_used_as_traction");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "use_as_steering"), "set_use_as_steering", "is_used_as_steering");
	ADD_GROUP("Wheel", "wheel_");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "wheel_roll_influence"), "set_roll_influence", "get_roll_influence");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "wheel_radius", PROPERTY_HINT_NONE, "suffix:m"), "set_radius", "get_radius");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "wheel_rest_length", PROPERTY_HINT_NONE, "suffix:m"), "set_suspension_rest_length", "get_suspension_rest_length");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "wheel_friction_slip"), "set_friction_slip", "get_friction_slip");
	ADD_GROUP("Suspension", "suspension_");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "suspension_travel", PROPERTY_HINT_NONE, "suffix:m"), "set_suspension_travel", "get_suspension_travel");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "suspension_stiffness", PROPERTY_HINT_NONE, U"suffix:N/mm"), "set_suspension_stiffness", "get_suspension_stiffness");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "suspension_max_force", PROPERTY_HINT_NONE, U"suffix:kg\u22C5m/s\u00B2 (N)"), "set_suspension_max_force", "get_suspension_max_force");
	ADD_GROUP("Damping", "damping_");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "damping_compression", PROPERTY_HINT_NONE, U"suffix:N\u22C5s/mm"), "set_damping_compression", "get_damping_compression");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "damping_relaxation", PROPERTY_HINT_NONE, U"suffix:N\u22C5s/mm"), "set_damping_relaxation", "get_damping_relaxation");
}

VehicleWheel3D::VehicleWheel3D() {
	set_physics_interpolation_mode(PHYSICS_INTERPOLATION_MODE_OFF);
}
