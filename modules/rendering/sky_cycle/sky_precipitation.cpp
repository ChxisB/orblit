/**************************************************************************/
/*  sky_precipitation.cpp                                                 */

#include "sky_precipitation.h"

#include "core/config/engine.h"
#include "scene/resources/multimesh.h"
#include "scene/resources/shader.h"
#include "scene/resources/spatial/primitive_meshes.h"
#include "scene/resources/world_weather.h"
#include "scene/resources/world_wind.h"
#include "scene/spatial/camera_spatial.h"
#include "scene/spatial/multimesh_instance_spatial.h"
#include "scene/stage/viewport.h"

#ifndef PHYSICS_SPATIAL_DISABLED
#include "scene/resources/spatial/world_spatial.h"
#include "scene/spatial/physics/character_body_spatial.h"
#include "scene/spatial/physics/rigid_body_spatial.h"
#include "systems/physics_spatial/physics_system_spatial.h"
#endif

const SkyPrecipitation::Look SkyPrecipitation::RAIN_LOOK = { "Rain", "", MAX_DROPS, 9.0, 0.35, 1.4 };
const SkyPrecipitation::Look SkyPrecipitation::SNOW_LOOK = { "Snow", "#define SNOW\n", MAX_FLAKES, 1.2, 0.3, 2.0 };
const SkyPrecipitation::Look SkyPrecipitation::SPLASH_LOOK = { "Splashes", "#define SPLASH\n", MAX_SPLASHES, 0.0, 0.0, 1.6 };

static_assert(SkyShelter::CELLS * SkyShelter::CELL_SIZE == WorldWeather::SHELTER_SPAN);

namespace {

// The box the drops stay in, centered on the camera. It is inside the shelter grid.
const Vector3 BOX(24, 16, 24);

constexpr const char *SHADER_HEAD = "shader_type spatial;\n"
									"render_mode unshaded, world_vertex_coords, cull_disabled;\n";

constexpr const char *SHADER_BODY = R"(
uniform sampler2D shelter : filter_nearest, repeat_enable;
uniform vec3 tint : source_color;
uniform vec3 fall;
uniform vec3 offset;
uniform vec3 box;
uniform float shelter_span;
uniform vec2 shelter_low;

varying float fade;
// How far through its short life a splash is.
varying float age;

vec3 hash(uint in_seed) {
	uvec3 x = uvec3(in_seed) * uvec3(1597334677u, 3812015801u, 2798796415u);
	x = (x ^ (x >> 15u)) * 0x2c1b3c6du;
	return vec3((x ^ (x >> 16u)) >> 8u) / float(0xffffffu);
}

#ifdef SPLASH

void vertex() {
	vec3 seed = hash(uint(INSTANCE_ID) + 1u);
	float life = TIME * 2.5 + seed.z;
	age = fract(life);
	// Each life lands in another cell, near its middle, where the ray was cast.
	vec3 spot = hash(uint(INSTANCE_ID) * 8009u + uint(life));
	vec2 cell = floor(CAMERA_POSITION_WORLD.xz + (spot.xy - 0.5) * 16.0) + 0.5;
	float height = textureLod(shelter, cell / shelter_span, 0.0).r;
	vec3 at = vec3(cell.x + (spot.z - 0.5) * 0.5, height, cell.y + (seed.y - 0.5) * 0.5);
	fade = 1.0 - smoothstep(5.0, 8.0, distance(at.xz, CAMERA_POSITION_WORLD.xz));
	float size = mix(0.04, 0.12, age);
	VERTEX = at + INV_VIEW_MATRIX[0].xyz * (UV.x - 0.5) * size + vec3(0.0, (1.0 - UV.y) * size * 0.5, 0.0);
	// No collider under the cell, or the grid has not reached it.
	vec2 from_middle = abs(cell - shelter_low - shelter_span * 0.5);
	if (height < -1.0e8 || max(from_middle.x, from_middle.y) > shelter_span * 0.5) {
		VERTEX = CAMERA_POSITION_WORLD;
	}
}

void fragment() {
	ALBEDO = tint;
	// A half ring that opens and fades.
	float ring = abs(length(vec2(UV.x * 2.0 - 1.0, 1.0 - UV.y)) - 0.75);
	ALPHA = fade * (1.0 - age) * 0.6 * (1.0 - smoothstep(0.05, 0.25, ring));
}

#else

void vertex() {
	vec3 seed = hash(uint(INSTANCE_ID) + 1u);
	vec3 low = CAMERA_POSITION_WORLD - box * 0.5;
	vec3 center = low + mod(seed * box + offset - low, box);
	vec2 corner = UV - 0.5;
	vec3 to_camera = CAMERA_POSITION_WORLD - center;
	// Fades in past the near plane and out before the edge of the box, so a drop never pops.
	fade = smoothstep(0.4, 1.5, length(to_camera)) * (1.0 - smoothstep(9.0, 12.0, length(to_camera.xz)));
#ifdef SNOW
	center.xz += vec2(sin(TIME * 1.3 + seed.y * 40.0), cos(TIME * 1.1 + seed.x * 40.0)) * 0.15;
	VERTEX = center + (INV_VIEW_MATRIX[0].xyz * corner.x + INV_VIEW_MATRIX[1].xyz * corner.y) * mix(0.03, 0.065, seed.z);
#else
	vec3 along = normalize(fall);
	// The small push keeps the side defined when the camera looks along the fall.
	vec3 side = normalize(cross(along, to_camera) + vec3(0.0001, 0.0, 0.0));
	VERTEX = center + side * corner.x * 0.015 + along * corner.y * 0.45;
#endif
	// Past the grid the texels hold other places, so it counts as open there.
	vec2 from_middle = abs(center.xz - shelter_low - shelter_span * 0.5);
	if (max(from_middle.x, from_middle.y) < shelter_span * 0.5 && center.y < textureLod(shelter, center.xz / shelter_span, 0.0).r) {
		VERTEX = center;
	}
}

void fragment() {
	ALBEDO = tint;
#ifdef SNOW
	ALPHA = fade * 0.85 * (1.0 - smoothstep(0.25, 0.5, length(UV - 0.5)));
#else
	ALPHA = fade * 0.4 * (1.0 - abs(UV.x * 2.0 - 1.0)) * sin(UV.y * PI);
#endif
}

#endif
)";

// Twelve floats place one instance. All sit at the origin, as the shader moves them.
Vector<float> make_identity_buffer(int in_count) {
	Vector<float> buffer;
	buffer.resize_initialized(in_count * 12);
	float *write = buffer.ptrw();
	for (int i = 0; i < in_count; i++) {
		write[i * 12] = write[i * 12 + 5] = write[i * 12 + 10] = 1.0f;
	}
	return buffer;
}

#ifndef PHYSICS_SPATIAL_DISABLED

// Rays start high enough to find the roof of a hangar or a cave, and end well
// below the lowest drop.
constexpr real_t SEARCH_UP = 500.0;
constexpr real_t SEARCH_DOWN = 40.0;
// Bodies piled over a place are passed one ray each.
constexpr int MAX_SKIPS = 16;

// The top of the highest still collider over a point. A character or a loose
// body is not a roof, so the ray goes past it.
float find_roof(PhysicsDirectSpaceState3D *in_space, const Vector2 &in_at, real_t in_height) {
	PS3DT::RayParameters ray;
	ray.from = Vector3(in_at.x, in_height + SEARCH_UP, in_at.y);
	ray.to = Vector3(in_at.x, in_height - SEARCH_DOWN, in_at.y);
	for (int skips = 0; skips <= MAX_SKIPS; skips++) {
		PS3DT::RayResult hit;
		if (!in_space->intersect_ray(ray, hit)) {
			break;
		}
		const Object *collider = hit.get_collider();
		if (!Object::cast_to<CharacterBody3D>(collider) && !Object::cast_to<RigidBody3D>(collider)) {
			return hit.position.y;
		}
		ray.exclude.insert(hit.rid);
	}
	return SkyShelter::OPEN;
}

#endif // PHYSICS_SPATIAL_DISABLED

} // namespace

void SkyPrecipitation::make(Kind &r_kind) {
	Ref<Shader> shader;
	shader.instantiate();
	shader->set_code(String(SHADER_HEAD) + r_kind.look.define + SHADER_BODY);
	r_kind.material.instantiate();
	r_kind.material->set_shader(shader);
	// Drawn after other see-through things, or water behind a drop would paint over it.
	r_kind.material->set_render_priority(1);
	shelter.make_texture();
	r_kind.material->set_shader_parameter("shelter", shelter.get_texture());
	r_kind.material->set_shader_parameter("shelter_span", SkyShelter::CELLS * SkyShelter::CELL_SIZE);
	r_kind.material->set_shader_parameter("box", BOX);

	Ref<QuadMesh> quad;
	quad.instantiate();
	quad->set_material(r_kind.material);
	Ref<MultiMesh> quads;
	quads.instantiate();
	quads->set_transform_format(MultiMesh::TRANSFORM_3D);
	quads->set_mesh(quad);
	quads->set_instance_count(r_kind.look.count);
	quads->set_buffer(make_identity_buffer(r_kind.look.count));

	r_kind.instance = heap_new(MultiMeshInstance3D);
	r_kind.instance->set_name(r_kind.look.name);
	r_kind.instance->set_multimesh(quads);
	r_kind.instance->set_cast_shadows_setting(GeometryInstance3D::SHADOW_CASTING_SETTING_OFF);
	r_kind.instance->set_gi_mode(GeometryInstance3D::GI_MODE_DISABLED);
	// The shader puts the quads at the camera, wherever that is, so none may be culled.
	r_kind.instance->set_custom_aabb(AABB(Vector3(-1e5, -1e5, -1e5), Vector3(2e5, 2e5, 2e5)));
	r_kind.instance->set_ignore_occlusion_culling(true);
	add_child(r_kind.instance, false, INTERNAL_MODE_FRONT);
}

// A Wind3D blows the rain and snow too. The weather's own wind applies while none does.
Vector3 SkyPrecipitation::get_velocity(const Look &in_look) const {
	const Vector3 world = WorldWind::get_state().velocity;
	const Vector2 blowing(world.x, world.z);
	const Vector2 carried = (blowing.is_zero_approx() ? wind : blowing) * in_look.wind_share;
	return Vector3(carried.x, -in_look.fall_speed, carried.y);
}

// A kind is made when it first has something to draw.
void SkyPrecipitation::set_kind(Kind &r_kind, real_t in_amount, const Color &in_light) {
	const int drawn = Math::round(in_amount * r_kind.look.count);
	if (drawn > 0 && !r_kind.instance) {
		make(r_kind);
	}
	if (!r_kind.instance) {
		return;
	}
	r_kind.instance->set_visible(drawn > 0);
	r_kind.instance->get_multimesh()->set_visible_instance_count(drawn);
	const Color lit = (in_light * float(r_kind.look.brightness)).linear_to_srgb().clamp();
	r_kind.material->set_shader_parameter("tint", Color(lit.r, lit.g, lit.b));
	r_kind.material->set_shader_parameter("fall", get_velocity(r_kind.look));
}

void SkyPrecipitation::set_weather(const SkyWeatherValues &in_values, const Color &in_light) {
	wind = in_values.cloud_wind;
	set_kind(rain, in_values.rain, in_light);
	set_kind(snow, in_values.snow, in_light);
	set_kind(splashes, in_values.rain, in_light);
	surface = Vector2(in_values.wetness, in_values.snow_cover);
	const bool in_game = !Engine::get_singleton()->is_editor_hint();
	const bool falling = in_game && (in_values.rain > 0.0 || in_values.snow > 0.0);
	set_internal_frame_enabled(falling);
	// Wet and snowy ground reads the roof grid after the rain has stopped.
	set_internal_step_enabled(falling || (in_game && (in_values.wetness > 0.0 || in_values.snow_cover > 0.0)));
}

// The distance fallen is added up here, so a change of wind turns the drops
// without moving them all at once.
void SkyPrecipitation::fall(Kind &r_kind, double in_seconds) const {
	if (!r_kind.instance || !r_kind.instance->is_visible()) {
		return;
	}
	const Vector3 velocity = get_velocity(r_kind.look);
	r_kind.offset = (r_kind.offset + velocity * real_t(in_seconds)).posmodv(BOX);
	r_kind.material->set_shader_parameter("offset", r_kind.offset);
	r_kind.material->set_shader_parameter("fall", velocity);
}

// Takes over the world when the sky that was writing it has left, so a wet world
// stays wet when a level is swapped.
void SkyPrecipitation::write_world() {
	const ObjectID sky = get_parent()->get_instance_id();
	WorldWeather::claim(sky);
	if (WorldWeather::is_writer(sky)) {
		WorldWeather::set_surface(surface.x, surface.y);
		WorldWeather::set_shelter(shelter.get_texture()->get_rid());
	}
}

void SkyPrecipitation::cast_shelter() {
#ifndef PHYSICS_SPATIAL_DISABLED
	const Camera3D *camera = get_viewport()->get_camera_3d();
	if (!camera) {
		return;
	}
	PhysicsDirectSpaceState3D *space = get_viewport()->find_world_3d()->get_direct_space_state();
	if (!space) {
		return;
	}
	const Vector3 eye = camera->get_global_position();
	shelter.update(Vector2(eye.x, eye.z), RAYS_PER_STEP, [space, eye](const Vector2 &in_at) { return find_roof(space, in_at, eye.y); });
	if (WorldWeather::is_writer(get_parent()->get_instance_id())) {
		WorldWeather::set_shelter_corner(shelter.get_low());
	}
	for (const Kind *kind : { &rain, &snow, &splashes }) {
		if (kind->material.is_valid()) {
			kind->material->set_shader_parameter("shelter_low", shelter.get_low());
		}
	}
#endif // PHYSICS_SPATIAL_DISABLED
}

void SkyPrecipitation::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ENTER_STAGE: {
			shelter.make_texture();
		} break;

		case NOTIFICATION_INTERNAL_FRAME: {
			fall(rain, get_frame_delta());
			fall(snow, get_frame_delta());
		} break;

		case NOTIFICATION_INTERNAL_STEP: {
			write_world();
			cast_shelter();
		} break;
	}
}
