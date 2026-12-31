/**************************************************************************/
/*  test_destructible.h                                                   */

#pragma once

#include "../destructible.h"

#include "scene/resources/spatial/primitive_meshes.h"
#include "scene/spatial/mesh_instance_spatial.h"
#include "scene/spatial/physics/rigid_body_spatial.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "systems/physics_spatial/physics_system_spatial.h"
#include "tests/signal_watcher.h"
#include "tests/test_macros.h"

namespace TestDestructible {

#ifndef PHYSICS_SPATIAL_DISABLED

// A wall three blocks wide and three high, standing on the ground. Blocks are 1 m and touch.
struct Wall {
	Destructible3D *wall = heap_new(Destructible3D);

	Wall() {
		Ref<BoxMesh> box = heap_new(BoxMesh);
		for (int row = 0; row < 3; row++) {
			for (int column = -1; column <= 1; column++) {
				MeshInstance3D *block = heap_new(MeshInstance3D);
				block->set_mesh(box);
				block->set_position(Vector3(column, row + 0.5f, 0));
				wall->add_child(block);
			}
		}
		// Something with no mesh, such as a lamp's marker, is not a piece.
		wall->add_child(heap_new(Entity3D));
	}

	~Wall() { heap_delete(wall); }

	void enter() { Stage::get_singleton()->get_root()->add_child(wall); }

	// The body that holds the piece at a place in the wall.
	RigidBody3D *at(const Vector3 &in_position) const {
		for (int i = 0; i < wall->get_child_count(); i++) {
			RigidBody3D *body = Object::cast_to<RigidBody3D>(wall->get_child(i));
			if (body && body->get_global_position().is_equal_approx(in_position)) {
				return body;
			}
		}
		return nullptr;
	}

	static void step(int in_count) {
		PhysicsSystem3D *physics = PhysicsSystem3D::get_singleton();
		for (int i = 0; i < in_count; i++) {
			Stage::get_singleton()->flush_transform_notifications();
			physics->end_sync();
			physics->step(1.0 / 60.0);
			physics->sync();
			physics->flush_queries();
		}
	}
};

TEST_CASE("[Stage][Destructible3D] Every child with a mesh stands as a piece") {
	Wall rig;
	rig.enter();

	CHECK(rig.wall->get_piece_count() == 9);
	CHECK(rig.wall->get_standing_count() == 9);
	RigidBody3D *corner = rig.at(Vector3(-1, 0.5, 0));
	REQUIRE(corner != nullptr);
	CHECK(corner->is_freeze_enabled());
	Wall::step(30);
	CHECK(corner->get_global_position().is_equal_approx(Vector3(-1, 0.5, 0)));
}

TEST_CASE("[Stage][Destructible3D] A blast frees the pieces in reach and throws them away from it") {
	Wall rig;
	rig.enter();
	RigidBody3D *top = rig.at(Vector3(0, 2.5, 0));
	RigidBody3D *base = rig.at(Vector3(0, 0.5, 0));
	REQUIRE(top != nullptr);
	REQUIRE(base != nullptr);

	rig.wall->blast(Vector3(0, 2.5, -0.3), 0.4, 8.0);

	CHECK(rig.wall->get_standing_count() == 8);
	CHECK_FALSE(top->is_freeze_enabled());
	CHECK(base->is_freeze_enabled());
	CHECK(top->get_linear_velocity().z > 4.0);
	Wall::step(30);
	CHECK(top->get_global_position().z > 1.0);
	CHECK(base->get_global_position().is_equal_approx(Vector3(0, 0.5, 0)));
}

TEST_CASE("[Stage][Destructible3D] What loses its support falls") {
	Wall rig;
	SUBCASE("the top row stays while one block still holds it, then comes down") {
		rig.enter();
		rig.wall->blast(Vector3(-1, 1.5, 0), 0.4, 5.0);
		rig.wall->blast(Vector3(0, 1.5, 0), 0.4, 5.0);
		CHECK(rig.wall->get_standing_count() == 7);
		SIGNAL_WATCH(rig.wall, "broke");
		rig.wall->blast(Vector3(1, 1.5, 0), 0.4, 5.0);
		CHECK(rig.wall->get_standing_count() == 3);
		// One emission, so the outer array is built by hand: braces would read it as a copy.
		Array emissions;
		emissions.push_back(Array({ 4 }));
		SIGNAL_CHECK("broke", emissions);
		SIGNAL_UNWATCH(rig.wall, "broke");
	}
	SUBCASE("unless collapse is off") {
		rig.wall->set_collapse(false);
		rig.enter();
		for (int column = -1; column <= 1; column++) {
			rig.wall->blast(Vector3(column, 1.5, 0), 0.4, 5.0);
		}
		CHECK(rig.wall->get_standing_count() == 6);
	}
}

TEST_CASE("[Stage][Destructible3D] A blast that reaches nothing says nothing") {
	Wall rig;
	rig.enter();
	SIGNAL_WATCH(rig.wall, "broke");
	rig.wall->blast(Vector3(20, 0, 0), 2.0, 5.0);
	CHECK(rig.wall->get_standing_count() == 9);
	SIGNAL_CHECK_FALSE("broke");
	SIGNAL_UNWATCH(rig.wall, "broke");
}

TEST_CASE("[Stage][Destructible3D] Debris moves to its own layers") {
	Wall rig;
	rig.wall->set_collision_layer(2);
	rig.wall->set_debris_layer(8);
	rig.wall->set_debris_mask(3);
	rig.enter();
	RigidBody3D *top = rig.at(Vector3(1, 2.5, 0));
	REQUIRE(top != nullptr);
	CHECK(top->get_collision_layer() == 2);

	rig.wall->blast(Vector3(1, 2.5, 0), 0.4, 3.0);

	CHECK(top->get_collision_layer() == 8);
	CHECK(top->get_collision_mask() == 3);
}

#endif // PHYSICS_SPATIAL_DISABLED

} // namespace TestDestructible
