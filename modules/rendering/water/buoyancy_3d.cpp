/**************************************************************************/
/*  buoyancy_3d.cpp                                                       */

#include "buoyancy_3d.h"

#ifndef PHYSICS_SPATIAL_DISABLED

#include "water_system.h"

#include "core/config/engine.h"
#include "core/math/math_funcs.h"
#include "core/object/class_registry.h"
#include "scene/spatial/physics/rigid_body_spatial.h"

// Below these speeds a point enters without a splash and a body leaves no wake.
static constexpr float SPLASH_SPEED = 1.0f;
static constexpr float WAKE_SPEED = 0.5f;

void Buoyancy3D::float_body(RigidBody3D &io_body) {
	PhysicsDirectBodyState3D *state = PhysicsSystem3D::get_singleton()->body_get_direct_state(io_body.get_rid());
	RETURN_IF_NULL(state);
	const Transform3D to_world = get_global_transform();
	Dip dip{ io_body, *state };
	dip.tall = size.y * to_world.basis.get_scale().abs().y;
	dip.delta = get_step_delta();
	for (int i = 0; i < POINTS; i++) {
		float_point(to_world.xform(Vector3(i & 1 ? size.x : -size.x, 0, i & 2 ? size.z : -size.z) * 0.5f), dip);
	}
	stir(dip);
	wet = dip.under;
}

void Buoyancy3D::float_point(const Vector3 &in_point, Dip &io_dip) const {
	const WaterReading reading = WaterSystem::get_singleton()->read_nearest(in_point);
	if (!reading.over_water) {
		return;
	}
	const float level = reading.height - reading.ripple;
	const float under = CLAMP((level - in_point.y) / io_dip.tall + 0.5f, 0.0f, 1.0f);
	if (under <= 0.0f) {
		return;
	}
	const Vector3 at = in_point - io_dip.state.get_transform().origin;
	const Vector3 velocity = io_dip.state.get_velocity_at_local_position(at);
	const Vector3 slip = velocity - reading.flow;
	io_dip.touching++;
	io_dip.levels += level;
	io_dip.past_water += slip;
	if (in_point.y < level) {
		io_dip.under = true;
		io_dip.fall = MAX(io_dip.fall, -velocity.y);
	}
	// A frozen body keeps any force until it thaws, and would leap with all of them at once.
	if (io_dip.body.is_freeze_enabled()) {
		return;
	}
	// How much speed a push here takes, moving the body and turning it. Drag that took more than
	// the point has in one step would throw it back, faster each time.
	const Vector3 turn = (at - io_dip.state.get_center_of_mass()).cross(slip.normalized());
	const float give = io_dip.state.get_inverse_mass() + turn.dot(io_dip.state.get_inverse_inertia_tensor().xform(turn));
	const float grip = MIN(drag * io_dip.body.get_mass(), 1.0f / (io_dip.delta * give)) / POINTS;
	const Vector3 lift = io_dip.state.get_total_gravity() * (-buoyancy * io_dip.body.get_mass() / POINTS);
	// shortcut: a force wakes the body, so one that floats never sleeps. Let calm water rest it
	// if many floating bodies show in a profile.
	io_dip.body.apply_force((lift - slip * grip) * under, at);
}

void Buoyancy3D::stir(const Dip &in_dip) {
	if (in_dip.touching == 0) {
		return;
	}
	WaterSystem *water = WaterSystem::get_singleton();
	const Transform3D to_world = get_global_transform();
	const Vector3 scale = to_world.basis.get_scale().abs();
	const float reach = MIN(size.x * scale.x, size.z * scale.z);
	const Vector3 on_water(to_world.origin.x, in_dip.levels / in_dip.touching, to_world.origin.z);
	if (in_dip.under && !wet && in_dip.fall > SPLASH_SPEED) {
		// One round splash, wide enough to show past the hull.
		const float across = Vector2(size.x * scale.x, size.z * scale.z).length();
		water->add_ripple(on_water, across * 0.6f, MIN(in_dip.fall * 0.04f, MIN(reach * 0.3f, 0.3f)));
	}
	const Vector3 past_water = in_dip.past_water / in_dip.touching;
	const float speed = Vector2(past_water.x, past_water.z).length();
	if (speed < WAKE_SPEED) {
		return;
	}
	// A push a step, scaled so a faster hull digs a deeper wake.
	const float radius = reach * 0.5f;
	water->add_ripple(on_water, radius, MIN(0.01f * speed * speed * in_dip.delta / radius, 0.02f));
}

void Buoyancy3D::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_PARENTED:
			update_configuration_warnings();
			break;

		case NOTIFICATION_ENTER_STAGE:
			wet = false;
			set_internal_step_enabled(!Engine::get_singleton()->is_editor_hint());
			break;

		case NOTIFICATION_INTERNAL_STEP: {
			RigidBody3D *body = Object::cast_to<RigidBody3D>(get_parent());
			if (body) {
				float_body(*body);
			}
		} break;
	}
}

void Buoyancy3D::set_size(const Vector3 &in_size) {
	RETURN_IF_MSG(!in_size.is_finite(), "A hull needs a finite size.");
	size = in_size.max(Vector3(0.05f, 0.05f, 0.05f));
}

void Buoyancy3D::set_buoyancy(float in_times_weight) {
	RETURN_IF_MSG(!Math::is_finite(in_times_weight), "Buoyancy needs a finite number.");
	buoyancy = MAX(in_times_weight, 0.0f);
}

void Buoyancy3D::set_drag(float in_per_second) {
	RETURN_IF_MSG(!Math::is_finite(in_per_second), "Drag needs a finite number.");
	drag = MAX(in_per_second, 0.0f);
}

PackedStringArray Buoyancy3D::get_configuration_warnings() const {
	PackedStringArray warnings = Entity3D::get_configuration_warnings();
	if (!Object::cast_to<RigidBody3D>(get_parent())) {
		warnings.push_back(RTR("Buoyancy3D floats a RigidBody3D. Make it a child of one."));
	}
	return warnings;
}

void Buoyancy3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_size", "size"), &Buoyancy3D::set_size);
	ClassRegistry::bind_method(D_METHOD("get_size"), &Buoyancy3D::get_size);
	ClassRegistry::bind_method(D_METHOD("set_buoyancy", "times_weight"), &Buoyancy3D::set_buoyancy);
	ClassRegistry::bind_method(D_METHOD("get_buoyancy"), &Buoyancy3D::get_buoyancy);
	ClassRegistry::bind_method(D_METHOD("set_drag", "per_second"), &Buoyancy3D::set_drag);
	ClassRegistry::bind_method(D_METHOD("get_drag"), &Buoyancy3D::get_drag);

	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "size", PROPERTY_HINT_NONE, "suffix:m"), "set_size", "get_size");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "buoyancy", PROPERTY_HINT_RANGE, "0,10,0.01,or_greater"), "set_buoyancy", "get_buoyancy");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "drag", PROPERTY_HINT_RANGE, "0,10,0.01,or_greater"), "set_drag", "get_drag");
}

#endif // PHYSICS_SPATIAL_DISABLED
