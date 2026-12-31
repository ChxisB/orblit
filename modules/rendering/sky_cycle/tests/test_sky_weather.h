/**************************************************************************/
/*  test_sky_weather.h                                                    */

#pragma once

#include "../sky_weather.h"
#include "test_sky_helpers.h"

#include "core/io/resource_loader.h"
#include "core/io/resource_saver.h"
#include "core/object/class_registry.h"
#include "scene/resources/world_weather.h"
#include "tests/test_utils.h"

namespace TestSkyCycle {

TEST_CASE("[Sky][SkyWeather] A preset fills the values and a change by hand makes it custom") {
	const Ref<SkyWeather> weather = make_weather(SkyWeather::PRESET_STORM);
	CHECK(weather->get_cloud_coverage() == doctest::Approx(1.0));
	CHECK(weather->get_overcast() == doctest::Approx(1.0));
	CHECK(weather->get_cloud_wind() == Vector2(22, 9));

	weather->set_cloud_coverage(1.0);
	CHECK(weather->get_preset() == SkyWeather::PRESET_STORM);

	weather->set_cloud_coverage(0.4);
	CHECK(weather->get_preset() == SkyWeather::PRESET_CUSTOM);
	CHECK(weather->get_overcast() == doctest::Approx(1.0));
}

TEST_CASE("[Sky][SkyWeather] No two presets give the same weather") {
	for (int a = SkyWeather::PRESET_CLEAR; a < SkyWeather::PRESET_MAX; a++) {
		const SkyWeatherValues first = make_weather(SkyWeather::Preset(a))->get_values();
		for (int b = a + 1; b < SkyWeather::PRESET_MAX; b++) {
			CHECK_FALSE_MESSAGE(first == make_weather(SkyWeather::Preset(b))->get_values(), "Presets ", a, " and ", b);
		}
	}
}

TEST_CASE("[Sky][SkyWeather] A saved weather keeps its preset and its own values") {
	const String path = TestUtils::get_temp_path("sky_weather.ores");

	const Ref<SkyWeather> preset = make_weather(SkyWeather::PRESET_FOG);
	CHECK(ResourceSaver::save(preset, path) == OK);
	Ref<SkyWeather> loaded = ResourceLoader::load(path, "", ResourceFormatLoader::CACHE_MODE_IGNORE);
	REQUIRE(loaded.is_valid());
	CHECK(loaded->get_preset() == SkyWeather::PRESET_FOG);
	CHECK(loaded->get_values() == preset->get_values());

	const Ref<SkyWeather> own = make_weather(SkyWeather::PRESET_FOG);
	own->set_haze(2.5);
	CHECK(ResourceSaver::save(own, path) == OK);
	loaded = ResourceLoader::load(path, "", ResourceFormatLoader::CACHE_MODE_IGNORE);
	REQUIRE(loaded.is_valid());
	CHECK(loaded->get_preset() == SkyWeather::PRESET_CUSTOM);
	CHECK(loaded->get_values() == own->get_values());
}

TEST_CASE("[Sky][SkyCycle][Stage] A change of weather with no time applies at once") {
	SkyCycle *sky = make_equinox_sky(12.0);
	enter_stage(sky);
	const Ref<SkyWeather> storm = make_weather(SkyWeather::PRESET_STORM);

	sky->change_weather(storm, 0.0);

	CHECK(sky->get_cloud_coverage() == doctest::Approx(1.0));
	CHECK(sky->get_overcast() == doctest::Approx(1.0));
	CHECK(sky->get_cloud_wind() == Vector2(22, 9));
	CHECK(sky->get_fog_density() == doctest::Approx(0.006));
	leave_stage(sky);
}

TEST_CASE("[Sky][SkyCycle][Stage] A change of weather moves over its time and then stops") {
	SkyCycle *sky = make_equinox_sky(12.0);
	// Clouds follow the camera on every frame, so they are off here.
	sky->set_clouds_enabled(false);
	enter_stage(sky);
	const Ref<SkyWeather> still = make_weather(SkyWeather::PRESET_STORM);
	still->set_cloud_wind(Vector2());
	CHECK_FALSE(sky->is_internal_frame_enabled());

	sky->change_weather(still, 10.0);
	CHECK(sky->is_internal_frame_enabled());
	CHECK(sky->get_overcast() == doctest::Approx(0.0));

	sky->advance_clock(5.0);
	CHECK(sky->get_overcast() == doctest::Approx(0.5));
	CHECK(sky->get_cloud_coverage() == doctest::Approx(0.75));

	sky->advance_clock(6.0);
	CHECK(sky->get_overcast() == 1.0);
	CHECK(sky->get_cloud_coverage() == 1.0);
	CHECK_FALSE(sky->is_internal_frame_enabled());
	leave_stage(sky);
}

TEST_CASE("[Sky][SkyCycle][Stage] A change of weather blends the thickness of the cloud") {
	SkyCycle *sky = make_equinox_sky(12.0);
	enter_stage(sky);
	const Ref<SkyWeather> storm = make_weather(SkyWeather::PRESET_STORM);
	CHECK(storm->get_cloud_thickness() == doctest::Approx(2600.0));
	CHECK(make_weather(SkyWeather::PRESET_FOG)->get_cloud_thickness() < 900.0);

	sky->change_weather(storm, 10.0);
	sky->advance_clock(5.0);
	CHECK(sky->get_cloud_thickness() == doctest::Approx(1750.0));
	CHECK(real_t(get_sky_material(sky)->get_shader_parameter("cloud_thickness")) == doctest::Approx(1750.0));
	sky->advance_clock(6.0);
	CHECK(sky->get_cloud_thickness() == doctest::Approx(2600.0));

	storm->set_cloud_thickness(1.0);
	CHECK(storm->get_cloud_thickness() == doctest::Approx(100.0));
	CHECK(storm->get_preset() == SkyWeather::PRESET_CUSTOM);
	leave_stage(sky);
}

TEST_CASE("[Sky][SkyCycle][Stage] Rain wets the world over the change and a leaving sky dries it") {
	SkyCycle *sky = make_equinox_sky(12.0);
	enter_stage(sky);
	sky->change_weather(make_weather(SkyWeather::PRESET_RAIN), 10.0);

	sky->advance_clock(5.0);
	CHECK(sky->get_wetness() == doctest::Approx(0.425));
	CHECK(WorldWeather::get_values().x == doctest::Approx(0.425));

	sky->change_weather(make_weather(SkyWeather::PRESET_SNOW), 0.0);
	CHECK(WorldWeather::get_values().y == doctest::Approx(sky->get_snow_cover()));
	CHECK(sky->get_snow_cover() > 0.5);

	leave_stage(sky);
	CHECK(WorldWeather::get_values().x == 0.0);
	CHECK(WorldWeather::get_values().y == 0.0);
}

TEST_CASE("[Sky][SkyCycle][Stage] One sky writes the world, and the next takes over when it leaves") {
	SkyCycle *first = make_equinox_sky(12.0);
	SkyCycle *second = make_equinox_sky(12.0);
	first->set_wetness(1.0);
	enter_stage(first);
	enter_stage(second);
	second->set_wetness(0.5);
	CHECK(WorldWeather::get_values().x == doctest::Approx(1.0));

	leave_stage(first);
	CHECK(WorldWeather::get_values().x == 0.0);
	Stage::get_singleton()->physics_process(0.016);
	CHECK(WorldWeather::get_values().x == doctest::Approx(0.5));

	leave_stage(second);
	CHECK(WorldWeather::get_values().x == 0.0);
}

TEST_CASE("[Sky][SkyCycle][Stage] A change of weather moves in finer steps than the clock") {
	SkyCycle *sky = make_equinox_sky(12.0);
	enter_stage(sky);
	sky->change_weather(make_weather(SkyWeather::PRESET_STORM), 10.0);

	sky->advance_clock(0.1);

	CHECK(sky->get_overcast() == doctest::Approx(0.01));
	leave_stage(sky);
}

TEST_CASE("[Sky][SkyCycle][Stage] Time already waiting does not count toward a new change") {
	SkyCycle *sky = make_equinox_sky(12.0);
	sky->set_overcast(0.0);
	enter_stage(sky);
	sky->advance_clock(0.45);
	sky->change_weather(make_weather(SkyWeather::PRESET_STORM), 1.0);
	sky->advance_clock(0.1);
	CHECK(sky->get_overcast() == doctest::Approx(0.1));
	leave_stage(sky);
}

#ifdef TOOLS_ENABLED

TEST_CASE("[Sky][SkyWeather] The editor undoes a preset with the values it fills") {
	List<StringName> linked;
	ClassRegistry::get_linked_properties_info("SkyWeather", "preset", &linked);
	CHECK(linked.size() == 13);
}

#endif // TOOLS_ENABLED

TEST_CASE("[Sky][SkyCycle][Stage] Overcast dims the sun and reaches the shader") {
	SkyCycle *sky = make_equinox_sky(12.0);
	enter_stage(sky);
	const DirectionalLight3D *sun = get_light(sky, "SunLight");
	REQUIRE(sun);
	const real_t clear_energy = sun->get_param(Light3D::PARAM_ENERGY);

	sky->set_overcast(1.0);

	CHECK(sun->get_param(Light3D::PARAM_ENERGY) == doctest::Approx(clear_energy * 0.15));
	CHECK(double(get_sky_material(sky)->get_shader_parameter("overcast")) == doctest::Approx(1.0));
	leave_stage(sky);
}

TEST_CASE("[Sky][SkyCycle] A weather that is missing changes nothing") {
	SkyCycle *sky = make_equinox_sky(12.0);
	MUTE_ERROR_PRINTING;
	sky->change_weather(Ref<SkyWeather>(), 1.0);
	UNMUTE_ERROR_PRINTING;
	CHECK(sky->get_cloud_coverage() == doctest::Approx(0.5));
	heap_delete(sky);
}

} // namespace TestSkyCycle
