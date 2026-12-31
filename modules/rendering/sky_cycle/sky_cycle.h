/**************************************************************************/
/*  sky_cycle.h                                                           */

#pragma once

#include "sky_calendar.h"
#include "sky_ephemeris.h"
#include "sky_scatter.h"
#include "sky_uniforms.h"
#include "sky_weather.h"

#include "scene/resources/texture.h"
#include "scene/spatial/world_environment.h"

class Camera3D;
class DirectionalLight3D;
class SkyCloudFront;
class SkyLightning;
class SkyPrecipitation;

// A clock, a place on Earth and the sun and moon that follow from them.
// The clock is local time. `utc_offset` says how far local time is ahead of
// UTC, and the sun is found from UTC. The clock runs in a game, one day in
// `day_length` seconds, and stays where the inspector puts it in the editor.
// Directions are in the world frame. North is -Z until `north_offset` turns it.
// The sky is solved when the entity is made and when the time or the place
// changes, and at no other time. When it is ready the entity builds a sky and
// a shader material, and shows them through the Environment the author set. If
// there is none it makes one, and does not store it, because it is built again
// on each ready. An Environment set later gets the sky at the next update.
// A change reaches the material only as the uniforms that moved.
// Two internal directional lights, for the sun and the moon, follow the
// solution. The sky is also the ambient light, and the exposure and the fog of
// the Environment follow it. The lights are not saved with the scene.
// Stars come from a hash in the shader and turn with the hours and the season.
// The twinkle phase moves with the running clock, and a paused night writes
// nothing to the material.
// Clouds are a volume marched in the half resolution pass, from noise baked once
// on the CPU. A camera near the cloud layer or above it also gets a
// SkyCloudFront, which puts cloud in front of solid things. In a game each frame gives the shader the camera and how far the
// wind has carried the clouds, as global values that redraw nothing else. The
// reflection map sees them from the world origin and catches up every
// `REFLECTION_STEP`. In the editor they stand still, seen from the origin. With
// clouds off the shader has no cloud code and no half resolution pass.
// The engine draws the sky into its reflection map again when a uniform or the
// fog changes, and that takes GPU time on many frames. A moving sky therefore
// moves on in steps of `WRITE_STEP`, not on every frame.
// `change_weather` blends the cloud, haze, fog and overcast values to a
// weather. While it runs it moves in steps of `WEATHER_STEP` and overwrites
// values set by hand. The editor has no running time, so it applies at once.
// Properties save in the order the date is checked, so a day is checked
// against its own month.
class SkyCycle final : public WorldEnvironment {
	ORBLIT_CLASS(SkyCycle, WorldEnvironment);

	SkyCalendar calendar{ 2024, 6, 21, 12.0 };
	SkyPlace place{ 45.0, 0.0 };
	double day_length = 600.0;
	double utc_offset = 0.0;
	double north_offset = 0.0;
	SkySolution solution;
	uint32_t solve_count = 0;

	real_t air_thickness = 1.0;
	real_t haze = 1.0;
	real_t sun_halo = SkyScatterOptions::DEFAULT_SUN_HALO;
	Color ground_color = Color(0.3, 0.28, 0.25);
	real_t sun_disk_size = 2.0;
	real_t moon_disk_size = 3.0;
	Ref<Texture2D> moon_texture;

	real_t sun_energy = 1.0;
	real_t moon_energy = 0.06;
	bool sun_shadows = true;
	real_t night_ambient = 0.1;
	bool fog_enabled = true;
	real_t fog_density = 0.0003;

	bool stars_enabled = true;
	real_t star_brightness = 1.0;
	Ref<Texture2D> star_map;
	real_t star_map_energy = 1.0;
	double twinkle_phase = 0.0;
	double pending_seconds = 0.0;

	bool clouds_enabled = true;
	real_t cloud_coverage = 0.5;
	real_t cloud_density = 1.0;
	real_t cloud_altitude = 1500.0;
	real_t cloud_thickness = 900.0;
	Vector2 cloud_wind = Vector2(6, 2);
	real_t cirrus_coverage = 0.3;
	Vector2 cloud_offset;
	// The drift the reflection map sees, and the seconds since it was written.
	Vector2 reflected_offset;
	double reflected_age = 0.0;
	Ref<Texture2D> cloud_noise;
	Ref<Texture3D> cloud_shape;
	Ref<Texture3D> cloud_detail;

	real_t overcast = 0.0;
	real_t rain = 0.0;
	real_t snow = 0.0;
	real_t wetness = 0.0;
	real_t snow_cover = 0.0;
	real_t lightning = 0.0;
	SkyPrecipitation *precipitation = nullptr;
	SkyLightning *bolts = nullptr;
	SkyCloudFront *cloud_front = nullptr;
	SkyWeatherChange weather_change;

	DirectionalLight3D *sun_light = nullptr;
	DirectionalLight3D *moon_light = nullptr;
	Ref<Environment> own_environment;
	// The Environment whose volumetric fog is off the sky for the clouds in
	// front, and how much of the sky it covered before.
	Ref<Environment> unhazed_environment;
	real_t authored_sky_haze = 1.0;
	Ref<Shader> sky_shader;
	Ref<ShaderMaterial> sky_material;
	SkyUniforms uniforms;

	void set_date(int in_year, int in_month, int in_day, double in_hours);
	void set_place(double in_latitude, double in_longitude);
	void solve();
	bool needs_frame() const;
	void update_frame_processing();
	DirectionalLight3D *add_light(const StringName &in_name_arg);
	String get_shader_code() const;
	void build_sky();
	void attach_environment();
	void update_sky();
	void write_uniforms(const SkyScatterState &in_state_arg);
	void write_stars(const SkyScatterState &in_state_arg, real_t in_moon_glow);
	void write_lighting(const SkyScatterState &in_state_arg);
	void bake_cloud_noise();
	void write_clouds();
	void write_cloud_view();
	void write_cloud_front(const Camera3D *in_camera);
	void fade_sky_haze(real_t in_fade);
	real_t get_cloud_brightness() const;
	void write_surface();
	void write_precipitation(const Color &in_light);
	void write_lightning();
	void make_bolts();
	void drift_clouds(double in_seconds);
	SkyWeatherValues get_weather_values() const;
	void apply_weather(const SkyWeatherValues &in_values);
	void advance_weather(double in_seconds);
	void apply_pending_time();

protected:
	void _notification(int in_what);
	void _validate_property(PropertyInfo &in_property) const;
	static void register_members();

public:
	static constexpr double WRITE_STEP = 0.5;
	static constexpr double WEATHER_STEP = 0.1;
	// Seconds of drift between redraws of the reflection map for the clouds.
	static constexpr double REFLECTION_STEP = 10.0;

	void set_year(int in_year);
	int get_year() const;
	void set_month(int in_month);
	int get_month() const;
	void set_day(int in_day);
	int get_day() const;
	void set_time_of_day(double in_hours);
	double get_time_of_day() const;

	void set_day_length(double in_seconds);
	double get_day_length() const;
	void set_utc_offset(double in_hours);
	double get_utc_offset() const;

	void set_latitude(double in_degrees);
	double get_latitude() const;
	void set_longitude(double in_degrees);
	double get_longitude() const;
	void set_north_offset(double in_degrees);
	double get_north_offset() const;

	void set_air_thickness(real_t in_thickness);
	real_t get_air_thickness() const;
	void set_haze(real_t in_haze);
	real_t get_haze() const;
	void set_sun_halo(real_t in_asymmetry);
	real_t get_sun_halo() const;
	void set_ground_color(const Color &in_color);
	Color get_ground_color() const;
	void set_sun_disk_size(real_t in_degrees);
	real_t get_sun_disk_size() const;
	void set_moon_disk_size(real_t in_degrees);
	real_t get_moon_disk_size() const;
	void set_moon_texture(const Ref<Texture2D> &in_texture);
	Ref<Texture2D> get_moon_texture() const;

	void set_sun_energy(real_t in_energy);
	real_t get_sun_energy() const;
	void set_moon_energy(real_t in_energy);
	real_t get_moon_energy() const;
	void set_sun_shadows(bool in_enabled);
	bool has_sun_shadows() const;
	void set_night_ambient(real_t in_energy);
	real_t get_night_ambient() const;
	void set_fog_enabled(bool in_enabled);
	bool is_fog_enabled() const;
	void set_fog_density(real_t in_density);
	real_t get_fog_density() const;

	void set_stars_enabled(bool in_enabled);
	bool is_stars_enabled() const;
	void set_star_brightness(real_t in_brightness);
	real_t get_star_brightness() const;
	void set_star_map(const Ref<Texture2D> &in_texture);
	Ref<Texture2D> get_star_map() const;
	void set_star_map_energy(real_t in_energy);
	real_t get_star_map_energy() const;

	void set_clouds_enabled(bool in_enabled);
	bool is_clouds_enabled() const;
	void set_cloud_coverage(real_t in_coverage);
	real_t get_cloud_coverage() const;
	void set_cloud_density(real_t in_density);
	real_t get_cloud_density() const;
	void set_cloud_altitude(real_t in_meters);
	real_t get_cloud_altitude() const;
	void set_cloud_thickness(real_t in_meters);
	real_t get_cloud_thickness() const;
	void set_cloud_wind(const Vector2 &in_meters_per_second);
	Vector2 get_cloud_wind() const;
	void set_cirrus_coverage(real_t in_coverage);
	real_t get_cirrus_coverage() const;
	void set_overcast(real_t in_overcast);
	real_t get_overcast() const;
	void set_rain(real_t in_rain);
	real_t get_rain() const;
	void set_snow(real_t in_snow);
	real_t get_snow() const;
	void set_wetness(real_t in_wetness);
	real_t get_wetness() const;
	void set_snow_cover(real_t in_cover);
	real_t get_snow_cover() const;
	void set_lightning(real_t in_per_minute);
	real_t get_lightning() const;

	// Strikes a point now, with a bolt, a flash and thunder to follow.
	void strike_lightning(const Vector3 &in_at);

	void change_weather(const Ref<SkyWeather> &in_weather, double in_seconds);

	// Moves the weather and the clouds on by real seconds, and the clock too while
	// `day_length` is above 0. Calls that add up to less than one step wait and
	// take effect together.
	void advance_clock(double in_seconds);

	Vector3 get_sun_direction() const;
	Vector3 get_moon_direction() const;
	real_t get_moon_illumination() const;
	bool is_day() const;
	// The tests read these two counters to see how often the sky is solved and written.
	uint32_t get_solve_count() const;
	uint32_t get_uniform_write_count() const;

	SkyCycle();
};
