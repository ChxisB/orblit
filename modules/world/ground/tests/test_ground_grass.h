/**************************************************************************/
/*  test_ground_grass.h                                                   */

#pragma once

#include "../ground_grass.h"
#include "../ground_grass_surface.h"
#include "../ground_spatial.h"

#include "core/containers/hash_set.h"
#include "scene/resources/multimesh.h"
#include "tests/test_macros.h"

namespace TestGroundGrass {

static const GroundGrassSurface *find_surface(const Ground3D *in_ground) {
	for (int i = 0; i < in_ground->get_child_count(true); i++) {
		const GroundGrassSurface *surface = Object::cast_to<GroundGrassSurface>(in_ground->get_child(i, true));
		if (surface != nullptr) {
			return surface;
		}
	}
	return nullptr;
}

TEST_CASE("[Ground][GroundGrass] Every point in range has a tuft in each ring that shows there") {
	Ref<GroundGrass> grass;
	grass.instantiate();
	grass->set_range(70.0f);
	const LocalVector<Vector3i> cells = grass->make_cells();
	HashSet<Vector3i> drawn;
	for (const Vector3i &cell : cells) {
		drawn.insert(cell);
	}
	CHECK(drawn.size() == cells.size());

	// A tuft sits anywhere in its cell, and the camera anywhere in the world.
	int missing = 0;
	for (int step = 0; step < 40000; step++) {
		const Vector2 camera = Vector2(123.0f, -47.0f) + Vector2(Math::fmod(step * 0.618f, 1.0f), Math::fmod(step * 0.414f, 1.0f));
		const float away = 69.99f * Math::fmod(step * 0.7071f, 1.0f);
		const Vector2 at = camera + Vector2(away, 0.0f).rotated(step * 2.399f);
		for (int ring = 0; ring < grass->get_ring_count(); ring++) {
			// The share of the ring that shows here, as the shader reads it.
			const float outer = grass->get_ring_radius(ring);
			const float inner = ring == 0 ? 0.0f : grass->get_ring_radius(ring - 1) * (1.0f - GroundGrass::RING_FADE);
			if (away < inner || away >= outer) {
				continue;
			}
			const float side = grass->get_spacing() * float(1 << ring);
			const Vector2i cell = Vector2i((at / side).floor()) - Vector2i((camera / side + Vector2(0.5f, 0.5f)).floor());
			missing += drawn.has(Vector3i(cell.x, cell.y, ring)) ? 0 : 1;
		}
	}
	CHECK(missing == 0);
}

TEST_CASE("[Ground][GroundGrass] The default grass stays cheap") {
	Ref<GroundGrass> grass;
	grass.instantiate();
	CHECK(grass->get_ring_count() == 4);
	CHECK(grass->make_cells().size() < 28000);
}

TEST_CASE("[Ground][GroundGrass] Slots make a mask and a bad value is refused") {
	Ref<GroundGrass> grass;
	grass.instantiate();
	CHECK(grass->get_slot_mask() == 0xffffffff);
	grass->set_slots(Vector<int>({ 1, 3, 40, -1 }));
	CHECK(grass->get_slot_mask() == 0xa);

	MUTE_ERROR_PRINTING;
	grass->set_density(0.0f);
	grass->set_range(Math::NaN);
	grass->set_blade_height(-1.0f);
	grass->set_max_slope(91.0f);
	UNMUTE_ERROR_PRINTING;
	CHECK(grass->get_density() == 20.0f);
	CHECK(grass->get_range() == 80.0f);
	CHECK(grass->get_blade_height() == 0.35f);
	CHECK(grass->get_max_slope() == 40.0f);
}

TEST_CASE("[SceneTree][Ground3D] The grass node comes and goes with the grass") {
	Ground3D *ground = heap_new(Ground3D);
	CHECK(find_surface(ground) == nullptr);

	Ref<GroundGrass> grass;
	grass.instantiate();
	ground->set_grass(grass);
	const GroundGrassSurface *surface = find_surface(ground);
	REQUIRE(surface != nullptr);
	CHECK(surface->get_multimesh()->get_instance_count() == (int)grass->make_cells().size());

	grass->set_density(4.0f);
	CHECK(surface->get_multimesh()->get_instance_count() == (int)grass->make_cells().size());
	CHECK(float(surface->get_material()->get_shader_parameter("grass_spacing")) == doctest::Approx(0.5f));

	ground->set_grass(Ref<GroundGrass>());
	CHECK(find_surface(ground) == nullptr);
	heap_delete(ground);
}

} // namespace TestGroundGrass
