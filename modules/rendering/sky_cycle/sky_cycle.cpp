/**************************************************************************/
/*  sky_cycle.cpp                                                         */

#include "sky_cycle.h"

#include "sky_cloud_front.h"
#include "sky_lighting.h"
#include "sky_lightning.h"
#include "sky_noise.h"
#include "sky_precipitation.h"
#include "sky_scatter.h"
#include "sky_shader.h"

#include "core/config/engine.h"
#include "core/object/class_registry.h"
#include "core/os/os.h"
#include "scene/resources/environment.h"
#include "scene/resources/image_texture.h"
#include "scene/resources/shader.h"
#include "scene/resources/sky.h"
#include "scene/resources/world_clouds.h"
#include "scene/resources/world_weather.h"
#include "scene/resources/world_wind.h"
#include "scene/spatial/camera_spatial.h"
#include "scene/spatial/light_spatial.h"
#include "scene/stage/viewport.h"

namespace {

// The ambient light of a night with no moon, in sRGB. It is a cool blue.
const Color NIGHT_AMBIENT_COLOR(0.35, 0.45, 0.7);

// A full moon high in the sky leaves this share of the stars out.
constexpr real_t STAR_MOON_WASH = 0.7;

// The twinkle phase turns this fast, in radians a second. The shader gives each
// star a whole number of turns, so the phase can wrap at one turn.
constexpr double TWINKLE_RATE = Math::PI;

// The cloud noise is the same for every sky, so its seed is fixed. The cloud
// pattern is the same from one run to the next.
constexpr int CLOUD_NOISE_SIZE = 256;
constexpr int CLOUD_SHAPE_SIZE = 64;
constexpr int CLOUD_DETAIL_SIZE = 32;
constexpr uint32_t CLOUD_NOISE_SEED = 2024;
// Past this a halo is a second sun, and at 1 the glare has no width at all.
constexpr real_t SUN_HALO_MAX = 0.99;
constexpr real_t CLOUD_ALTITUDE_MIN = 100.0;
constexpr real_t CLOUD_ALTITUDE_MAX = 6000.0;

Ref<Texture3D> bake_volume_texture(int in_size_arg, uint32_t in_seed) {
	Ref<ImageTexture3D> volume;
	volume.instantiate();
	volume->create(Image::FORMAT_RG8, in_size_arg, in_size_arg, in_size_arg, true, SkyNoise::bake_volume(in_size_arg, in_seed));
	return volume;
}

bool is_opengl() {
	return OS::get_singleton()->get_current_rendering_method() == "gl_compatibility";
}

// A light shines along its -Z axis, so +Z points at the body that lights.
Basis face_toward(const Vector3 &in_direction) {
	const Vector3 up = Math::abs(in_direction.y) > 0.99 ? Vector3(0, 0, 1) : Vector3(0, 1, 0);
	return Basis::looking_at(-in_direction, up);
}

// The solver works in linear color. Light and fog colors are sRGB.
void apply_light(DirectionalLight3D *in_light, const Vector3 &in_toward, const Color &in_color, real_t in_energy) {
	in_light->set_transform(Transform3D(face_toward(in_toward), Vector3()));
	in_light->set_color(in_color.linear_to_srgb());
	in_light->set_param(Light3D::PARAM_ENERGY, in_energy);
	in_light->set_visible(in_energy > 0.0);
}

} // namespace

void SkyCycle::set_date(int in_year, int in_month, int in_day, double in_hours) {
	const uint32_t before = calendar.get_revision();
	calendar.reset(in_year, in_month, in_day, in_hours);
	if (calendar.get_revision() != before) {
		solve();
	}
}

void SkyCycle::set_place(double in_latitude, double in_longitude) {
	RETURN_IF(!Math::is_finite(in_latitude) || !Math::is_finite(in_longitude));
	const SkyPlace next(in_latitude, in_longitude);
	if (next.get_latitude() == place.get_latitude() && next.get_longitude() == place.get_longitude()) {
		return;
	}
	place = next;
	solve();
}

void SkyCycle::solve() {
	const double ut_hours = calendar.get_hours() - utc_offset;
	const double days = SkyEphemeris::day_number(calendar.get_year(), calendar.get_month(), calendar.get_day(), ut_hours);
	solution = SkyEphemeris::solve(days, place);

	const Basis turn(Vector3(0, 1, 0), Math::deg_to_rad(north_offset));
	solution.sun = turn.xform(solution.sun);
	solution.moon = turn.xform(solution.moon);
	solution.sky_rotation = turn * solution.sky_rotation;
	solve_count++;
	update_sky();
}

DirectionalLight3D *SkyCycle::add_light(const StringName &in_name_arg) {
	DirectionalLight3D *light = heap_new(DirectionalLight3D);
	light->set_name(in_name_arg);
	// The shader draws the discs, so the lights must not draw them again.
	light->set_sky_mode(DirectionalLight3D::SKY_MODE_LIGHT_ONLY);
	add_child(light, false, INTERNAL_MODE_FRONT);
	return light;
}

String SkyCycle::get_shader_code() const {
	return SkyShader::get_code(clouds_enabled, is_opengl());
}

void SkyCycle::build_sky() {
	sun_light = add_light(CACHED_NAME("SunLight"));
	moon_light = add_light(CACHED_NAME("MoonLight"));

	sky_shader.instantiate();
	sky_shader->set_code(get_shader_code());
	sky_material.instantiate();
	sky_material->set_shader(sky_shader);

	uniforms = SkyUniforms(sky_material);
	update_sky();
}

void SkyCycle::attach_environment() {
	Ref<Environment> active_environment = get_environment();
	if (active_environment.is_null()) {
		active_environment.instantiate();
		own_environment = active_environment;
		set_environment(active_environment);
	}
	// The author can set another Environment at any time, so each update checks that the sky is in it.
	const Ref<Sky> current = active_environment->get_sky();
	if (current.is_valid() && current->get_material().ptr() == sky_material.ptr()) {
		return;
	}
	Ref<Sky> built_sky;
	built_sky.instantiate();
	built_sky->set_material(sky_material);
	active_environment->set_background(Environment::BG_SKY);
	active_environment->set_sky(built_sky);
	active_environment->set_ambient_source(Environment::AMBIENT_SOURCE_SKY);
}

void SkyCycle::update_sky() {
	if (sky_material.is_null()) {
		return;
	}
	attach_environment();
	SkyScatterOptions options;
	options.air_thickness = air_thickness;
	options.haze = haze;
	options.sun_halo = sun_halo;
	const SkyScatterState state = SkyScatter::solve(solution.sun.y, options);
	write_uniforms(state);
	write_lighting(state);
}

void SkyCycle::write_uniforms(const SkyScatterState &in_state_arg) {
	// The glow of the moon needs the moon up and the sun gone.
	const real_t moon_glow = solution.moon_illumination * in_state_arg.night_amount * Math::smoothstep(real_t(0), real_t(0.1), solution.moon.y);

	uniforms.set(CACHED_NAME("sun_direction"), solution.sun);
	uniforms.set(CACHED_NAME("moon_direction"), solution.moon);
	uniforms.set(CACHED_NAME("rayleigh"), in_state_arg.rayleigh);
	uniforms.set(CACHED_NAME("mie"), in_state_arg.mie);
	uniforms.set(CACHED_NAME("light_low"), in_state_arg.light_low);
	uniforms.set(CACHED_NAME("light_high"), in_state_arg.light_high);
	uniforms.set(CACHED_NAME("sun_color"), in_state_arg.sun_color);
	uniforms.set(CACHED_NAME("horizon_color"), in_state_arg.horizon_color);
	uniforms.set(CACHED_NAME("moon_color"), in_state_arg.moon_color);
	uniforms.set(CACHED_NAME("night_sky"), in_state_arg.night_sky);
	uniforms.set(CACHED_NAME("moon_glow"), moon_glow);
	uniforms.set(CACHED_NAME("sun_disk_cos"), Math::cos(Math::deg_to_rad(sun_disk_size * 0.5)));
	uniforms.set(CACHED_NAME("moon_disk_cos"), Math::cos(Math::deg_to_rad(moon_disk_size * 0.5)));
	uniforms.set(CACHED_NAME("ground_color"), ground_color);
	uniforms.set(CACHED_NAME("overcast"), overcast);
	uniforms.set(CACHED_NAME("sun_halo"), sun_halo);
	uniforms.set(CACHED_NAME("moon_texture"), moon_texture);
	write_stars(in_state_arg, moon_glow);
	write_clouds();
}

void SkyCycle::write_stars(const SkyScatterState &in_state_arg, real_t in_moon_glow) {
	const real_t dark = in_state_arg.night_amount * (1.0 - STAR_MOON_WASH * in_moon_glow);
	const real_t level = stars_enabled ? star_brightness * dark : 0.0;
	const real_t map_level = star_map.is_valid() ? star_map_energy * dark : 0.0;
	uniforms.set(CACHED_NAME("star_level"), level);
	uniforms.set(CACHED_NAME("star_map_level"), map_level);
	// By day the shader skips the stars, so nothing about them is written.
	if (level <= 0.0 && map_level <= 0.0) {
		return;
	}
	uniforms.set(CACHED_NAME("star_rotation"), solution.sky_rotation.transposed());
	uniforms.set(CACHED_NAME("star_twinkle"), twinkle_phase);
	uniforms.set(CACHED_NAME("star_map"), star_map);
}

void SkyCycle::write_lighting(const SkyScatterState &in_state_arg) {
	SkyLightingOptions options;
	options.sun_energy = sun_energy;
	options.moon_energy = moon_energy;
	options.haze = haze;
	options.overcast = overcast;
	const SkyLightingState lighting = SkyLighting::solve(in_state_arg, solution, options);

	apply_light(sun_light, solution.sun, lighting.sun_color, lighting.sun_energy);
	sun_light->set_shadow(sun_shadows);
	apply_light(moon_light, solution.moon, lighting.moon_color, lighting.moon_energy);

	const Ref<Environment> active_environment = get_environment();
	active_environment->set_ambient_light_color(NIGHT_AMBIENT_COLOR);
	active_environment->set_ambient_light_energy(night_ambient);
	active_environment->set_ambient_light_sky_contribution(lighting.ambient_sky_contribution);
	active_environment->set_tonemap_exposure(lighting.exposure);

	// The shader draws the haze in the sky itself, so the fog leaves the sky alone.
	active_environment->set_fog_enabled(fog_enabled);
	active_environment->set_fog_light_color(lighting.fog_color.linear_to_srgb());
	active_environment->set_fog_density(fog_density);
	active_environment->set_fog_sun_scatter(lighting.fog_sun_scatter);
	active_environment->set_fog_aerial_perspective(lighting.fog_aerial_perspective);
	active_environment->set_fog_sky_affect(0.0);
	write_precipitation(lighting.fog_color);
	write_lightning();
}

// Only a sky in the stage writes the world, and only one of them at a time.
void SkyCycle::write_surface() {
	if (!is_inside_stage()) {
		return;
	}
	const ObjectID sky = get_instance_id();
	WorldWeather::claim(sky);
	if (WorldWeather::is_writer(sky)) {
		WorldWeather::set_surface(wetness, snow_cover);
	}
}

// Most skies never rain, so the drops are made when there is first something to show.
void SkyCycle::write_precipitation(const Color &in_light) {
	write_surface();
	if (!precipitation) {
		// Wet or snowy ground needs the roof grid as much as falling rain does.
		if (rain <= 0.0 && snow <= 0.0 && wetness <= 0.0 && snow_cover <= 0.0) {
			return;
		}
		precipitation = heap_new(SkyPrecipitation);
		precipitation->set_name(CACHED_NAME("Precipitation"));
		add_child(precipitation, false, INTERNAL_MODE_FRONT);
	}
	precipitation->set_weather(get_weather_values(), in_light);
}

void SkyCycle::make_bolts() {
	if (!bolts) {
		bolts = heap_new(SkyLightning);
		bolts->set_name(CACHED_NAME("Lightning"));
		add_child(bolts, false, INTERNAL_MODE_FRONT);
	}
}

void SkyCycle::write_lightning() {
	if (lightning > 0.0) {
		make_bolts();
	}
	if (bolts) {
		bolts->set_weather(lightning, cloud_altitude);
	}
}

void SkyCycle::strike_lightning(const Vector3 &in_at) {
	make_bolts();
	bolts->set_weather(lightning, cloud_altitude);
	bolts->strike(in_at);
}

void SkyCycle::bake_cloud_noise() {
	if (cloud_noise.is_null()) {
		cloud_noise = ImageTexture::create_from_image(SkyNoise::bake(CLOUD_NOISE_SIZE, CLOUD_NOISE_SEED));
		cloud_shape = bake_volume_texture(CLOUD_SHAPE_SIZE, CLOUD_NOISE_SEED);
		cloud_detail = bake_volume_texture(CLOUD_DETAIL_SIZE, CLOUD_NOISE_SEED + 1);
	}
}

void SkyCycle::write_clouds() {
	if (!clouds_enabled) {
		return;
	}
	bake_cloud_noise();
	uniforms.set(CACHED_NAME("cloud_noise"), cloud_noise);
	uniforms.set(CACHED_NAME("cloud_shape"), cloud_shape);
	uniforms.set(CACHED_NAME("cloud_detail"), cloud_detail);
	uniforms.set(CACHED_NAME("cloud_coverage"), cloud_coverage);
	uniforms.set(CACHED_NAME("cloud_density"), cloud_density);
	uniforms.set(CACHED_NAME("cloud_altitude"), cloud_altitude);
	uniforms.set(CACHED_NAME("cloud_thickness"), cloud_thickness);
	uniforms.set(CACHED_NAME("cirrus_coverage"), cirrus_coverage);
	uniforms.set(CACHED_NAME("cloud_offset"), reflected_offset);
}

// Only a sky in a running game says where the clouds are seen from, and only one
// of them at a time. The editor sees them from the world origin, as no frame
// would keep them with its camera. These are global values, so no write redraws
// the sky's reflection map.
void SkyCycle::write_cloud_view() {
	if (!clouds_enabled || !is_inside_stage() || Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	const ObjectID sky = get_instance_id();
	WorldClouds::claim(sky);
	if (!WorldClouds::is_writer(sky)) {
		return;
	}
	WorldClouds::set_drift(cloud_offset);
	const Camera3D *camera = get_viewport()->get_camera_3d();
	if (camera) {
		WorldClouds::set_camera(camera->get_global_position());
	}
	write_cloud_front(camera);
}

// Shows the clouds in front of solid things while a camera is near them. They
// are made the first time one is, so a game on the ground pays nothing.
void SkyCycle::write_cloud_front(const Camera3D *in_camera) {
	// Their values come from the sky's material, which is built when the sky is ready.
	const bool cloudy = clouds_enabled && cloud_coverage > 0.0 && sky_material.is_valid();
	const real_t fade = cloudy && in_camera ? SkyCloudFront::get_fade(in_camera->get_global_position().y, cloud_altitude) : real_t(0);
	fade_sky_haze(fade);
	if (!cloud_front) {
		if (fade <= 0.0) {
			return;
		}
		cloud_front = heap_new(SkyCloudFront);
		cloud_front->set_name(CACHED_NAME("CloudFront"));
		add_child(cloud_front, false, INTERNAL_MODE_FRONT);
		uniforms.follow(cloud_front->get_material());
	}
	cloud_front->set_view(fade, get_cloud_brightness());
}

// The renderer lays volumetric fog over the sky but cannot lay it over the
// clouds in front, which leaves a line where the two meet. So the fog leaves the
// sky as they fade in, and comes back as they go.
void SkyCycle::fade_sky_haze(real_t in_fade) {
	const Ref<Environment> wanted = in_fade > 0.0 ? get_environment() : Ref<Environment>();
	if (unhazed_environment != wanted) {
		if (unhazed_environment.is_valid()) {
			unhazed_environment->set_volumetric_fog_sky_affect(authored_sky_haze);
		}
		unhazed_environment = wanted;
		if (wanted.is_valid()) {
			authored_sky_haze = wanted->get_volumetric_fog_sky_affect();
		}
	}
	if (unhazed_environment.is_valid()) {
		unhazed_environment->set_volumetric_fog_sky_affect(authored_sky_haze * (1.0 - in_fade));
	}
}

// The renderer brightens the sky pass by the background energy. Where the sky
// has a half resolution pass, that pass is brightened too, so its clouds get the
// energy twice. The clouds in front must match them.
real_t SkyCycle::get_cloud_brightness() const {
	const Ref<Environment> active_environment = get_environment();
	const real_t energy = active_environment.is_valid() ? active_environment->get_bg_energy_multiplier() : 1.0f;
	return is_opengl() ? energy : energy * energy;
}

void SkyCycle::drift_clouds(double in_seconds) {
	if (!clouds_enabled || sky_material.is_null()) {
		return;
	}
	// A Wind3D blows the clouds too. Their own wind applies while none does.
	const Vector3 world = WorldWind::get_state().velocity;
	const Vector2 blowing(world.x, world.z);
	const Vector2 wind = blowing.is_zero_approx() ? cloud_wind : blowing;
	// The noise at a point of the sky moves against the offset, so the offset runs backwards to carry the clouds with the wind.
	const Vector2 step = wind * real_t(in_seconds / SkyShader::CLOUD_TILE);
	cloud_offset = Vector2(Math::fposmod(cloud_offset.x - step.x, real_t(1)), Math::fposmod(cloud_offset.y - step.y, real_t(1)));
	// The reflection map is redrawn for a material write, so it gets one now and then.
	reflected_age += Math::abs(in_seconds);
	if (reflected_age >= REFLECTION_STEP) {
		reflected_age = 0.0;
		reflected_offset = cloud_offset;
		uniforms.set(CACHED_NAME("cloud_offset"), reflected_offset);
	}
}

// Clouds are seen from the camera, so a sky with them follows it on every frame.
bool SkyCycle::needs_frame() const {
	return (day_length > 0.0 || clouds_enabled || weather_change.is_running()) && !Engine::get_singleton()->is_editor_hint();
}

void SkyCycle::update_frame_processing() {
	set_internal_frame_enabled(needs_frame());
}

void SkyCycle::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ENTER_STAGE: {
			update_frame_processing();
			write_surface();
			write_cloud_view();
		} break;

		case NOTIFICATION_EXIT_STAGE: {
			WorldWeather::release(get_instance_id());
			WorldClouds::release(get_instance_id());
			write_cloud_front(nullptr);
		} break;

		case NOTIFICATION_START: {
			if (sky_material.is_null()) {
				build_sky();
			}
		} break;

		case NOTIFICATION_INTERNAL_FRAME: {
			advance_clock(get_frame_delta());
		} break;
	}
}

void SkyCycle::_validate_property(PropertyInfo &in_property) const {
	// The sky this entity makes is built again on each ready, so a scene never stores it.
	if (in_property.name == "environment" && own_environment.is_valid() && get_environment() == own_environment) {
		in_property.usage &= ~PROPERTY_USAGE_STORAGE;
	}
}

void SkyCycle::set_year(int in_year) {
	set_date(in_year, calendar.get_month(), calendar.get_day(), calendar.get_hours());
}

int SkyCycle::get_year() const {
	return calendar.get_year();
}

void SkyCycle::set_month(int in_month) {
	set_date(calendar.get_year(), in_month, calendar.get_day(), calendar.get_hours());
}

int SkyCycle::get_month() const {
	return calendar.get_month();
}

void SkyCycle::set_day(int in_day) {
	set_date(calendar.get_year(), calendar.get_month(), in_day, calendar.get_hours());
}

int SkyCycle::get_day() const {
	return calendar.get_day();
}

void SkyCycle::set_time_of_day(double in_hours) {
	set_date(calendar.get_year(), calendar.get_month(), calendar.get_day(), in_hours);
}

double SkyCycle::get_time_of_day() const {
	return calendar.get_hours();
}

void SkyCycle::set_day_length(double in_seconds) {
	RETURN_IF(!Math::is_finite(in_seconds));
	day_length = MAX(in_seconds, 0.0);
	update_frame_processing();
}

double SkyCycle::get_day_length() const {
	return day_length;
}

void SkyCycle::set_utc_offset(double in_hours) {
	RETURN_IF(!Math::is_finite(in_hours));
	const double next = CLAMP(in_hours, -14.0, 14.0);
	if (next == utc_offset) {
		return;
	}
	utc_offset = next;
	solve();
}

double SkyCycle::get_utc_offset() const {
	return utc_offset;
}

void SkyCycle::set_latitude(double in_degrees) {
	set_place(in_degrees, place.get_longitude());
}

double SkyCycle::get_latitude() const {
	return place.get_latitude();
}

void SkyCycle::set_longitude(double in_degrees) {
	set_place(place.get_latitude(), in_degrees);
}

double SkyCycle::get_longitude() const {
	return place.get_longitude();
}

void SkyCycle::set_north_offset(double in_degrees) {
	RETURN_IF(!Math::is_finite(in_degrees));
	if (in_degrees == north_offset) {
		return;
	}
	north_offset = in_degrees;
	solve();
}

double SkyCycle::get_north_offset() const {
	return north_offset;
}

void SkyCycle::set_air_thickness(real_t in_thickness) {
	RETURN_IF(!Math::is_finite(in_thickness));
	air_thickness = MAX(in_thickness, real_t(0));
	update_sky();
}

real_t SkyCycle::get_air_thickness() const {
	return air_thickness;
}

void SkyCycle::set_haze(real_t in_haze) {
	RETURN_IF(!Math::is_finite(in_haze));
	haze = MAX(in_haze, real_t(0));
	update_sky();
}

real_t SkyCycle::get_haze() const {
	return haze;
}

void SkyCycle::set_sun_halo(real_t in_asymmetry) {
	RETURN_IF(!Math::is_finite(in_asymmetry));
	sun_halo = CLAMP(in_asymmetry, real_t(0), SUN_HALO_MAX);
	update_sky();
}

real_t SkyCycle::get_sun_halo() const {
	return sun_halo;
}

void SkyCycle::set_ground_color(const Color &in_color) {
	ground_color = in_color;
	update_sky();
}

Color SkyCycle::get_ground_color() const {
	return ground_color;
}

void SkyCycle::set_sun_disk_size(real_t in_degrees) {
	RETURN_IF(!Math::is_finite(in_degrees));
	sun_disk_size = CLAMP(in_degrees, real_t(0), real_t(90));
	update_sky();
}

real_t SkyCycle::get_sun_disk_size() const {
	return sun_disk_size;
}

void SkyCycle::set_moon_disk_size(real_t in_degrees) {
	RETURN_IF(!Math::is_finite(in_degrees));
	moon_disk_size = CLAMP(in_degrees, real_t(0), real_t(90));
	update_sky();
}

real_t SkyCycle::get_moon_disk_size() const {
	return moon_disk_size;
}

void SkyCycle::set_moon_texture(const Ref<Texture2D> &in_texture) {
	moon_texture = in_texture;
	update_sky();
}

Ref<Texture2D> SkyCycle::get_moon_texture() const {
	return moon_texture;
}

void SkyCycle::set_sun_energy(real_t in_energy) {
	RETURN_IF(!Math::is_finite(in_energy));
	sun_energy = MAX(in_energy, real_t(0));
	update_sky();
}

real_t SkyCycle::get_sun_energy() const {
	return sun_energy;
}

void SkyCycle::set_moon_energy(real_t in_energy) {
	RETURN_IF(!Math::is_finite(in_energy));
	moon_energy = MAX(in_energy, real_t(0));
	update_sky();
}

real_t SkyCycle::get_moon_energy() const {
	return moon_energy;
}

void SkyCycle::set_sun_shadows(bool in_enabled) {
	sun_shadows = in_enabled;
	update_sky();
}

bool SkyCycle::has_sun_shadows() const {
	return sun_shadows;
}

void SkyCycle::set_night_ambient(real_t in_energy) {
	RETURN_IF(!Math::is_finite(in_energy));
	night_ambient = MAX(in_energy, real_t(0));
	update_sky();
}

real_t SkyCycle::get_night_ambient() const {
	return night_ambient;
}

void SkyCycle::set_fog_enabled(bool in_enabled) {
	fog_enabled = in_enabled;
	update_sky();
}

bool SkyCycle::is_fog_enabled() const {
	return fog_enabled;
}

void SkyCycle::set_fog_density(real_t in_density) {
	RETURN_IF(!Math::is_finite(in_density));
	fog_density = MAX(in_density, real_t(0));
	update_sky();
}

real_t SkyCycle::get_fog_density() const {
	return fog_density;
}

void SkyCycle::set_stars_enabled(bool in_enabled) {
	stars_enabled = in_enabled;
	update_sky();
}

bool SkyCycle::is_stars_enabled() const {
	return stars_enabled;
}

void SkyCycle::set_star_brightness(real_t in_brightness) {
	RETURN_IF(!Math::is_finite(in_brightness));
	star_brightness = MAX(in_brightness, real_t(0));
	update_sky();
}

real_t SkyCycle::get_star_brightness() const {
	return star_brightness;
}

void SkyCycle::set_star_map(const Ref<Texture2D> &in_texture) {
	star_map = in_texture;
	update_sky();
}

Ref<Texture2D> SkyCycle::get_star_map() const {
	return star_map;
}

void SkyCycle::set_star_map_energy(real_t in_energy) {
	RETURN_IF(!Math::is_finite(in_energy));
	star_map_energy = MAX(in_energy, real_t(0));
	update_sky();
}

real_t SkyCycle::get_star_map_energy() const {
	return star_map_energy;
}

void SkyCycle::set_clouds_enabled(bool in_enabled) {
	if (in_enabled == clouds_enabled) {
		return;
	}
	clouds_enabled = in_enabled;
	if (!clouds_enabled) {
		WorldClouds::release(get_instance_id());
		write_cloud_front(nullptr);
	}
	// The shader without clouds has no half resolution pass, so the code is swapped, not only switched.
	if (sky_shader.is_valid()) {
		sky_shader->set_code(get_shader_code());
	}
	update_frame_processing();
	update_sky();
	write_cloud_view();
}

bool SkyCycle::is_clouds_enabled() const {
	return clouds_enabled;
}

void SkyCycle::set_cloud_coverage(real_t in_coverage) {
	RETURN_IF(!Math::is_finite(in_coverage));
	cloud_coverage = CLAMP(in_coverage, real_t(0), real_t(1));
	update_sky();
}

real_t SkyCycle::get_cloud_coverage() const {
	return cloud_coverage;
}

void SkyCycle::set_cloud_density(real_t in_density) {
	RETURN_IF(!Math::is_finite(in_density));
	cloud_density = MAX(in_density, real_t(0));
	update_sky();
}

real_t SkyCycle::get_cloud_density() const {
	return cloud_density;
}

void SkyCycle::set_cloud_altitude(real_t in_meters) {
	RETURN_IF(!Math::is_finite(in_meters));
	cloud_altitude = CLAMP(in_meters, CLOUD_ALTITUDE_MIN, CLOUD_ALTITUDE_MAX);
	update_sky();
}

real_t SkyCycle::get_cloud_altitude() const {
	return cloud_altitude;
}

void SkyCycle::set_cloud_thickness(real_t in_meters) {
	RETURN_IF(!Math::is_finite(in_meters));
	cloud_thickness = CLAMP(in_meters, SkyWeatherValues::CLOUD_THICKNESS_MIN, SkyWeatherValues::CLOUD_THICKNESS_MAX);
	update_sky();
}

real_t SkyCycle::get_cloud_thickness() const {
	return cloud_thickness;
}

void SkyCycle::set_cloud_wind(const Vector2 &in_meters_per_second) {
	RETURN_IF(!in_meters_per_second.is_finite());
	cloud_wind = in_meters_per_second;
}

Vector2 SkyCycle::get_cloud_wind() const {
	return cloud_wind;
}

void SkyCycle::set_cirrus_coverage(real_t in_coverage) {
	RETURN_IF(!Math::is_finite(in_coverage));
	cirrus_coverage = CLAMP(in_coverage, real_t(0), real_t(1));
	update_sky();
}

real_t SkyCycle::get_cirrus_coverage() const {
	return cirrus_coverage;
}

void SkyCycle::set_overcast(real_t in_overcast) {
	RETURN_IF(!Math::is_finite(in_overcast));
	overcast = CLAMP(in_overcast, real_t(0), real_t(1));
	update_sky();
}

real_t SkyCycle::get_overcast() const {
	return overcast;
}

void SkyCycle::set_rain(real_t in_rain) {
	RETURN_IF(!Math::is_finite(in_rain));
	rain = CLAMP(in_rain, real_t(0), real_t(1));
	update_sky();
}

real_t SkyCycle::get_rain() const {
	return rain;
}

void SkyCycle::set_snow(real_t in_snow) {
	RETURN_IF(!Math::is_finite(in_snow));
	snow = CLAMP(in_snow, real_t(0), real_t(1));
	update_sky();
}

real_t SkyCycle::get_snow() const {
	return snow;
}

void SkyCycle::set_wetness(real_t in_wetness) {
	RETURN_IF(!Math::is_finite(in_wetness));
	wetness = CLAMP(in_wetness, real_t(0), real_t(1));
	update_sky();
}

real_t SkyCycle::get_wetness() const {
	return wetness;
}

void SkyCycle::set_snow_cover(real_t in_cover) {
	RETURN_IF(!Math::is_finite(in_cover));
	snow_cover = CLAMP(in_cover, real_t(0), real_t(1));
	update_sky();
}

real_t SkyCycle::get_snow_cover() const {
	return snow_cover;
}

void SkyCycle::set_lightning(real_t in_per_minute) {
	RETURN_IF(!Math::is_finite(in_per_minute));
	lightning = CLAMP(in_per_minute, real_t(0), real_t(60));
	update_sky();
}

real_t SkyCycle::get_lightning() const {
	return lightning;
}

SkyWeatherValues SkyCycle::get_weather_values() const {
	SkyWeatherValues values;
	values.cloud_coverage = cloud_coverage;
	values.cloud_density = cloud_density;
	values.cloud_thickness = cloud_thickness;
	values.cirrus_coverage = cirrus_coverage;
	values.cloud_wind = cloud_wind;
	values.haze = haze;
	values.fog_density = fog_density;
	values.overcast = overcast;
	values.rain = rain;
	values.snow = snow;
	values.wetness = wetness;
	values.snow_cover = snow_cover;
	values.lightning = lightning;
	return values;
}

// The values come from a `SkyWeather`, so they are in range already. Writing them
// together solves the sky once, not once for each.
void SkyCycle::apply_weather(const SkyWeatherValues &in_values) {
	cloud_coverage = in_values.cloud_coverage;
	cloud_density = in_values.cloud_density;
	cloud_thickness = in_values.cloud_thickness;
	cirrus_coverage = in_values.cirrus_coverage;
	cloud_wind = in_values.cloud_wind;
	haze = in_values.haze;
	fog_density = in_values.fog_density;
	overcast = in_values.overcast;
	rain = in_values.rain;
	snow = in_values.snow;
	wetness = in_values.wetness;
	snow_cover = in_values.snow_cover;
	lightning = in_values.lightning;
	update_frame_processing();
	update_sky();
}

void SkyCycle::change_weather(const Ref<SkyWeather> &in_weather, double in_seconds) {
	RETURN_IF(in_weather.is_null() || !Math::is_finite(in_seconds));
	// Time already waiting belongs to the sky before this change.
	apply_pending_time();
	weather_change.from = get_weather_values();
	weather_change.to = in_weather->get_values();
	weather_change.done = 0.0;
	weather_change.length = Engine::get_singleton()->is_editor_hint() ? 0.0 : MAX(in_seconds, 0.0);
	if (weather_change.is_running()) {
		update_frame_processing();
	} else {
		apply_weather(weather_change.to);
	}
}

void SkyCycle::advance_weather(double in_seconds) {
	if (weather_change.is_running()) {
		weather_change.advance(in_seconds);
		apply_weather(weather_change.get_values());
	}
}

void SkyCycle::advance_clock(double in_seconds) {
	if (!Math::is_finite(in_seconds)) {
		return;
	}
	// The clouds move on every call, as moving them redraws nothing but the view.
	drift_clouds(in_seconds);
	write_cloud_view();
	pending_seconds += in_seconds;
	if (Math::abs(pending_seconds) >= (weather_change.is_running() ? WEATHER_STEP : WRITE_STEP)) {
		apply_pending_time();
	}
}

void SkyCycle::apply_pending_time() {
	const double seconds = pending_seconds;
	pending_seconds = 0.0;

	advance_weather(seconds);
	if (day_length <= 0.0) {
		return;
	}
	twinkle_phase = Math::fmod(twinkle_phase + seconds * TWINKLE_RATE, Math::TAU);
	const uint32_t before = calendar.get_revision();
	calendar.advance(seconds * 24.0 / day_length);
	if (calendar.get_revision() != before) {
		solve();
	}
}

Vector3 SkyCycle::get_sun_direction() const {
	return solution.sun;
}

Vector3 SkyCycle::get_moon_direction() const {
	return solution.moon;
}

real_t SkyCycle::get_moon_illumination() const {
	return solution.moon_illumination;
}

bool SkyCycle::is_day() const {
	return solution.sun.y > 0.0;
}

uint32_t SkyCycle::get_solve_count() const {
	return solve_count;
}

uint32_t SkyCycle::get_uniform_write_count() const {
	return uniforms.get_write_count();
}

void SkyCycle::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_year", "year"), &SkyCycle::set_year);
	ClassRegistry::bind_method(D_METHOD("get_year"), &SkyCycle::get_year);
	ClassRegistry::bind_method(D_METHOD("set_month", "month"), &SkyCycle::set_month);
	ClassRegistry::bind_method(D_METHOD("get_month"), &SkyCycle::get_month);
	ClassRegistry::bind_method(D_METHOD("set_day", "day"), &SkyCycle::set_day);
	ClassRegistry::bind_method(D_METHOD("get_day"), &SkyCycle::get_day);
	ClassRegistry::bind_method(D_METHOD("set_time_of_day", "hours"), &SkyCycle::set_time_of_day);
	ClassRegistry::bind_method(D_METHOD("get_time_of_day"), &SkyCycle::get_time_of_day);
	ClassRegistry::bind_method(D_METHOD("set_day_length", "seconds"), &SkyCycle::set_day_length);
	ClassRegistry::bind_method(D_METHOD("get_day_length"), &SkyCycle::get_day_length);
	ClassRegistry::bind_method(D_METHOD("set_utc_offset", "hours"), &SkyCycle::set_utc_offset);
	ClassRegistry::bind_method(D_METHOD("get_utc_offset"), &SkyCycle::get_utc_offset);
	ClassRegistry::bind_method(D_METHOD("set_latitude", "degrees"), &SkyCycle::set_latitude);
	ClassRegistry::bind_method(D_METHOD("get_latitude"), &SkyCycle::get_latitude);
	ClassRegistry::bind_method(D_METHOD("set_longitude", "degrees"), &SkyCycle::set_longitude);
	ClassRegistry::bind_method(D_METHOD("get_longitude"), &SkyCycle::get_longitude);
	ClassRegistry::bind_method(D_METHOD("set_north_offset", "degrees"), &SkyCycle::set_north_offset);
	ClassRegistry::bind_method(D_METHOD("get_north_offset"), &SkyCycle::get_north_offset);

	ClassRegistry::bind_method(D_METHOD("set_air_thickness", "thickness"), &SkyCycle::set_air_thickness);
	ClassRegistry::bind_method(D_METHOD("get_air_thickness"), &SkyCycle::get_air_thickness);
	ClassRegistry::bind_method(D_METHOD("set_haze", "haze"), &SkyCycle::set_haze);
	ClassRegistry::bind_method(D_METHOD("get_haze"), &SkyCycle::get_haze);
	ClassRegistry::bind_method(D_METHOD("set_sun_halo", "asymmetry"), &SkyCycle::set_sun_halo);
	ClassRegistry::bind_method(D_METHOD("get_sun_halo"), &SkyCycle::get_sun_halo);
	ClassRegistry::bind_method(D_METHOD("set_ground_color", "color"), &SkyCycle::set_ground_color);
	ClassRegistry::bind_method(D_METHOD("get_ground_color"), &SkyCycle::get_ground_color);
	ClassRegistry::bind_method(D_METHOD("set_sun_disk_size", "degrees"), &SkyCycle::set_sun_disk_size);
	ClassRegistry::bind_method(D_METHOD("get_sun_disk_size"), &SkyCycle::get_sun_disk_size);
	ClassRegistry::bind_method(D_METHOD("set_moon_disk_size", "degrees"), &SkyCycle::set_moon_disk_size);
	ClassRegistry::bind_method(D_METHOD("get_moon_disk_size"), &SkyCycle::get_moon_disk_size);
	ClassRegistry::bind_method(D_METHOD("set_moon_texture", "texture"), &SkyCycle::set_moon_texture);
	ClassRegistry::bind_method(D_METHOD("get_moon_texture"), &SkyCycle::get_moon_texture);

	ClassRegistry::bind_method(D_METHOD("set_sun_energy", "energy"), &SkyCycle::set_sun_energy);
	ClassRegistry::bind_method(D_METHOD("get_sun_energy"), &SkyCycle::get_sun_energy);
	ClassRegistry::bind_method(D_METHOD("set_moon_energy", "energy"), &SkyCycle::set_moon_energy);
	ClassRegistry::bind_method(D_METHOD("get_moon_energy"), &SkyCycle::get_moon_energy);
	ClassRegistry::bind_method(D_METHOD("set_sun_shadows", "enabled"), &SkyCycle::set_sun_shadows);
	ClassRegistry::bind_method(D_METHOD("has_sun_shadows"), &SkyCycle::has_sun_shadows);
	ClassRegistry::bind_method(D_METHOD("set_night_ambient", "energy"), &SkyCycle::set_night_ambient);
	ClassRegistry::bind_method(D_METHOD("get_night_ambient"), &SkyCycle::get_night_ambient);
	ClassRegistry::bind_method(D_METHOD("set_fog_enabled", "enabled"), &SkyCycle::set_fog_enabled);
	ClassRegistry::bind_method(D_METHOD("is_fog_enabled"), &SkyCycle::is_fog_enabled);
	ClassRegistry::bind_method(D_METHOD("set_fog_density", "density"), &SkyCycle::set_fog_density);
	ClassRegistry::bind_method(D_METHOD("get_fog_density"), &SkyCycle::get_fog_density);

	ClassRegistry::bind_method(D_METHOD("set_stars_enabled", "enabled"), &SkyCycle::set_stars_enabled);
	ClassRegistry::bind_method(D_METHOD("is_stars_enabled"), &SkyCycle::is_stars_enabled);
	ClassRegistry::bind_method(D_METHOD("set_star_brightness", "brightness"), &SkyCycle::set_star_brightness);
	ClassRegistry::bind_method(D_METHOD("get_star_brightness"), &SkyCycle::get_star_brightness);
	ClassRegistry::bind_method(D_METHOD("set_star_map", "texture"), &SkyCycle::set_star_map);
	ClassRegistry::bind_method(D_METHOD("get_star_map"), &SkyCycle::get_star_map);
	ClassRegistry::bind_method(D_METHOD("set_star_map_energy", "energy"), &SkyCycle::set_star_map_energy);
	ClassRegistry::bind_method(D_METHOD("get_star_map_energy"), &SkyCycle::get_star_map_energy);

	ClassRegistry::bind_method(D_METHOD("set_clouds_enabled", "enabled"), &SkyCycle::set_clouds_enabled);
	ClassRegistry::bind_method(D_METHOD("is_clouds_enabled"), &SkyCycle::is_clouds_enabled);
	ClassRegistry::bind_method(D_METHOD("set_cloud_coverage", "coverage"), &SkyCycle::set_cloud_coverage);
	ClassRegistry::bind_method(D_METHOD("get_cloud_coverage"), &SkyCycle::get_cloud_coverage);
	ClassRegistry::bind_method(D_METHOD("set_cloud_density", "density"), &SkyCycle::set_cloud_density);
	ClassRegistry::bind_method(D_METHOD("get_cloud_density"), &SkyCycle::get_cloud_density);
	ClassRegistry::bind_method(D_METHOD("set_cloud_altitude", "meters"), &SkyCycle::set_cloud_altitude);
	ClassRegistry::bind_method(D_METHOD("get_cloud_altitude"), &SkyCycle::get_cloud_altitude);
	ClassRegistry::bind_method(D_METHOD("set_cloud_thickness", "meters"), &SkyCycle::set_cloud_thickness);
	ClassRegistry::bind_method(D_METHOD("get_cloud_thickness"), &SkyCycle::get_cloud_thickness);
	ClassRegistry::bind_method(D_METHOD("set_cloud_wind", "meters_per_second"), &SkyCycle::set_cloud_wind);
	ClassRegistry::bind_method(D_METHOD("get_cloud_wind"), &SkyCycle::get_cloud_wind);
	ClassRegistry::bind_method(D_METHOD("set_cirrus_coverage", "coverage"), &SkyCycle::set_cirrus_coverage);
	ClassRegistry::bind_method(D_METHOD("get_cirrus_coverage"), &SkyCycle::get_cirrus_coverage);

	ClassRegistry::bind_method(D_METHOD("set_overcast", "overcast"), &SkyCycle::set_overcast);
	ClassRegistry::bind_method(D_METHOD("get_overcast"), &SkyCycle::get_overcast);
	ClassRegistry::bind_method(D_METHOD("set_rain", "rain"), &SkyCycle::set_rain);
	ClassRegistry::bind_method(D_METHOD("get_rain"), &SkyCycle::get_rain);
	ClassRegistry::bind_method(D_METHOD("set_snow", "snow"), &SkyCycle::set_snow);
	ClassRegistry::bind_method(D_METHOD("get_snow"), &SkyCycle::get_snow);
	ClassRegistry::bind_method(D_METHOD("set_wetness", "wetness"), &SkyCycle::set_wetness);
	ClassRegistry::bind_method(D_METHOD("get_wetness"), &SkyCycle::get_wetness);
	ClassRegistry::bind_method(D_METHOD("set_snow_cover", "cover"), &SkyCycle::set_snow_cover);
	ClassRegistry::bind_method(D_METHOD("get_snow_cover"), &SkyCycle::get_snow_cover);
	ClassRegistry::bind_method(D_METHOD("set_lightning", "per_minute"), &SkyCycle::set_lightning);
	ClassRegistry::bind_method(D_METHOD("get_lightning"), &SkyCycle::get_lightning);
	ClassRegistry::bind_method(D_METHOD("strike_lightning", "position"), &SkyCycle::strike_lightning);
	ClassRegistry::bind_method(D_METHOD("change_weather", "weather", "seconds"), &SkyCycle::change_weather);

	ClassRegistry::bind_method(D_METHOD("advance_clock", "seconds"), &SkyCycle::advance_clock);
	ClassRegistry::bind_method(D_METHOD("get_sun_direction"), &SkyCycle::get_sun_direction);
	ClassRegistry::bind_method(D_METHOD("get_moon_direction"), &SkyCycle::get_moon_direction);
	ClassRegistry::bind_method(D_METHOD("get_moon_illumination"), &SkyCycle::get_moon_illumination);
	ClassRegistry::bind_method(D_METHOD("is_day"), &SkyCycle::is_day);

	// The date properties come in the order a date is checked in.
	ADD_GROUP("Time", "");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "year", PROPERTY_HINT_RANGE, "1,9999,1"), "set_year", "get_year");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "month", PROPERTY_HINT_RANGE, "1,12,1"), "set_month", "get_month");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "day", PROPERTY_HINT_RANGE, "1,31,1"), "set_day", "get_day");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "time_of_day", PROPERTY_HINT_RANGE, "0,24,0.01,suffix:h"), "set_time_of_day", "get_time_of_day");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "day_length", PROPERTY_HINT_RANGE, "0,86400,0.1,or_greater,suffix:s"), "set_day_length", "get_day_length");

	ADD_GROUP("Place", "");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "utc_offset", PROPERTY_HINT_RANGE, "-14,14,0.25,suffix:h"), "set_utc_offset", "get_utc_offset");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "latitude", PROPERTY_HINT_RANGE, "-90,90,0.001,degrees"), "set_latitude", "get_latitude");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "longitude", PROPERTY_HINT_RANGE, "-180,180,0.001,degrees"), "set_longitude", "get_longitude");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "north_offset", PROPERTY_HINT_RANGE, "-360,360,0.1,degrees"), "set_north_offset", "get_north_offset");

	ADD_GROUP("Atmosphere", "");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "air_thickness", PROPERTY_HINT_RANGE, "0,5,0.01,or_greater"), "set_air_thickness", "get_air_thickness");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "haze", PROPERTY_HINT_RANGE, "0,10,0.01,or_greater"), "set_haze", "get_haze");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "sun_halo", PROPERTY_HINT_RANGE, "0,0.99,0.01"), "set_sun_halo", "get_sun_halo");
	ADD_PROPERTY(PropertyInfo(Variant::COLOR, "ground_color"), "set_ground_color", "get_ground_color");

	ADD_GROUP("Discs", "");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "sun_disk_size", PROPERTY_HINT_RANGE, "0,90,0.01,degrees"), "set_sun_disk_size", "get_sun_disk_size");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "moon_disk_size", PROPERTY_HINT_RANGE, "0,90,0.01,degrees"), "set_moon_disk_size", "get_moon_disk_size");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "moon_texture", PROPERTY_HINT_RESOURCE_TYPE, Texture2D::get_static_class_name()), "set_moon_texture", "get_moon_texture");

	ADD_GROUP("Stars", "");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "stars_enabled"), "set_stars_enabled", "is_stars_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "star_brightness", PROPERTY_HINT_RANGE, "0,8,0.01,or_greater"), "set_star_brightness", "get_star_brightness");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "star_map", PROPERTY_HINT_RESOURCE_TYPE, Texture2D::get_static_class_name()), "set_star_map", "get_star_map");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "star_map_energy", PROPERTY_HINT_RANGE, "0,8,0.01,or_greater"), "set_star_map_energy", "get_star_map_energy");

	ADD_GROUP("Clouds", "");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "clouds_enabled"), "set_clouds_enabled", "is_clouds_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "cloud_coverage", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_cloud_coverage", "get_cloud_coverage");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "cloud_density", PROPERTY_HINT_RANGE, "0,4,0.01,or_greater"), "set_cloud_density", "get_cloud_density");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "cloud_altitude", PROPERTY_HINT_RANGE, "100,6000,1,suffix:m"), "set_cloud_altitude", "get_cloud_altitude");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "cloud_thickness", PROPERTY_HINT_RANGE, "100,6000,1,suffix:m"), "set_cloud_thickness", "get_cloud_thickness");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "cloud_wind", PROPERTY_HINT_NONE, "suffix:m/s"), "set_cloud_wind", "get_cloud_wind");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "cirrus_coverage", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_cirrus_coverage", "get_cirrus_coverage");

	ADD_GROUP("Weather", "");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "overcast", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_overcast", "get_overcast");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "rain", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_rain", "get_rain");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "snow", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_snow", "get_snow");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "wetness", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_wetness", "get_wetness");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "snow_cover", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_snow_cover", "get_snow_cover");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "lightning", PROPERTY_HINT_RANGE, "0,60,0.1,suffix:/min"), "set_lightning", "get_lightning");

	ADD_SIGNAL(MethodInfo("lightning_struck", PropertyInfo(Variant::VECTOR3, "position")));
	ADD_SIGNAL(MethodInfo("thunder", PropertyInfo(Variant::FLOAT, "distance", PROPERTY_HINT_NONE, "suffix:m")));

	ADD_GROUP("Lighting", "");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "sun_energy", PROPERTY_HINT_RANGE, "0,16,0.01,or_greater"), "set_sun_energy", "get_sun_energy");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "moon_energy", PROPERTY_HINT_RANGE, "0,16,0.01,or_greater"), "set_moon_energy", "get_moon_energy");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "sun_shadows"), "set_sun_shadows", "has_sun_shadows");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "night_ambient", PROPERTY_HINT_RANGE, "0,4,0.01,or_greater"), "set_night_ambient", "get_night_ambient");

	ADD_GROUP("Fog", "fog_");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "fog_enabled"), "set_fog_enabled", "is_fog_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "fog_density", PROPERTY_HINT_RANGE, "0,1,0.0001,or_greater"), "set_fog_density", "get_fog_density");
}

SkyCycle::SkyCycle() {
	solve();
}
