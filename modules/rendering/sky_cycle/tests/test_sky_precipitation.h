/**************************************************************************/
/*  test_sky_precipitation.h                                              */

#pragma once

#include "../sky_precipitation.h"
#include "test_sky_helpers.h"

#include "scene/resources/multimesh.h"
#include "scene/resources/spatial/primitive_meshes.h"
#include "scene/resources/world_wind.h"
#include "scene/spatial/camera_spatial.h"
#include "scene/spatial/multimesh_instance_spatial.h"

#include "modules/modules_enabled.gen.h" // For physics 3D.

#ifdef MODULE_PHYSICS_SPATIAL_ENABLED
#include "scene/resources/spatial/box_shape_spatial.h"
#include "scene/spatial/physics/collision_shape_spatial.h"
#include "scene/spatial/physics/rigid_body_spatial.h"
#include "scene/spatial/physics/static_body_spatial.h"
#include "systems/physics_spatial/physics_system_spatial.h"
#endif

namespace TestSkyCycle {

static SkyPrecipitation *get_precipitation(const SkyCycle *in_sky) {
	for (int i = 0; i < in_sky->get_child_count(true); i++) {
		SkyPrecipitation *found = Object::cast_to<SkyPrecipitation>(in_sky->get_child(i, true));
		if (found) {
			return found;
		}
	}
	return nullptr;
}

// Instances drawn, or -1 if that kind was never made.
static int get_drawn(const SkyPrecipitation *in_precipitation, const char *in_name_arg) {
	for (int i = 0; i < in_precipitation->get_child_count(true); i++) {
		const MultiMeshInstance3D *kind = Object::cast_to<MultiMeshInstance3D>(in_precipitation->get_child(i, true));
		if (kind && kind->get_name() == StringName(in_name_arg)) {
			return kind->is_visible() ? kind->get_multimesh()->get_visible_instance_count() : 0;
		}
	}
	return -1;
}

// The way one kind of drop falls, as its shader reads it.
static Vector3 get_fall(const SkyPrecipitation *in_precipitation, const char *in_name_arg) {
	for (int i = 0; i < in_precipitation->get_child_count(true); i++) {
		const MultiMeshInstance3D *kind = Object::cast_to<MultiMeshInstance3D>(in_precipitation->get_child(i, true));
		if (kind && kind->get_name() == StringName(in_name_arg)) {
			const Ref<PrimitiveMesh> quad = kind->get_multimesh()->get_mesh();
			const Ref<ShaderMaterial> material = quad->get_material();
			return material->get_shader_parameter("fall");
		}
	}
	return Vector3();
}

// A flat roof 3 m up, over x from 2 to 4 and z from 1 to 3.
static float fake_roof(const Vector2 &in_at) {
	const bool under = in_at.x > 2 && in_at.x < 4 && in_at.y > 1 && in_at.y < 3;
	return under ? 3.0f : SkyShelter::OPEN;
}

TEST_CASE("[Sky][SkyShelter] The grid holds the roof over each cell around a point") {
	SkyShelter shelter;
	int casts = 0;
	const auto height_at = [&casts](const Vector2 &in_at) {
		casts++;
		return fake_roof(in_at);
	};

	shelter.update(Vector2(0, 0), 0, height_at);
	CHECK(casts == SkyShelter::CELLS * SkyShelter::CELLS);
	CHECK(shelter.get_height(Vector2(2.5, 1.5)) == 3.0f);
	CHECK(shelter.get_height(Vector2(-5.5, 1.5)) == SkyShelter::OPEN);

	// Nothing moved, so only the cells asked for are cast again.
	casts = 0;
	shelter.update(Vector2(0.4, 0.4), 10, height_at);
	CHECK(casts == 10);

	// One cell along, the new column is cast and no more.
	casts = 0;
	shelter.update(Vector2(1.4, 0.4), 0, height_at);
	CHECK(casts == SkyShelter::CELLS);
}

TEST_CASE("[Sky][SkyShelter] A move far away leaves no old height behind") {
	SkyShelter shelter;
	shelter.update(Vector2(0, 0), 0, fake_roof);
	shelter.update(Vector2(34.5, 33.5), 0, fake_roof);
	// The same texel as the roof, one whole grid away.
	CHECK(shelter.get_height(Vector2(34.5, 33.5)) == SkyShelter::OPEN);
}

TEST_CASE("[Sky][SkyWeather] The wet and white presets give rain or snow") {
	CHECK(make_weather(SkyWeather::PRESET_RAIN)->get_rain() == doctest::Approx(0.5));
	CHECK(make_weather(SkyWeather::PRESET_RAIN)->get_snow() == 0.0);
	CHECK(make_weather(SkyWeather::PRESET_STORM)->get_rain() == 1.0);
	CHECK(make_weather(SkyWeather::PRESET_SNOW)->get_snow() == doctest::Approx(0.5));
	CHECK(make_weather(SkyWeather::PRESET_SNOW)->get_rain() == 0.0);
	CHECK(make_weather(SkyWeather::PRESET_CLEAR)->get_rain() == 0.0);
	CHECK(make_weather(SkyWeather::PRESET_CLEAR)->get_snow() == 0.0);
}

TEST_CASE("[Sky][SkyCycle][Stage] Rain and snow are made only when there is some") {
	SkyCycle *sky = make_equinox_sky(12.0);
	enter_stage(sky);
	CHECK(get_precipitation(sky) == nullptr);

	sky->set_rain(0.5);
	const SkyPrecipitation *precipitation = get_precipitation(sky);
	REQUIRE(precipitation);
	CHECK(get_drawn(precipitation, "Rain") == SkyPrecipitation::MAX_DROPS / 2);
	CHECK(get_drawn(precipitation, "Splashes") == SkyPrecipitation::MAX_SPLASHES / 2);
	CHECK(get_drawn(precipitation, "Snow") == -1);

	sky->set_snow(1.0);
	CHECK(get_drawn(precipitation, "Snow") == SkyPrecipitation::MAX_FLAKES);

	sky->set_rain(0.0);
	sky->set_snow(0.0);
	CHECK(get_drawn(precipitation, "Rain") == 0);
	CHECK(get_drawn(precipitation, "Splashes") == 0);
	CHECK(get_drawn(precipitation, "Snow") == 0);
	CHECK_FALSE(precipitation->is_internal_frame_enabled());
	leave_stage(sky);
}

TEST_CASE("[Sky][SkyCycle][Stage] The world's wind tilts the rain while it blows") {
	SkyCycle *sky = make_equinox_sky(12.0);
	sky->set_cloud_wind(Vector2(6, 2));
	sky->set_rain(1.0);
	enter_stage(sky);
	const SkyPrecipitation *precipitation = get_precipitation(sky);
	REQUIRE(precipitation);
	CHECK(get_fall(precipitation, "Rain").is_equal_approx(Vector3(2.1, -9, 0.7)));

	WorldWind::State blowing;
	blowing.velocity = Vector3(-10, 0, 4);
	WorldWind::set_state(blowing);
	Stage::get_singleton()->process(0.1);
	CHECK(get_fall(precipitation, "Rain").is_equal_approx(Vector3(-3.5, -9, 1.4)));

	WorldWind::set_state(WorldWind::State());
	Stage::get_singleton()->process(0.1);
	CHECK(get_fall(precipitation, "Rain").is_equal_approx(Vector3(2.1, -9, 0.7)));
	leave_stage(sky);
}

#ifdef MODULE_PHYSICS_SPATIAL_ENABLED

TEST_CASE("[Sky][SkyCycle][Stage][Physics] The shelter finds a roof around the camera") {
	StaticBody3D *roof = heap_new(StaticBody3D);
	CollisionShape3D *shape = heap_new(CollisionShape3D);
	Ref<BoxShape3D> box;
	box.instantiate();
	box->set_size(Vector3(4, 0.2, 4));
	shape->set_shape(box);
	roof->add_child(shape);
	roof->set_position(Vector3(0, 3, 0));
	Stage::get_singleton()->get_root()->add_child(roof);
	// A second roof far overhead, and a pile of loose bodies on the first one.
	StaticBody3D *high = heap_new(StaticBody3D);
	CollisionShape3D *high_shape = heap_new(CollisionShape3D);
	high_shape->set_shape(box);
	high->add_child(high_shape);
	high->set_position(Vector3(10, 60, 10));
	Stage::get_singleton()->get_root()->add_child(high);
	Vector<RigidBody3D *> pile;
	for (int i = 0; i < 5; i++) {
		RigidBody3D *body = heap_new(RigidBody3D);
		CollisionShape3D *body_shape = heap_new(CollisionShape3D);
		body_shape->set_shape(box);
		body->add_child(body_shape);
		body->set_freeze_enabled(true);
		body->set_position(Vector3(0, 4 + i, 0));
		Stage::get_singleton()->get_root()->add_child(body);
		pile.push_back(body);
	}
	Camera3D *camera = heap_new(Camera3D);
	camera->set_position(Vector3(0, 1.6, 0));
	Stage::get_singleton()->get_root()->add_child(camera);
	camera->make_current();

	SkyCycle *sky = make_equinox_sky(12.0);
	sky->set_rain(1.0);
	enter_stage(sky);
	PhysicsSystem3D *physics = PhysicsSystem3D::get_singleton();
	Stage::get_singleton()->flush_transform_notifications();
	physics->step(1.0 / 60.0);
	physics->flush_queries();
	Stage::get_singleton()->physics_process(1.0 / 60.0);

	const SkyPrecipitation *precipitation = get_precipitation(sky);
	REQUIRE(precipitation);
	CHECK(precipitation->get_shelter().get_height(Vector2(0.5, 0.5)) == doctest::Approx(3.1));
	CHECK(precipitation->get_shelter().get_height(Vector2(9.5, 9.5)) == doctest::Approx(60.1));
	CHECK(precipitation->get_shelter().get_height(Vector2(-9.5, -9.5)) == SkyShelter::OPEN);

	leave_stage(sky);
	for (RigidBody3D *body : pile) {
		heap_delete(body);
	}
	heap_delete(camera);
	heap_delete(high);
	heap_delete(roof);
}

#endif // MODULE_PHYSICS_SPATIAL_ENABLED

} // namespace TestSkyCycle
