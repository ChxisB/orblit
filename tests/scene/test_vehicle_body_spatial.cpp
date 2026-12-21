/**************************************************************************/
/*  test_vehicle_body_spatial.cpp                                         */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_vehicle_body_spatial)

#include "modules/modules_enabled.gen.h" // For physics 3D.

#ifdef MODULE_PHYSICS_SPATIAL_ENABLED

#include "scene/resources/spatial/box_shape_spatial.h"
#include "scene/spatial/physics/collision_shape_spatial.h"
#include "scene/spatial/physics/static_body_spatial.h"
#include "scene/spatial/physics/vehicle_body_spatial.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "systems/physics_spatial/physics_system_spatial.h"

namespace TestVehicleBodySpatial {

constexpr int FRAMES = 240;
// The wheels hang below the chassis and the default springs are soft, so each one is stiffened to hold the car up.
constexpr real_t WHEEL_RADIUS = 0.4;
constexpr real_t WHEEL_HEIGHT = -0.2;
constexpr real_t WHEEL_STIFFNESS = 50.0;

static void step_frame() {
	PhysicsSystem3D *physics = PhysicsSystem3D::get_singleton();
	Stage::get_singleton()->flush_transform_notifications();
	physics->end_sync();
	physics->step(1.0 / 60.0);
	physics->sync();
	physics->flush_queries();
}

// A car with a box body and four wheels, on a floor whose top is at y = 0.
struct Car {
	StaticBody3D *floor = heap_new(StaticBody3D);
	VehicleBody3D *body = heap_new(VehicleBody3D);
	LocalVector<VehicleWheel3D *> wheels;

	Car() {
		CollisionShape3D *floor_shape = heap_new(CollisionShape3D);
		Ref<BoxShape3D> floor_box = heap_new(BoxShape3D);
		floor_box->set_size(Vector3(200, 1, 200));
		floor_shape->set_shape(floor_box);
		floor->add_child(floor_shape);
		floor->set_position(Vector3(0, -0.5, 0));

		CollisionShape3D *body_shape = heap_new(CollisionShape3D);
		Ref<BoxShape3D> body_box = heap_new(BoxShape3D);
		body_box->set_size(Vector3(1.6, 0.5, 3.2));
		body_shape->set_shape(body_box);
		body->add_child(body_shape);
		for (const Vector3 &corner : { Vector3(-0.8, WHEEL_HEIGHT, -1.2), Vector3(0.8, WHEEL_HEIGHT, -1.2), Vector3(-0.8, WHEEL_HEIGHT, 1.2), Vector3(0.8, WHEEL_HEIGHT, 1.2) }) {
			VehicleWheel3D *wheel = heap_new(VehicleWheel3D);
			wheel->set_radius(WHEEL_RADIUS);
			wheel->set_suspension_stiffness(WHEEL_STIFFNESS);
			wheel->set_position(corner);
			wheel->set_use_as_traction(corner.z > 0);
			body->add_child(wheel);
			wheels.push_back(wheel);
		}
		body->set_position(Vector3(0, 1.0, 0));
		Stage::get_singleton()->get_root()->add_child(floor);
		Stage::get_singleton()->get_root()->add_child(body);
	}

	~Car() {
		heap_delete(body);
		heap_delete(floor);
	}
};

TEST_CASE("[Stage][VehicleBody3D] A car drops onto its wheels and settles level") {
	Car car;
	for (int i = 0; i < FRAMES; i++) {
		step_frame();
	}

	const Vector3 position = car.body->get_global_position();
	const Vector3 up = car.body->get_global_transform().basis.get_column(1);
	CHECK(position.y > 0.5);
	CHECK(position.y < 0.8);
	CHECK(up.y > 0.99);
	CHECK(car.body->get_linear_velocity().length() < 0.2);
	for (VehicleWheel3D *wheel : car.wheels) {
		CHECK(wheel->is_in_contact());
	}
}

TEST_CASE("[Stage][VehicleBody3D] Engine force drives a car forward in a straight line") {
	Car car;
	car.body->set_engine_force(60);
	for (int i = 0; i < FRAMES; i++) {
		step_frame();
	}

	const Vector3 velocity = car.body->get_linear_velocity();
	const Vector3 position = car.body->get_global_position();
	CHECK(velocity.length() > 5.0);
	CHECK(Math::abs(position.x) < 0.5);
	CHECK(car.body->get_global_transform().basis.get_column(1).y > 0.99);
}

TEST_CASE("[Stage][VehicleBody3D] A car that parked until it fell asleep drives off again") {
	Car car;
	for (int i = 0; i < FRAMES; i++) {
		step_frame();
	}
	REQUIRE(car.body->is_sleeping());

	car.body->set_engine_force(60);
	for (int i = 0; i < FRAMES; i++) {
		step_frame();
	}

	CHECK(car.body->get_linear_velocity().length() > 5.0);
}

} // namespace TestVehicleBodySpatial

#endif // MODULE_PHYSICS_SPATIAL_ENABLED
