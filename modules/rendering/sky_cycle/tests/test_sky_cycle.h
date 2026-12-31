/**************************************************************************/
/*  test_sky_cycle.h                                                      */

#pragma once

#include "../sky_cycle.h"
#include "../sky_shader.h"
#include "test_sky_helpers.h"

#include "core/config/engine.h"
#include "core/io/image.h"
#include "core/os/os.h"
#include "scene/resources/environment.h"
#include "scene/resources/image_texture.h"
#include "scene/resources/material.h"
#include "scene/resources/prefab.h"
#include "scene/resources/shader.h"
#include "scene/resources/sky.h"
#include "scene/resources/world_clouds.h"
#include "scene/resources/world_wind.h"
#include "scene/spatial/camera_spatial.h"
#include "scene/spatial/light_spatial.h"
#include "scene/stage/shader_globals_override.h"
#include "scene/stage/stage.h"
#include "systems/rendering/rendering_system.h"
#include "tests/test_macros.h"

namespace TestSkyCycle {

TEST_CASE("[Sky][SkyCycle] Properties round trip and clamp") {
	SkyCycle *sky = heap_new(SkyCycle);
	sky->set_year(2031);
	sky->set_month(2);
	sky->set_day(30);
	sky->set_time_of_day(7.5);
	sky->set_day_length(120.0);
	sky->set_utc_offset(2.0);
	sky->set_latitude(120.0);
	sky->set_longitude(190.0);
	sky->set_north_offset(15.0);

	CHECK(sky->get_year() == 2031);
	CHECK(sky->get_month() == 2);
	CHECK(sky->get_day() == 28);
	CHECK(sky->get_time_of_day() == doctest::Approx(7.5));
	CHECK(sky->get_day_length() == doctest::Approx(120.0));
	CHECK(sky->get_utc_offset() == doctest::Approx(2.0));
	CHECK(sky->get_latitude() == doctest::Approx(90.0));
	CHECK(sky->get_longitude() == doctest::Approx(-170.0));
	CHECK(sky->get_north_offset() == doctest::Approx(15.0));

	sky->set_day_length(-5.0);
	CHECK(sky->get_day_length() == doctest::Approx(0.0));
	heap_delete(sky);
}

TEST_CASE("[Sky][SkyCycle] A prefab keeps the time, date, place and speed") {
	SkyCycle *sky = heap_new(SkyCycle);
	// Properties save in this order, so a day is checked against its own month.
	sky->set_year(2028);
	sky->set_month(12);
	sky->set_day(31);
	sky->set_time_of_day(18.25);
	sky->set_day_length(300.0);
	sky->set_utc_offset(-5.0);
	sky->set_latitude(-33.9);
	sky->set_longitude(151.2);
	sky->set_north_offset(30.0);

	Ref<Prefab> prefab;
	prefab.instantiate();
	REQUIRE(prefab->pack(sky) == OK);
	heap_delete(sky);

	SkyCycle *copy = Object::cast_to<SkyCycle>(prefab->instantiate(Prefab::GEN_EDIT_STATE_DISABLED));
	REQUIRE(copy != nullptr);
	CHECK(copy->get_year() == 2028);
	CHECK(copy->get_month() == 12);
	CHECK(copy->get_day() == 31);
	CHECK(copy->get_time_of_day() == doctest::Approx(18.25));
	CHECK(copy->get_day_length() == doctest::Approx(300.0));
	CHECK(copy->get_utc_offset() == doctest::Approx(-5.0));
	CHECK(copy->get_latitude() == doctest::Approx(-33.9));
	CHECK(copy->get_longitude() == doctest::Approx(151.2));
	CHECK(copy->get_north_offset() == doctest::Approx(30.0));
	heap_delete(copy);
}

TEST_CASE("[Sky][SkyCycle] The sun is overhead at noon and gone at midnight") {
	SkyCycle *noon = make_equinox_sky(12.0);
	CHECK(noon->is_day());
	CHECK(noon->get_sun_direction().y > 0.99);
	heap_delete(noon);

	SkyCycle *midnight = make_equinox_sky(0.0);
	CHECK_FALSE(midnight->is_day());
	CHECK(midnight->get_sun_direction().y < -0.99);
	heap_delete(midnight);
}

TEST_CASE("[Sky][SkyCycle] The utc offset moves the clock against the sun") {
	SkyCycle *sky = make_equinox_sky(14.0);
	sky->set_utc_offset(2.0);
	CHECK(sky->get_sun_direction().y > 0.99);
	heap_delete(sky);
}

TEST_CASE("[Sky][SkyCycle] Directions are unit vectors and the moon shows a phase") {
	SkyCycle *sky = make_equinox_sky(12.0);
	sky->set_year(2024);
	sky->set_month(1);
	sky->set_day(25);
	CHECK(sky->get_sun_direction().length() == doctest::Approx(1.0));
	CHECK(sky->get_moon_direction().length() == doctest::Approx(1.0));
	CHECK(sky->get_moon_illumination() > 0.9);
	heap_delete(sky);
}

TEST_CASE("[Sky][SkyCycle] North offset turns the directions about the up axis") {
	SkyCycle *sky = make_equinox_sky(9.0);
	const Vector3 before = sky->get_sun_direction();
	REQUIRE(before.y > 0.2);
	REQUIRE(before.y < 0.95);

	sky->set_north_offset(90.0);
	const Vector3 expected = Basis(Vector3(0, 1, 0), Math::PI / 2.0).xform(before);
	CHECK(sky->get_sun_direction().is_equal_approx(expected));
	heap_delete(sky);
}

TEST_CASE("[Sky][SkyCycle] The sky solves once for a change and never while paused") {
	SkyCycle *sky = make_equinox_sky(6.0);
	const uint32_t start = sky->get_solve_count();

	sky->set_time_of_day(7.0);
	CHECK(sky->get_solve_count() == start + 1);
	sky->set_time_of_day(7.0);
	CHECK(sky->get_solve_count() == start + 1);

	sky->advance_clock(1000.0);
	CHECK(sky->get_solve_count() == start + 1);
	CHECK(sky->get_time_of_day() == doctest::Approx(7.0));

	sky->set_day_length(24.0);
	sky->advance_clock(2.0);
	CHECK(sky->get_solve_count() == start + 2);
	CHECK(sky->get_time_of_day() == doctest::Approx(9.0));
	heap_delete(sky);
}

TEST_CASE("[Sky][SkyCycle] A running clock rolls into the next day") {
	SkyCycle *sky = make_equinox_sky(23.0);
	sky->set_day_length(24.0);
	sky->advance_clock(2.0);
	CHECK(sky->get_day() == 21);
	CHECK(sky->get_time_of_day() == doctest::Approx(1.0));
	heap_delete(sky);
}

TEST_CASE("[Sky][SkyCycle] The clock runs only in a game, and only when a day has a length") {
	SkyCycle *sky = heap_new(SkyCycle);
	// Clouds follow the camera on every frame, so they are off here.
	sky->set_clouds_enabled(false);
	sky->set_day_length(0.0);
	CHECK_FALSE(sky->is_internal_frame_enabled());
	sky->set_day_length(60.0);
	CHECK(sky->is_internal_frame_enabled());
	sky->set_day_length(0.0);
	CHECK_FALSE(sky->is_internal_frame_enabled());
	heap_delete(sky);

#ifdef TOOLS_ENABLED // A template build has no editor hint to set.
	Engine::get_singleton()->set_editor_hint(true);
	SkyCycle *editor_sky = heap_new(SkyCycle);
	editor_sky->set_day_length(60.0);
	CHECK_FALSE(editor_sky->is_internal_frame_enabled());
	heap_delete(editor_sky);
	Engine::get_singleton()->set_editor_hint(false);
#endif
}

TEST_CASE("[Sky][SkyCycle] The look properties round trip and clamp") {
	SkyCycle *sky = heap_new(SkyCycle);
	sky->set_air_thickness(-1.0);
	CHECK(sky->get_air_thickness() == doctest::Approx(0.0));
	sky->set_air_thickness(1.5);
	sky->set_haze(-3.0);
	CHECK(sky->get_haze() == doctest::Approx(0.0));
	sky->set_haze(2.5);
	sky->set_ground_color(Color(0.1, 0.2, 0.3));
	sky->set_sun_disk_size(500.0);
	CHECK(sky->get_sun_disk_size() == doctest::Approx(90.0));
	sky->set_sun_disk_size(2.5);
	sky->set_moon_disk_size(-1.0);
	CHECK(sky->get_moon_disk_size() == doctest::Approx(0.0));
	sky->set_moon_disk_size(4.0);

	Ref<Prefab> prefab;
	prefab.instantiate();
	REQUIRE(prefab->pack(sky) == OK);
	heap_delete(sky);

	SkyCycle *copy = Object::cast_to<SkyCycle>(prefab->instantiate(Prefab::GEN_EDIT_STATE_DISABLED));
	REQUIRE(copy != nullptr);
	CHECK(copy->get_air_thickness() == doctest::Approx(1.5));
	CHECK(copy->get_haze() == doctest::Approx(2.5));
	CHECK(copy->get_ground_color().is_equal_approx(Color(0.1, 0.2, 0.3)));
	CHECK(copy->get_sun_disk_size() == doctest::Approx(2.5));
	CHECK(copy->get_moon_disk_size() == doctest::Approx(4.0));
	heap_delete(copy);
}

TEST_CASE("[Sky][SkyCycle][Stage] A ready entity builds a sky, a shader material and a sky environment") {
	SkyCycle *sky = make_equinox_sky(12.0);
	CHECK(sky->get_environment().is_null());
	enter_stage(sky);

	Ref<Environment> environment = sky->get_environment();
	REQUIRE(environment.is_valid());
	CHECK(environment->get_background() == Environment::BG_SKY);
	CHECK(environment->get_ambient_source() == Environment::AMBIENT_SOURCE_SKY);

	Ref<ShaderMaterial> material = get_sky_material(sky);
	REQUIRE(material.is_valid());
	REQUIRE(material->get_shader().is_valid());
	CHECK(Vector3(material->get_shader_parameter("sun_direction")).is_equal_approx(sky->get_sun_direction()));

	// A shader that fails to compile lists no uniforms.
	List<PropertyInfo> uniforms;
	material->get_shader()->get_shader_uniform_list(&uniforms);
	CHECK(uniforms.size() == 31);
	leave_stage(sky);
}

TEST_CASE("[Sky][SkyCycle][Stage] The environment an author set is kept and the one it made is not stored") {
	SkyCycle *own = make_equinox_sky(12.0);
	enter_stage(own);
	bool found = false;
	List<PropertyInfo> properties;
	own->get_property_list(&properties);
	for (const PropertyInfo &property : properties) {
		if (property.name == "environment") {
			found = true;
			CHECK((property.usage & PROPERTY_USAGE_STORAGE) == 0);
		}
	}
	CHECK(found);
	leave_stage(own);

	Ref<Environment> mine;
	mine.instantiate();
	SkyCycle *authored = make_equinox_sky(12.0);
	authored->set_environment(mine);
	enter_stage(authored);
	CHECK(authored->get_environment() == mine);
	CHECK(mine->get_background() == Environment::BG_SKY);
	CHECK(mine->get_sky().is_valid());
	properties.clear();
	authored->get_property_list(&properties);
	for (const PropertyInfo &property : properties) {
		if (property.name == "environment") {
			CHECK((property.usage & PROPERTY_USAGE_STORAGE) != 0);
		}
	}
	leave_stage(authored);
}

TEST_CASE("[Sky][SkyCycle][Stage] An environment set after ready gets the sky at the next update") {
	SkyCycle *sky = make_equinox_sky(12.0);
	enter_stage(sky);
	const Ref<ShaderMaterial> material = get_sky_material(sky);

	Ref<Environment> later;
	later.instantiate();
	sky->set_environment(later);
	CHECK(later->get_sky().is_null());
	sky->set_time_of_day(13.0);
	CHECK(later->get_background() == Environment::BG_SKY);
	REQUIRE(later->get_sky().is_valid());
	CHECK(later->get_sky()->get_material() == material);
	CHECK(later->get_ambient_source() == Environment::AMBIENT_SOURCE_SKY);

	sky->set_environment(Ref<Environment>());
	sky->set_time_of_day(14.0);
	const Ref<Environment> made = sky->get_environment();
	REQUIRE(made.is_valid());
	REQUIRE(made->get_sky().is_valid());
	CHECK(made->get_sky()->get_material() == material);
	leave_stage(sky);
}

TEST_CASE("[Sky][SkyCycle] The sun halo and the cloud thickness clamp and save") {
	SkyCycle *sky = heap_new(SkyCycle);
	CHECK(sky->get_sun_halo() == doctest::Approx(0.76));
	CHECK(sky->get_cloud_thickness() == doctest::Approx(900.0));
	sky->set_sun_halo(2.0);
	CHECK(sky->get_sun_halo() == doctest::Approx(0.99));
	sky->set_sun_halo(-1.0);
	CHECK(sky->get_sun_halo() == doctest::Approx(0.0));
	sky->set_cloud_thickness(5.0);
	CHECK(sky->get_cloud_thickness() == doctest::Approx(100.0));
	sky->set_cloud_thickness(90000.0);
	CHECK(sky->get_cloud_thickness() == doctest::Approx(6000.0));

	sky->set_sun_halo(0.5);
	sky->set_cloud_thickness(1750.0);
	MUTE_ERROR_PRINTING;
	sky->set_sun_halo(Math::NaN);
	sky->set_cloud_thickness(Math::INF);
	UNMUTE_ERROR_PRINTING;

	Ref<Prefab> prefab;
	prefab.instantiate();
	REQUIRE(prefab->pack(sky) == OK);
	heap_delete(sky);

	SkyCycle *copy = Object::cast_to<SkyCycle>(prefab->instantiate(Prefab::GEN_EDIT_STATE_DISABLED));
	REQUIRE(copy != nullptr);
	CHECK(copy->get_sun_halo() == doctest::Approx(0.5));
	CHECK(copy->get_cloud_thickness() == doctest::Approx(1750.0));
	heap_delete(copy);
}

TEST_CASE("[Sky][SkyCycle][Stage] The sun halo and the cloud thickness reach the material") {
	SkyCycle *sky = make_equinox_sky(12.0);
	enter_stage(sky);
	Ref<ShaderMaterial> material = get_sky_material(sky);
	CHECK(real_t(material->get_shader_parameter("sun_halo")) == doctest::Approx(0.76));
	CHECK(real_t(material->get_shader_parameter("cloud_thickness")) == doctest::Approx(900.0));

	const Vector3 horizon = material->get_shader_parameter("horizon_color");
	sky->set_sun_halo(0.2);
	sky->set_cloud_thickness(2000.0);
	CHECK(real_t(material->get_shader_parameter("sun_halo")) == doctest::Approx(0.2));
	CHECK(real_t(material->get_shader_parameter("cloud_thickness")) == doctest::Approx(2000.0));
	CHECK_FALSE(Vector3(material->get_shader_parameter("horizon_color")).is_equal_approx(horizon));
	leave_stage(sky);
}

TEST_CASE("[Sky][SkyCycle][Stage] A second sky in the same scene warns") {
	SkyCycle *first = make_equinox_sky(12.0);
	SkyCycle *second = make_equinox_sky(12.0);
	enter_stage(first);
	enter_stage(second);
	CHECK(first->get_configuration_warnings().is_empty());
	CHECK_FALSE(second->get_configuration_warnings().is_empty());
	leave_stage(second);
	leave_stage(first);
}

TEST_CASE("[Sky][SkyCycle][Stage] A paused sky writes no uniform and a change writes only what moved") {
	SkyCycle *sky = make_equinox_sky(12.0);
	enter_stage(sky);
	const uint32_t start = sky->get_uniform_write_count();
	CHECK(start > 0);

	sky->advance_clock(1000.0);
	sky->set_time_of_day(12.0);
	sky->set_haze(sky->get_haze());
	CHECK(sky->get_uniform_write_count() == start);

	sky->set_time_of_day(15.0);
	const uint32_t after_time = sky->get_uniform_write_count();
	CHECK(after_time > start);
	CHECK(after_time < start + 8);

	sky->set_haze(2.0);
	CHECK(sky->get_uniform_write_count() > after_time);
	leave_stage(sky);
}

TEST_CASE("[Sky][SkyCycle][Stage] The moon texture and the ground colour reach the material") {
	SkyCycle *sky = make_equinox_sky(12.0);
	enter_stage(sky);
	Ref<ShaderMaterial> material = get_sky_material(sky);

	Ref<ImageTexture> texture = ImageTexture::create_from_image(Image::create_empty(4, 4, false, Image::FORMAT_RGBA8));
	sky->set_moon_texture(texture);
	CHECK(Ref<Texture2D>(material->get_shader_parameter("moon_texture")) == Ref<Texture2D>(texture));

	sky->set_ground_color(Color(0.2, 0.4, 0.6));
	CHECK(Color(material->get_shader_parameter("ground_color")).is_equal_approx(Color(0.2, 0.4, 0.6)));
	leave_stage(sky);
}

TEST_CASE("[Sky][SkyCycle] The lighting properties round trip and clamp") {
	SkyCycle *sky = heap_new(SkyCycle);
	sky->set_sun_energy(-1.0);
	CHECK(sky->get_sun_energy() == doctest::Approx(0.0));
	sky->set_sun_energy(2.0);
	sky->set_moon_energy(-1.0);
	CHECK(sky->get_moon_energy() == doctest::Approx(0.0));
	sky->set_moon_energy(0.5);
	sky->set_night_ambient(-1.0);
	CHECK(sky->get_night_ambient() == doctest::Approx(0.0));
	sky->set_night_ambient(0.3);
	sky->set_fog_density(-1.0);
	CHECK(sky->get_fog_density() == doctest::Approx(0.0));
	sky->set_fog_density(0.002);
	sky->set_sun_shadows(false);
	sky->set_fog_enabled(false);

	Ref<Prefab> prefab;
	prefab.instantiate();
	REQUIRE(prefab->pack(sky) == OK);
	heap_delete(sky);

	SkyCycle *copy = Object::cast_to<SkyCycle>(prefab->instantiate(Prefab::GEN_EDIT_STATE_DISABLED));
	REQUIRE(copy != nullptr);
	CHECK(copy->get_sun_energy() == doctest::Approx(2.0));
	CHECK(copy->get_moon_energy() == doctest::Approx(0.5));
	CHECK(copy->get_night_ambient() == doctest::Approx(0.3));
	CHECK(copy->get_fog_density() == doctest::Approx(0.002));
	CHECK_FALSE(copy->has_sun_shadows());
	CHECK_FALSE(copy->is_fog_enabled());
	heap_delete(copy);
}

TEST_CASE("[Sky][SkyCycle][Stage] The lights are internal children and are not saved") {
	SkyCycle *sky = make_equinox_sky(12.0);
	enter_stage(sky);
	CHECK(sky->get_child_count(false) == 0);
	CHECK(sky->get_child_count(true) == 2);
	CHECK(get_light(sky, "SunLight") != nullptr);
	CHECK(get_light(sky, "MoonLight") != nullptr);

	Ref<Prefab> prefab;
	prefab.instantiate();
	REQUIRE(prefab->pack(sky) == OK);
	CHECK(prefab->get_state()->get_entity_count() == 1);
	leave_stage(sky);
}

TEST_CASE("[Sky][SkyCycle][Stage] The sun light shines from the sun as it moves round") {
	// Noon at the equator on the equinox puts the sun straight up.
	for (const double hours : { 9.0, 12.0, 15.0 }) {
		SkyCycle *sky = make_equinox_sky(hours);
		enter_stage(sky);
		DirectionalLight3D *sun = get_light(sky, "SunLight");
		REQUIRE(sun != nullptr);
		const Vector3 shines = -sun->get_global_transform().basis.get_column(2);
		CHECK(shines.is_equal_approx(-sky->get_sun_direction()));
		CHECK(sun->is_visible());
		CHECK(sun->get_param(Light3D::PARAM_ENERGY) > 0.3);
		CHECK(sun->get_sky_mode() == DirectionalLight3D::SKY_MODE_LIGHT_ONLY);
		leave_stage(sky);
	}
}

TEST_CASE("[Sky][SkyCycle][Stage] The moon lights a moonlit night and the sun lights the day") {
	// The moon was full on 2000-03-20, so it is high at midnight.
	SkyCycle *sky = make_equinox_sky(12.0);
	enter_stage(sky);
	DirectionalLight3D *sun = get_light(sky, "SunLight");
	DirectionalLight3D *moon = get_light(sky, "MoonLight");
	REQUIRE(sun != nullptr);
	REQUIRE(moon != nullptr);
	CHECK(sun->is_visible());
	CHECK_FALSE(moon->is_visible());

	sky->set_time_of_day(0.0);
	CHECK_FALSE(sun->is_visible());
	CHECK(moon->is_visible());
	CHECK(moon->get_param(Light3D::PARAM_ENERGY) > 0.03);
	const Vector3 shines = -moon->get_global_transform().basis.get_column(2);
	CHECK(shines.is_equal_approx(-sky->get_moon_direction()));
	leave_stage(sky);
}

TEST_CASE("[Sky][SkyCycle][Stage] Ambient light, exposure and fog follow the sun") {
	SkyCycle *sky = make_equinox_sky(12.0);
	enter_stage(sky);
	Ref<Environment> environment = sky->get_environment();
	REQUIRE(environment.is_valid());

	CHECK(environment->is_fog_enabled());
	CHECK(environment->get_fog_sky_affect() == doctest::Approx(0.0));
	CHECK(environment->get_tonemap_exposure() == doctest::Approx(1.0));
	CHECK(environment->get_ambient_light_sky_contribution() == doctest::Approx(1.0));
	const Color noon_fog = environment->get_fog_light_color();
	CHECK(noon_fog.b > 0.2);

	sky->set_time_of_day(0.0);
	CHECK(environment->get_tonemap_exposure() > 2.0);
	CHECK(environment->get_ambient_light_sky_contribution() < 0.1);
	CHECK(environment->get_ambient_light_energy() == doctest::Approx(sky->get_night_ambient()));
	CHECK(environment->get_fog_light_color().b < 0.5 * noon_fog.b);

	sky->set_fog_density(0.002);
	CHECK(environment->get_fog_density() == doctest::Approx(0.002));
	sky->set_fog_enabled(false);
	CHECK_FALSE(environment->is_fog_enabled());
	leave_stage(sky);
}

TEST_CASE("[Sky][SkyCycle][Stage] The lighting properties reach the lights") {
	SkyCycle *sky = make_equinox_sky(12.0);
	enter_stage(sky);
	DirectionalLight3D *sun = get_light(sky, "SunLight");
	REQUIRE(sun != nullptr);
	CHECK(sun->has_shadow());
	sky->set_sun_shadows(false);
	CHECK_FALSE(sun->has_shadow());

	const real_t bright = sun->get_param(Light3D::PARAM_ENERGY);
	sky->set_sun_energy(0.5 * sky->get_sun_energy());
	CHECK(sun->get_param(Light3D::PARAM_ENERGY) == doctest::Approx(0.5 * bright));
	sky->set_sun_energy(0.0);
	CHECK_FALSE(sun->is_visible());
	leave_stage(sky);
}

TEST_CASE("[Sky][SkyCycle] The star properties round trip and clamp") {
	SkyCycle *sky = heap_new(SkyCycle);
	CHECK(sky->is_stars_enabled());
	CHECK(sky->get_star_brightness() == doctest::Approx(1.0));
	CHECK(sky->get_star_map_energy() == doctest::Approx(1.0));
	CHECK(sky->get_star_map().is_null());

	sky->set_stars_enabled(false);
	sky->set_star_brightness(-2.0);
	sky->set_star_map_energy(-1.0);
	CHECK_FALSE(sky->is_stars_enabled());
	CHECK(sky->get_star_brightness() == doctest::Approx(0.0));
	CHECK(sky->get_star_map_energy() == doctest::Approx(0.0));

	Ref<ImageTexture> texture = ImageTexture::create_from_image(Image::create_empty(4, 4, false, Image::FORMAT_RGBA8));
	sky->set_star_map(texture);
	CHECK(sky->get_star_map() == Ref<Texture2D>(texture));
	heap_delete(sky);
}

TEST_CASE("[Sky][SkyCycle][Stage] Stars show at night, turn with the pole and are gone by day") {
	SkyCycle *sky = make_equinox_sky(0.0);
	sky->set_latitude(45.0);
	enter_stage(sky);
	Ref<ShaderMaterial> material = get_sky_material(sky);

	CHECK(real_t(material->get_shader_parameter("star_level")) > 0.2);
	CHECK(real_t(material->get_shader_parameter("star_map_level")) == doctest::Approx(0.0));
	// The star frame has its pole on +Y. The celestial pole stands at the latitude.
	const Basis rotation = material->get_shader_parameter("star_rotation");
	const Vector3 pole(0, Math::sin(Math::deg_to_rad(45.0)), -Math::cos(Math::deg_to_rad(45.0)));
	CHECK(rotation.xform(pole).is_equal_approx(Vector3(0, 1, 0)));

	sky->set_time_of_day(12.0);
	CHECK(real_t(material->get_shader_parameter("star_level")) == doctest::Approx(0.0));

	sky->set_stars_enabled(false);
	sky->set_time_of_day(0.0);
	CHECK(real_t(material->get_shader_parameter("star_level")) == doctest::Approx(0.0));
	leave_stage(sky);
}

TEST_CASE("[Sky][SkyCycle][Stage] The star map is read only when it is set and the sky is dark") {
	SkyCycle *sky = make_equinox_sky(0.0);
	enter_stage(sky);
	Ref<ShaderMaterial> material = get_sky_material(sky);
	CHECK(real_t(material->get_shader_parameter("star_map_level")) == doctest::Approx(0.0));

	Ref<ImageTexture> texture = ImageTexture::create_from_image(Image::create_empty(4, 4, false, Image::FORMAT_RGBA8));
	sky->set_star_map(texture);
	const real_t level = material->get_shader_parameter("star_map_level");
	CHECK(level > 0.2);
	CHECK(Ref<Texture2D>(material->get_shader_parameter("star_map")) == Ref<Texture2D>(texture));

	sky->set_star_map_energy(0.5 * sky->get_star_map_energy());
	CHECK(real_t(material->get_shader_parameter("star_map_level")) == doctest::Approx(0.5 * level));

	sky->set_time_of_day(12.0);
	CHECK(real_t(material->get_shader_parameter("star_map_level")) == doctest::Approx(0.0));
	leave_stage(sky);
}

TEST_CASE("[Sky][SkyCycle][Stage] The twinkle moves with a running night and a paused night writes nothing") {
	SkyCycle *sky = make_equinox_sky(0.0);
	sky->set_day_length(600.0);
	enter_stage(sky);
	Ref<ShaderMaterial> material = get_sky_material(sky);

	sky->advance_clock(SkyCycle::WRITE_STEP);
	const double first = material->get_shader_parameter("star_twinkle");
	sky->advance_clock(SkyCycle::WRITE_STEP);
	const double second = material->get_shader_parameter("star_twinkle");
	CHECK(second != doctest::Approx(first));
	CHECK(second >= 0.0);
	CHECK(second < Math::TAU);

	sky->set_day_length(0.0);
	const uint32_t paused = sky->get_uniform_write_count();
	sky->advance_clock(30.0);
	sky->set_stars_enabled(true);
	sky->set_star_brightness(sky->get_star_brightness());
	CHECK(sky->get_uniform_write_count() == paused);
	leave_stage(sky);
}

TEST_CASE("[Sky][SkyCycle][Stage] A running day writes no star uniform at noon") {
	SkyCycle *sky = make_equinox_sky(12.0);
	sky->set_day_length(600.0);
	enter_stage(sky);
	Ref<ShaderMaterial> material = get_sky_material(sky);

	sky->advance_clock(SkyCycle::WRITE_STEP);
	sky->advance_clock(SkyCycle::WRITE_STEP);
	CHECK(material->get_shader_parameter("star_twinkle").get_type() == Variant::NIL);
	CHECK(material->get_shader_parameter("star_rotation").get_type() == Variant::NIL);
	leave_stage(sky);
}

static int count_uniforms(const Ref<ShaderMaterial> &in_material) {
	List<PropertyInfo> uniforms;
	in_material->get_shader()->get_shader_uniform_list(&uniforms);
	return uniforms.size();
}

TEST_CASE("[Sky][SkyCycle] The cloud properties round trip and clamp") {
	SkyCycle *sky = heap_new(SkyCycle);
	CHECK(sky->is_clouds_enabled());
	sky->set_cloud_coverage(2.0);
	CHECK(sky->get_cloud_coverage() == doctest::Approx(1.0));
	sky->set_cloud_coverage(-1.0);
	CHECK(sky->get_cloud_coverage() == doctest::Approx(0.0));
	sky->set_cloud_coverage(0.7);
	sky->set_cloud_density(-2.0);
	CHECK(sky->get_cloud_density() == doctest::Approx(0.0));
	sky->set_cloud_density(1.5);
	sky->set_cloud_altitude(5.0);
	CHECK(sky->get_cloud_altitude() == doctest::Approx(100.0));
	sky->set_cloud_altitude(90000.0);
	CHECK(sky->get_cloud_altitude() == doctest::Approx(6000.0));
	sky->set_cloud_altitude(2500.0);
	sky->set_cirrus_coverage(5.0);
	CHECK(sky->get_cirrus_coverage() == doctest::Approx(1.0));
	sky->set_cirrus_coverage(0.2);

	sky->set_cloud_wind(Vector2(3, -4));
	MUTE_ERROR_PRINTING;
	sky->set_cloud_wind(Vector2(Math::INF, 0));
	sky->set_cloud_wind(Vector2(0, Math::NaN));
	UNMUTE_ERROR_PRINTING;
	CHECK(sky->get_cloud_wind().is_equal_approx(Vector2(3, -4)));
	sky->set_clouds_enabled(false);

	Ref<Prefab> prefab;
	prefab.instantiate();
	REQUIRE(prefab->pack(sky) == OK);
	heap_delete(sky);

	SkyCycle *copy = Object::cast_to<SkyCycle>(prefab->instantiate(Prefab::GEN_EDIT_STATE_DISABLED));
	REQUIRE(copy != nullptr);
	CHECK_FALSE(copy->is_clouds_enabled());
	CHECK(copy->get_cloud_coverage() == doctest::Approx(0.7));
	CHECK(copy->get_cloud_density() == doctest::Approx(1.5));
	CHECK(copy->get_cloud_altitude() == doctest::Approx(2500.0));
	CHECK(copy->get_cirrus_coverage() == doctest::Approx(0.2));
	CHECK(copy->get_cloud_wind().is_equal_approx(Vector2(3, -4)));
	heap_delete(copy);
}

TEST_CASE("[Sky][SkyShader] The OpenGL renderer gets sRGB colors and no half resolution pass") {
	const String opengl = SkyShader::get_code(true, true);
	CHECK(opengl.contains("#define CLOUDS"));
	CHECK(opengl.contains("#define SRGB_COLORS"));
	CHECK_FALSE(opengl.contains("use_half_res_pass"));
	CHECK_FALSE(opengl.contains("#define HALF_RES_CLOUDS"));
	CHECK(SkyShader::get_code(false, true).contains("#define SRGB_COLORS"));

	const String other = SkyShader::get_code(true, false);
	CHECK(other.contains("use_half_res_pass"));
	CHECK_FALSE(other.contains("#define SRGB_COLORS"));
}

TEST_CASE("[Sky][SkyCycle][Stage] Clouds on give the shader its cloud code and the material its uniforms") {
	SkyCycle *sky = make_equinox_sky(12.0);
	sky->set_cloud_coverage(0.8);
	sky->set_cloud_altitude(2000.0);
	enter_stage(sky);
	Ref<ShaderMaterial> material = get_sky_material(sky);

	CHECK(material->get_shader()->get_code().contains("use_half_res_pass"));
	CHECK(count_uniforms(material) == 31);
	CHECK(real_t(material->get_shader_parameter("cloud_coverage")) == doctest::Approx(0.8));
	CHECK(real_t(material->get_shader_parameter("cloud_altitude")) == doctest::Approx(2000.0));
	Ref<Texture2D> noise = material->get_shader_parameter("cloud_noise");
	REQUIRE(noise.is_valid());
	CHECK(noise->get_width() == 256);
	Ref<Texture3D> shape = material->get_shader_parameter("cloud_shape");
	REQUIRE(shape.is_valid());
	CHECK(shape->get_depth() == 64);
	Ref<Texture3D> detail = material->get_shader_parameter("cloud_detail");
	REQUIRE(detail.is_valid());
	CHECK(detail->get_depth() == 32);
	leave_stage(sky);
}

TEST_CASE("[Sky][SkyCycle][Stage] Clouds off leave no cloud code, no half resolution pass and no cloud uniform") {
	SkyCycle *sky = make_equinox_sky(12.0);
	sky->set_clouds_enabled(false);
	enter_stage(sky);
	Ref<ShaderMaterial> material = get_sky_material(sky);

	CHECK_FALSE(material->get_shader()->get_code().contains("use_half_res_pass"));
	CHECK(count_uniforms(material) == 22);
	CHECK(material->get_shader_parameter("cloud_noise").get_type() == Variant::NIL);
	CHECK(material->get_shader_parameter("cloud_shape").get_type() == Variant::NIL);
	CHECK(material->get_shader_parameter("cloud_coverage").get_type() == Variant::NIL);
	CHECK(material->get_shader_parameter("cloud_offset").get_type() == Variant::NIL);
	leave_stage(sky);
}

TEST_CASE("[Sky][SkyCycle][Stage] Clouds switch on and off while the sky is running") {
	SkyCycle *sky = make_equinox_sky(12.0);
	sky->set_clouds_enabled(false);
	enter_stage(sky);
	Ref<ShaderMaterial> material = get_sky_material(sky);
	REQUIRE(count_uniforms(material) == 22);

	sky->set_clouds_enabled(true);
	CHECK(material->get_shader()->get_code().contains("use_half_res_pass"));
	CHECK(count_uniforms(material) == 31);
	CHECK(material->get_shader_parameter("cloud_noise").get_type() == Variant::OBJECT);

	// The dummy renderer keeps the uniforms of an earlier compile, so only the code shows the swap.
	sky->set_clouds_enabled(false);
	CHECK_FALSE(material->get_shader()->get_code().contains("use_half_res_pass"));

	// The values stay on the material across the swap, so the change cache can skip them.
	const uint32_t before = sky->get_uniform_write_count();
	sky->set_clouds_enabled(true);
	CHECK(sky->get_uniform_write_count() == before);
	CHECK(real_t(material->get_shader_parameter("cloud_coverage")) == doctest::Approx(0.5));
	CHECK(material->get_shader_parameter("cloud_noise").get_type() == Variant::OBJECT);
	leave_stage(sky);
}

TEST_CASE("[Sky][SkyCycle][Stage] The wind drifts the clouds with a stopped clock and no material write") {
	SkyCycle *sky = make_equinox_sky(12.0);
	sky->set_cloud_wind(Vector2(6, 0));
	CHECK(sky->is_internal_frame_enabled());
	enter_stage(sky);
	CHECK(WorldClouds::get_drift().is_equal_approx(Vector2()));
	const double time = sky->get_time_of_day();

	const uint32_t before = sky->get_uniform_write_count();
	for (int i = 0; i < 60; i++) {
		sky->advance_clock(1.0 / 60.0);
		// 6 m of wind a second on one noise tile. The drift runs backwards, so the clouds go with the wind.
		const double carried = 6.0 * (i + 1) / 60.0 / SkyShader::CLOUD_TILE;
		CHECK(WorldClouds::get_drift().x == doctest::Approx(1.0 - carried));
	}
	CHECK(sky->get_uniform_write_count() == before);
	CHECK(WorldClouds::get_drift().y == doctest::Approx(0.0));
	CHECK(sky->get_time_of_day() == doctest::Approx(time));

	sky->advance_clock(1.0e9);
	CHECK(WorldClouds::get_drift().x >= 0.0);
	CHECK(WorldClouds::get_drift().x < 1.0);

	const Vector2 still = WorldClouds::get_drift();
	MUTE_ERROR_PRINTING;
	sky->advance_clock(Math::NaN);
	sky->advance_clock(Math::INF);
	UNMUTE_ERROR_PRINTING;
	sky->set_cloud_wind(Vector2());
	sky->advance_clock(30.0);
	CHECK(WorldClouds::get_drift() == still);
	leave_stage(sky);
	CHECK(WorldClouds::get_drift() == Vector2());
}

TEST_CASE("[Sky][SkyCycle][Stage] The reflection map gets the drift once every reflection step") {
	SkyCycle *sky = make_equinox_sky(12.0);
	sky->set_cloud_wind(Vector2(6, 0));
	enter_stage(sky);
	Ref<ShaderMaterial> material = get_sky_material(sky);
	const uint32_t before = sky->get_uniform_write_count();

	const int short_of_step = int(SkyCycle::REFLECTION_STEP * 60.0) - 1;
	for (int i = 0; i < short_of_step; i++) {
		sky->advance_clock(1.0 / 60.0);
	}
	CHECK(sky->get_uniform_write_count() == before);
	CHECK(Vector2(material->get_shader_parameter("cloud_offset")).is_equal_approx(Vector2()));

	sky->advance_clock(2.0 / 60.0);
	CHECK(sky->get_uniform_write_count() == before + 1);
	CHECK(Vector2(material->get_shader_parameter("cloud_offset")).is_equal_approx(WorldClouds::get_drift()));
	leave_stage(sky);
}

TEST_CASE("[Sky][SkyCycle][Stage] The world's wind takes over the clouds while it blows") {
	SkyCycle *sky = make_equinox_sky(12.0);
	sky->set_cloud_wind(Vector2(6, 0));
	enter_stage(sky);

	WorldWind::State blowing;
	blowing.velocity = Vector3(0, 0, 3);
	WorldWind::set_state(blowing);
	sky->advance_clock(10.0);
	CHECK(WorldClouds::get_drift().x == doctest::Approx(0.0));
	CHECK(WorldClouds::get_drift().y == doctest::Approx(1.0 - 30.0 / SkyShader::CLOUD_TILE));

	WorldWind::set_state(WorldWind::State());
	sky->advance_clock(10.0);
	CHECK(WorldClouds::get_drift().x == doctest::Approx(1.0 - 60.0 / SkyShader::CLOUD_TILE));
	CHECK(sky->get_cloud_wind() == Vector2(6, 0));
	leave_stage(sky);
}

TEST_CASE("[Sky][SkyCycle][Stage] The clouds are seen from the camera") {
	SkyCycle *sky = make_equinox_sky(12.0);
	enter_stage(sky);
	Camera3D *camera = heap_new(Camera3D);
	Stage::get_singleton()->get_root()->add_child(camera);
	camera->set_position(Vector3(20, 2000, -30));
	camera->make_current();

	sky->advance_clock(1.0 / 60.0);
	CHECK(WorldClouds::get_camera().is_equal_approx(Vector3(20, 2000, -30)));

	camera->set_position(Vector3(25, 2100, -30));
	sky->advance_clock(1.0 / 60.0);
	CHECK(WorldClouds::get_camera().is_equal_approx(Vector3(25, 2100, -30)));

	leave_stage(sky);
	CHECK(WorldClouds::get_camera() == Vector3());
	Stage::get_singleton()->get_root()->remove_child(camera);
	heap_delete(camera);
}

TEST_CASE("[Sky][SkyCycle][Stage] Only one sky at a time says where the clouds are seen from") {
	SkyCycle *first = make_equinox_sky(12.0);
	SkyCycle *second = make_equinox_sky(12.0);
	first->set_cloud_wind(Vector2(6, 0));
	enter_stage(first);
	enter_stage(second);
	CHECK(WorldClouds::is_writer(first->get_instance_id()));
	CHECK_FALSE(WorldClouds::is_writer(second->get_instance_id()));

	first->advance_clock(1.0);
	const Vector2 drifted = WorldClouds::get_drift();
	REQUIRE(drifted != Vector2());
	// The second sky stands still, and must not put the drift back.
	second->advance_clock(1.0);
	CHECK(WorldClouds::get_drift() == drifted);
	// Nor when its clouds go, as they were never writing.
	second->set_clouds_enabled(false);
	CHECK(WorldClouds::get_drift() == drifted);
	second->set_clouds_enabled(true);

	leave_stage(first);
	CHECK(WorldClouds::get_drift() == Vector2());
	second->advance_clock(1.0);
	CHECK(WorldClouds::is_writer(second->get_instance_id()));
	leave_stage(second);
}

TEST_CASE("[Sky][SkyCycle][Stage] A scene cannot override the cloud values the engine writes") {
	ShaderGlobalsOverride *overrides = heap_new(ShaderGlobalsOverride);
	List<PropertyInfo> listed;
	overrides->get_property_list(&listed);
	const Vector<StringName> globals = RS::get_singleton()->global_shader_parameter_get_list();
	for (const char *value : { "orblit_cloud_camera", "orblit_cloud_drift", "orblit_cloud_level" }) {
		CHECK(globals.has(value));
		CHECK(WorldClouds::is_engine_value(value));
		for (const PropertyInfo &property : listed) {
			CHECK(property.name != "params/" + String(value));
		}
	}
	CHECK_FALSE(WorldClouds::is_engine_value("my_value"));
	heap_delete(overrides);
}

TEST_CASE("[Sky][SkyCycle] The frame runs to follow the camera, but not in the editor or with clouds off") {
	SkyCycle *sky = heap_new(SkyCycle);
	sky->set_day_length(0.0);
	sky->set_cloud_wind(Vector2());
	CHECK(sky->is_internal_frame_enabled());
	sky->set_clouds_enabled(false);
	CHECK_FALSE(sky->is_internal_frame_enabled());
	sky->set_clouds_enabled(true);
	CHECK(sky->is_internal_frame_enabled());
	heap_delete(sky);

#ifdef TOOLS_ENABLED // A template build has no editor hint to set.
	Engine::get_singleton()->set_editor_hint(true);
	SkyCycle *editor_sky = heap_new(SkyCycle);
	editor_sky->set_day_length(0.0);
	CHECK_FALSE(editor_sky->is_internal_frame_enabled());
	heap_delete(editor_sky);
	Engine::get_singleton()->set_editor_hint(false);
#endif
}

struct FrameCost {
	double mean_usec = 0.0;
	double worst_usec = 0.0;
	uint32_t writes = 0;
	uint32_t solves = 0;
};

constexpr int COST_FRAMES = 3600;

// Runs a sky for a minute of frames at 60 a second, then frees it.
static FrameCost measure_frames(SkyCycle *in_sky) {
	enter_stage(in_sky);
	FrameCost cost;
	const uint32_t writes_before = in_sky->get_uniform_write_count();
	const uint32_t solves_before = in_sky->get_solve_count();
	const uint64_t loop_start = OS::get_singleton()->get_ticks_usec();
	for (int i = 0; i < COST_FRAMES; i++) {
		const uint64_t start = OS::get_singleton()->get_ticks_usec();
		in_sky->advance_clock(1.0 / 60.0);
		cost.worst_usec = MAX(cost.worst_usec, double(OS::get_singleton()->get_ticks_usec() - start));
	}
	cost.mean_usec = double(OS::get_singleton()->get_ticks_usec() - loop_start) / COST_FRAMES;
	cost.writes = in_sky->get_uniform_write_count() - writes_before;
	cost.solves = in_sky->get_solve_count() - solves_before;
	leave_stage(in_sky);
	return cost;
}

// Prints the cost of a frame and asserts only the write counts, which are exact.
TEST_CASE("[Sky][SkyCycle][Stage][Timing] A frame of a paused sky, a moving sky and a moving sky with clouds") {
	// A day in a minute, so the minute crosses dawn, noon, dusk and night.
	SkyCycle *moving = make_equinox_sky(0.0);
	moving->set_day_length(60.0);
	moving->set_clouds_enabled(false);
	SkyCycle *moving_clouds = make_equinox_sky(0.0);
	moving_clouds->set_day_length(60.0);
	moving_clouds->set_cloud_wind(Vector2(6, 2));
	SkyCycle *paused = make_equinox_sky(12.0);

	const FrameCost moving_cost = measure_frames(moving);
	const FrameCost clouds_cost = measure_frames(moving_clouds);
	const FrameCost paused_cost = measure_frames(paused);

	const char *names[3] = { "moving, no clouds", "moving, clouds", "paused" };
	const FrameCost *costs[3] = { &moving_cost, &clouds_cost, &paused_cost };
	for (int i = 0; i < 3; i++) {
		const double seconds = COST_FRAMES / 60.0;
		print_line(vformat("SkyCycle frame, %s: mean %s us, worst %s us, %s solves and %s uniform writes a second", names[i], String::num(costs[i]->mean_usec, 3), String::num(costs[i]->worst_usec, 1), String::num(costs[i]->solves / seconds, 1), String::num(costs[i]->writes / seconds, 1)));
	}

	// One step more than the count, because the sums of frames can land either side of a step.
	const uint32_t most_steps = 1 + uint32_t(COST_FRAMES / (SkyCycle::WRITE_STEP * 60.0));
	CHECK(paused_cost.writes == 0);
	CHECK(moving_cost.writes > 0);
	CHECK(moving_cost.solves <= most_steps);
	// The drift adds one write every reflection step and nothing else.
	CHECK(clouds_cost.writes <= moving_cost.writes + 1 + uint32_t(COST_FRAMES / (SkyCycle::REFLECTION_STEP * 60.0)));
}

} // namespace TestSkyCycle
