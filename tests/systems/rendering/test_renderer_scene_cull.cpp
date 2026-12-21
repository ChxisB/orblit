/**************************************************************************/
/*  test_renderer_scene_cull.cpp                                          */
/**************************************************************************/

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_renderer_scene_cull)

#include "tests/test_tools.h"

#include "systems/rendering/rendering_system.h"

namespace TestRendererSceneCull {

// Owns the renderer objects of one test, so a failed check does not leak them.
struct Stage {
	RenderingSystem *rs = RenderingSystem::get_singleton();
	RID scenario = rs->scenario_create();
	RID mesh = rs->mesh_create();
	Vector<RID> instances;

	// The dummy mesh has no bounds, so each instance brings a 2 unit cube of its own.
	RID add_cube(uint64_t in_object_id, const Vector3 &in_center) {
		RID instance = rs->instance_create();
		rs->instance_set_base(instance, mesh);
		rs->instance_set_scenario(instance, scenario);
		rs->instance_set_custom_aabb(instance, AABB(Vector3(-1, -1, -1), Vector3(2, 2, 2)));
		rs->instance_attach_object_instance_id(instance, ObjectID(in_object_id));
		rs->instance_set_transform(instance, Transform3D(Basis(), in_center));
		instances.push_back(instance);
		return instance;
	}

	// Ids found in the 1 unit cube around a point.
	Vector<ObjectID> ids_near(const Vector3 &in_point) const {
		return rs->instances_cull_aabb(AABB(in_point - Vector3(0.5, 0.5, 0.5), Vector3(1, 1, 1)), scenario);
	}

	~Stage() {
		for (const RID &instance : instances) {
			rs->free_rid(instance);
		}
		rs->free_rid(mesh);
		rs->free_rid(scenario);
	}
};

bool holds_only(const Vector<ObjectID> &in_ids, uint64_t in_object_id) {
	return in_ids.size() == 1 && in_ids[0] == ObjectID(in_object_id);
}

Vector<Plane> box_planes(const Vector3 &in_center, real_t in_half) {
	Vector<Plane> planes;
	planes.push_back(Plane(Vector3(1, 0, 0), in_center.x + in_half));
	planes.push_back(Plane(Vector3(-1, 0, 0), -in_center.x + in_half));
	planes.push_back(Plane(Vector3(0, 1, 0), in_center.y + in_half));
	planes.push_back(Plane(Vector3(0, -1, 0), -in_center.y + in_half));
	planes.push_back(Plane(Vector3(0, 0, 1), in_center.z + in_half));
	planes.push_back(Plane(Vector3(0, 0, -1), -in_center.z + in_half));
	return planes;
}

TEST_CASE("[SceneCull] Box queries return the object id of the instance in range") {
	Stage stage;
	stage.add_cube(1001, Vector3(10, 0, 0));
	stage.add_cube(1002, Vector3(-10, 0, 0));

	CHECK(holds_only(stage.ids_near(Vector3(10, 0, 0)), 1001));
	CHECK(holds_only(stage.ids_near(Vector3(-10, 0, 0)), 1002));
	CHECK(stage.ids_near(Vector3(0, 0, 0)).is_empty());
	CHECK_EQ(stage.rs->instances_cull_aabb(AABB(Vector3(-20, -2, -2), Vector3(40, 4, 4)), stage.scenario).size(), 2);
}

TEST_CASE("[SceneCull] Ray queries return only the instances the ray crosses") {
	Stage stage;
	stage.add_cube(1001, Vector3(10, 0, 0));
	stage.add_cube(1002, Vector3(-10, 0, 0));

	CHECK(holds_only(stage.rs->instances_cull_ray(Vector3(10, -5, 0), Vector3(10, 5, 0), stage.scenario), 1001));
	CHECK(stage.rs->instances_cull_ray(Vector3(0, -5, 0), Vector3(0, 5, 0), stage.scenario).is_empty());
	CHECK_EQ(stage.rs->instances_cull_ray(Vector3(-20, 0, 0), Vector3(20, 0, 0), stage.scenario).size(), 2);
}

TEST_CASE("[SceneCull] Convex queries return the instances inside the planes") {
	Stage stage;
	stage.add_cube(1001, Vector3(10, 0, 0));
	stage.add_cube(1002, Vector3(-10, 0, 0));

	CHECK(holds_only(stage.rs->instances_cull_convex(box_planes(Vector3(10, 0, 0), 3), stage.scenario), 1001));
	CHECK(stage.rs->instances_cull_convex(box_planes(Vector3(0, 0, 0), 3), stage.scenario).is_empty());
}

TEST_CASE("[SceneCull] A moved instance leaves its old place in the index") {
	Stage stage;
	RID moving = stage.add_cube(1001, Vector3(10, 0, 0));
	stage.add_cube(1002, Vector3(-10, 0, 0));
	REQUIRE(holds_only(stage.ids_near(Vector3(10, 0, 0)), 1001));

	stage.rs->instance_set_transform(moving, Transform3D(Basis(), Vector3(0, 30, 0)));

	CHECK(stage.ids_near(Vector3(10, 0, 0)).is_empty());
	CHECK(holds_only(stage.ids_near(Vector3(0, 30, 0)), 1001));
	CHECK(holds_only(stage.ids_near(Vector3(-10, 0, 0)), 1002));
}

TEST_CASE("[SceneCull] A hidden instance is not found until it is shown again") {
	Stage stage;
	RID hidden = stage.add_cube(1001, Vector3(10, 0, 0));
	REQUIRE(holds_only(stage.ids_near(Vector3(10, 0, 0)), 1001));

	stage.rs->instance_set_visible(hidden, false);
	CHECK(stage.ids_near(Vector3(10, 0, 0)).is_empty());

	stage.rs->instance_set_visible(hidden, true);
	CHECK(holds_only(stage.ids_near(Vector3(10, 0, 0)), 1001));
}

TEST_CASE("[SceneCull] Leaving the scenario keeps the other instances updatable") {
	Stage stage;
	ErrorDetector detector;
	RID first = stage.add_cube(1001, Vector3(10, 0, 0));
	stage.add_cube(1002, Vector3(-10, 0, 0));
	RID last = stage.add_cube(1003, Vector3(0, 0, 10));
	REQUIRE(holds_only(stage.ids_near(Vector3(0, 0, 10)), 1003));

	// The last packed slot moves into the freed one, so a later move of it must find its new slot.
	stage.rs->instance_set_scenario(first, RID());
	stage.rs->instance_set_transform(last, Transform3D(Basis(), Vector3(0, 0, 40)));

	CHECK(stage.ids_near(Vector3(10, 0, 0)).is_empty());
	CHECK(stage.ids_near(Vector3(0, 0, 10)).is_empty());
	CHECK(holds_only(stage.ids_near(Vector3(0, 0, 40)), 1003));
	CHECK(holds_only(stage.ids_near(Vector3(-10, 0, 0)), 1002));
	CHECK_FALSE(detector.has_error);
}

TEST_CASE("[SceneCull] A visibility parent cycle is refused and a plain chain is accepted") {
	Stage stage;
	RID a = stage.add_cube(1, Vector3(0, 0, 0));
	RID b = stage.add_cube(2, Vector3(5, 0, 0));
	RID c = stage.add_cube(3, Vector3(10, 0, 0));
	ErrorDetector detector;

	stage.rs->instance_set_visibility_parent(b, a);
	stage.rs->instance_set_visibility_parent(c, b);
	CHECK_FALSE(detector.has_error);

	MUTE_ERROR_PRINTING;
	stage.rs->instance_set_visibility_parent(a, c);
	UNMUTE_ERROR_PRINTING;
	CHECK(detector.has_error);

	// The refused link left no trace, so the same parent can be set the other way round.
	detector.clear();
	stage.rs->instance_set_visibility_parent(c, RID());
	stage.rs->instance_set_visibility_parent(b, RID());
	stage.rs->instance_set_visibility_parent(a, c);
	CHECK_FALSE(detector.has_error);
}

} // namespace TestRendererSceneCull
