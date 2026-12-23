/**************************************************************************/
/*  vehicle_body_spatial_forces.cpp                                       */

#include "scene/spatial/physics/vehicle_body_spatial.h"

// Contacts flatter than this along the suspension push straight up instead of along the slope.
static constexpr real_t MIN_CONTACT_DOT = -0.1;
// The share of the sideways speed removed in one step.
static constexpr real_t SIDE_DAMPING = 0.2;
// How much the drive counts against the grip, next to the sideways impulse.
static constexpr real_t DRIVE_GRIP_WEIGHT = 0.5;

struct WheelFriction {
	Vector3 forward;
	Vector3 axle;
	real_t drive = 0;
	real_t side = 0;
};

// The velocity of the chassis at p_point, less that of the ground body there.
static Vector3 contact_velocity(PhysicsDirectBodyState3D *p_state, const PhysicsBody3D *p_ground, const Vector3 &p_point) {
	const Vector3 velocity = p_state->get_linear_velocity() + p_state->get_angular_velocity().cross(p_point - p_state->get_transform().origin);
	if (!p_ground) {
		return velocity;
	}
	const Vector3 ground_velocity = p_ground->get_linear_velocity() + p_ground->get_angular_velocity().cross(p_point - p_ground->get_global_transform().origin);
	return velocity - ground_velocity;
}

void VehicleBody3D::_cast_wheel(VehicleWheel3D &p_wheel, PhysicsDirectBodyState3D *p_state) {
	VehicleWheel3D::Contact &contact = p_wheel.contact;
	const real_t reach = p_wheel.rest_length + p_wheel.radius;

	// The ray starts a radius above the mount, so that a wheel already pushed into the ground still finds it.
	PS3DT::RayParameters ray;
	ray.from = contact.ray_start - contact.down * p_wheel.radius;
	ray.to = contact.ray_start + contact.down * reach;
	ray.exclude = exclude;
	ray.collision_mask = get_collision_mask();

	contact.ground = nullptr;
	PS3DT::RayResult hit;
	if (!p_state->get_space_state()->intersect_ray(ray, hit)) {
		contact.point = ray.to;
		contact.normal = -contact.down;
		contact.suspension_length = p_wheel.rest_length;
		p_wheel.suspension_velocity = 0;
		p_wheel.inverse_contact_dot = 1;
		return;
	}

	contact.touching = true;
	contact.normal = hit.normal;
	contact.point = hit.position;
	if (hit.collider_id.is_valid()) {
		contact.ground = ObjectRegistry::get_instance<PhysicsBody3D>(hit.collider_id);
	}

	const real_t along_ray = ray.from.distance_to(hit.position) / ray.from.distance_to(ray.to);
	real_t length = along_ray * reach - p_wheel.radius;
	if (length < p_wheel.rest_length - p_wheel.travel) {
		length = p_wheel.rest_length - p_wheel.travel;
	}
	if (length > p_wheel.rest_length + p_wheel.travel) {
		length = p_wheel.rest_length + p_wheel.travel;
	}
	contact.suspension_length = length;

	const real_t alignment = contact.normal.dot(contact.down);
	if (alignment >= MIN_CONTACT_DOT) {
		p_wheel.suspension_velocity = 0;
		p_wheel.inverse_contact_dot = real_t(1.0) / -MIN_CONTACT_DOT;
		return;
	}
	const real_t inverse = real_t(-1.) / alignment;
	p_wheel.suspension_velocity = contact.normal.dot(contact_velocity(p_state, nullptr, contact.point)) * inverse;
	p_wheel.inverse_contact_dot = inverse;
}

void VehicleBody3D::_apply_suspension(PhysicsDirectBodyState3D *p_state) {
	for (VehicleWheel3D *wheel : wheels) {
		real_t force = 0;
		if (wheel->contact.touching) {
			const real_t compression = wheel->rest_length - wheel->contact.suspension_length;
			const real_t spring = wheel->stiffness * compression * wheel->inverse_contact_dot;
			const real_t damping = wheel->suspension_velocity < 0 ? wheel->compression_damping : wheel->relaxation_damping;
			force = MAX((spring - damping * wheel->suspension_velocity) * get_mass(), real_t(0));
		}
		// The grip limit uses the force before it is capped.
		wheel->suspension_force = force;

		const Vector3 impulse = wheel->contact.normal * MIN(force, wheel->max_suspension_force) * p_state->get_step();
		p_state->apply_impulse(impulse, wheel->contact.point - p_state->get_transform().origin);
	}
}

real_t VehicleBody3D::_side_impulse(PhysicsDirectBodyState3D *p_state, const VehicleWheel3D &p_wheel, const Vector3 &p_axle, real_t p_chassis_mass) {
	const VehicleWheel3D::Contact &contact = p_wheel.contact;
	const real_t slip_speed = p_axle.dot(contact_velocity(p_state, contact.ground, contact.point));

	// Damping by time keeps the anti roll effect the same at any step length.
	real_t damping = SIDE_DAMPING;
	if (p_wheel.roll_influence > 0.0) {
		damping = MIN(damping, p_state->get_step() / p_wheel.roll_influence);
	}

	const real_t ground_inverse_mass = contact.ground ? contact.ground->get_inverse_mass() : real_t(0);
	const real_t mass_term = real_t(1.) / ((1.0 / p_chassis_mass) + ground_inverse_mass);
	return -damping * slip_speed * mass_term;
}

real_t VehicleBody3D::_drive_impulse(PhysicsDirectBodyState3D *p_state, const VehicleWheel3D &p_wheel, const Vector3 &p_forward) {
	if (p_wheel.engine_force != 0) {
		return -p_wheel.engine_force * p_state->get_step();
	}

	// Without engine force the wheel only brakes: up to the impulse that would stop its roll.
	const Vector3 arm = p_wheel.contact.point - p_state->get_transform().origin;
	const Vector3 turned = p_state->get_inverse_inertia_tensor().xform_inv(arm.cross(p_forward)).cross(arm);
	const real_t effective_mass = real_t(1) / (p_state->get_inverse_mass() + p_forward.dot(turned));
	const real_t speed = p_forward.dot(contact_velocity(p_state, p_wheel.contact.ground, p_wheel.contact.point));
	return CLAMP(-speed * effective_mass, -p_wheel.brake, p_wheel.brake);
}

void VehicleBody3D::_apply_friction(PhysicsDirectBodyState3D *p_state) {
	LocalVector<WheelFriction> friction;
	friction.resize(wheels.size());
	bool sliding = false;

	for (int i = 0; i < wheels.size(); i++) {
		VehicleWheel3D &wheel = *wheels[i];
		wheel.skid = 1.0;
		if (!wheel.contact.touching) {
			continue;
		}

		WheelFriction &pull = friction[i];
		const Vector3 normal = wheel.contact.normal;
		const Vector3 across = wheel.world_transform.basis.get_column(Vector3::AXIS_X);
		pull.axle = (across - normal * across.dot(normal)).normalized();
		pull.forward = normal.cross(pull.axle).normalized();
		pull.side = _side_impulse(p_state, wheel, pull.axle, get_mass());
		pull.drive = _drive_impulse(p_state, wheel, pull.forward);

		const real_t grip = wheel.suspension_force * p_state->get_step() * wheel.friction_slip;
		const real_t weighted_drive = pull.drive * DRIVE_GRIP_WEIGHT;
		const real_t wanted = weighted_drive * weighted_drive + pull.side * pull.side;
		if (wanted > grip * grip) {
			sliding = true;
			wheel.skid *= grip / Math::sqrt(wanted);
		}
	}

	const Vector3 chassis_up = p_state->get_transform().basis.get_column(Vector3::AXIS_Y);
	for (int i = 0; i < wheels.size(); i++) {
		const VehicleWheel3D &wheel = *wheels[i];
		WheelFriction &pull = friction[i];
		// One sliding wheel limits every wheel that has lost grip and is being pushed sideways.
		if (sliding && pull.side != 0 && wheel.skid < 1) {
			pull.drive *= wheel.skid;
			pull.side *= wheel.skid;
		}

		Vector3 arm = wheel.contact.point - p_state->get_transform().origin;
		if (pull.drive != 0) {
			p_state->apply_impulse(pull.forward * pull.drive, arm);
		}
		if (pull.side != 0) {
			// Lower roll influence applies the side force nearer the height of the chassis origin.
			arm -= chassis_up * (chassis_up.dot(arm) * (1.f - wheel.roll_influence));
			p_state->apply_impulse(pull.axle * pull.side, arm);
		}
	}
}
