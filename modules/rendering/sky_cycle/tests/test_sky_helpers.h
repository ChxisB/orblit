/**************************************************************************/
/*  test_sky_helpers.h                                                    */

#pragma once

#include "../sky_cycle.h"
#include "../sky_weather.h"

#include "scene/resources/environment.h"
#include "scene/resources/material.h"
#include "scene/resources/sky.h"
#include "scene/spatial/light_spatial.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "tests/test_macros.h"

// Shared by the sky tests. A test header that includes one with test cases does not lint.
namespace TestSkyCycle {

// A sky at the equator on the March equinox, with its clock and its clouds stopped.
static SkyCycle *make_equinox_sky(double in_hours) {
	SkyCycle *sky = heap_new(SkyCycle);
	sky->set_day_length(0.0);
	sky->set_cloud_wind(Vector2());
	sky->set_year(2000);
	sky->set_month(3);
	sky->set_day(20);
	sky->set_time_of_day(in_hours);
	sky->set_latitude(0.0);
	sky->set_longitude(0.0);
	return sky;
}

static void enter_stage(SkyCycle *in_sky) {
	Stage::get_singleton()->get_root()->add_child(in_sky);
}

static void leave_stage(SkyCycle *in_sky) {
	Stage::get_singleton()->get_root()->remove_child(in_sky);
	heap_delete(in_sky);
}

static Ref<ShaderMaterial> get_sky_material(const SkyCycle *in_sky) {
	Ref<Environment> environment = in_sky->get_environment();
	REQUIRE(environment.is_valid());
	REQUIRE(environment->get_sky().is_valid());
	return environment->get_sky()->get_material();
}

static DirectionalLight3D *get_light(const SkyCycle *in_sky, const char *in_name_arg) {
	for (int i = 0; i < in_sky->get_child_count(true); i++) {
		Entity *child = in_sky->get_child(i, true);
		if (child->get_name() == StringName(in_name_arg)) {
			return Object::cast_to<DirectionalLight3D>(child);
		}
	}
	return nullptr;
}

static Ref<SkyWeather> make_weather(SkyWeather::Preset in_preset) {
	Ref<SkyWeather> weather;
	weather.instantiate();
	weather->set_preset(in_preset);
	return weather;
}

} // namespace TestSkyCycle
