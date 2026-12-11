/**************************************************************************/
/*  test_physics_box_tree_spatial.cpp                                     */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_physics_box_tree_spatial)

#include "modules/modules_enabled.gen.h" // For physics 3D.

#ifdef MODULE_PHYSICS_SPATIAL_ENABLED

#include "core/math/random_pcg.h"

#include "modules/physics/physics_spatial/box_tree_spatial.h"

namespace TestPhysicsBoxTree3D {

using Box = OrblitBoxTree3D::Box;

Box random_box(RandomPCG &in_rng) {
	const Vector3 center(in_rng.random(-50.0f, 50.0f), in_rng.random(-50.0f, 50.0f), in_rng.random(-50.0f, 50.0f));
	const Vector3 half(in_rng.random(0.1f, 3.0f), in_rng.random(0.1f, 3.0f), in_rng.random(0.1f, 3.0f));
	return { center - half, center + half };
}

// A tree after many inserts, removes and moves, and the boxes it should hold, by value.
struct Scene {
	OrblitBoxTree3D tree;
	LocalVector<Box> boxes;
	LocalVector<int32_t> leaves;

	explicit Scene(RandomPCG &in_rng) {
		for (uint32_t i = 0; i < 600; i++) {
			boxes.push_back(random_box(in_rng));
			leaves.push_back(tree.insert(boxes[i], i));
		}
		// The broadphase moves a leaf by growing it in place. Inserts and removes then rotate nodes above grown ones.
		for (uint32_t i = 1; i < 600; i += 2) {
			boxes[i] = random_box(in_rng);
			tree.enlarge(leaves[i], boxes[i]);
		}
		// A leaf of -1 is removed.
		for (uint32_t i = 0; i < 600; i += 2) {
			tree.remove(leaves[i]);
			leaves[i] = OrblitBoxTree3D::NONE;
			if (i % 4 == 0) {
				boxes[i] = random_box(in_rng);
				leaves[i] = tree.insert(boxes[i], i);
			}
		}
	}

	bool is_live(uint32_t in_value) const { return leaves[in_value] != OrblitBoxTree3D::NONE; }
};

void check_queries(const Scene &in_scene_arg, RandomPCG &in_rng) {
	for (int query = 0; query < 50; query++) {
		const Box probe = random_box(in_rng);
		LocalVector<uint32_t> found;
		in_scene_arg.tree.walk([&probe](const Box &in_box_arg) { return probe.overlaps(in_box_arg); }, [&found](uint32_t in_value) { found.push_back(in_value); });
		uint32_t expected = 0;
		for (uint32_t i = 0; i < in_scene_arg.boxes.size(); i++) {
			if (in_scene_arg.is_live(i) && probe.overlaps(in_scene_arg.boxes[i])) {
				expected++;
				CHECK(found.has(i));
			}
		}
		CHECK(found.size() == expected);
	}
}

TEST_CASE("[PhysicsSystem3D] The box tree finds every box a query overlaps and no other") {
	RandomPCG rng(7);
	Scene scene(rng);
	check_queries(scene, rng);
	scene.tree.rebuild();
	check_queries(scene, rng);
}

TEST_CASE("[PhysicsSystem3D] The box tree stays balanced") {
	RandomPCG rng(11);
	Scene scene(rng);
	scene.tree.rebuild();
	// A perfectly balanced tree of 450 leaves is 9 high. Insertion by area alone can run far deeper.
	CHECK(scene.tree.get_height() <= 16);
}

TEST_CASE("[PhysicsSystem3D] A ray through the box tree reaches the nearest box first") {
	RandomPCG rng(3);
	const Scene scene(rng);
	for (int ray_index = 0; ray_index < 50; ray_index++) {
		const Vector3 from(rng.random(-60.0f, 60.0f), rng.random(-60.0f, 60.0f), -60);
		const Vector3 to(rng.random(-60.0f, 60.0f), rng.random(-60.0f, 60.0f), 60);
		const OrblitBoxTree3D::Ray ray(from, to);

		real_t nearest = 1;
		int touched = 0;
		for (uint32_t i = 0; i < scene.boxes.size(); i++) {
			real_t entry;
			if (scene.is_live(i) && ray.enters(scene.boxes[i], 1, entry)) {
				nearest = MIN(nearest, entry);
				touched++;
			}
		}

		// A visitor that hits every box it is given lowers the limit to that box's entry.
		real_t limit = 1;
		int visits = 0;
		scene.tree.ray_nearest(ray, limit, [&](uint32_t in_value, real_t in_limit) {
			visits++;
			real_t entry;
			return ray.enters(scene.boxes[in_value], in_limit, entry) ? entry : in_limit;
		});
		CHECK(limit == doctest::Approx(nearest));
		// Only boxes the segment enters are visited.
		CHECK(visits <= touched);
	}
}

} // namespace TestPhysicsBoxTree3D

#endif // MODULE_PHYSICS_SPATIAL_ENABLED
