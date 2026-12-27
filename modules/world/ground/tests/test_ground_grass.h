/**************************************************************************/
/*  test_ground_grass.h                                                   */

#pragma once

#include "../ground_grass.h"
#include "../ground_grass_shader.h"
#include "../ground_grass_surface.h"
#include "../ground_palette.h"
#include "../ground_spatial.h"

#include "core/containers/hash_set.h"
#include "core/object/callable_mp.h"
#include "scene/resources/multimesh.h"
#include "scene/resources/world_wind.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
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

TEST_CASE("[Stage][Ground][Ground3D] The grass node comes and goes with the grass") {
	Ground3D *ground = heap_new(Ground3D);
	CHECK(find_surface(ground) == nullptr);

	Ref<GroundGrass> grass;
	grass.instantiate();
	ground->set_grass(grass);
	const GroundGrassSurface *surface = find_surface(ground);
	REQUIRE(surface != nullptr);
	CHECK(surface->get_multimesh()->get_instance_count() == (int)grass->make_cells().size());
	CHECK(surface->get_gi_mode() == GeometryInstance3D::GI_MODE_DISABLED);

	grass->set_density(4.0f);
	CHECK(surface->get_multimesh()->get_instance_count() == (int)grass->make_cells().size());
	CHECK(float(surface->get_material()->get_shader_parameter("grass_spacing")) == doctest::Approx(0.5f));

	ground->set_grass(Ref<GroundGrass>());
	CHECK(find_surface(ground) == nullptr);
	heap_delete(ground);
}

TEST_CASE("[Stage][Ground][Ground3D] A change of look keeps the tufts") {
	Ground3D *ground = heap_new(Ground3D);
	Ref<GroundGrass> grass;
	grass.instantiate();
	ground->set_grass(grass);
	const GroundGrassSurface *surface = find_surface(ground);
	REQUIRE(surface != nullptr);
	const Ref<MultiMesh> tufts = surface->get_multimesh();

	grass->set_wind(Vector2(1.0f, 0.0f));
	grass->set_tip_color(Color(1, 0, 0));
	CHECK(surface->get_multimesh() == tufts);
	CHECK(Vector2(surface->get_material()->get_shader_parameter("wind")) == Vector2(1.0f, 0.0f));

	grass->set_range(40.0f);
	CHECK(surface->get_multimesh() != tufts);
	heap_delete(ground);
}

TEST_CASE("[Stage][Ground][Ground3D] A child can set the grass while the ground starts") {
	Ground3D *ground = heap_new(Ground3D);
	Entity *child = heap_new(Entity);
	ground->add_child(child);
	Ref<GroundGrass> grass;
	grass.instantiate();
	child->connect(SCENE_NAME(started), member_callable(ground, &Ground3D::set_grass).bind(grass));
	Stage::get_singleton()->get_root()->add_child(ground);
	CHECK(find_surface(ground) != nullptr);
	heap_delete(ground);
}

TEST_CASE("[Stage][Ground][Ground3D] A child can turn the grass off while the ground starts") {
	Ground3D *ground = heap_new(Ground3D);
	Entity *child = heap_new(Entity);
	ground->add_child(child);
	Ref<GroundGrass> grass;
	grass.instantiate();
	ground->set_grass(grass);
	child->connect(SCENE_NAME(started), member_callable(ground, &Ground3D::set_grass).bind(Ref<GroundGrass>()));
	Stage::get_singleton()->get_root()->add_child(ground);
	Stage::get_singleton()->process(0.1);
	CHECK(find_surface(ground) == nullptr);
	heap_delete(ground);
}

TEST_CASE("[Stage][Ground][Ground3D] Gusts move on from where they are when the wind turns") {
	Ground3D *ground = heap_new(Ground3D);
	Ref<GroundGrass> grass;
	grass.instantiate();
	grass->set_wind(Vector2(1.0f, 0.0f));
	ground->set_grass(grass);
	Stage::get_singleton()->get_root()->add_child(ground);
	const GroundGrassSurface *surface = find_surface(ground);
	REQUIRE(surface != nullptr);

	Stage::get_singleton()->process(0.5);
	const Vector2 before = surface->get_material()->get_shader_parameter("drift");
	CHECK(before.x > 0.0f);
	grass->set_wind(Vector2(0.0f, 1.0f));
	Stage::get_singleton()->process(0.5);
	const Vector2 after = surface->get_material()->get_shader_parameter("drift");
	CHECK(after.x == doctest::Approx(before.x));
	CHECK(after.y > 0.0f);
	heap_delete(ground);
}

TEST_CASE("[Stage][Ground][Ground3D] The world's wind takes over the grass while it blows") {
	Ground3D *ground = heap_new(Ground3D);
	Ref<GroundGrass> grass;
	grass.instantiate();
	grass->set_wind(Vector2(1.0f, 0.0f));
	ground->set_grass(grass);
	Stage::get_singleton()->get_root()->add_child(ground);
	const GroundGrassSurface *surface = find_surface(ground);
	REQUIRE(surface != nullptr);

	WorldWind::State blowing;
	blowing.velocity = Vector3(0, 0, 8);
	WorldWind::set_state(blowing);
	Stage::get_singleton()->process(0.5);
	CHECK(Vector2(surface->get_material()->get_shader_parameter("wind")).is_equal_approx(Vector2(0.0f, 0.8f)));
	const Vector2 drift = surface->get_material()->get_shader_parameter("drift");
	CHECK(drift.x == doctest::Approx(0.0));
	CHECK(drift.y > 0.0f);

	WorldWind::set_state(WorldWind::State());
	Stage::get_singleton()->process(0.5);
	CHECK(Vector2(surface->get_material()->get_shader_parameter("wind")) == Vector2(1.0f, 0.0f));
	heap_delete(ground);
}

TEST_CASE("[Ground][GroundGrass] The grass takes the world's weather") {
	const String code = GroundGrassShader::get_code();
	CHECK(code.contains("orblit_surface_weather.x"));
	CHECK_FALSE(code.contains("// weather"));
}

TEST_CASE("[Stage][Ground][Ground3D] Grass follows the slots of a palette with no textures") {
	Ground3D *ground = heap_new(Ground3D);
	Ref<GroundGrass> grass;
	grass.instantiate();
	ground->set_grass(grass);
	Ref<GroundPalette> palette;
	palette.instantiate();
	TypedArray<GroundSlot> slots;
	slots.resize(2);
	palette->set_slots(slots);
	ground->set_palette(palette);
	const GroundGrassSurface *surface = find_surface(ground);
	REQUIRE(surface != nullptr);
	CHECK(int(surface->get_material()->get_shader_parameter("slot_count")) == 2);
	heap_delete(ground);
}

} // namespace TestGroundGrass
