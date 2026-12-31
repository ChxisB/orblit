/**************************************************************************/
/*  test_sky_cloud_front.h                                                */
/**************************************************************************/

#pragma once

#include "../sky_cloud_front.h"
#include "../sky_cycle.h"
#include "test_sky_helpers.h"

#include "scene/resources/environment.h"
#include "scene/resources/material.h"
#include "scene/resources/prefab.h"
#include "scene/resources/shader.h"
#include "scene/spatial/camera_spatial.h"
#include "scene/stage/stage.h"
#include "tests/test_macros.h"

namespace TestSkyCloudFront {

static SkyCloudFront *get_front(const SkyCycle *in_sky) {
	for (int i = 0; i < in_sky->get_child_count(true); i++) {
		if (SkyCloudFront *front = Object::cast_to<SkyCloudFront>(in_sky->get_child(i, true))) {
			return front;
		}
	}
	return nullptr;
}

// A sky in the stage and the camera that sees it. The cloud base is at 1500 m.
struct FlightScene {
	SkyCycle *sky = TestSkyCycle::make_equinox_sky(12.0);
	Camera3D *camera = heap_new(Camera3D);

	FlightScene() {
		TestSkyCycle::enter_stage(sky);
		Stage::get_singleton()->get_root()->add_child(camera);
		camera->make_current();
	}

	~FlightScene() {
		TestSkyCycle::leave_stage(sky);
		Stage::get_singleton()->get_root()->remove_child(camera);
		heap_delete(camera);
	}

	void fly_to(real_t in_height) {
		camera->set_position(Vector3(0, in_height, 0));
		sky->advance_clock(1.0 / 60.0);
	}

	bool is_front_shown() const {
		const SkyCloudFront *front = get_front(sky);
		return front && front->is_visible();
	}
};

TEST_CASE("[Sky][SkyCloudFront] It fades in under the cloud base") {
	CHECK(SkyCloudFront::get_fade(2.0, 1500.0) == doctest::Approx(0.0));
	CHECK(SkyCloudFront::get_fade(1300.0, 1500.0) == doctest::Approx(0.0));
	CHECK(SkyCloudFront::get_fade(1400.0, 1500.0) == doctest::Approx(0.5));
	CHECK(SkyCloudFront::get_fade(1500.0, 1500.0) == doctest::Approx(1.0));
	CHECK(SkyCloudFront::get_fade(9000.0, 1500.0) == doctest::Approx(1.0));
	// The lowest base still leaves the ground clear.
	CHECK(SkyCloudFront::get_fade(2.0, 100.0) == doctest::Approx(0.0));
}

TEST_CASE("[Sky][SkyCloudFront][Stage] A camera on the ground gets no node") {
	FlightScene scene;
	scene.fly_to(2.0);
	CHECK(get_front(scene.sky) == nullptr);
}

TEST_CASE("[Sky][SkyCloudFront][Stage] It shows near the base, inside the layer and above it") {
	FlightScene scene;
	scene.fly_to(1400.0);
	CHECK(scene.is_front_shown());
	CHECK(real_t(get_front(scene.sky)->get_material()->get_shader_parameter("fade")) == doctest::Approx(0.5));
	scene.fly_to(1900.0);
	CHECK(scene.is_front_shown());
	scene.fly_to(3600.0);
	CHECK(scene.is_front_shown());
	CHECK(real_t(get_front(scene.sky)->get_material()->get_shader_parameter("fade")) == doctest::Approx(1.0));
	// Back on the ground it stays, hidden.
	scene.fly_to(2.0);
	CHECK(get_front(scene.sky) != nullptr);
	CHECK_FALSE(scene.is_front_shown());
}

TEST_CASE("[Sky][SkyCloudFront][Stage] It goes away with the clouds") {
	FlightScene scene;
	scene.fly_to(1900.0);
	REQUIRE(scene.is_front_shown());

	scene.sky->set_clouds_enabled(false);
	CHECK_FALSE(scene.is_front_shown());
	scene.fly_to(1900.0);
	CHECK_FALSE(scene.is_front_shown());
	scene.sky->set_clouds_enabled(true);
	CHECK(scene.is_front_shown());

	scene.sky->set_cloud_coverage(0.0);
	scene.fly_to(1900.0);
	CHECK_FALSE(scene.is_front_shown());
}

TEST_CASE("[Sky][SkyCloudFront][Stage] The volumetric fog leaves the sky while it shows") {
	FlightScene scene;
	const Ref<Environment> environment = scene.sky->get_environment();
	environment->set_volumetric_fog_sky_affect(0.5);
	scene.fly_to(1400.0);
	CHECK(environment->get_volumetric_fog_sky_affect() == doctest::Approx(0.25));
	scene.fly_to(1900.0);
	CHECK(environment->get_volumetric_fog_sky_affect() == doctest::Approx(0.0));
	scene.fly_to(2.0);
	CHECK(environment->get_volumetric_fog_sky_affect() == doctest::Approx(0.5));

	scene.fly_to(1900.0);
	scene.sky->set_clouds_enabled(false);
	CHECK(environment->get_volumetric_fog_sky_affect() == doctest::Approx(0.5));
}

TEST_CASE("[Sky][SkyCloudFront][Stage] It marches with the sky's cloud values") {
	FlightScene scene;
	scene.sky->set_cloud_coverage(0.8);
	scene.fly_to(1900.0);
	const Ref<ShaderMaterial> front = get_front(scene.sky)->get_material();
	const Ref<ShaderMaterial> sky = TestSkyCycle::get_sky_material(scene.sky);
	// The values from before it was made.
	CHECK(real_t(front->get_shader_parameter("cloud_coverage")) == doctest::Approx(0.8));
	CHECK(front->get_shader_parameter("cloud_noise") == sky->get_shader_parameter("cloud_noise"));
	// And the ones that move after.
	scene.sky->set_cloud_density(2.5);
	CHECK(real_t(front->get_shader_parameter("cloud_density")) == doctest::Approx(2.5));
	CHECK(front->get_render_priority() == SkyCloudFront::RENDER_PRIORITY);
	CHECK(front->get_shader()->get_code().contains("depth_test_inverted"));
}

TEST_CASE("[Sky][SkyCloudFront][Stage] It is as bright as the clouds the sky draws") {
	FlightScene scene;
	scene.sky->get_environment()->set_bg_energy_multiplier(2.0);
	scene.fly_to(1900.0);
	// The sky's half size pass and its full one each take the energy, so the clouds get it twice.
	// The tests run no OpenGL renderer, which takes it once.
	CHECK(real_t(get_front(scene.sky)->get_material()->get_shader_parameter("brightness")) == doctest::Approx(4.0));
}

TEST_CASE("[Sky][SkyCloudFront][Stage] It is not saved with the scene") {
	FlightScene scene;
	scene.fly_to(1900.0);
	REQUIRE(get_front(scene.sky) != nullptr);

	Ref<Prefab> prefab;
	prefab.instantiate();
	REQUIRE(prefab->pack(scene.sky) == OK);
	SkyCycle *copy = Object::cast_to<SkyCycle>(prefab->instantiate(Prefab::GEN_EDIT_STATE_DISABLED));
	REQUIRE(copy != nullptr);
	CHECK(get_front(copy) == nullptr);
	heap_delete(copy);
}

} // namespace TestSkyCloudFront
