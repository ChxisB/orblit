/**************************************************************************/
/*  vehicle_body_spatial.cpp                                                   */

#include "vehicle_body_spatial.h"

#include "core/config/engine.h"
#include "core/object/class_registry.h"

void VehicleBody3D::_physics_interpolated_changed() {
	_update_process_mode();
	RigidBody3D::_physics_interpolated_changed();
}

void VehicleBody3D::fti_pump_xform() {
	for (VehicleWheel3D *wheel : wheels) {
		wheel->interpolation.pump();
	}

	RigidBody3D::fti_pump_xform();
}

void VehicleBody3D::_update_process_mode() {
	set_internal_frame_enabled(is_physics_interpolated_and_enabled());
}

void VehicleBody3D::_blend_wheels() {
	const real_t fraction = Engine::get_singleton()->get_physics_interpolation_fraction();
	const Transform3D to_vehicle = get_global_transform_interpolated().affine_inverse();

	for (VehicleWheel3D *wheel : wheels) {
		Transform3D drawn;
		if (wheel->interpolation.blend(fraction, drawn)) {
			wheel->set_transform(to_vehicle * drawn);
		}
	}
}

void VehicleBody3D::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ENTER_STAGE: {
			_update_process_mode();
		} break;
		case NOTIFICATION_INTERNAL_FRAME: {
#ifdef DEV_ENABLED
			if (!is_physics_interpolated_and_enabled()) {
				PRINT_WARNING_ONCE("VehicleBody NOTIFICATION_INTERNAL_FRAME with physics interpolation OFF. (benign)");
			}
#endif
			_blend_wheels();
		} break;
		case NOTIFICATION_RESET_PHYSICS_INTERPOLATION: {
			_update_process_mode();
			for (VehicleWheel3D *wheel : wheels) {
				wheel->interpolation.queue_snap();
			}
		} break;
		default:
			break;
	}
}

void VehicleBody3D::_body_state_changed(PhysicsDirectBodyState3D *p_state) {
	RigidBody3D::_body_state_changed(p_state);

	const bool interpolated = is_physics_interpolated_and_enabled();
	for (VehicleWheel3D *wheel : wheels) {
		wheel->_place(p_state->get_transform(), interpolated);
		if (!interpolated) {
			wheel->set_transform(p_state->get_transform().inverse() * wheel->world_transform);
		}
		_cast_wheel(*wheel, p_state);
	}

	_apply_suspension(p_state);
	_apply_friction(p_state);

	for (VehicleWheel3D *wheel : wheels) {
		wheel->_roll(p_state, interpolated);
	}
}

void VehicleBody3D::set_engine_force(real_t p_force) {
	engine_force = p_force;
	// A parked car falls asleep, and a sleeping body takes no wheel forces.
	if (p_force != 0) {
		set_sleeping(false);
	}
	for (VehicleWheel3D *wheel : wheels) {
		if (wheel->traction) {
			wheel->engine_force = p_force;
		}
	}
}

void VehicleBody3D::set_brake(real_t p_brake) {
	brake = p_brake;
	for (VehicleWheel3D *wheel : wheels) {
		wheel->brake = p_brake;
	}
}

void VehicleBody3D::set_steering(real_t p_angle) {
	steering = p_angle;
	for (VehicleWheel3D *wheel : wheels) {
		if (wheel->steers) {
			wheel->steering = p_angle;
		}
	}
}

void VehicleBody3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_engine_force", "engine_force"), &VehicleBody3D::set_engine_force);
	ClassRegistry::bind_method(D_METHOD("get_engine_force"), &VehicleBody3D::get_engine_force);

	ClassRegistry::bind_method(D_METHOD("set_brake", "brake"), &VehicleBody3D::set_brake);
	ClassRegistry::bind_method(D_METHOD("get_brake"), &VehicleBody3D::get_brake);

	ClassRegistry::bind_method(D_METHOD("set_steering", "steering"), &VehicleBody3D::set_steering);
	ClassRegistry::bind_method(D_METHOD("get_steering"), &VehicleBody3D::get_steering);

	ADD_GROUP("Motion", "");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "engine_force", PROPERTY_HINT_RANGE, U"-1024,1024,0.01,or_less,or_greater,suffix:kg\u22C5m/s\u00B2 (N)"), "set_engine_force", "get_engine_force");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "brake", PROPERTY_HINT_RANGE, U"-128,128,0.01,or_less,or_greater,suffix:kg\u22C5m/s\u00B2 (N)"), "set_brake", "get_brake");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "steering", PROPERTY_HINT_RANGE, "-180,180,0.01,radians_as_degrees"), "set_steering", "get_steering");
}

VehicleBody3D::VehicleBody3D() {
	exclude.insert(get_rid());
	set_mass(40);
}
