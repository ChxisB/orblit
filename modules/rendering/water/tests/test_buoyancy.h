/**************************************************************************/
/*  test_buoyancy.h                                                       */

#pragma once

#ifndef PHYSICS_SPATIAL_DISABLED

#include "../buoyancy_3d.h"
#include "../water_3d.h"
#include "../water_system.h"

#include "scene/resources/spatial/box_shape_spatial.h"
#include "scene/spatial/physics/collision_shape_spatial.h"
#include "scene/spatial/physics/rigid_body_spatial.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "systems/physics_spatial/physics_system_spatial.h"
#include "tests/test_macros.h"

namespace TestBuoyancy {

// Water that runs one way everywhere, level with the origin.
struct Stream final : public WaterSurface {
	Vector3 flow;
	WaterReading read(const Vector3 &) const override { return { true, 0.0f, 0.0f, flow }; }
};

static RigidBody3D *add_floater(float in_buoyancy, const Vector3 &in_at) {
	RigidBody3D *body = heap_new(RigidBody3D);
	body->set_mass(2.0f);
	CollisionShape3D *shape = heap_new(CollisionShape3D);
	Ref<BoxShape3D> box = heap_new(BoxShape3D);
	box->set_size(Vector3(1, 0.5f, 1));
	shape->set_shape(box);
	body->add_child(shape);
	Buoyancy3D *floats = heap_new(Buoyancy3D);
	floats->set_size(Vector3(1, 0.5f, 1));
	floats->set_buoyancy(in_buoyancy);
	body->add_child(floats);
	body->set_position(in_at);
	Stage::get_singleton()->get_root()->add_child(body);
	return body;
}

// One main loop turn each: bodies move, then the water steps its ripples.
static void run_frames(int in_frames) {
	PhysicsSystem3D *physics = PhysicsSystem3D::get_singleton();
	const double step = 1.0 / 60.0;
	for (int i = 0; i < in_frames; i++) {
		physics->sync();
		physics->flush_queries();
		Stage::get_singleton()->physics_process(step);
		physics->end_sync();
		physics->step(step);
		Stage::get_singleton()->process(step);
	}
}

static Water3D *add_flat_lake() {
	Water3D *lake = heap_new(Water3D);
	lake->set_size(Vector2(20, 20));
	lake->set_wave_height(0.0f);
	Stage::get_singleton()->get_root()->add_child(lake);
	return lake;
}

TEST_CASE("[Stage][Buoyancy3D] A box floats where its buoyancy says and wakes as it moves") {
	Water3D *lake = add_flat_lake();
	RigidBody3D *body = add_floater(4.0f, Vector3(0, 1.5f, 0));
	// Long enough for the splash to die in a closed pond.
	run_frames(1200);
	// A quarter of the box is under water, so its middle sits above it.
	CHECK_LT(Math::abs(body->get_global_position().y - 0.125f), 0.02f);
	CHECK_LT(Math::abs(lake->get_height_at(body->get_global_position())), 0.002f);

	body->set_linear_velocity(Vector3(4, 0, 0));
	run_frames(5);
	CHECK_LT(lake->get_height_at(body->get_global_position()), -0.005f);
	heap_delete(body);
	heap_delete(lake);
}

TEST_CASE("[Stage][Buoyancy3D] A box that drops in splashes") {
	Water3D *lake = add_flat_lake();
	RigidBody3D *body = add_floater(2.0f, Vector3(0, 3, 0));
	for (int i = 0; i < 120 && body->get_global_position().y > 0.0f; i++) {
		run_frames(1);
	}
	CHECK_LT(lake->get_height_at(Vector3()), -0.05f);
	// A splash must not dig a hole that the box falls into, to splash again and dig on.
	float lowest = 0.0f;
	for (int i = 0; i < 180; i++) {
		run_frames(1);
		lowest = MIN(lowest, lake->get_height_at(body->get_global_position()));
	}
	CHECK_GT(lowest, -0.5f);
	CHECK_GT(body->get_global_position().y, -0.2f);
	heap_delete(body);
	heap_delete(lake);
}

TEST_CASE("[Stage][Buoyancy3D] The flow carries a floating box") {
	Stream stream;
	stream.flow = Vector3(2, 0, 0);
	WaterSystem::get_singleton()->add_surface(&stream);
	RigidBody3D *body = add_floater(2.0f, Vector3());
	run_frames(300);
	CHECK_GT(body->get_linear_velocity().x, 1.7f);
	CHECK_LT(body->get_linear_velocity().x, 2.05f);
	heap_delete(body);
	WaterSystem::get_singleton()->remove_surface(&stream);

	Buoyancy3D *loose = heap_new(Buoyancy3D);
	Stage::get_singleton()->get_root()->add_child(loose);
	run_frames(2);
	CHECK_EQ(loose->get_configuration_warnings().size(), 1);
	heap_delete(loose);
}

TEST_CASE("[Stage][Buoyancy3D] A box floats on the water nearest to it, not on a pond overhead") {
	Water3D *sea = add_flat_lake();
	Water3D *pond = add_flat_lake();
	pond->set_position(Vector3(0, 8, 0));
	RigidBody3D *body = add_floater(2.0f, Vector3());
	run_frames(120);
	CHECK_LT(Math::abs(body->get_global_position().y), 0.2f);
	heap_delete(body);
	heap_delete(pond);
	heap_delete(sea);
}

TEST_CASE("[Stage][Buoyancy3D] A high drag stops a sunk box from spinning") {
	Stream still;
	WaterSystem::get_singleton()->add_surface(&still);
	// Buoyancy of one holds it fully under, where all four points drag.
	RigidBody3D *body = add_floater(1.0f, Vector3(0, -2, 0));
	Object::cast_to<Buoyancy3D>(body->get_child(1))->set_drag(60.0f);
	run_frames(2);
	body->set_angular_velocity(Vector3(0, 3, 0));
	run_frames(30);
	CHECK_LT(body->get_angular_velocity().length(), 0.5f);
	heap_delete(body);
	WaterSystem::get_singleton()->remove_surface(&still);
}

TEST_CASE("[Stage][Buoyancy3D] A frozen box stores no lift to leap with") {
	Stream still;
	WaterSystem::get_singleton()->add_surface(&still);
	RigidBody3D *body = add_floater(2.0f, Vector3());
	run_frames(30);
	body->set_freeze_enabled(true);
	run_frames(120);
	body->set_freeze_enabled(false);
	run_frames(2);
	CHECK_LT(body->get_linear_velocity().length(), 1.0f);
	heap_delete(body);
	WaterSystem::get_singleton()->remove_surface(&still);
}

} // namespace TestBuoyancy

#endif // PHYSICS_SPATIAL_DISABLED
