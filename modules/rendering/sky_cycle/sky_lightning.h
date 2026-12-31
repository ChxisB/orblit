/**************************************************************************/
/*  sky_lightning.h                                                     */
/**************************************************************************/

#pragma once

#include "core/containers/local_vector.h"
#include "core/math/random_pcg.h"
#include "core/math/vector3.h"
#include "scene/resources/immediate_mesh.h"
#include "scene/resources/material.h"
#include "scene/spatial/entity_spatial.h"

class DirectionalLight3D;
class MeshInstance3D;

// Lightning around the camera. A strike draws a branched bolt, flickers a light
// and the clouds, and signals thunder on the sky when its sound arrives. The
// flash casts no shadow and writes nothing to the sky's reflection map.
class SkyLightning final : public Entity3D {
	ORBLIT_CLASS(SkyLightning, Entity3D);

public:
	static constexpr double FLASH_LENGTH = 0.5;
	static constexpr double SOUND_SPEED = 343.0;

	// One straight piece of a bolt. The trunk has a weight of 1, branches less.
	struct Segment {
		Vector3 from;
		Vector3 to;
		float weight = 1.0;
	};

	// How bright a strike is `in_seconds` after it hit, from 0 to 1.
	[[nodiscard]] static real_t flash_at(double in_seconds);
	// A jagged path from `in_from` down to `in_to` with side branches.
	[[nodiscard]] static LocalVector<Segment> make_bolt(const Vector3 &in_from, const Vector3 &in_to, RandomPCG &r_random);

private:
	struct Thunder {
		double wait = 0.0;
		real_t distance = 0.0;
	};

	MeshInstance3D *bolt = nullptr;
	DirectionalLight3D *light = nullptr;
	Ref<ImmediateMesh> mesh;
	Ref<ShaderMaterial> material;
	LocalVector<Thunder> thunders;
	// Strikes draw from their own stream, so a game's seeded one is left alone.
	RandomPCG random;
	double since_strike = FLASH_LENGTH;
	// Toward the next strike the rate sets off, one unit a strike on average.
	double charge = 0.0;
	double needed = 1.0;
	real_t per_minute = 0.0;
	real_t cloud_base = 1500.0;
	// Toward the strike, and how strongly a near one shows.
	Vector3 flash_direction;
	real_t closeness = 0.0;

	void make_nodes();
	void draw_bolt(const Vector3 &in_from, const Vector3 &in_to, real_t in_half_width);
	void show_flash(real_t in_brightness);
	void strike_near_camera();
	void advance(double in_seconds);
	void sound(double in_seconds);
	void update_processing();

protected:
	void _notification(int in_what);

public:
	SkyLightning();

	// Strikes a minute, and the height in the world of the cloud base the bolts come from.
	void set_weather(real_t in_per_minute, real_t in_cloud_base);
	// Strikes a point now. The editor shows none.
	void strike(const Vector3 &in_at);
};
