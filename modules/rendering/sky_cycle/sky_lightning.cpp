/**************************************************************************/
/*  sky_lightning.cpp                                                   */
/**************************************************************************/

#include "sky_lightning.h"

#include "core/config/engine.h"
#include "core/math/math_funcs.h"
#include "scene/resources/shader.h"
#include "scene/resources/world_weather.h"
#include "scene/spatial/camera_spatial.h"
#include "scene/spatial/light_spatial.h"
#include "scene/spatial/mesh_instance_spatial.h"
#include "scene/stage/viewport.h"

#ifndef PHYSICS_SPATIAL_DISABLED
#include "scene/resources/spatial/world_spatial.h"
#include "systems/physics_spatial/physics_system_spatial.h"
#endif

namespace {

// The rate strikes this far from the camera, in meters.
constexpr real_t NEAREST = 150.0;
constexpr real_t FARTHEST = 2000.0;
// A point up in the cloud still gets a bolt long enough to see.
constexpr real_t SHORTEST_BOLT = 100.0;
// A strike nearer than this lights the world in full.
constexpr real_t FULL_LIGHT_RANGE = 600.0;
constexpr real_t LIGHT_ENERGY = 1.2;
// Half the glow's width for each meter of distance, so a far bolt still shows.
constexpr real_t WIDTH_PER_METER = 0.009;
constexpr int TRUNK_SPLITS = 7;
constexpr int BRANCH_SPLITS = 4;

constexpr const char *BOLT_SHADER = R"(
shader_type spatial;
render_mode unshaded, blend_add, cull_disabled, depth_draw_never, fog_disabled, shadows_disabled, world_vertex_coords;

uniform float flash = 0.0;
uniform float half_width = 1.0;

void vertex() {
	// NORMAL runs along the segment. UV is the side and the weight.
	vec3 side = normalize(cross(NORMAL, CAMERA_POSITION_WORLD - VERTEX) + vec3(0.0001, 0.0, 0.0));
	VERTEX += side * UV.x * UV.y * half_width;
}

void fragment() {
	float core = 1.0 - smoothstep(0.1, 0.25, abs(UV.x));
	float glow = 1.0 - abs(UV.x);
	ALBEDO = vec3(0.7, 0.75, 1.0) * (core * 6.0 + glow * glow * 0.8) * UV.y * flash;
}
)";

Vector3 random_offset(RandomPCG &r_random, const Vector3 &in_along, real_t in_size) {
	const Vector3 any(r_random.randf() - 0.5, r_random.randf() - 0.5, r_random.randf() - 0.5);
	return (any - in_along * any.dot(in_along)).normalized() * in_size * real_t(r_random.randf());
}

// Halves every segment `in_splits` times, pushing each middle point sideways.
LocalVector<Vector3> jagged(RandomPCG &r_random, const Vector3 &in_from, const Vector3 &in_to, int in_splits) {
	LocalVector<Vector3> points{ in_from, in_to };
	for (int split = 0; split < in_splits; split++) {
		LocalVector<Vector3> finer;
		finer.reserve(points.size() * 2);
		for (uint32_t i = 0; i + 1 < points.size(); i++) {
			const Vector3 along = points[i + 1] - points[i];
			finer.push_back(points[i]);
			finer.push_back((points[i] + points[i + 1]) * 0.5 + random_offset(r_random, along.normalized(), along.length() * 0.3));
		}
		finer.push_back(points[points.size() - 1]);
		points = finer;
	}
	return points;
}

void add_path(LocalVector<SkyLightning::Segment> &r_bolt, const LocalVector<Vector3> &in_points, float in_weight) {
	for (uint32_t i = 0; i + 1 < in_points.size(); i++) {
		r_bolt.push_back({ in_points[i], in_points[i + 1], in_weight });
	}
}

} // namespace

real_t SkyLightning::flash_at(double in_seconds) {
	if (in_seconds < 0.0 || in_seconds >= FLASH_LENGTH) {
		return 0.0;
	}
	// The first stroke and two that follow down the same path.
	constexpr double STROKES[][2] = { { 0.0, 1.0 }, { 0.09, 0.5 }, { 0.2, 0.75 } };
	real_t brightest = 0.0;
	for (const double *stroke : STROKES) {
		if (in_seconds >= stroke[0]) {
			brightest = MAX(brightest, real_t(stroke[1] * Math::exp((stroke[0] - in_seconds) * 20.0)));
		}
	}
	return brightest;
}

LocalVector<SkyLightning::Segment> SkyLightning::make_bolt(const Vector3 &in_from, const Vector3 &in_to, RandomPCG &r_random) {
	const LocalVector<Vector3> trunk = jagged(r_random, in_from, in_to, TRUNK_SPLITS);
	LocalVector<Segment> segments;
	add_path(segments, trunk, 1.0);
	// Branches leave the trunk above its foot and run on downward and outward.
	for (uint32_t i = 12; i + 24 < trunk.size(); i += 18) {
		const Vector3 ahead = trunk[i + 12] - trunk[i];
		const Vector3 end = trunk[i] + ahead * 1.5 + random_offset(r_random, ahead.normalized(), ahead.length() * 1.2);
		add_path(segments, jagged(r_random, trunk[i], end, BRANCH_SPLITS), 0.4);
	}
	return segments;
}

SkyLightning::SkyLightning() {
	random.randomize();
}

void SkyLightning::make_nodes() {
	Ref<Shader> shader;
	shader.instantiate();
	shader->set_code(BOLT_SHADER);
	material.instantiate();
	material->set_shader(shader);
	material->set_render_priority(1);
	mesh.instantiate();

	bolt = heap_new(MeshInstance3D);
	bolt->set_name("Bolt");
	bolt->set_mesh(mesh);
	bolt->set_material_override(material);
	bolt->set_cast_shadows_setting(GeometryInstance3D::SHADOW_CASTING_SETTING_OFF);
	bolt->set_gi_mode(GeometryInstance3D::GI_MODE_DISABLED);
	bolt->set_ignore_occlusion_culling(true);
	add_child(bolt, false, INTERNAL_MODE_FRONT);

	light = heap_new(DirectionalLight3D);
	light->set_name("Flash");
	light->set_color(Color(0.75, 0.8, 1.0));
	// A light the sky sees would redraw its reflection map on every flicker.
	light->set_sky_mode(DirectionalLight3D::SKY_MODE_LIGHT_ONLY);
	// shortcut: no shadows, so a flash lights rooms too. Turn them on for strong machines.
	light->set_visible(false);
	add_child(light, false, INTERNAL_MODE_FRONT);
}

void SkyLightning::draw_bolt(const Vector3 &in_from, const Vector3 &in_to, real_t in_half_width) {
	mesh->clear_surfaces();
	mesh->surface_begin(Mesh::PRIMITIVE_TRIANGLES);
	for (const Segment &segment : make_bolt(in_from, in_to, random)) {
		const Vector3 along = (segment.to - segment.from).normalized();
		const Vector3 corners[6] = { segment.from, segment.from, segment.to, segment.to, segment.from, segment.to };
		constexpr real_t SIDES[6] = { -1, 1, -1, -1, 1, 1 };
		for (int i = 0; i < 6; i++) {
			mesh->surface_set_normal(along);
			mesh->surface_set_uv(Vector2(SIDES[i], segment.weight));
			mesh->surface_add_vertex(corners[i]);
		}
	}
	mesh->surface_end();
	bolt->set_extra_cull_margin(in_half_width);
	material->set_shader_parameter("half_width", in_half_width);
}

void SkyLightning::show_flash(real_t in_brightness) {
	const bool shown = in_brightness > 0.0;
	bolt->set_visible(shown);
	light->set_visible(shown);
	light->set_param(Light3D::PARAM_ENERGY, LIGHT_ENERGY * closeness * in_brightness);
	material->set_shader_parameter("flash", in_brightness);
	const ObjectID owner = get_parent()->get_instance_id();
	WorldWeather::claim(owner);
	if (WorldWeather::is_writer(owner)) {
		const real_t sky = closeness * in_brightness;
		WorldWeather::set_flash(Vector4(flash_direction.x, flash_direction.y, flash_direction.z, sky));
	}
}

void SkyLightning::strike(const Vector3 &in_at) {
	RETURN_IF(!in_at.is_finite());
	if (Engine::get_singleton()->is_editor_hint() || !is_inside_stage()) {
		return;
	}
	if (!bolt) {
		make_nodes();
	}
	const Camera3D *camera = get_viewport()->get_camera_3d();
	const Vector3 eye = camera ? camera->get_global_position() : Vector3();
	const real_t distance = eye.distance_to(in_at);
	const real_t top_height = MAX(cloud_base, in_at.y + SHORTEST_BOLT);
	const real_t lean = (top_height - in_at.y) * 0.3;
	const Vector3 top(in_at.x + (random.randf() - 0.5) * lean, top_height, in_at.z + (random.randf() - 0.5) * lean);
	draw_bolt(top, in_at, MAX(distance, NEAREST) * WIDTH_PER_METER);

	// The light comes from a third of the way up the bolt.
	const Vector3 source = in_at.lerp(top, 0.33);
	flash_direction = (source - eye).normalized();
	closeness = CLAMP(FULL_LIGHT_RANGE / MAX(distance, real_t(1)), real_t(0.25), real_t(1));
	const Vector3 up = Math::abs(flash_direction.y) > 0.99 ? Vector3(1, 0, 0) : Vector3(0, 1, 0);
	light->set_basis(Basis::looking_at(-flash_direction, up));

	since_strike = 0.0;
	show_flash(flash_at(0.0));
	thunders.push_back({ distance / SOUND_SPEED, distance });
	update_processing();
	get_parent()->emit_signal(CACHED_NAME("lightning_struck"), in_at);
}

void SkyLightning::strike_near_camera() {
	const Camera3D *camera = get_viewport()->get_camera_3d();
	if (!camera) {
		return;
	}
	const Vector3 eye = camera->get_global_position();
	const real_t angle = random.randf() * Math::TAU;
	const real_t range = Math::lerp(NEAREST, FARTHEST, real_t(Math::sqrt(random.randf())));
	// With nothing to hit, the land is at sea level, or just under a camera that is lower.
	Vector3 at(eye.x + Math::cos(angle) * range, MIN(eye.y - 2.0, 0.0), eye.z + Math::sin(angle) * range);
#ifndef PHYSICS_SPATIAL_DISABLED
	PhysicsDirectSpaceState3D *space = get_viewport()->find_world_3d()->get_direct_space_state();
	PS3DT::RayParameters ray;
	// From well above the cloud base and the camera, so a peak that stands up into the cloud is found.
	ray.from = Vector3(at.x, MAX(cloud_base, eye.y) + FARTHEST, at.z);
	ray.to = Vector3(at.x, MIN(eye.y, real_t(0)) - cloud_base, at.z);
	PS3DT::RayResult hit;
	// Lightning takes the highest thing under it.
	if (space && space->intersect_ray(ray, hit)) {
		at = hit.position;
	}
#endif // PHYSICS_SPATIAL_DISABLED
	strike(at);
}

void SkyLightning::advance(double in_seconds) {
	if (since_strike < FLASH_LENGTH) {
		since_strike += in_seconds;
		show_flash(flash_at(since_strike));
	}
	sound(in_seconds);
	charge += in_seconds * per_minute / 60.0;
	if (charge >= needed) {
		charge = 0.0;
		// Strikes come at random, as often on average as the rate says.
		needed = -Math::log(MAX(1.0 - random.randf(), 1.0e-6));
		// The ray that finds what it hits needs the physics step.
		set_internal_step_enabled(true);
	}
	update_processing();
}

// A thunder handler may strike again, so the list is settled before it hears.
void SkyLightning::sound(double in_seconds) {
	LocalVector<real_t> heard;
	for (uint32_t i = 0; i < thunders.size();) {
		thunders[i].wait -= in_seconds;
		if (thunders[i].wait > 0.0) {
			i++;
			continue;
		}
		heard.push_back(thunders[i].distance);
		thunders.remove_at_unordered(i);
	}
	for (const real_t distance : heard) {
		get_parent()->emit_signal(CACHED_NAME("thunder"), distance);
	}
}

void SkyLightning::update_processing() {
	const bool waiting = per_minute > 0.0 || since_strike < FLASH_LENGTH || !thunders.is_empty();
	set_internal_frame_enabled(waiting && !Engine::get_singleton()->is_editor_hint());
}

void SkyLightning::set_weather(real_t in_per_minute, real_t in_cloud_base) {
	per_minute = in_per_minute;
	cloud_base = in_cloud_base;
	update_processing();
}

void SkyLightning::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_INTERNAL_FRAME: {
			advance(get_frame_delta());
		} break;

		case NOTIFICATION_INTERNAL_STEP: {
			set_internal_step_enabled(false);
			strike_near_camera();
		} break;
	}
}
