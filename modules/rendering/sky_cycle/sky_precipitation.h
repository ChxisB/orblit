/**************************************************************************/
/*  sky_precipitation.h                                                   */

#pragma once

#include "sky_shelter.h"
#include "sky_weather.h"

#include "scene/resources/material.h"
#include "scene/spatial/entity_spatial.h"

class MultiMeshInstance3D;

// Rain and snow around the camera. Each is a fixed set of quads that the vertex
// shader keeps in a box around the camera, so the CPU does no work per drop.
// A collider above a place keeps both out of it, and rain splashes on the
// highest one. In the editor the drops stand still and nothing shelters them.
class SkyPrecipitation final : public Entity3D {
	ORBLIT_CLASS(SkyPrecipitation, Entity3D);

public:
	// How one kind looks and moves.
	struct Look {
		const char *name;
		const char *define;
		int count;
		real_t fall_speed;
		real_t wind_share;
		real_t brightness;
	};

	static constexpr int MAX_DROPS = 8000;
	static constexpr int MAX_FLAKES = 8000;
	static constexpr int MAX_SPLASHES = 1500;
	static constexpr int RAYS_PER_STEP = 32;

private:
	struct Kind {
		const Look &look;
		MultiMeshInstance3D *instance = nullptr;
		Ref<ShaderMaterial> material = nullptr;
		Vector3 offset = Vector3(0, 0, 0);
	};

	static const Look RAIN_LOOK;
	static const Look SNOW_LOOK;
	static const Look SPLASH_LOOK;

	Kind rain{ RAIN_LOOK };
	Kind snow{ SNOW_LOOK };
	Kind splashes{ SPLASH_LOOK };
	SkyShelter shelter;
	// The weather's own wind.
	Vector2 wind;
	// Wetness and snow cover.
	Vector2 surface;

	void make(Kind &r_kind);
	Vector3 get_velocity(const Look &in_look) const;
	void set_kind(Kind &r_kind, real_t in_amount, const Color &in_light);
	void fall(Kind &r_kind, double in_seconds) const;
	void write_world();
	void cast_shelter();

protected:
	void _notification(int in_what);

public:
	// `in_light` is the light the drops are seen in, in linear color.
	void set_weather(const SkyWeatherValues &in_values, const Color &in_light);
	const SkyShelter &get_shelter() const { return shelter; }
};
