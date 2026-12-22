/**************************************************************************/
/*  test_entity_panel_rules.cpp                                           */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_entity_panel_rules)

#ifdef TOOLS_ENABLED

#include "editor/scene/spatial/entity_spatial_panel_rules.h"

namespace TestEntityPanelRules {

using namespace EntityPanelRules;

TEST_CASE("[Editor] Every view layout has a state code that finds it again") {
	const ViewLayout layouts[VIEW_LAYOUT_COUNT] = { ViewLayout::ONE, ViewLayout::TWO, ViewLayout::TWO_ALT, ViewLayout::THREE, ViewLayout::THREE_ALT, ViewLayout::FOUR };
	for (const ViewLayout layout : layouts) {
		ViewLayout found = ViewLayout::ONE;
		REQUIRE(find_layout_for_state_code(get_layout_state_code(layout), found));
		CHECK(found == layout);
	}
}

TEST_CASE("[Editor] The state codes of the layouts match what older editor states stored") {
	CHECK(get_layout_state_code(ViewLayout::ONE) == 1);
	CHECK(get_layout_state_code(ViewLayout::TWO) == 2);
	CHECK(get_layout_state_code(ViewLayout::THREE) == 3);
	CHECK(get_layout_state_code(ViewLayout::FOUR) == 4);
	CHECK(get_layout_state_code(ViewLayout::TWO_ALT) == 5);
	CHECK(get_layout_state_code(ViewLayout::THREE_ALT) == 6);
}

TEST_CASE("[Editor] A state code that names no layout is not found") {
	ViewLayout found = ViewLayout::THREE;
	CHECK_FALSE(find_layout_for_state_code(0, found));
	CHECK_FALSE(find_layout_for_state_code(7, found));
	CHECK_FALSE(find_layout_for_state_code(-1, found));
	CHECK(found == ViewLayout::THREE);
}

TEST_CASE("[Editor] A layout shows one to four viewports, and the last used one stays inside them") {
	CHECK(get_layout_viewport_count(ViewLayout::ONE) == 1);
	CHECK(get_layout_viewport_count(ViewLayout::TWO_ALT) == 2);
	CHECK(get_layout_viewport_count(ViewLayout::THREE) == 3);
	CHECK(get_layout_viewport_count(ViewLayout::FOUR) == 4);

	CHECK(clamp_last_used_viewport(ViewLayout::ONE, 0) == 0);
	CHECK(clamp_last_used_viewport(ViewLayout::ONE, 2) == 0);
	CHECK(clamp_last_used_viewport(ViewLayout::TWO, 1) == 1);
	CHECK(clamp_last_used_viewport(ViewLayout::TWO, 2) == 0);
	CHECK(clamp_last_used_viewport(ViewLayout::THREE_ALT, 2) == 2);
	CHECK(clamp_last_used_viewport(ViewLayout::THREE_ALT, 3) == 0);
	CHECK(clamp_last_used_viewport(ViewLayout::FOUR, 3) == 3);
}

TEST_CASE("[Editor] Texture presets map to their level pairs and back") {
	LodRange range;
	REQUIRE(find_texture_preset_lods(0, range));
	CHECK(range.min_lod == 4);
	CHECK(range.max_lod == 8);
	REQUIRE(find_texture_preset_lods(5, range));
	CHECK(range.min_lod == 0);
	CHECK(range.max_lod == 0);

	for (int preset = 0; preset < TEXTURE_PRESET_COUNT; preset++) {
		REQUIRE(find_texture_preset_lods(preset, range));
		CHECK(find_texture_preset(range.min_lod, range.max_lod) == preset);
	}
}

TEST_CASE("[Editor] A texture preset outside the list has no levels, and odd levels have no preset") {
	LodRange range;
	range.min_lod = 9;
	CHECK_FALSE(find_texture_preset_lods(-1, range));
	CHECK_FALSE(find_texture_preset_lods(TEXTURE_PRESET_COUNT, range));
	CHECK(range.min_lod == 9);
	CHECK(find_texture_preset(1, 6) == -1);
	CHECK(find_texture_preset(8, 4) == -1);
}

TEST_CASE("[Editor] The sun angles turn into a rotation and back") {
	const Vector2 rotation = get_sun_rotation(60.0, 30.0);
	CHECK(get_sun_altitude_degrees(rotation) == doctest::Approx(60.0));
	CHECK(get_sun_azimuth_degrees(rotation) == doctest::Approx(30.0));
	// An altitude of 60 degrees is stored as a negative angle.
	CHECK(rotation.x == doctest::Approx(-Math::deg_to_rad(60.0)));
}

TEST_CASE("[Editor] Dragging the sun circle turns the sun and stops at straight up and down") {
	const Vector2 start(0.1, 0.2);
	const Vector2 moved = drag_sun_rotation(start, Vector2(10, 5), 1.0);
	CHECK(moved.x == doctest::Approx(0.1 + 5 * 0.02));
	CHECK(moved.y == doctest::Approx(0.2 - 10 * 0.02));

	const Vector2 up = drag_sun_rotation(start, Vector2(0, 100000), 1.0);
	CHECK(up.x == doctest::Approx(Math::TAU / 4));
	const Vector2 down = drag_sun_rotation(start, Vector2(0, -100000), 1.0);
	CHECK(down.x == doctest::Approx(-Math::TAU / 4));

	const Vector2 scaled = drag_sun_rotation(start, Vector2(10, 0), 2.0);
	CHECK(scaled.y == doctest::Approx(0.2 - 10 * 0.04));
}

TEST_CASE("[Editor] The horizon color is between sky and ground and has less saturation") {
	const Color gray = get_horizon_color(Color(0.4, 0.4, 0.4), Color(0.4, 0.4, 0.4));
	CHECK(gray.r == doctest::Approx(gray.g));
	CHECK(gray.g == doctest::Approx(gray.b));

	const Color mixed = get_horizon_color(Color(1, 0, 0), Color(0, 0, 1));
	CHECK(mixed.r == doctest::Approx(mixed.b));
	CHECK(mixed.g > 0.0);
	CHECK(mixed.a == doctest::Approx(1.0));
}

TEST_CASE("[Editor] A node without any bounds probes from above its origin") {
	const FloorProbe probe = plan_floor_probe(Vector<ShapeBounds>(), Vector<AABB>(), Vector3(1, 2, 3));
	CHECK(probe.from.is_equal_approx(Vector3(1, 3, 3)));
	CHECK(probe.origin_height == doctest::Approx(0.0));
}

TEST_CASE("[Editor] Visual bounds give the middle of the footprint and the height of the origin above it") {
	Vector<AABB> visual;
	visual.push_back(AABB(Vector3(-1, 1, -1), Vector3(2, 2, 2)));
	visual.push_back(AABB(Vector3(3, 1, 3), Vector3(2, 2, 2)));
	const FloorProbe probe = plan_floor_probe(Vector<ShapeBounds>(), visual, Vector3(0, 4, 0));
	// The merged bounds run from -1 to 5 on X and Z, and start at Y of 1.
	CHECK(probe.from.is_equal_approx(Vector3(2, 2, 2)));
	CHECK(probe.origin_height == doctest::Approx(1.0 - 4.0));
}

TEST_CASE("[Editor] Collision bounds win over visual bounds") {
	Vector<ShapeBounds> collision;
	ShapeBounds shape;
	shape.valid = true;
	shape.bounds = AABB(Vector3(0, 0, 0), Vector3(2, 2, 2));
	collision.push_back(shape);

	Vector<AABB> visual;
	visual.push_back(AABB(Vector3(10, 10, 10), Vector3(2, 2, 2)));

	const FloorProbe probe = plan_floor_probe(collision, visual, Vector3(0, 5, 0));
	CHECK(probe.from.is_equal_approx(Vector3(1, 1, 1)));
	CHECK(probe.origin_height == doctest::Approx(0.0 - 5.0));
}

TEST_CASE("[Editor] Collision entries without a shape are skipped, and visual bounds step in when none has one") {
	Vector<ShapeBounds> collision;
	collision.push_back(ShapeBounds());
	collision.push_back(ShapeBounds());

	Vector<AABB> visual;
	visual.push_back(AABB(Vector3(0, 0, 0), Vector3(2, 2, 2)));

	const FloorProbe probe = plan_floor_probe(collision, visual, Vector3(0, 0, 0));
	CHECK(probe.from.is_equal_approx(Vector3(1, 1, 1)));
}

TEST_CASE("[Editor] A later shape joins the world origin when the first collision entry has no shape") {
	Vector<ShapeBounds> collision;
	collision.push_back(ShapeBounds());
	ShapeBounds shape;
	shape.valid = true;
	shape.bounds = AABB(Vector3(4, 4, 4), Vector3(2, 2, 2));
	collision.push_back(shape);

	const FloorProbe probe = plan_floor_probe(collision, Vector<AABB>(), Vector3(0, 0, 0));
	// The bounds run from the origin to (6, 6, 6), so the footprint is centered at 3 and sits at height 0.
	CHECK(probe.from.is_equal_approx(Vector3(3, 1, 3)));
}

} // namespace TestEntityPanelRules

#endif // TOOLS_ENABLED
