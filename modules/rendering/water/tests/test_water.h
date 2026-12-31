/**************************************************************************/
/*  test_water.h                                                          */

#pragma once

#include "../river_3d.h"
#include "../river_bake.h"
#include "../water_3d.h"
#include "../water_ripples.h"
#include "../water_shader.h"
#include "../water_system.h"
#include "../water_waves.h"

#include "core/math/random_pcg.h"
#include "core/os/os.h"
#include "scene/resources/curve.h"
#include "scene/resources/material.h"
#include "scene/resources/prefab.h"
#include "scene/resources/texture.h"
#include "scene/resources/world_wind.h"
#include "scene/spatial/camera_spatial.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "systems/rendering/shader_language.h"
#include "systems/rendering/shader_types.h"
#include "tests/test_macros.h"

namespace TestWater {

static Ref<Curve3D> straight_curve(float in_length_arg) {
	Ref<Curve3D> curve;
	curve.instantiate();
	curve->add_point(Vector3());
	curve->add_point(Vector3(0, 0, -in_length_arg));
	return curve;
}

static Ref<Curve3D> bent_curve() {
	Ref<Curve3D> curve;
	curve.instantiate();
	curve->add_point(Vector3(), Vector3(), Vector3(0, 0, -8));
	curve->add_point(Vector3(-20, 0, -20), Vector3(0, 0, 8), Vector3());
	return curve;
}

static float read_steps(const MeshInstance3D *in_water) {
	const Ref<ShaderMaterial> material = in_water->get_material_override();
	return material->get_shader_parameter("poly_steps");
}

static void check_compiles(const String &in_code_arg) {
	ShaderLanguage language;
	ShaderLanguage::ShaderCompileInfo info;
	info.functions = ShaderTypes::get_singleton()->get_functions(RenderingSystemEnums::SHADER_SPATIAL);
	info.render_modes = ShaderTypes::get_singleton()->get_modes(RenderingSystemEnums::SHADER_SPATIAL);
	info.shader_types = ShaderTypes::get_singleton()->get_types();
	CHECK_MESSAGE(language.compile(in_code_arg, info) == OK, language.get_error_text());
}

static void run_ripples(WaterRipples &out_ripples, double in_seconds) {
	for (int i = 0; i < int(in_seconds / WaterRipples::STEP); i++) {
		out_ripples.advance(WaterRipples::STEP);
	}
}

// The sum of the squared heights inside a square round the origin.
static float ripple_energy(const WaterRipples &in_ripples, float in_half) {
	float sum = 0.0f;
	for (float x = -in_half; x <= in_half; x += 0.5f) {
		for (float y = -in_half; y <= in_half; y += 0.5f) {
			const float height = in_ripples.height_at(Vector2(x, y));
			sum += height * height;
		}
	}
	return sum;
}

TEST_CASE("[WaterRipples] A push makes rings that spread and die away") {
	WaterRipples ripples;
	CHECK_FALSE(ripples.is_awake());
	ripples.push(Vector2(), 1.0f, 0.2f);
	REQUIRE(ripples.is_awake());
	CHECK(ripples.height_at(Vector2()) == doctest::Approx(-0.2f).epsilon(0.1));
	CHECK_EQ(ripples.height_at(Vector2(6, 0)), 0.0f);
	// Two seconds carry the first ring six meters.
	run_ripples(ripples, 2.0);
	float ring = 0.0f;
	for (float x = 4.0f; x <= 7.0f; x += 0.25f) {
		ring = MAX(ring, Math::abs(ripples.height_at(Vector2(x, 0))));
	}
	CHECK_GT(ring, 0.002f);
	run_ripples(ripples, 60.0);
	CHECK_FALSE(ripples.is_awake());
	CHECK_EQ(ripples.height_at(Vector2()), 0.0f);
}

TEST_CASE("[WaterRipples] Gentle pushes build up and a far one leaves the grid alone") {
	WaterRipples ripples;
	// A slow hull pushes under two millimeters a step, and a frame may step twice between pushes.
	ripples.push(Vector2(), 1.0f, 0.001f);
	run_ripples(ripples, 2.5 * WaterRipples::STEP);
	CHECK(ripples.is_awake());
	run_ripples(ripples, 60.0);
	CHECK_FALSE(ripples.is_awake());

	// Once the grid knows what is looked at, a push out of sight does not claim it.
	ripples.follow(Vector2());
	ripples.push(Vector2(100, 0), 1.0f, 0.2f);
	CHECK_FALSE(ripples.is_awake());
	ripples.push(Vector2(10, 0), 1.0f, 0.2f);
	REQUIRE(ripples.is_awake());
	CHECK_EQ(ripples.get_origin(), Vector2(-16, -16));
	CHECK_LT(ripples.height_at(Vector2(10, 0)), -0.1f);
}

TEST_CASE("[WaterRipples] The grid follows the focus and keeps the water where it was") {
	WaterRipples ripples;
	ripples.push(Vector2(2, 1), 1.0f, 0.2f);
	run_ripples(ripples, 0.25);
	const float before = ripples.height_at(Vector2(3, 1));
	REQUIRE_NE(before, 0.0f);
	const Vector2 origin = ripples.get_origin();
	ripples.follow(Vector2(6, 3));
	CHECK_NE(ripples.get_origin(), origin);
	CHECK_EQ(ripples.height_at(Vector2(3, 1)), before);
	// Far off, the old water falls from the grid.
	ripples.follow(Vector2(500, 0));
	CHECK_EQ(ripples.height_at(Vector2(3, 1)), 0.0f);
}

TEST_CASE("[WaterRipples] The shore of a pool turns waves back") {
	WaterRipples pool;
	pool.reset(32.0f, Rect2(-4, -4, 8, 8));
	WaterRipples open;
	pool.push(Vector2(), 1.0f, 0.2f);
	open.push(Vector2(), 1.0f, 0.2f);
	run_ripples(pool, 4.0);
	run_ripples(open, 4.0);
	CHECK_GT(ripple_energy(pool, 4.0f), 3.0f * ripple_energy(open, 4.0f));
}

TEST_CASE("[WaterRipples] A push off the water does nothing") {
	WaterRipples ripples;
	ripples.reset(32.0f, Rect2(-4, -4, 8, 8));
	ripples.push(Vector2(10, 0), 1.0f, 0.2f);
	CHECK_FALSE(ripples.is_awake());
}

TEST_CASE("[WaterRipples] A texel holds the height the lookup gives at its middle") {
	WaterRipples ripples;
	ripples.push(Vector2(1, 2), 1.0f, 0.2f);
	run_ripples(ripples, 0.5);
	const Vector<uint8_t> data = ripples.texels();
	REQUIRE_EQ(data.size(), WaterRipples::CELLS * WaterRipples::CELLS * 8);
	const uint16_t *texel = reinterpret_cast<const uint16_t *>(data.ptr());
	const float cell = ripples.get_span() / WaterRipples::CELLS;
	for (const int x : { 62, 70 }) {
		const Vector2 middle = ripples.get_origin() + Vector2(x + 0.5f, 66.5f) * cell;
		const float stored = Math::half_to_float(texel[(66 * WaterRipples::CELLS + x) * 4]);
		CHECK(stored == doctest::Approx(ripples.height_at(middle)).epsilon(0.01));
	}
}

TEST_CASE("[WaterWaves] The number of waves follows the renderer") {
	CHECK_EQ(WaterWaves::terms_for_renderer("forward_plus"), 8);
	CHECK_EQ(WaterWaves::terms_for_renderer("mobile"), 4);
	CHECK_EQ(WaterWaves::terms_for_renderer("gl_compatibility"), 3);
}

TEST_CASE("[WaterWaves] A table is made valid whatever the settings") {
	WaterWaveSettings settings;
	settings.height = -2.0f;
	settings.wavelength = 0.0f;
	settings.steepness = 5.0f;
	const WaterWaves waves(settings, 99);
	CHECK_EQ(waves.get_terms().size(), WaterWaves::MAX_TERMS);
	float reach = 0.0f;
	for (const WaterWaves::Term &term : waves.get_terms()) {
		CHECK_EQ(term.amplitude, 0.0f);
		reach += term.lean * term.k;
	}
	CHECK_LE(reach, 1.0f + 0.0001f);
	CHECK_EQ(WaterWaves(settings, 0).get_terms().size(), 1);
}

TEST_CASE("[WaterWaves] The lookup finds the height the shader draws at 1000 random points") {
	WaterWaveSettings settings;
	settings.steepness = 0.5f;
	for (const int count : { 3, 4, 8 }) {
		const WaterWaves waves(settings, count);
		RandomPCG random(7);
		float worst = 0.0f;
		for (int i = 0; i < 1000; i++) {
			const Vector2 rest(random.random(-200.0f, 200.0f), random.random(-200.0f, 200.0f));
			const double time = random.random(0.0f, 600.0f);
			const Vector3 moved = waves.displacement(rest, time);
			const float found = waves.height_at(rest + Vector2(moved.x, moved.z), time);
			worst = MAX(worst, Math::abs(found - moved.y));
		}
		CHECK_LT(worst, 0.02f * settings.height);
	}
}

TEST_CASE("[WaterWaves] Flat settings give a flat sea") {
	WaterWaveSettings settings;
	settings.height = 0.0f;
	const WaterWaves waves(settings, 8);
	CHECK_EQ(waves.height_at(Vector2(3, 4), 12.0), 0.0f);
}

TEST_CASE("[WaterWaves] An ocean table follows the renderer and keeps the height and steepness") {
	CHECK_EQ(WaterWaves::ocean_terms_for_renderer("forward_plus"), 32);
	CHECK_EQ(WaterWaves::ocean_terms_for_renderer("mobile"), 16);
	CHECK_EQ(WaterWaves::ocean_terms_for_renderer("gl_compatibility"), 8);
	WaterWaveSettings settings;
	settings.height = 2.0f;
	settings.wavelength = 60.0f;
	settings.steepness = 0.6f;
	for (const int count : { 8, 16, 32 }) {
		const WaterWaves waves = WaterWaves::ocean(settings, count, 0.01f);
		REQUIRE_EQ(waves.get_terms().size(), count);
		float energy = 0.0f;
		float reach = 0.0f;
		float last_k = 0.0f;
		for (const WaterWaves::Term &term : waves.get_terms()) {
			CHECK_GE(term.k, last_k);
			last_k = term.k;
			energy += term.amplitude * term.amplitude * 0.5f;
			reach += term.lean * term.k;
		}
		// The significant wave height is four standard deviations of the surface.
		CHECK(4.0f * Math::sqrt(energy) == doctest::Approx(settings.height));
		CHECK(reach == doctest::Approx(settings.steepness));
	}
}

TEST_CASE("[WaterWaves] The lookup finds the drawn height on an ocean") {
	WaterWaveSettings settings;
	settings.height = 2.0f;
	settings.wavelength = 60.0f;
	settings.steepness = 0.6f;
	const WaterWaves waves = WaterWaves::ocean(settings, WaterWaves::MAX_OCEAN_TERMS, 1.0f);
	RandomPCG random(7);
	float worst = 0.0f;
	for (int i = 0; i < 1000; i++) {
		const Vector2 rest(random.random(-500.0f, 500.0f), random.random(-500.0f, 500.0f));
		const double time = random.random(0.0f, 600.0f);
		const Vector3 moved = waves.displacement(rest, time);
		const float found = waves.height_at(rest + Vector2(moved.x, moved.z), time);
		worst = MAX(worst, Math::abs(found - moved.y));
	}
	CHECK_LT(worst, 0.02f * settings.height);
}

TEST_CASE("[WaterWaves] An ocean leaves out the waves its cells cannot draw") {
	const WaterWaveSettings settings;
	const WaterWaves coarse = WaterWaves::ocean(settings, 16, 1000.0f);
	CHECK_EQ(coarse.height_at(Vector2(3, 4), 12.0), 0.0f);
}

TEST_CASE("[WaterWaves] The fold spread says how far the waves squeeze the surface") {
	WaterWaveSettings settings;
	settings.steepness = 0.5f;
	CHECK(WaterWaves(settings, 8).fold_spread(0.0f) == doctest::Approx(0.125f));
	// Cells too coarse for any wave leave nothing squeezed.
	CHECK_EQ(WaterWaves(settings, 8).fold_spread(1000.0f), 0.0f);
	CHECK(WaterWaves(settings, 8).fold_spread(1.0f) < 0.125f);
	settings.steepness = 0.0f;
	CHECK_EQ(WaterWaves(settings, 8).fold_spread(0.0f), 0.0f);
}

TEST_CASE("[WaterShader] Only steep water glows and foams") {
	const WaterShader::Crest pond = WaterShader::crest_for({ 0.125f, 0.005f, 1.0f, 0.5f });
	CHECK_EQ(pond.light, 0.0f);
	CHECK_EQ(pond.foam_gain, 0.0f);
	const WaterShader::Crest storm = WaterShader::crest_for({ 0.125f, 0.1f, 1.0f, 0.5f });
	CHECK(storm.fold_scale == doctest::Approx(8.0f));
	CHECK_EQ(storm.light, 1.0f);
	CHECK_EQ(storm.foam_gain, 1.0f);
	CHECK(storm.foam_from == doctest::Approx(1.5f));
	CHECK_EQ(WaterShader::crest_for({ 0.0f, 0.1f, 1.0f, 0.5f }).fold_scale, 0.0f);
}

TEST_CASE("[Stage][Water3D] Crest light and foam follow the waves and the settings") {
	Water3D *water = heap_new(Water3D);
	water->set_wave_height(1.2f);
	const Ref<ShaderMaterial> material = water->get_material_override();
	CHECK(float(material->get_shader_parameter("foam_gain")) == doctest::Approx(1.0f));
	CHECK(float(material->get_shader_parameter("crest_light")) == doctest::Approx(1.0f));
	water->set_crest_foam(0.0f);
	water->set_crest_light(2.0f);
	CHECK_EQ(float(material->get_shader_parameter("foam_gain")), 0.0f);
	CHECK(float(material->get_shader_parameter("crest_light")) == doctest::Approx(2.0f));
	water->set_wave_height(0.0f);
	CHECK_EQ(float(material->get_shader_parameter("crest_light")), 0.0f);
	heap_delete(water);
}

TEST_CASE("[Stage][Water3D] Caustics reach the water and river shaders") {
	Water3D *water = heap_new(Water3D);
	River3D *river = heap_new(River3D);
	for (GeometryInstance3D *body : { static_cast<GeometryInstance3D *>(water), static_cast<GeometryInstance3D *>(river) }) {
		const Ref<ShaderMaterial> material = body->get_material_override();
		CHECK_EQ(float(material->get_shader_parameter("caustics")), 1.0f);
	}
	water->set_caustics(-1.0f);
	river->set_caustics(2.0f);
	CHECK_EQ(water->get_caustics(), 0.0f);
	CHECK_EQ(float(Ref<ShaderMaterial>(water->get_material_override())->get_shader_parameter("caustics")), 0.0f);
	CHECK_EQ(float(Ref<ShaderMaterial>(river->get_material_override())->get_shader_parameter("caustics")), 2.0f);
	heap_delete(river);
	heap_delete(water);
}

TEST_CASE("[Stage][Water3D] A layer over the view draws the water from inside") {
	Water3D *water = heap_new(Water3D);
	CHECK(water->has_underwater());
	MeshInstance3D *layer = Object::cast_to<MeshInstance3D>(water->get_child(0, true));
	REQUIRE(layer);
	CHECK(layer->is_visible());
	const Ref<ShaderMaterial> material = layer->get_material_override();
	water->set_deep_color(Color(1, 0, 0));
	water->set_size(Vector2(10, 6));
	CHECK_EQ(Color(material->get_shader_parameter("deep_color")), Color(1, 0, 0));
	CHECK_EQ(Vector2(material->get_shader_parameter("half_size")), Vector2(5, 3));
	// The layer reads the surface on the same grid as the mesh draws it.
	water->set_cell_size(3);
	CHECK_EQ(Vector2(material->get_shader_parameter("grid_origin")), Vector2(-5, -3));
	CHECK_EQ(Vector2(material->get_shader_parameter("grid_cell")), Vector2(2.5, 3));
	water->set_ocean(true);
	CHECK_EQ(Vector2(material->get_shader_parameter("half_size")), Vector2(-1, -1));
	water->set_underwater(false);
	CHECK_FALSE(layer->is_visible());
	heap_delete(water);
}

TEST_CASE("[Stage][Water3D] A camera that leaves the water out gets no fog from it") {
	Water3D *water = heap_new(Water3D);
	const MeshInstance3D *layer = Object::cast_to<MeshInstance3D>(water->get_child(0, true));
	REQUIRE(layer);
	water->set_layer_mask(2);
	Stage::get_singleton()->get_root()->add_child(water);
	CHECK_EQ(layer->get_layer_mask(), 2u);
	water->set_layer_mask(4);
	water->notification(Entity::NOTIFICATION_INTERNAL_FRAME);
	CHECK_EQ(layer->get_layer_mask(), 4u);
	heap_delete(water);
}

TEST_CASE("[WaterShader] The sea shader compiles for every renderer") {
	for (const int count : { 8, 16, 32 }) {
		const String code = WaterShader::sea_code(count, 16);
		CHECK_FALSE(code.contains(WaterShader::TERMS_MARK));
		CHECK_FALSE(code.contains(WaterShader::STEPS_MARK));
		check_compiles(code);
	}
}

TEST_CASE("[WaterShader] The renderer decides how far a reflection searches") {
	CHECK_EQ(WaterShader::reflect_steps_for_renderer("forward_plus"), 16);
	CHECK_EQ(WaterShader::reflect_steps_for_renderer("mobile"), 8);
	CHECK_EQ(WaterShader::reflect_steps_for_renderer("gl_compatibility"), 0);
}

TEST_CASE("[Stage][Water3D] Reflections are on until they are turned off") {
	Water3D *water = heap_new(Water3D);
	const Ref<ShaderMaterial> material = water->get_material_override();
	CHECK(water->has_reflections());
	water->set_reflections(false);
	CHECK_EQ(bool(material->get_shader_parameter("reflections")), false);
	heap_delete(water);

	River3D *river = heap_new(River3D);
	CHECK(river->has_reflections());
	river->set_reflections(false);
	const Ref<ShaderMaterial> flow = river->get_material_override();
	CHECK_EQ(bool(flow->get_shader_parameter("reflections")), false);
	heap_delete(river);
}

TEST_CASE("[Stage][Water3D] An ocean has no edge and draws the clipmap") {
	Water3D *water = heap_new(Water3D);
	Stage::get_singleton()->get_root()->add_child(water);
	CHECK(Math::is_nan(water->get_height_at(Vector3(5000, 0, 5000))));
	water->set_ocean(true);
	CHECK_FALSE(Math::is_nan(water->get_height_at(Vector3(5000, 0, 5000))));
	// Only the shader places the sea's vertices, so no mesh is there to pick or bake.
	CHECK(water->get_mesh().is_null());
	CHECK(water->get_base().is_valid());
	water->set_ocean(false);
	CHECK(Math::is_nan(water->get_height_at(Vector3(5000, 0, 5000))));
	const Ref<PlaneMesh> plane = water->get_mesh();
	CHECK(plane.is_valid());
	heap_delete(water);
}

TEST_CASE("[Stage][Water3D] An ocean asks for no mesh and keeps the other warnings") {
	Water3D *water = heap_new(Water3D);
	water->set_ocean(true);
	CHECK(water->get_configuration_warnings().is_empty());
	water->set_visibility_range_begin(10.0f);
	water->set_visibility_range_end(5.0f);
	CHECK_EQ(water->get_configuration_warnings().size(), 1);
	heap_delete(water);
}

// A material keeps its values only when the shader it is given already has code.
TEST_CASE("[Stage][Water3D] A new surface gives the material a new shader with code") {
	Water3D *water = heap_new(Water3D);
	const Ref<ShaderMaterial> material = water->get_material_override();
	const Ref<Shader> lake = material->get_shader();
	water->set_ocean(true);
	CHECK(material->get_shader() != lake);
	CHECK_FALSE(material->get_shader()->get_code().is_empty());
	heap_delete(water);
}

TEST_CASE("[WaterShader] The lake and river shaders compile") {
	for (const int count : { 3, 4, 8 }) {
		check_compiles(WaterShader::lake_code(count, 8));
		check_compiles(WaterShader::underwater_code(count));
	}
	for (const int steps : { 0, 8, 16 }) {
		check_compiles(WaterShader::river_code(steps));
	}
}

TEST_CASE("[WaterShader] A river shows every back face, as it has no waves to hide") {
	CHECK_FALSE(WaterShader::river_code(8).contains("discard"));
	CHECK(WaterShader::lake_code(4, 8).contains("discard"));
}

TEST_CASE("[WaterShader] All three shaders draw the surface from below") {
	for (const String &code : { WaterShader::lake_code(4, 8), WaterShader::sea_code(8, 8), WaterShader::river_code(8) }) {
		CHECK(code.contains("cull_disabled"));
		CHECK(code.contains("if (!FRONT_FACING) {"));
	}
}

TEST_CASE("[WaterShader] Both shaders read the step count and are smooth with none") {
	// The style is a uniform, so one compile covers both styles.
	CHECK(WaterShader::lake_code(4, 12).contains("uniform float poly_steps = 0.0;"));
	CHECK(WaterShader::river_code(12).contains("uniform float poly_steps = 0.0;"));
	CHECK(WaterShader::lake_code(4, 12).contains("dFdx(VERTEX)"));
	CHECK(WaterShader::river_code(12).contains("dFdx(VERTEX)"));
}

TEST_CASE("[WaterShader] The lake table is as long as the renderer draws") {
	const String code = WaterShader::lake_code(4, 12);
	CHECK(code.contains("uniform vec4 wave_dir[4];"));
	CHECK(code.contains("i < 4;"));
	CHECK_FALSE(code.contains(WaterShader::TERMS_MARK));
}

TEST_CASE("[RiverBake] A straight river runs down its curve") {
	const RiverBake bake(*straight_curve(10.0f).ptr(), 4.0f, 1.0f);
	REQUIRE_EQ(bake.get_sample_count(), 11);
	CHECK(bake.get_samples()[5].flow.is_equal_approx(Vector3(0, 0, -1)));
	CHECK_EQ(bake.get_samples()[5].speed, 1.0f);
	CHECK_EQ(bake.get_map_data().size(), 11 * RiverBake::ACROSS * 3);
	CHECK(bake.get_distance(10) == doctest::Approx(10.0f));
}

TEST_CASE("[RiverBake] A bake of the same river twice gives the same bytes") {
	const Ref<Curve3D> curve = bent_curve();
	const RiverBake first(*curve.ptr(), 4.0f, 0.5f);
	const RiverBake second(*curve.ptr(), 4.0f, 0.5f);
	CHECK(first.get_map_data() == second.get_map_data());
}

TEST_CASE("[RiverBake] A bend slows the water and whitens it") {
	const RiverBake bent(*bent_curve().ptr(), 4.0f, 1.0f);
	const RiverBake straight(*straight_curve(20.0f).ptr(), 4.0f, 1.0f);
	float slowest = 1.0f;
	for (const RiverBake::Sample &sample : bent.get_samples()) {
		slowest = MIN(slowest, sample.speed);
	}
	CHECK_LT(slowest, 1.0f);
	int bent_foam = 0;
	int straight_foam = 0;
	for (int i = 2; i < bent.get_map_data().size(); i += 3) {
		bent_foam += bent.get_map_data()[i];
	}
	for (int i = 2; i < straight.get_map_data().size(); i += 3) {
		straight_foam += straight.get_map_data()[i];
	}
	CHECK_GT(bent_foam / bent.get_sample_count(), straight_foam / straight.get_sample_count());
}

TEST_CASE("[RiverBake] The sample count stops at the cap") {
	const RiverBake bake(*straight_curve(100000.0f).ptr(), 4.0f, 0.1f);
	CHECK_EQ(bake.get_sample_count(), RiverBake::MAX_SAMPLES);
}

TEST_CASE("[RiverBake] A river with no length has no samples and no flow map") {
	Ref<Curve3D> curve;
	curve.instantiate();
	const RiverBake bake(*curve.ptr(), 4.0f, 1.0f);
	CHECK_EQ(bake.get_sample_count(), 0);
	CHECK(bake.make_flow_map().is_null());
	CHECK_FALSE(bake.read(Vector3()).over_water);
}

TEST_CASE("[RiverBake] The lookup reads the banks and the middle") {
	const RiverBake bake(*straight_curve(20.0f).ptr(), 4.0f, 1.0f);
	const WaterReading middle = bake.read(Vector3(0, 5, -10));
	REQUIRE(middle.over_water);
	CHECK(middle.flow.is_equal_approx(Vector3(0, 0, -1)));
	const WaterReading bank = bake.read(Vector3(1.9f, 0, -10));
	REQUIRE(bank.over_water);
	CHECK_LT(bank.flow.length(), middle.flow.length());
	CHECK_FALSE(bake.read(Vector3(2.5f, 0, -10)).over_water);
	CHECK_FALSE(bake.read(Vector3(0, 0, 3)).over_water);
}

TEST_CASE("[Stage][Water3D] A lake answers the height of its surface and registers while on stage") {
	Water3D *lake = heap_new(Water3D);
	lake->set_size(Vector2(20, 20));
	lake->set_wave_height(0.0f);
	lake->set_position(Vector3(0, 3, 0));
	CHECK_EQ(WaterSystem::get_singleton()->get_surface_count(), 0);
	Stage::get_singleton()->get_root()->add_child(lake);
	CHECK_EQ(WaterSystem::get_singleton()->get_surface_count(), 1);
	CHECK(lake->get_height_at(Vector3(4, 0, -4)) == doctest::Approx(3.0f));
	CHECK(Math::is_nan(lake->get_height_at(Vector3(40, 0, 0))));
	CHECK(WaterSystem::get_singleton()->is_over_water(Vector3(0, 9, 0)));
	CHECK(WaterSystem::get_singleton()->get_flow_at(Vector3(0, 0, 0)).is_zero_approx());
	Stage::get_singleton()->get_root()->remove_child(lake);
	CHECK_EQ(WaterSystem::get_singleton()->get_surface_count(), 0);
	CHECK_FALSE(WaterSystem::get_singleton()->is_over_water(Vector3(0, 9, 0)));
	heap_delete(lake);
}

TEST_CASE("[Stage][Water3D] The grid stops at the cap and the settings are made valid") {
	Water3D *lake = heap_new(Water3D);
	lake->set_size(Vector2(100000, -4));
	lake->set_cell_size(0.0f);
	CHECK_GT(lake->get_size().y, 0.0f);
	CHECK_GT(lake->get_cell_size(), 0.0f);
	const Ref<PlaneMesh> plane = lake->get_mesh();
	CHECK_EQ(plane->get_subdivide_width(), Water3D::MAX_CELLS - 1);
	lake->set_steepness(4.0f);
	CHECK_EQ(lake->get_steepness(), 1.0f);
	heap_delete(lake);
}

TEST_CASE("[Stage][Water3D] A moving lake lifts a point the way the table says") {
	Water3D *lake = heap_new(Water3D);
	lake->set_size(Vector2(50, 50));
	lake->set_time(5.0);
	Stage::get_singleton()->get_root()->add_child(lake);
	const WaterWaves waves(WaterWaveSettings(), lake->get_wave_count());
	CHECK(lake->get_height_at(Vector3(2, 0, 3)) == doctest::Approx(waves.height_at(Vector2(2, 3), 5.0)));
	Stage::get_singleton()->get_root()->remove_child(lake);
	heap_delete(lake);
}

TEST_CASE("[Stage][Water3D] The waves run with the world's wind and return when it drops") {
	Water3D *lake = heap_new(Water3D);
	Stage::get_singleton()->get_root()->add_child(lake);
	// Paused water keeps still, but still turns with the wind.
	lake->set_time_scale(0.0f);
	CHECK(lake->is_internal_frame_enabled());
	lake->set_time(5.0);
	const Vector3 point(2, 0, 3);
	const float own = lake->get_height_at(point);

	WorldWind::State blowing;
	blowing.velocity = Vector3(0, 0, 8);
	WorldWind::set_state(blowing);
	lake->notification(Entity::NOTIFICATION_INTERNAL_FRAME);
	lake->set_time(5.0);
	WaterWaveSettings turned;
	turned.direction = Math::PI / 2;
	const WaterWaves along(turned, lake->get_wave_count());
	CHECK(lake->get_height_at(point) == doctest::Approx(along.height_at(Vector2(2, 3), 5.0)));
	CHECK(lake->get_wind_direction() == doctest::Approx(0.0f));

	WorldWind::set_state(WorldWind::State());
	lake->notification(Entity::NOTIFICATION_INTERNAL_FRAME);
	lake->set_time(5.0);
	CHECK(lake->get_height_at(point) == doctest::Approx(own));
	heap_delete(lake);
}

TEST_CASE("[Stage][River3D] A new river has a strip and the lookup follows its flow") {
	River3D *river = heap_new(River3D);
	river->set_flow_speed(2.0f);
	CHECK(river->get_curve().is_null());
	Stage::get_singleton()->get_root()->add_child(river);
	CHECK_GE(river->get_sample_count(), 2);
	const Ref<ArrayMesh> strip = river->get_mesh();
	CHECK_EQ(strip->get_surface_count(), 1);
	const Vector3 flow = WaterSystem::get_singleton()->get_flow_at(Vector3(0, 0, -10));
	CHECK(flow.is_equal_approx(Vector3(0, 0, -2)));
	CHECK(WaterSystem::get_singleton()->get_height_at(Vector3(0, 7, -10)) == doctest::Approx(0.0f));
	CHECK(WaterSystem::get_singleton()->get_flow_at(Vector3(30, 0, -10)).is_zero_approx());
	Stage::get_singleton()->get_root()->remove_child(river);
	heap_delete(river);
}

TEST_CASE("[Stage][River3D] A river keeps the curve it was given when it enters the stage") {
	River3D *river = heap_new(River3D);
	river->set_curve(straight_curve(5.0f));
	Stage::get_singleton()->get_root()->add_child(river);
	CHECK(river->get_curve()->get_point_position(1).is_equal_approx(Vector3(0, 0, -5)));
	Stage::get_singleton()->get_root()->remove_child(river);
	heap_delete(river);
}

TEST_CASE("[Stage][Water3D] A lake is smooth until it is given the low poly style") {
	Water3D *lake = heap_new(Water3D);
	CHECK(lake->get_style() == Water3D::STYLE_SMOOTH);
	CHECK_EQ(read_steps(lake), 0.0f);
	lake->set_style(Water3D::STYLE_LOW_POLY);
	CHECK_GT(lake->get_color_steps(), 1);
	CHECK_EQ(read_steps(lake), float(lake->get_color_steps()));
	lake->set_color_steps(7);
	CHECK_EQ(read_steps(lake), 7.0f);
	lake->set_color_steps(-3);
	CHECK_EQ(lake->get_color_steps(), 2);
	CHECK_EQ(read_steps(lake), 2.0f);
	lake->set_style(Water3D::STYLE_SMOOTH);
	CHECK_EQ(read_steps(lake), 0.0f);
	CHECK_EQ(lake->get_color_steps(), 2);
	heap_delete(lake);
}

TEST_CASE("[Stage][Water3D] The low poly style and a coarse grid leave the height of the water as it was") {
	Water3D *lake = heap_new(Water3D);
	lake->set_size(Vector2(50, 50));
	lake->set_time(5.0);
	Stage::get_singleton()->get_root()->add_child(lake);
	const float smooth = lake->get_height_at(Vector3(2, 0, 3));
	lake->set_style(Water3D::STYLE_LOW_POLY);
	lake->set_cell_size(8.0f);
	CHECK(lake->get_height_at(Vector3(2, 0, 3)) == doctest::Approx(smooth));
	Stage::get_singleton()->get_root()->remove_child(lake);
	heap_delete(lake);
}

TEST_CASE("[Stage][River3D] A river is smooth until it is given the low poly style") {
	River3D *river = heap_new(River3D);
	CHECK(river->get_style() == River3D::STYLE_SMOOTH);
	CHECK_EQ(read_steps(river), 0.0f);
	river->set_style(River3D::STYLE_LOW_POLY);
	CHECK_GT(river->get_color_steps(), 1);
	CHECK_EQ(read_steps(river), float(river->get_color_steps()));
	river->set_color_steps(0);
	CHECK_EQ(river->get_color_steps(), 2);
	CHECK_EQ(read_steps(river), 2.0f);
	river->set_style(River3D::STYLE_SMOOTH);
	CHECK_EQ(read_steps(river), 0.0f);
	heap_delete(river);
}

TEST_CASE("[Stage][River3D] The low poly style leaves the flow and the height of the river as they were") {
	River3D *river = heap_new(River3D);
	river->set_flow_speed(2.0f);
	Stage::get_singleton()->get_root()->add_child(river);
	const Vector3 flow = WaterSystem::get_singleton()->get_flow_at(Vector3(0, 0, -10));
	river->set_style(River3D::STYLE_LOW_POLY);
	CHECK(WaterSystem::get_singleton()->get_flow_at(Vector3(0, 0, -10)).is_equal_approx(flow));
	CHECK(WaterSystem::get_singleton()->get_height_at(Vector3(0, 7, -10)) == doctest::Approx(0.0f));
	Stage::get_singleton()->get_root()->remove_child(river);
	heap_delete(river);
}

// The editor keeps one default for each property until exit, after the renderer is gone.
static void check_no_object_default(Entity *in_entity) {
	List<PropertyInfo> properties;
	in_entity->get_property_list(&properties);
	for (const PropertyInfo &property : properties) {
		if (property.usage & (PROPERTY_USAGE_STORAGE | PROPERTY_USAGE_EDITOR)) {
			const Variant value = in_entity->get(property.name);
			const bool holds_object = value.get_type() == Variant::OBJECT && value.get_validated_object() != nullptr;
			CHECK_FALSE_MESSAGE(holds_object, String(property.name));
		}
	}
}

TEST_CASE("[Stage][Water3D] A new water entity holds no object as a property default") {
	Water3D *lake = heap_new(Water3D);
	check_no_object_default(lake);
	heap_delete(lake);
	River3D *river = heap_new(River3D);
	check_no_object_default(river);
	heap_delete(river);
}

TEST_CASE("[Stage][Water3D] A saved lake keeps its own material when it loads") {
	Water3D *lake = heap_new(Water3D);
	Ref<Prefab> prefab;
	prefab.instantiate();
	REQUIRE(prefab->pack(lake) == OK);
	heap_delete(lake);

	Water3D *copy = Object::cast_to<Water3D>(prefab->instantiate(Prefab::GEN_EDIT_STATE_DISABLED));
	REQUIRE(copy != nullptr);
	copy->set_clarity(7.0f);
	const Ref<ShaderMaterial> material = copy->get_material_override();
	REQUIRE(material.is_valid());
	CHECK_EQ(float(material->get_shader_parameter("clarity")), 7.0f);
	heap_delete(copy);
}

TEST_CASE("[Stage][River3D] A river follows a moved entity") {
	River3D *river = heap_new(River3D);
	river->set_position(Vector3(100, 2, 0));
	Stage::get_singleton()->get_root()->add_child(river);
	CHECK(WaterSystem::get_singleton()->get_height_at(Vector3(100, 0, -5)) == doctest::Approx(2.0f));
	CHECK(Math::is_nan(WaterSystem::get_singleton()->get_height_at(Vector3(0, 0, -5))));
	Stage::get_singleton()->get_root()->remove_child(river);
	heap_delete(river);
}

TEST_CASE("[Stage][River3D] The highest surface wins where two overlap") {
	Water3D *lake = heap_new(Water3D);
	lake->set_size(Vector2(40, 40));
	lake->set_wave_height(0.0f);
	lake->set_position(Vector3(0, 5, -10));
	River3D *river = heap_new(River3D);
	Stage::get_singleton()->get_root()->add_child(lake);
	Stage::get_singleton()->get_root()->add_child(river);
	CHECK(WaterSystem::get_singleton()->get_height_at(Vector3(0, 0, -10)) == doctest::Approx(5.0f));
	Stage::get_singleton()->get_root()->remove_child(river);
	Stage::get_singleton()->get_root()->remove_child(lake);
	heap_delete(river);
	heap_delete(lake);
}

TEST_CASE("[RiverBake] A bake is quick at the sample cap") {
	Ref<Curve3D> curve = straight_curve(100000.0f);
	const uint64_t start = OS::get_singleton()->get_ticks_usec();
	const RiverBake bake(*curve.ptr(), 4.0f, 0.1f);
	const uint64_t micros = OS::get_singleton()->get_ticks_usec() - start;
	MESSAGE("A bake of ", bake.get_sample_count(), " samples took ", micros, " microseconds.");
	CHECK_LT(micros, 100000);
}

TEST_CASE("[Stage][Water3D] A ripple moves the height lookup and reaches the shaders") {
	Water3D *water = heap_new(Water3D);
	water->set_wave_height(0.0f);
	water->set_position(Vector3(100, 2, 0));
	Stage::get_singleton()->get_root()->add_child(water);
	const Ref<ShaderMaterial> material = water->get_material_override();
	const Vector3 point(103, 2, 2);
	CHECK_EQ(float(material->get_shader_parameter("ripple_span")), 0.0f);
	WaterSystem::get_singleton()->add_ripple(point, 1.0f, 0.2f);
	CHECK_LT(water->get_height_at(point), 1.85f);
	Stage::get_singleton()->process(1.0 / 60.0);
	CHECK(float(material->get_shader_parameter("ripple_span")) == doctest::Approx(32.0f));
	CHECK(Ref<Texture2D>(material->get_shader_parameter("ripple_map")).is_valid());
	for (int i = 0; i < 120; i++) {
		Stage::get_singleton()->process(1.0 / 60.0);
	}
	CHECK(water->get_height_at(point) == doctest::Approx(2.0f).epsilon(0.02));
	water->set_ripple_area(0.0f);
	CHECK_EQ(float(material->get_shader_parameter("ripple_span")), 0.0f);
	water->add_ripple(point, 1.0f, 0.2f);
	CHECK_EQ(water->get_height_at(point), 2.0f);
	Stage::get_singleton()->process(0.0);
	Stage::get_singleton()->get_root()->remove_child(water);
	heap_delete(water);
}

TEST_CASE("[Stage][Water3D] Still water stops its ripples once they calm") {
	Water3D *water = heap_new(Water3D);
	water->set_time_scale(0.0f);
	Stage::get_singleton()->get_root()->add_child(water);
	const Ref<ShaderMaterial> material = water->get_material_override();
	water->add_ripple(Vector3(), 1.0f, 0.05f);
	Stage::get_singleton()->process(1.0 / 60.0);
	CHECK(float(material->get_shader_parameter("ripple_span")) > 0.0f);
	for (int i = 0; i < 3600 && float(material->get_shader_parameter("ripple_span")) > 0.0f; i++) {
		Stage::get_singleton()->process(1.0 / 60.0);
	}
	CHECK_EQ(float(material->get_shader_parameter("ripple_span")), 0.0f);
	Stage::get_singleton()->process(0.0);
	Stage::get_singleton()->get_root()->remove_child(water);
	heap_delete(water);
}

TEST_CASE("[Stage][Water3D] Ripples follow what the camera looks at") {
	Water3D *water = heap_new(Water3D);
	Camera3D *camera = heap_new(Camera3D);
	camera->set_position(Vector3(10, 5, 0));
	camera->set_rotation(Vector3(Math::deg_to_rad(-90.0f), 0, 0));
	Stage::get_singleton()->get_root()->add_child(water);
	Stage::get_singleton()->get_root()->add_child(camera);
	camera->make_current();
	water->add_ripple(Vector3(), 1.0f, 0.2f);
	Stage::get_singleton()->process(1.0 / 60.0);
	const Ref<ShaderMaterial> material = water->get_material_override();
	const Vector2 origin = material->get_shader_parameter("ripple_origin");
	CHECK(origin.x == doctest::Approx(-6.0f));
	CHECK(origin.y == doctest::Approx(-16.0f));
	Stage::get_singleton()->process(0.0);
	Stage::get_singleton()->get_root()->remove_child(camera);
	Stage::get_singleton()->get_root()->remove_child(water);
	heap_delete(camera);
	heap_delete(water);
}

TEST_CASE("[Stage][Water3D] A ripple lands on the water nearest its height") {
	Water3D *sea = heap_new(Water3D);
	sea->set_ocean(true);
	sea->set_wave_height(0.0f);
	Water3D *pond = heap_new(Water3D);
	pond->set_wave_height(0.0f);
	pond->set_position(Vector3(0, 8, 0));
	Stage::get_singleton()->get_root()->add_child(sea);
	Stage::get_singleton()->get_root()->add_child(pond);
	WaterSystem::get_singleton()->add_ripple(Vector3(0, 8, 0), 1.0f, 0.2f);
	CHECK_LT(pond->get_height_at(Vector3()), 7.85f);
	CHECK_EQ(sea->get_height_at(Vector3()), 0.0f);
	Stage::get_singleton()->get_root()->remove_child(pond);
	Stage::get_singleton()->get_root()->remove_child(sea);
	heap_delete(pond);
	heap_delete(sea);
}

TEST_CASE("[Stage][Water3D] Adding, baking and freeing water leaks nothing") {
	const int before = ObjectRegistry::get_object_count();
	for (int round = 0; round < 3; round++) {
		Water3D *lake = heap_new(Water3D);
		River3D *river = heap_new(River3D);
		Stage::get_singleton()->get_root()->add_child(lake);
		Stage::get_singleton()->get_root()->add_child(river);
		river->set_curve(bent_curve());
		river->bake();
		lake->set_wave_height(1.0f);
		lake->set_style(Water3D::STYLE_LOW_POLY);
		river->set_style(River3D::STYLE_LOW_POLY);
		Stage::get_singleton()->get_root()->remove_child(lake);
		Stage::get_singleton()->get_root()->remove_child(river);
		heap_delete(lake);
		heap_delete(river);
	}
	CHECK_EQ(ObjectRegistry::get_object_count(), before);
}

} // namespace TestWater
