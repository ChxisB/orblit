/**************************************************************************/
/*  test_character_body_spatial.cpp                                       */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_character_body_spatial)

#include "modules/modules_enabled.gen.h" // For physics 3D.

#ifdef MODULE_PHYSICS_SPATIAL_ENABLED

#include "scene/resources/spatial/box_shape_spatial.h"
#include "scene/spatial/physics/character_body_spatial.h"
#include "scene/spatial/physics/collision_shape_spatial.h"
#include "scene/spatial/physics/static_body_spatial.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "systems/physics_spatial/physics_system_spatial.h"

namespace TestCharacterBodySpatial {

static void step_frame() {
	PhysicsSystem3D *physics = PhysicsSystem3D::get_singleton();
	Stage::get_singleton()->flush_transform_notifications();
	physics->end_sync();
	physics->step(1.0 / 60.0);
	physics->sync();
	physics->flush_queries();
}

static void add_box(Entity3D *p_body, const Vector3 &p_size) {
	CollisionShape3D *shape = heap_new(CollisionShape3D);
	Ref<BoxShape3D> box = heap_new(BoxShape3D);
	box->set_size(p_size);
	shape->set_shape(box);
	p_body->add_child(shape);
}

static StaticBody3D *add_static(const Vector3 &p_position, const Vector3 &p_size) {
	StaticBody3D *body = heap_new(StaticBody3D);
	add_box(body, p_size);
	body->set_position(p_position);
	Stage::get_singleton()->get_root()->add_child(body);
	return body;
}

TEST_CASE("[Stage][CharacterBody3D] Lands on a floor and stops at a wall") {
	StaticBody3D *floor = add_static(Vector3(0, -0.5, 0), Vector3(20, 1, 20));
	StaticBody3D *wall = add_static(Vector3(3, 1, 0), Vector3(1, 2, 10));
	CharacterBody3D *body = heap_new(CharacterBody3D);
	add_box(body, Vector3(1, 1, 1));
	body->set_position(Vector3(0, 0.6, 0));
	Stage::get_singleton()->get_root()->add_child(body);
	// Outside a physics frame the move takes the frame delta.
	Stage::get_singleton()->process(1.0 / 60.0);

	for (int i = 0; i < 90; i++) {
		step_frame();
		body->set_velocity(Vector3(5, -1, 0));
		body->move_and_slide();
	}

	CHECK(body->is_on_floor());
	CHECK(body->is_on_wall());
	CHECK_FALSE(body->is_on_floor_only());
	CHECK(body->get_position().x == doctest::Approx(2.0).epsilon(0.01));
	CHECK(body->get_position().y == doctest::Approx(0.5).epsilon(0.01));
	CHECK(body->get_wall_normal().is_equal_approx(Vector3(-1, 0, 0)));
	CHECK(body->get_floor_normal().is_equal_approx(Vector3(0, 1, 0)));

	heap_delete(body);
	heap_delete(wall);
	heap_delete(floor);
}

} // namespace TestCharacterBodySpatial

#endif // MODULE_PHYSICS_SPATIAL_ENABLED
