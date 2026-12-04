/**************************************************************************/
/*  light_storage.cpp                                                     */

#include "light_storage.h"

#include "core/config/project_settings.h"
#include "core/math/geometry_spatial.h"
#include "core/os/os.h"
#include "systems/rendering/renderer_rendering_device/renderer_scene_render_rendering_device.h"
#include "systems/rendering/renderer_rendering_device/storage_rendering_device/texture_storage.h"
#include "systems/rendering/rendering_system_globals.h"

using namespace RendererRD;

LightStorage *LightStorage::singleton = nullptr;

LightStorage *LightStorage::get_singleton() {
	return singleton;
}

LightStorage::LightStorage() {
	singleton = this;

	TextureStorage *texture_storage = TextureStorage::get_singleton();

	directional_shadow.size = GET_PROJECT_SETTING("rendering/lights_and_shadows/directional_shadow/size");
	directional_shadow.use_16_bits = GET_PROJECT_SETTING("rendering/lights_and_shadows/directional_shadow/16_bits");

	using_lightmap_array = true; // high end
	if (using_lightmap_array) {
		uint64_t textures_per_stage = RenderingDevice::get_singleton()->limit_get(RenderingDevice::LIMIT_MAX_TEXTURES_PER_SHADER_STAGE);

		if (textures_per_stage <= 256) {
			lightmap_textures.resize(32);
			shadowmask_textures.resize(32);
		} else {
			lightmap_textures.resize(1024);
			shadowmask_textures.resize(1024);
		}

		for (RID &lightmap_texture : lightmap_textures) {
			lightmap_texture = texture_storage->texture_rd_get_default(TextureStorage::DEFAULT_RD_TEXTURE_2D_ARRAY_WHITE);
		}

		for (RID &shadowmask_texture : shadowmask_textures) {
			shadowmask_texture = texture_storage->texture_rd_get_default(TextureStorage::DEFAULT_RD_TEXTURE_2D_ARRAY_WHITE);
		}
	}

	lightmap_probe_capture_update_speed = GET_PROJECT_SETTING("rendering/lightmapping/probe_capture/update_speed");
}

LightStorage::~LightStorage() {
	free_reflection_data();
	free_light_data();

	for (const KeyValue<int, ShadowCubemap> &E : shadow_cubemaps) {
		RenderingDevice::get_singleton()->free_rid(E.value.cubemap);
	}

	singleton = nullptr;
}

bool LightStorage::free(RID in_rid) {
	if (owns_reflection_probe(in_rid)) {
		reflection_probe_free(in_rid);
		return true;
	} else if (owns_reflection_atlas(in_rid)) {
		reflection_atlas_free(in_rid);
		return true;
	} else if (owns_reflection_probe_instance(in_rid)) {
		reflection_probe_instance_free(in_rid);
		return true;
	} else if (owns_light(in_rid)) {
		light_free(in_rid);
		return true;
	} else if (owns_light_instance(in_rid)) {
		light_instance_free(in_rid);
		return true;
	} else if (owns_lightmap(in_rid)) {
		lightmap_free(in_rid);
		return true;
	} else if (owns_lightmap_instance(in_rid)) {
		lightmap_instance_free(in_rid);
		return true;
	} else if (owns_shadow_atlas(in_rid)) {
		shadow_atlas_free(in_rid);
		return true;
	}

	return false;
}

/* LIGHT */

ForwardIDType LightStorage::_light_type_to_forward_id_type(RenderingSystemEnums::LightType in_type_arg) {
	switch (in_type_arg) {
		case RenderingSystemEnums::LIGHT_OMNI: {
			return FORWARD_ID_TYPE_OMNI_LIGHT;
		} break;
		case RenderingSystemEnums::LIGHT_SPOT: {
			return FORWARD_ID_TYPE_SPOT_LIGHT;
		} break;
		case RenderingSystemEnums::LIGHT_AREA: {
			return FORWARD_ID_TYPE_AREA_LIGHT;
		} break;
		default: {
			CRASH_ALWAYS_MSG("Supplied LightType has no equivalent forward type.");
		} break;
	}
	return FORWARD_ID_TYPE_OMNI_LIGHT; // unreachable
}

void LightStorage::_light_initialize(RID in_light, RenderingSystemEnums::LightType in_type_arg) {
	Light light;
	light.type = in_type_arg;

	light.param[RenderingSystemEnums::LIGHT_PARAM_ENERGY] = 1.0;
	light.param[RenderingSystemEnums::LIGHT_PARAM_INDIRECT_ENERGY] = 1.0;
	light.param[RenderingSystemEnums::LIGHT_PARAM_VOLUMETRIC_FOG_ENERGY] = 1.0;
	light.param[RenderingSystemEnums::LIGHT_PARAM_SPECULAR] = 0.5;
	light.param[RenderingSystemEnums::LIGHT_PARAM_RANGE] = 1.0;
	light.param[RenderingSystemEnums::LIGHT_PARAM_SIZE] = 0.0;
	light.param[RenderingSystemEnums::LIGHT_PARAM_ATTENUATION] = 1.0;
	light.param[RenderingSystemEnums::LIGHT_PARAM_SPOT_ANGLE] = 45;
	light.param[RenderingSystemEnums::LIGHT_PARAM_SPOT_ATTENUATION] = 1.0;
	light.param[RenderingSystemEnums::LIGHT_PARAM_SHADOW_MAX_DISTANCE] = 0;
	light.param[RenderingSystemEnums::LIGHT_PARAM_SHADOW_SPLIT_1_OFFSET] = 0.1;
	light.param[RenderingSystemEnums::LIGHT_PARAM_SHADOW_SPLIT_2_OFFSET] = 0.3;
	light.param[RenderingSystemEnums::LIGHT_PARAM_SHADOW_SPLIT_3_OFFSET] = 0.6;
	light.param[RenderingSystemEnums::LIGHT_PARAM_SHADOW_FADE_START] = 0.8;
	light.param[RenderingSystemEnums::LIGHT_PARAM_SHADOW_NORMAL_BIAS] = 1.0;
	light.param[RenderingSystemEnums::LIGHT_PARAM_SHADOW_BIAS] = 0.02;
	light.param[RenderingSystemEnums::LIGHT_PARAM_SHADOW_OPACITY] = 1.0;
	light.param[RenderingSystemEnums::LIGHT_PARAM_SHADOW_BLUR] = 0;
	light.param[RenderingSystemEnums::LIGHT_PARAM_SHADOW_PANCAKE_SIZE] = 20.0;
	light.param[RenderingSystemEnums::LIGHT_PARAM_TRANSMITTANCE_BIAS] = 0.05;
	light.param[RenderingSystemEnums::LIGHT_PARAM_INTENSITY] = in_type_arg == RenderingSystemEnums::LIGHT_DIRECTIONAL ? 100000.0 : 1000.0;
	light.param[RenderingSystemEnums::LIGHT_PARAM_CONTACT_SHADOW_BLUR] = 1.0;

	light_owner.initialize_rid(in_light, light);
}

RID LightStorage::directional_light_allocate() {
	return light_owner.allocate_rid();
}

void LightStorage::directional_light_initialize(RID in_light) {
	_light_initialize(in_light, RenderingSystemEnums::LIGHT_DIRECTIONAL);
}

RID LightStorage::omni_light_allocate() {
	return light_owner.allocate_rid();
}

void LightStorage::omni_light_initialize(RID in_light) {
	_light_initialize(in_light, RenderingSystemEnums::LIGHT_OMNI);
}

RID LightStorage::spot_light_allocate() {
	return light_owner.allocate_rid();
}

void LightStorage::spot_light_initialize(RID in_light) {
	_light_initialize(in_light, RenderingSystemEnums::LIGHT_SPOT);
}

RID LightStorage::area_light_allocate() {
	return light_owner.allocate_rid();
}

void LightStorage::area_light_initialize(RID in_rid) {
	_light_initialize(in_rid, RenderingSystemEnums::LIGHT_AREA);
}

void LightStorage::light_free(RID in_rid) {
	light_set_projector(in_rid, RID()); //clear projector
	light_area_set_texture(in_rid, RID()); //clear area texture

	// delete the texture
	Light *light = light_owner.get_or_null(in_rid);
	light->dependency.deleted_notify(in_rid);
	light_owner.free(in_rid);
}

void LightStorage::light_set_color(RID in_light, const Color &in_color) {
	Light *light = light_owner.get_or_null(in_light);
	RETURN_IF_NULL(light);

	light->color = in_color;
}

void LightStorage::light_set_param(RID in_light, RenderingSystemEnums::LightParam in_param, float in_value) {
	Light *light = light_owner.get_or_null(in_light);
	RETURN_IF_NULL(light);
	RETURN_IF_BAD_INDEX(in_param, RenderingSystemEnums::LIGHT_PARAM_MAX);

	if (light->param[in_param] == in_value) {
		return;
	}

	switch (in_param) {
		case RenderingSystemEnums::LIGHT_PARAM_RANGE:
		case RenderingSystemEnums::LIGHT_PARAM_SPOT_ANGLE:
		case RenderingSystemEnums::LIGHT_PARAM_SHADOW_MAX_DISTANCE:
		case RenderingSystemEnums::LIGHT_PARAM_SHADOW_SPLIT_1_OFFSET:
		case RenderingSystemEnums::LIGHT_PARAM_SHADOW_SPLIT_2_OFFSET:
		case RenderingSystemEnums::LIGHT_PARAM_SHADOW_SPLIT_3_OFFSET:
		case RenderingSystemEnums::LIGHT_PARAM_SHADOW_NORMAL_BIAS:
		case RenderingSystemEnums::LIGHT_PARAM_SHADOW_PANCAKE_SIZE:
		case RenderingSystemEnums::LIGHT_PARAM_SHADOW_BIAS: {
			light->version++;
			light->dependency.changed_notify(Dependency::DEPENDENCY_CHANGED_LIGHT);
		} break;
		case RenderingSystemEnums::LIGHT_PARAM_SIZE: {
			if ((light->param[in_param] > CMP_EPSILON) != (in_value > CMP_EPSILON)) {
				//changing from no size to size and the opposite
				light->dependency.changed_notify(Dependency::DEPENDENCY_CHANGED_LIGHT_SOFT_SHADOW_AND_PROJECTOR);
			}
		} break;
		default: {
		}
	}

	light->param[in_param] = in_value;
}

void LightStorage::light_set_shadow(RID in_light, bool in_enabled) {
	Light *light = light_owner.get_or_null(in_light);
	RETURN_IF_NULL(light);
	light->shadow = in_enabled;

	light->version++;
	light->dependency.changed_notify(Dependency::DEPENDENCY_CHANGED_LIGHT);
}

void LightStorage::light_set_projector(RID in_light, RID in_texture) {
	TextureStorage *texture_storage = TextureStorage::get_singleton();
	Light *light = light_owner.get_or_null(in_light);
	RETURN_IF_NULL(light);

	if (light->projector == in_texture) {
		return;
	}

	RETURN_IF(in_texture.is_valid() && !texture_storage->owns_texture(in_texture));

	if (light->type != RenderingSystemEnums::LIGHT_DIRECTIONAL && light->projector.is_valid()) {
		texture_storage->texture_remove_from_decal_atlas(light->projector, light->type == RenderingSystemEnums::LIGHT_OMNI);
	}

	light->projector = in_texture;

	if (light->type != RenderingSystemEnums::LIGHT_DIRECTIONAL) {
		if (light->projector.is_valid()) {
			texture_storage->texture_add_to_decal_atlas(light->projector, light->type == RenderingSystemEnums::LIGHT_OMNI);
		}
		light->dependency.changed_notify(Dependency::DEPENDENCY_CHANGED_LIGHT_SOFT_SHADOW_AND_PROJECTOR);
	}
}

void LightStorage::light_set_negative(RID in_light, bool in_enable) {
	Light *light = light_owner.get_or_null(in_light);
	RETURN_IF_NULL(light);

	light->negative = in_enable;
}

void LightStorage::light_set_cull_mask(RID in_light, uint32_t in_mask_arg) {
	Light *light = light_owner.get_or_null(in_light);
	RETURN_IF_NULL(light);

	light->cull_mask = in_mask_arg;

	light->version++;
	light->dependency.changed_notify(Dependency::DEPENDENCY_CHANGED_CULL_MASK);
}

void LightStorage::light_set_distance_fade(RID in_light, bool in_enabled, float in_begin, float in_shadow, float in_length_arg) {
	Light *light = light_owner.get_or_null(in_light);
	RETURN_IF_NULL(light);

	light->distance_fade = in_enabled;
	light->distance_fade_begin = in_begin;
	light->distance_fade_shadow = in_shadow;
	light->distance_fade_length = in_length_arg;
}

void LightStorage::light_set_reverse_cull_face_mode(RID in_light, bool in_enabled) {
	Light *light = light_owner.get_or_null(in_light);
	RETURN_IF_NULL(light);

	light->reverse_cull = in_enabled;

	light->version++;
	light->dependency.changed_notify(Dependency::DEPENDENCY_CHANGED_LIGHT);
}

void LightStorage::light_set_shadow_caster_mask(RID in_light, uint32_t in_caster_mask) {
	Light *light = light_owner.get_or_null(in_light);
	RETURN_IF_NULL(light);

	light->shadow_caster_mask = in_caster_mask;

	light->version++;
	light->dependency.changed_notify(Dependency::DEPENDENCY_CHANGED_LIGHT);
}

uint32_t LightStorage::light_get_shadow_caster_mask(RID in_light) const {
	Light *light = light_owner.get_or_null(in_light);
	RETURN_VALUE_IF_NULL(light, 0);

	return light->shadow_caster_mask;
}

void LightStorage::light_set_bake_mode(RID in_light, RenderingSystemEnums::LightBakeMode in_bake_mode) {
	Light *light = light_owner.get_or_null(in_light);
	RETURN_IF_NULL(light);

	light->bake_mode = in_bake_mode;

	light->version++;
	light->dependency.changed_notify(Dependency::DEPENDENCY_CHANGED_LIGHT);
}

void LightStorage::light_set_max_sdfgi_cascade(RID in_light, uint32_t in_cascade) {
	Light *light = light_owner.get_or_null(in_light);
	RETURN_IF_NULL(light);

	light->max_sdfgi_cascade = in_cascade;

	light->version++;
	light->dependency.changed_notify(Dependency::DEPENDENCY_CHANGED_LIGHT);
}

void LightStorage::light_set_allow_contact_shadows(RID in_light, bool in_enable) {
	Light *light = light_owner.get_or_null(in_light);
	RETURN_IF_NULL(light);

	light->allow_contact_shadows = in_enable;
}

bool LightStorage::light_get_allow_contact_shadows(RID in_light) const {
	const Light *light = light_owner.get_or_null(in_light);
	RETURN_VALUE_IF_NULL(light, true);

	return light->allow_contact_shadows;
}

void LightStorage::light_omni_set_shadow_mode(RID in_light, RenderingSystemEnums::LightOmniShadowMode in_mode) {
	Light *light = light_owner.get_or_null(in_light);
	RETURN_IF_NULL(light);

	light->omni_shadow_mode = in_mode;

	light->version++;
	light->dependency.changed_notify(Dependency::DEPENDENCY_CHANGED_LIGHT);

	if (in_mode == RenderingSystemEnums::LIGHT_OMNI_SHADOW_DUAL_PARABOLOID) {
		shadow_dual_paraboloid_used = true;
	} else if (in_mode == RenderingSystemEnums::LIGHT_OMNI_SHADOW_CUBE) {
		shadow_cubemaps_used = true;
	}
}

RenderingSystemEnums::LightOmniShadowMode LightStorage::light_omni_get_shadow_mode(RID in_light) {
	const Light *light = light_owner.get_or_null(in_light);
	RETURN_VALUE_IF_NULL(light, RenderingSystemEnums::LIGHT_OMNI_SHADOW_CUBE);

	return light->omni_shadow_mode;
}

void LightStorage::light_directional_set_shadow_mode(RID in_light, RenderingSystemEnums::LightDirectionalShadowMode in_mode) {
	Light *light = light_owner.get_or_null(in_light);
	RETURN_IF_NULL(light);

	light->directional_shadow_mode = in_mode;
	light->version++;
	light->dependency.changed_notify(Dependency::DEPENDENCY_CHANGED_LIGHT);
}

void LightStorage::light_directional_set_blend_splits(RID in_light, bool in_enable) {
	Light *light = light_owner.get_or_null(in_light);
	RETURN_IF_NULL(light);

	light->directional_blend_splits = in_enable;
	light->version++;
	light->dependency.changed_notify(Dependency::DEPENDENCY_CHANGED_LIGHT);
}

bool LightStorage::light_directional_get_blend_splits(RID in_light) const {
	const Light *light = light_owner.get_or_null(in_light);
	RETURN_VALUE_IF_NULL(light, false);

	return light->directional_blend_splits;
}

void LightStorage::light_directional_set_sky_mode(RID in_light, RenderingSystemEnums::LightDirectionalSkyMode in_mode) {
	Light *light = light_owner.get_or_null(in_light);
	RETURN_IF_NULL(light);

	light->directional_sky_mode = in_mode;
}

RenderingSystemEnums::LightDirectionalSkyMode LightStorage::light_directional_get_sky_mode(RID in_light) const {
	const Light *light = light_owner.get_or_null(in_light);
	RETURN_VALUE_IF_NULL(light, RenderingSystemEnums::LIGHT_DIRECTIONAL_SKY_MODE_LIGHT_AND_SKY);

	return light->directional_sky_mode;
}

RenderingSystemEnums::LightDirectionalShadowMode LightStorage::light_directional_get_shadow_mode(RID in_light) {
	const Light *light = light_owner.get_or_null(in_light);
	RETURN_VALUE_IF_NULL(light, RenderingSystemEnums::LIGHT_DIRECTIONAL_SHADOW_ORTHOGONAL);

	return light->directional_shadow_mode;
}

void LightStorage::light_area_set_size(RID in_light, const Vector2 &in_size_arg) {
	Light *light = light_owner.get_or_null(in_light);
	light->area_size = in_size_arg.maxf(0.0f);
	// The range in which objects are illuminated change, so the z-range of the shadow map needs to adjust accordingly.
	light->version++;
	light->dependency.changed_notify(Dependency::DEPENDENCY_CHANGED_LIGHT);
}
Vector2 LightStorage::light_area_get_size(RID in_light) const {
	const Light *light = light_owner.get_or_null(in_light);
	return light->area_size;
}

void LightStorage::light_area_set_normalize_energy(RID in_light, bool in_enabled) {
	Light *light = light_owner.get_or_null(in_light);
	light->area_normalize_energy = in_enabled;
}
bool LightStorage::light_area_get_normalize_energy(RID in_light) const {
	const Light *light = light_owner.get_or_null(in_light);
	return light->area_normalize_energy;
}

void LightStorage::light_area_set_texture(RID in_light, RID in_texture) {
	TextureStorage *texture_storage = TextureStorage::get_singleton();
	Light *light = light_owner.get_or_null(in_light);
	RETURN_IF_NULL(light);

	if (light->area_texture == in_texture) {
		return;
	}

	RETURN_IF(in_texture.is_valid() && !texture_storage->owns_texture(in_texture));

	if (light->area_texture.is_valid()) {
		texture_storage->texture_remove_from_area_light_atlas(light->area_texture);
	}

	light->area_texture = in_texture;

	if (light->area_texture.is_valid()) {
		texture_storage->texture_add_to_area_light_atlas(light->area_texture);
	}
	light->dependency.changed_notify(Dependency::DEPENDENCY_CHANGED_LIGHT_SOFT_SHADOW_AND_PROJECTOR);
}

RID LightStorage::light_area_get_texture(RID in_light) const {
	const Light *light = light_owner.get_or_null(in_light);
	return light->area_texture;
}

uint32_t LightStorage::light_get_max_sdfgi_cascade(RID in_light) {
	const Light *light = light_owner.get_or_null(in_light);
	RETURN_VALUE_IF_NULL(light, 0);

	return light->max_sdfgi_cascade;
}

RenderingSystemEnums::LightBakeMode LightStorage::light_get_bake_mode(RID in_light) {
	const Light *light = light_owner.get_or_null(in_light);
	RETURN_VALUE_IF_NULL(light, RenderingSystemEnums::LIGHT_BAKE_DISABLED);

	return light->bake_mode;
}

uint64_t LightStorage::light_get_version(RID in_light) const {
	const Light *light = light_owner.get_or_null(in_light);
	RETURN_VALUE_IF_NULL(light, 0);

	return light->version;
}

uint32_t LightStorage::light_get_cull_mask(RID in_light) const {
	const Light *light = light_owner.get_or_null(in_light);
	RETURN_VALUE_IF_NULL(light, 0);

	return light->cull_mask;
}

AABB LightStorage::light_get_aabb(RID in_light) const {
	const Light *light = light_owner.get_or_null(in_light);
	RETURN_VALUE_IF_NULL(light, AABB());

	switch (light->type) {
		case RenderingSystemEnums::LIGHT_SPOT: {
			float len = light->param[RenderingSystemEnums::LIGHT_PARAM_RANGE];
			float angle = Math::deg_to_rad(light->param[RenderingSystemEnums::LIGHT_PARAM_SPOT_ANGLE]);

			if (angle > Math::PI * 0.5) {
				// Light casts backwards as well.
				return AABB(Vector3(-1, -1, -1) * len, Vector3(2, 2, 2) * len);
			}

			float size = Math::sin(angle) * len;
			return AABB(Vector3(-size, -size, -len), Vector3(size * 2, size * 2, len));
		};
		case RenderingSystemEnums::LIGHT_OMNI: {
			float r = light->param[RenderingSystemEnums::LIGHT_PARAM_RANGE];
			return AABB(-Vector3(r, r, r), Vector3(r, r, r) * 2);
		};
		case RenderingSystemEnums::LIGHT_AREA: {
			float len = light->param[RenderingSystemEnums::LIGHT_PARAM_RANGE];
			float width = light->area_size.x / 2.0 + len;
			float height = light->area_size.y / 2.0 + len;
			return AABB(-Vector3(width, height, 0), Vector3(width * 2, height * 2, -len));
		};
		case RenderingSystemEnums::LIGHT_DIRECTIONAL: {
			return AABB();
		};
	}

	RETURN_VALUE_AFTER_ERROR(AABB());
}

Dependency *LightStorage::light_get_dependency(RID in_light) const {
	Light *light = light_owner.get_or_null(in_light);
	RETURN_VALUE_IF_NULL(light, nullptr);

	return &light->dependency;
}

/* LIGHT INSTANCE API */

RID LightStorage::light_instance_create(RID in_light) {
	RID li = light_instance_owner.make_rid(LightInstance());

	LightInstance *light_instance = light_instance_owner.get_or_null(li);

	light_instance->self = li;
	light_instance->light = in_light;
	light_instance->light_type = light_get_type(in_light);
	if (light_instance->light_type != RenderingSystemEnums::LIGHT_DIRECTIONAL) {
		ForwardIDType forward_id_type = _light_type_to_forward_id_type(light_instance->light_type);
		light_instance->forward_id = ForwardIDStorage::get_singleton()->allocate_forward_id(forward_id_type);
	}

	return li;
}

void LightStorage::light_instance_free(RID in_light) {
	LightInstance *light_instance = light_instance_owner.get_or_null(in_light);

	//remove from shadow atlases..
	for (const RID &E : light_instance->shadow_atlases) {
		ShadowAtlas *shadow_atlas = shadow_atlas_owner.get_or_null(E);
		CONTINUE_IF(!shadow_atlas->shadow_owners.has(in_light));
		uint32_t key = shadow_atlas->shadow_owners[in_light];
		uint32_t q = (key >> QUADRANT_SHIFT) & 0x3;
		uint32_t s = key & SHADOW_INDEX_MASK;

		shadow_atlas->quadrants[q].shadows.write[s].owner = RID();

		if (key & OMNI_LIGHT_FLAG) {
			// Omni lights use two atlas spots, make sure to clear the other as well
			shadow_atlas->quadrants[q].shadows.write[s + 1].owner = RID();
		}

		shadow_atlas->shadow_owners.erase(in_light);
	}

	if (light_instance->light_type != RenderingSystemEnums::LIGHT_DIRECTIONAL) {
		ForwardIDType forward_id_type = _light_type_to_forward_id_type(light_instance->light_type);
		ForwardIDStorage::get_singleton()->free_forward_id(forward_id_type, light_instance->forward_id);
	}
	light_instance_owner.free(in_light);
}

void LightStorage::light_instance_set_transform(RID in_light_instance, const Transform3D &in_transform) {
	LightInstance *light_instance = light_instance_owner.get_or_null(in_light_instance);
	RETURN_IF_NULL(light_instance);

	light_instance->transform = in_transform;
}

void LightStorage::light_instance_set_aabb(RID in_light_instance, const AABB &in_aabb_arg) {
	LightInstance *light_instance = light_instance_owner.get_or_null(in_light_instance);
	RETURN_IF_NULL(light_instance);

	light_instance->aabb = in_aabb_arg;
}

void LightStorage::light_instance_set_shadow_transform(RID in_light_instance, const Projection &in_projection, const Transform3D &in_transform, float in_far, float in_split, int in_pass, float in_shadow_texel_size, float in_bias_scale, float in_range_begin, const Vector2 &in_uv_scale) {
	LightInstance *light_instance = light_instance_owner.get_or_null(in_light_instance);
	RETURN_IF_NULL(light_instance);

	RETURN_IF_BAD_INDEX(in_pass, 6);

	light_instance->shadow_transform[in_pass].camera = in_projection;
	light_instance->shadow_transform[in_pass].transform = in_transform;
	light_instance->shadow_transform[in_pass].farplane = in_far;
	light_instance->shadow_transform[in_pass].split = in_split;
	light_instance->shadow_transform[in_pass].bias_scale = in_bias_scale;
	light_instance->shadow_transform[in_pass].range_begin = in_range_begin;
	light_instance->shadow_transform[in_pass].shadow_texel_size = in_shadow_texel_size;
	light_instance->shadow_transform[in_pass].uv_scale = in_uv_scale;
}

void LightStorage::light_instance_mark_visible(RID in_light_instance) {
	LightInstance *light_instance = light_instance_owner.get_or_null(in_light_instance);
	RETURN_IF_NULL(light_instance);

	light_instance->last_scene_pass = RendererSceneRenderRD::get_singleton()->get_scene_pass();
}

/* LIGHT DATA */

void LightStorage::free_light_data() {
	if (directional_light_buffer.is_valid()) {
		RenderingDevice::get_singleton()->free_rid(directional_light_buffer);
		directional_light_buffer = RID();
	}

	if (omni_light_buffer.is_valid()) {
		RenderingDevice::get_singleton()->free_rid(omni_light_buffer);
		omni_light_buffer = RID();
	}

	if (spot_light_buffer.is_valid()) {
		RenderingDevice::get_singleton()->free_rid(spot_light_buffer);
		spot_light_buffer = RID();
	}

	if (area_light_buffer.is_valid()) {
		RenderingDevice::get_singleton()->free_rid(area_light_buffer);
		area_light_buffer = RID();
	}

	if (directional_lights != nullptr) {
		heap_delete_array(directional_lights);
		directional_lights = nullptr;
	}

	if (omni_lights != nullptr) {
		heap_delete_array(omni_lights);
		omni_lights = nullptr;
	}

	if (spot_lights != nullptr) {
		heap_delete_array(spot_lights);
		spot_lights = nullptr;
	}

	if (area_lights != nullptr) {
		heap_delete_array(area_lights);
		area_lights = nullptr;
	}

	if (omni_light_sort != nullptr) {
		heap_delete_array(omni_light_sort);
		omni_light_sort = nullptr;
	}

	if (spot_light_sort != nullptr) {
		heap_delete_array(spot_light_sort);
		spot_light_sort = nullptr;
	}

	if (area_light_sort != nullptr) {
		heap_delete_array(area_light_sort);
		area_light_sort = nullptr;
	}
}

void LightStorage::set_max_lights(const uint32_t in_max_lights) {
	max_lights = in_max_lights;

	uint32_t light_buffer_size = max_lights * sizeof(LightData);
	omni_lights = heap_new_array(LightData, max_lights);
	omni_light_buffer = RenderingDevice::get_singleton()->storage_buffer_create(light_buffer_size);
	omni_light_sort = heap_new_array(LightInstanceDepthSort, max_lights);
	spot_lights = heap_new_array(LightData, max_lights);
	spot_light_buffer = RenderingDevice::get_singleton()->storage_buffer_create(light_buffer_size);
	spot_light_sort = heap_new_array(LightInstanceDepthSort, max_lights);
	//defines += "\n#define MAX_LIGHT_DATA_STRUCTS " + itos(max_lights) + "\n";

	area_lights = heap_new_array(LightData, max_lights);
	area_light_buffer = RenderingDevice::get_singleton()->storage_buffer_create(light_buffer_size);
	area_light_sort = heap_new_array(LightInstanceDepthSort, max_lights);

	max_directional_lights = RendererSceneRender::MAX_DIRECTIONAL_LIGHTS;
	uint32_t directional_light_buffer_size = max_directional_lights * sizeof(DirectionalLightData);
	directional_lights = heap_new_array(DirectionalLightData, max_directional_lights);
	directional_light_buffer = RenderingDevice::get_singleton()->uniform_buffer_create(directional_light_buffer_size);
}

void LightStorage::update_light_buffers(RenderDataRD *in_render_data, const PagedArray<RID> &in_lights, const Transform3D &in_camera_transform, RID in_shadow_atlas, bool in_using_shadows, uint32_t &out_directional_light_count, uint32_t &out_positional_light_count, bool &out_directional_light_soft_shadows) {
	ForwardIDStorage *forward_id_storage = ForwardIDStorage::get_singleton();
	RendererRD::TextureStorage *texture_storage = RendererRD::TextureStorage::get_singleton();

	Transform3D inverse_transform = in_camera_transform.affine_inverse();

	out_directional_light_count = 0;
	out_positional_light_count = 0;

	omni_light_count = 0;
	spot_light_count = 0;
	area_light_count = 0;
	uint32_t directional_contact_shadows_count = 0;

	out_directional_light_soft_shadows = false;

	for (int i = 0; i < (int)in_lights.size(); i++) {
		LightInstance *light_instance = light_instance_owner.get_or_null(in_lights[i]);
		if (!light_instance) {
			continue;
		}
		Light *light = light_owner.get_or_null(light_instance->light);

		CONTINUE_IF(light == nullptr);

		switch (light->type) {
			case RenderingSystemEnums::LIGHT_DIRECTIONAL: {
				if (out_directional_light_count >= max_directional_lights || light->directional_sky_mode == RenderingSystemEnums::LIGHT_DIRECTIONAL_SKY_MODE_SKY_ONLY) {
					continue;
				}

				DirectionalLightData &light_data = directional_lights[out_directional_light_count];

				Transform3D light_transform = light_instance->transform;

				Vector3 direction = inverse_transform.basis.xform(light_transform.basis.xform(Vector3(0, 0, 1))).normalized();

				light_data.direction[0] = direction.x;
				light_data.direction[1] = direction.y;
				light_data.direction[2] = direction.z;

				float sign = light->negative ? -1 : 1;

				light_data.energy = sign * light->param[RenderingSystemEnums::LIGHT_PARAM_ENERGY];

				if (RendererSceneRenderRD::get_singleton()->is_using_physical_light_units()) {
					light_data.energy *= light->param[RenderingSystemEnums::LIGHT_PARAM_INTENSITY];
				} else {
					light_data.energy *= Math::PI;
				}

				if (in_render_data->camera_attributes.is_valid()) {
					light_data.energy *= RSG::camera_attributes->camera_attributes_get_exposure_normalization_factor(in_render_data->camera_attributes);
				}

				Color linear_col = light->color.srgb_to_linear();
				light_data.color[0] = linear_col.r;
				light_data.color[1] = linear_col.g;
				light_data.color[2] = linear_col.b;

				light_data.specular = light->param[RenderingSystemEnums::LIGHT_PARAM_SPECULAR];
				light_data.volumetric_fog_energy = light->param[RenderingSystemEnums::LIGHT_PARAM_VOLUMETRIC_FOG_ENERGY];
				light_data.mask = light->cull_mask;

				float size = light->param[RenderingSystemEnums::LIGHT_PARAM_SIZE];

				light_data.size = 1.0 - Math::cos(Math::deg_to_rad(size)); //angle to cosine offset

				light_data.shadow_opacity = (in_using_shadows && light->shadow)
						? light->param[RenderingSystemEnums::LIGHT_PARAM_SHADOW_OPACITY]
						: 0.0;
				light_data.sscs_index = (light->shadow && light->allow_contact_shadows)
						? directional_contact_shadows_count++
						: 0xffffffff;

				float angular_diameter = light->param[RenderingSystemEnums::LIGHT_PARAM_SIZE];
				if (angular_diameter > 0.0) {
					// I know tan(0) is 0, but let's not risk it with numerical precision.
					// technically this will keep expanding until reaching the sun, but all we care
					// is expand until we reach the radius of the near plane (there can't be more occluders than that)
					angular_diameter = Math::tan(Math::deg_to_rad(angular_diameter));
					if (light->shadow && light->param[RenderingSystemEnums::LIGHT_PARAM_SHADOW_BLUR] > 0.0) {
						// Only enable PCSS-like soft shadows if blurring is enabled.
						// Otherwise, performance would decrease with no visual difference.
						out_directional_light_soft_shadows = true;
					}
				} else {
					angular_diameter = 0.0;
				}

				light_data.bake_mode = light->bake_mode;

				if (light_data.shadow_opacity > 0.001) {
					RenderingSystemEnums::LightDirectionalShadowMode smode = light->directional_shadow_mode;

					light_data.soft_shadow_scale = light->param[RenderingSystemEnums::LIGHT_PARAM_SHADOW_BLUR];
					light_data.softshadow_angle = angular_diameter;

					if (angular_diameter <= 0.0) {
						light_data.soft_shadow_scale *= RendererSceneRenderRD::get_singleton()->directional_shadow_quality_radius_get(); // Only use quality radius for PCF
					}

					int limit = smode == RenderingSystemEnums::LIGHT_DIRECTIONAL_SHADOW_ORTHOGONAL ? 0 : (smode == RenderingSystemEnums::LIGHT_DIRECTIONAL_SHADOW_PARALLEL_2_SPLITS ? 1 : 3);
					light_data.blend_splits = (smode != RenderingSystemEnums::LIGHT_DIRECTIONAL_SHADOW_ORTHOGONAL) && light->directional_blend_splits;
					for (int j = 0; j < 4; j++) {
						Rect2 atlas_rect = light_instance->shadow_transform[j].atlas_rect;
						Projection correction;
						correction.set_depth_correction(false, true, false);
						Projection matrix = correction * light_instance->shadow_transform[j].camera;
						float split = j <= limit ? light_instance->shadow_transform[j].split : 0;

						Projection bias;
						bias.set_light_bias();
						Projection rectm;
						rectm.set_light_atlas_rect(atlas_rect);

						Transform3D modelview = (inverse_transform * light_instance->shadow_transform[j].transform).inverse();

						Projection shadow_mtx = rectm * bias * matrix * modelview;
						light_data.shadow_split_offsets[j] = split;
						const float bias_scale = light_instance->shadow_transform[j].bias_scale * MAX(light_data.soft_shadow_scale, 1.0f);
						light_data.shadow_bias[j] = light->param[RenderingSystemEnums::LIGHT_PARAM_SHADOW_BIAS] / 100.0 * bias_scale;
						light_data.shadow_normal_bias[j] = light->param[RenderingSystemEnums::LIGHT_PARAM_SHADOW_NORMAL_BIAS] * light_instance->shadow_transform[j].shadow_texel_size;
						light_data.shadow_transmittance_bias[j] = light->param[RenderingSystemEnums::LIGHT_PARAM_TRANSMITTANCE_BIAS] / 100.0 * bias_scale;
						light_data.shadow_z_range[j] = light_instance->shadow_transform[j].farplane;
						light_data.shadow_range_begin[j] = light_instance->shadow_transform[j].range_begin;
						RendererRD::MaterialStorage::store_camera(shadow_mtx, light_data.shadow_matrices[j]);

						Vector2 uv_scale = light_instance->shadow_transform[j].uv_scale;
						uv_scale *= atlas_rect.size; //adapt to atlas size
						switch (j) {
							case 0: {
								light_data.uv_scale1[0] = uv_scale.x;
								light_data.uv_scale1[1] = uv_scale.y;
							} break;
							case 1: {
								light_data.uv_scale2[0] = uv_scale.x;
								light_data.uv_scale2[1] = uv_scale.y;
							} break;
							case 2: {
								light_data.uv_scale3[0] = uv_scale.x;
								light_data.uv_scale3[1] = uv_scale.y;
							} break;
							case 3: {
								light_data.uv_scale4[0] = uv_scale.x;
								light_data.uv_scale4[1] = uv_scale.y;
							} break;
						}
					}

					float fade_start = light->param[RenderingSystemEnums::LIGHT_PARAM_SHADOW_FADE_START];
					light_data.fade_from = -light_data.shadow_split_offsets[limit] * MIN(fade_start, 0.999); //using 1.0 would break smoothstep
					light_data.fade_to = -light_data.shadow_split_offsets[limit];
				}

				out_directional_light_count++;
			} break;
			case RenderingSystemEnums::LIGHT_OMNI: {
				if (omni_light_count >= max_lights) {
					continue;
				}

				Transform3D light_transform = light_instance->transform;
				const real_t distance = in_camera_transform.origin.distance_to(light_transform.origin);

				if (light->distance_fade) {
					const float fade_begin = light->distance_fade_begin;
					const float fade_length = light->distance_fade_length;

					if (distance > fade_begin) {
						if (distance > fade_begin + fade_length) {
							// Out of range, don't draw this light to improve performance.
							continue;
						}
					}
				}

				omni_light_sort[omni_light_count].light_instance = light_instance;
				omni_light_sort[omni_light_count].light = light;
				omni_light_sort[omni_light_count].depth = distance;
				omni_light_count++;
			} break;
			case RenderingSystemEnums::LIGHT_SPOT: {
				if (spot_light_count >= max_lights) {
					continue;
				}

				Transform3D light_transform = light_instance->transform;
				const real_t distance = in_camera_transform.origin.distance_to(light_transform.origin);

				if (light->distance_fade) {
					const float fade_begin = light->distance_fade_begin;
					const float fade_length = light->distance_fade_length;

					if (distance > fade_begin) {
						if (distance > fade_begin + fade_length) {
							// Out of range, don't draw this light to improve performance.
							continue;
						}
					}
				}

				spot_light_sort[spot_light_count].light_instance = light_instance;
				spot_light_sort[spot_light_count].light = light;
				spot_light_sort[spot_light_count].depth = distance;
				spot_light_count++;
			} break;
			case RenderingSystemEnums::LIGHT_AREA: {
				if (area_light_count >= max_lights) {
					continue;
				}

				Transform3D light_transform = light_instance->transform;
				const real_t distance = in_camera_transform.origin.distance_to(light_transform.origin);

				if (light->distance_fade) {
					const float fade_begin = light->distance_fade_begin;
					const float fade_length = light->distance_fade_length;

					if (distance > fade_begin) {
						if (distance > fade_begin + fade_length) {
							// Out of range, don't draw this light, to improve performance.
							continue;
						}
					}
				}

				area_light_sort[area_light_count].light_instance = light_instance;
				area_light_sort[area_light_count].light = light;
				area_light_sort[area_light_count].depth = distance;
				area_light_count++;
			}
		}

		light_instance->last_pass = RSG::rasterizer->get_frame_number();
	}

	if (omni_light_count) {
		SortArray<LightInstanceDepthSort> sorter;
		sorter.sort(omni_light_sort, omni_light_count);
	}

	if (spot_light_count) {
		SortArray<LightInstanceDepthSort> sorter;
		sorter.sort(spot_light_sort, spot_light_count);
	}

	if (area_light_count) {
		SortArray<LightInstanceDepthSort> sorter;
		sorter.sort(area_light_sort, area_light_count);
	}

	bool using_forward_ids = forward_id_storage->uses_forward_ids();

	for (uint32_t i = 0; i < (omni_light_count + spot_light_count + area_light_count); i++) {
		uint32_t index;
		LightData *light_data_ptr;
		RenderingSystemEnums::LightType type;
		LightInstance *light_instance;
		Light *light;
		real_t distance;

		if (i >= omni_light_count + spot_light_count) {
			index = i - (omni_light_count + spot_light_count);
			light_data_ptr = &area_lights[index];
			type = RenderingSystemEnums::LIGHT_AREA;
			light_instance = area_light_sort[index].light_instance;
			light = area_light_sort[index].light;
			distance = area_light_sort[index].depth;
		} else if (i >= omni_light_count) {
			index = i - (omni_light_count);
			light_data_ptr = &spot_lights[index];
			type = RenderingSystemEnums::LIGHT_SPOT;
			light_instance = spot_light_sort[index].light_instance;
			light = spot_light_sort[index].light;
			distance = spot_light_sort[index].depth;
		} else {
			index = i;
			light_data_ptr = &omni_lights[index];
			type = RenderingSystemEnums::LIGHT_OMNI;
			light_instance = omni_light_sort[index].light_instance;
			light = omni_light_sort[index].light;
			distance = omni_light_sort[index].depth;
		}

		if (using_forward_ids) {
			ForwardIDType forward_id_type = _light_type_to_forward_id_type(light_instance->light_type);
			forward_id_storage->map_forward_id(forward_id_type, light_instance->forward_id, index, light_instance->last_pass);
		}

		LightData &light_data = *light_data_ptr;
		Transform3D light_transform = light_instance->transform;

		float sign = light->negative ? -1 : 1;
		Color linear_col = light->color.srgb_to_linear();

		light_data.attenuation = light->param[RenderingSystemEnums::LIGHT_PARAM_ATTENUATION];

		// Reuse fade begin, fade length and distance for shadow LOD determination later.
		float fade_begin = 0.0;
		float fade_shadow = 0.0;
		float fade_length = 0.0;

		float fade = 1.0;
		float shadow_opacity_fade = 1.0;
		if (light->distance_fade) {
			fade_begin = light->distance_fade_begin;
			fade_shadow = light->distance_fade_shadow;
			fade_length = light->distance_fade_length;

			// Use `smoothstep()` to make opacity changes more gradual and less noticeable to the player.
			if (distance > fade_begin) {
				fade = Math::smoothstep(0.0f, 1.0f, 1.0f - float(distance - fade_begin) / fade_length);
			}

			if (distance > fade_shadow) {
				shadow_opacity_fade = Math::smoothstep(0.0f, 1.0f, 1.0f - float(distance - fade_shadow) / fade_length);
			}
		}

		float energy = sign * light->param[RenderingSystemEnums::LIGHT_PARAM_ENERGY] * fade;

		if (RendererSceneRenderRD::get_singleton()->is_using_physical_light_units()) {
			energy *= light->param[RenderingSystemEnums::LIGHT_PARAM_INTENSITY];

			// Convert from Luminous Power to Luminous Intensity
			if (type == RenderingSystemEnums::LIGHT_OMNI) {
				energy *= 1.0 / (Math::PI * 4.0);
			} else if (type == RenderingSystemEnums::LIGHT_AREA) {
				energy *= 1.0 / (Math::PI * 2.0);
			} else {
				// Spot Lights are not physically accurate, Luminous Intensity should change in relation to the cone angle.
				// We make this assumption to keep them easy to control.
				energy *= 1.0 / Math::PI;
			}
		} else {
			energy *= Math::PI;
		}

		if (in_render_data->camera_attributes.is_valid()) {
			energy *= RSG::camera_attributes->camera_attributes_get_exposure_normalization_factor(in_render_data->camera_attributes);
		}

		light_data.color[0] = linear_col.r * energy;
		light_data.color[1] = linear_col.g * energy;
		light_data.color[2] = linear_col.b * energy;
		light_data.specular_amount = light->param[RenderingSystemEnums::LIGHT_PARAM_SPECULAR] * 2.0;
		light_data.volumetric_fog_energy = light->param[RenderingSystemEnums::LIGHT_PARAM_VOLUMETRIC_FOG_ENERGY];
		light_data.bake_mode = light->bake_mode;

		float radius = MAX(0.001, light->param[RenderingSystemEnums::LIGHT_PARAM_RANGE]);
		light_data.inv_radius = 1.0 / radius;
		Vector2 area_size = light->area_size;
		Vector3 pos = inverse_transform.xform(light_transform.origin);
		light_data.position[0] = pos.x;
		light_data.position[1] = pos.y;
		light_data.position[2] = pos.z;

		Vector3 direction = inverse_transform.basis.xform(light_transform.basis.xform(Vector3(0, 0, -1))).normalized();

		light_data.direction[0] = direction.x;
		light_data.direction[1] = direction.y;
		light_data.direction[2] = direction.z;

		float size = light->param[RenderingSystemEnums::LIGHT_PARAM_SIZE];

		light_data.size = size;

		light_data.inv_spot_attenuation = 1.0f / light->param[RenderingSystemEnums::LIGHT_PARAM_SPOT_ATTENUATION];
		float spot_angle = light->param[RenderingSystemEnums::LIGHT_PARAM_SPOT_ANGLE];
		light_data.cos_spot_angle = Math::cos(Math::deg_to_rad(spot_angle));
		if (type == RenderingSystemEnums::LIGHT_AREA) {
			Vector3 area_vec_a = inverse_transform.basis.xform(light_transform.basis.xform(Vector3(1, 0, 0))).normalized() * area_size.x;
			Vector3 area_vec_b = inverse_transform.basis.xform(light_transform.basis.xform(Vector3(0, 1, 0))).normalized() * area_size.y;

			light_data.area_width[0] = area_vec_a.x;
			light_data.area_width[1] = area_vec_a.y;
			light_data.area_width[2] = area_vec_a.z;

			light_data.area_height[0] = area_vec_b.x;
			light_data.area_height[1] = area_vec_b.y;
			light_data.area_height[2] = area_vec_b.z;
			light_data.inv_spot_attenuation = 1.0 / (radius + area_size.length() / 2.0); // center range

			if (light->area_normalize_energy) {
				// normalization to make larger lights output same amount of light as smaller lights with same energy
				float surface_area = area_size.x * area_size.y;
				light_data.color[0] /= surface_area;
				light_data.color[1] /= surface_area;
				light_data.color[2] /= surface_area;
			}
		}
		light_data.mask = light->cull_mask;

		light_data.atlas_rect[0] = 0;
		light_data.atlas_rect[1] = 0;
		light_data.atlas_rect[2] = 0;
		light_data.atlas_rect[3] = 0;

		RID projector = light->projector;

		if (projector.is_valid() && type != RenderingSystemEnums::LIGHT_AREA) {
			Rect2 rect = texture_storage->decal_atlas_get_texture_rect(projector);

			if (type == RenderingSystemEnums::LIGHT_SPOT) {
				light_data.projector_rect[0] = rect.position.x;
				light_data.projector_rect[1] = rect.position.y + rect.size.height; //flip because shadow is flipped
				light_data.projector_rect[2] = rect.size.width;
				light_data.projector_rect[3] = -rect.size.height;
			} else {
				light_data.projector_rect[0] = rect.position.x;
				light_data.projector_rect[1] = rect.position.y;
				light_data.projector_rect[2] = rect.size.width;
				light_data.projector_rect[3] = rect.size.height * 0.5; //used by dp, so needs to be half
			}
		} else {
			light_data.projector_rect[0] = 0;
			light_data.projector_rect[1] = 0;
			light_data.projector_rect[2] = 0;
			light_data.projector_rect[3] = 0;
		}

		RID area_texture = light->area_texture;
		if (area_texture.is_valid() && type == RenderingSystemEnums::LIGHT_AREA) {
			Rect2 rect = texture_storage->area_light_atlas_get_texture_rect(area_texture);
			light_data.projector_rect[0] = rect.position.x;
			light_data.projector_rect[1] = rect.position.y;
			light_data.projector_rect[2] = rect.size.width;
			light_data.projector_rect[3] = rect.size.height;
			Size2i texture_size = (rect.size * texture_storage->area_light_atlas_get_size()).ceil();
			light_data.cos_spot_angle = MIN(Math::floor(Math::log2(MAX(MIN(texture_size.x, texture_size.y), 1.0f))), texture_storage->area_light_atlas_get_mipmaps()) - 1.0f; // max mipmaps
		}

		const bool needs_shadow =
				in_using_shadows &&
				owns_shadow_atlas(in_shadow_atlas) &&
				shadow_atlas_owns_light_instance(in_shadow_atlas, light_instance->self) &&
				light->shadow;

		bool in_shadow_range = true;
		if (needs_shadow && light->distance_fade) {
			if (distance > light->distance_fade_shadow + light->distance_fade_length) {
				// Out of range, don't draw shadows to improve performance.
				in_shadow_range = false;
			}
		}

		if (needs_shadow && in_shadow_range) {
			// fill in the shadow information

			light_data.shadow_opacity = light->param[RenderingSystemEnums::LIGHT_PARAM_SHADOW_OPACITY] * shadow_opacity_fade;

			float shadow_texel_size = light_instance_get_shadow_texel_size(light_instance->self, in_shadow_atlas);
			light_data.shadow_normal_bias = light->param[RenderingSystemEnums::LIGHT_PARAM_SHADOW_NORMAL_BIAS] * shadow_texel_size * 10.0;

			if (type == RenderingSystemEnums::LIGHT_SPOT) {
				light_data.shadow_bias = light->param[RenderingSystemEnums::LIGHT_PARAM_SHADOW_BIAS] / 100.0;
			} else { //omni or area
				light_data.shadow_bias = light->param[RenderingSystemEnums::LIGHT_PARAM_SHADOW_BIAS];
			}

			light_data.transmittance_bias = light->param[RenderingSystemEnums::LIGHT_PARAM_TRANSMITTANCE_BIAS];

			Vector2i omni_offset;
			Rect2 rect = light_instance_get_shadow_atlas_rect(light_instance->self, in_shadow_atlas, omni_offset);

			light_data.atlas_rect[0] = rect.position.x;
			light_data.atlas_rect[1] = rect.position.y;
			light_data.atlas_rect[2] = rect.size.width;
			light_data.atlas_rect[3] = rect.size.height;

			light_data.soft_shadow_scale = light->param[RenderingSystemEnums::LIGHT_PARAM_SHADOW_BLUR];

			if (type == RenderingSystemEnums::LIGHT_OMNI) {
				Transform3D proj = (inverse_transform * light_transform).inverse();

				RendererRD::MaterialStorage::store_transform(proj, light_data.shadow_matrix);

				if (size > 0.0 && light_data.soft_shadow_scale > 0.0) {
					// Only enable PCSS-like soft shadows if blurring is enabled.
					// Otherwise, performance would decrease with no visual difference.
					light_data.soft_shadow_size = size;
				} else {
					light_data.soft_shadow_size = 0.0;
					light_data.soft_shadow_scale *= RendererSceneRenderRD::get_singleton()->shadows_quality_radius_get(); // Only use quality radius for PCF
				}

				light_data.direction[0] = omni_offset.x * float(rect.size.width);
				light_data.direction[1] = omni_offset.y * float(rect.size.height);
			} else if (type == RenderingSystemEnums::LIGHT_AREA) {
				Transform3D proj = (inverse_transform * light_transform).inverse();

				RendererRD::MaterialStorage::store_transform(proj, light_data.shadow_matrix);

				if (light_data.size > 0.0 && light_data.soft_shadow_scale > 0.0) {
					// Only enable PCSS-like soft shadows if blurring is enabled.
					// Otherwise, performance would decrease with no visual difference.
					light_data.soft_shadow_size = light_data.size;
				} else {
					light_data.soft_shadow_size = 0.0;
					light_data.soft_shadow_scale *= RendererSceneRenderRD::get_singleton()->shadows_quality_radius_get(); // Only use quality radius for PCF
				}
			} else if (type == RenderingSystemEnums::LIGHT_SPOT) {
				Transform3D modelview = (inverse_transform * light_transform).inverse();
				Projection bias;
				bias.set_light_bias();

				Projection correction;
				correction.set_depth_correction(false, true, false);
				Projection cm = correction * light_instance->shadow_transform[0].camera;
				Projection shadow_mtx = bias * cm * modelview;
				RendererRD::MaterialStorage::store_camera(shadow_mtx, light_data.shadow_matrix);

				if (size > 0.0 && light_data.soft_shadow_scale > 0.0) {
					// Only enable PCSS-like soft shadows if blurring is enabled.
					// Otherwise, performance would decrease with no visual difference.
					float half_np = cm.get_z_near() * Math::tan(Math::deg_to_rad(spot_angle));
					light_data.soft_shadow_size = (size * 0.5 / radius) / (half_np / cm.get_z_near()) * rect.size.width;
				} else {
					light_data.soft_shadow_size = 0.0;
					light_data.soft_shadow_scale *= RendererSceneRenderRD::get_singleton()->shadows_quality_radius_get(); // Only use quality radius for PCF
				}
				light_data.shadow_bias *= MAX(light_data.soft_shadow_scale, 1.0f);
			}
		} else {
			light_data.shadow_opacity = 0.0;
		}

		light_instance->cull_mask = light->cull_mask;

		// hook for subclass to do further processing.
		RendererSceneRenderRD::get_singleton()->setup_added_light(type, light_transform, radius, spot_angle, area_size);

		out_positional_light_count++;
	}

	//update without barriers
	if (omni_light_count) {
		RenderingDevice::get_singleton()->buffer_update(omni_light_buffer, 0, sizeof(LightData) * omni_light_count, omni_lights);
	}

	if (spot_light_count) {
		RenderingDevice::get_singleton()->buffer_update(spot_light_buffer, 0, sizeof(LightData) * spot_light_count, spot_lights);
	}

	if (area_light_count) {
		RenderingDevice::get_singleton()->buffer_update(area_light_buffer, 0, sizeof(LightData) * area_light_count, area_lights);
	}

	if (out_directional_light_count) {
		RenderingDevice::get_singleton()->buffer_update(directional_light_buffer, 0, sizeof(DirectionalLightData) * out_directional_light_count, directional_lights);
	}
}

/* REFLECTION PROBE */

RID LightStorage::reflection_probe_allocate() {
	return reflection_probe_owner.allocate_rid();
}

void LightStorage::reflection_probe_initialize(RID in_reflection_probe) {
	reflection_probe_owner.initialize_rid(in_reflection_probe, ReflectionProbe());
}

void LightStorage::reflection_probe_free(RID in_rid) {
	ReflectionProbe *reflection_probe = reflection_probe_owner.get_or_null(in_rid);
	reflection_probe->dependency.deleted_notify(in_rid);
	reflection_probe_owner.free(in_rid);
}

void LightStorage::reflection_probe_set_update_mode(RID in_probe, RenderingSystemEnums::ReflectionProbeUpdateMode in_mode) {
	ReflectionProbe *reflection_probe = reflection_probe_owner.get_or_null(in_probe);
	RETURN_IF_NULL(reflection_probe);

	reflection_probe->update_mode = in_mode;
	reflection_probe->dependency.changed_notify(Dependency::DEPENDENCY_CHANGED_REFLECTION_PROBE);
}

void LightStorage::reflection_probe_set_intensity(RID in_probe, float in_intensity) {
	ReflectionProbe *reflection_probe = reflection_probe_owner.get_or_null(in_probe);
	RETURN_IF_NULL(reflection_probe);

	reflection_probe->intensity = in_intensity;
}

void LightStorage::reflection_probe_set_blend_distance(RID in_probe, float in_blend_distance) {
	ReflectionProbe *reflection_probe = reflection_probe_owner.get_or_null(in_probe);
	RETURN_IF_NULL(reflection_probe);

	reflection_probe->blend_distance = in_blend_distance;
}

void LightStorage::reflection_probe_set_ambient_mode(RID in_probe, RenderingSystemEnums::ReflectionProbeAmbientMode in_mode) {
	ReflectionProbe *reflection_probe = reflection_probe_owner.get_or_null(in_probe);
	RETURN_IF_NULL(reflection_probe);

	reflection_probe->ambient_mode = in_mode;
}

void LightStorage::reflection_probe_set_ambient_color(RID in_probe, const Color &in_color) {
	ReflectionProbe *reflection_probe = reflection_probe_owner.get_or_null(in_probe);
	RETURN_IF_NULL(reflection_probe);

	reflection_probe->ambient_color = in_color;
}

void LightStorage::reflection_probe_set_ambient_energy(RID in_probe, float in_energy) {
	ReflectionProbe *reflection_probe = reflection_probe_owner.get_or_null(in_probe);
	RETURN_IF_NULL(reflection_probe);

	reflection_probe->ambient_color_energy = in_energy;
}

void LightStorage::reflection_probe_set_max_distance(RID in_probe, float in_distance) {
	ReflectionProbe *reflection_probe = reflection_probe_owner.get_or_null(in_probe);
	RETURN_IF_NULL(reflection_probe);

	reflection_probe->max_distance = in_distance;

	reflection_probe->dependency.changed_notify(Dependency::DEPENDENCY_CHANGED_REFLECTION_PROBE);
}

void LightStorage::reflection_probe_set_size(RID in_probe, const Vector3 &in_size_arg) {
	ReflectionProbe *reflection_probe = reflection_probe_owner.get_or_null(in_probe);
	RETURN_IF_NULL(reflection_probe);

	if (reflection_probe->size == in_size_arg) {
		return;
	}
	reflection_probe->size = in_size_arg;
	reflection_probe->dependency.changed_notify(Dependency::DEPENDENCY_CHANGED_REFLECTION_PROBE);
}

void LightStorage::reflection_probe_set_origin_offset(RID in_probe, const Vector3 &in_offset_arg) {
	ReflectionProbe *reflection_probe = reflection_probe_owner.get_or_null(in_probe);
	RETURN_IF_NULL(reflection_probe);

	reflection_probe->origin_offset = in_offset_arg;
	reflection_probe->dependency.changed_notify(Dependency::DEPENDENCY_CHANGED_REFLECTION_PROBE);
}

void LightStorage::reflection_probe_set_as_interior(RID in_probe, bool in_enable) {
	ReflectionProbe *reflection_probe = reflection_probe_owner.get_or_null(in_probe);
	RETURN_IF_NULL(reflection_probe);

	reflection_probe->interior = in_enable;
	reflection_probe->dependency.changed_notify(Dependency::DEPENDENCY_CHANGED_REFLECTION_PROBE);
}

void LightStorage::reflection_probe_set_enable_box_projection(RID in_probe, bool in_enable) {
	ReflectionProbe *reflection_probe = reflection_probe_owner.get_or_null(in_probe);
	RETURN_IF_NULL(reflection_probe);

	reflection_probe->box_projection = in_enable;
}

void LightStorage::reflection_probe_set_enable_shadows(RID in_probe, bool in_enable) {
	ReflectionProbe *reflection_probe = reflection_probe_owner.get_or_null(in_probe);
	RETURN_IF_NULL(reflection_probe);

	reflection_probe->enable_shadows = in_enable;
	reflection_probe->dependency.changed_notify(Dependency::DEPENDENCY_CHANGED_REFLECTION_PROBE);
}

void LightStorage::reflection_probe_set_cull_mask(RID in_probe, uint32_t in_layers) {
	ReflectionProbe *reflection_probe = reflection_probe_owner.get_or_null(in_probe);
	RETURN_IF_NULL(reflection_probe);

	reflection_probe->cull_mask = in_layers;
	reflection_probe->dependency.changed_notify(Dependency::DEPENDENCY_CHANGED_REFLECTION_PROBE);
}

void LightStorage::reflection_probe_set_reflection_mask(RID in_probe, uint32_t in_layers) {
	ReflectionProbe *reflection_probe = reflection_probe_owner.get_or_null(in_probe);
	RETURN_IF_NULL(reflection_probe);

	reflection_probe->reflection_mask = in_layers;
	reflection_probe->dependency.changed_notify(Dependency::DEPENDENCY_CHANGED_REFLECTION_PROBE);
}

void LightStorage::reflection_probe_set_mesh_lod_threshold(RID in_probe, float in_ratio) {
	ReflectionProbe *reflection_probe = reflection_probe_owner.get_or_null(in_probe);
	RETURN_IF_NULL(reflection_probe);

	reflection_probe->mesh_lod_threshold = in_ratio;

	reflection_probe->dependency.changed_notify(Dependency::DEPENDENCY_CHANGED_REFLECTION_PROBE);
}

void LightStorage::reflection_probe_set_baked_exposure(RID in_probe, float in_exposure) {
	ReflectionProbe *reflection_probe = reflection_probe_owner.get_or_null(in_probe);
	RETURN_IF_NULL(reflection_probe);

	reflection_probe->baked_exposure = in_exposure;
}

AABB LightStorage::reflection_probe_get_aabb(RID in_probe) const {
	const ReflectionProbe *reflection_probe = reflection_probe_owner.get_or_null(in_probe);
	RETURN_VALUE_IF_NULL(reflection_probe, AABB());

	AABB aabb;
	aabb.position = -reflection_probe->size / 2;
	aabb.size = reflection_probe->size;

	return aabb;
}

RenderingSystemEnums::ReflectionProbeUpdateMode LightStorage::reflection_probe_get_update_mode(RID in_probe) const {
	const ReflectionProbe *reflection_probe = reflection_probe_owner.get_or_null(in_probe);
	RETURN_VALUE_IF_NULL(reflection_probe, RenderingSystemEnums::REFLECTION_PROBE_UPDATE_ALWAYS);

	return reflection_probe->update_mode;
}

uint32_t LightStorage::reflection_probe_get_cull_mask(RID in_probe) const {
	const ReflectionProbe *reflection_probe = reflection_probe_owner.get_or_null(in_probe);
	RETURN_VALUE_IF_NULL(reflection_probe, 0);

	return reflection_probe->cull_mask;
}

uint32_t LightStorage::reflection_probe_get_reflection_mask(RID in_probe) const {
	const ReflectionProbe *reflection_probe = reflection_probe_owner.get_or_null(in_probe);
	RETURN_VALUE_IF_NULL(reflection_probe, 0);

	return reflection_probe->reflection_mask;
}

Vector3 LightStorage::reflection_probe_get_size(RID in_probe) const {
	const ReflectionProbe *reflection_probe = reflection_probe_owner.get_or_null(in_probe);
	RETURN_VALUE_IF_NULL(reflection_probe, Vector3());

	return reflection_probe->size;
}

Vector3 LightStorage::reflection_probe_get_origin_offset(RID in_probe) const {
	const ReflectionProbe *reflection_probe = reflection_probe_owner.get_or_null(in_probe);
	RETURN_VALUE_IF_NULL(reflection_probe, Vector3());

	return reflection_probe->origin_offset;
}

bool LightStorage::reflection_probe_renders_shadows(RID in_probe) const {
	const ReflectionProbe *reflection_probe = reflection_probe_owner.get_or_null(in_probe);
	RETURN_VALUE_IF_NULL(reflection_probe, false);

	return reflection_probe->enable_shadows;
}

float LightStorage::reflection_probe_get_origin_max_distance(RID in_probe) const {
	const ReflectionProbe *reflection_probe = reflection_probe_owner.get_or_null(in_probe);
	RETURN_VALUE_IF_NULL(reflection_probe, 0);

	return reflection_probe->max_distance;
}

float LightStorage::reflection_probe_get_mesh_lod_threshold(RID in_probe) const {
	const ReflectionProbe *reflection_probe = reflection_probe_owner.get_or_null(in_probe);
	RETURN_VALUE_IF_NULL(reflection_probe, 0);

	return reflection_probe->mesh_lod_threshold;
}

float LightStorage::reflection_probe_get_baked_exposure(RID in_probe) const {
	const ReflectionProbe *reflection_probe = reflection_probe_owner.get_or_null(in_probe);
	RETURN_VALUE_IF_NULL(reflection_probe, 1.0);

	return reflection_probe->baked_exposure;
}

float LightStorage::reflection_probe_get_intensity(RID in_probe) const {
	const ReflectionProbe *reflection_probe = reflection_probe_owner.get_or_null(in_probe);
	RETURN_VALUE_IF_NULL(reflection_probe, 0);

	return reflection_probe->intensity;
}

float LightStorage::reflection_probe_get_blend_distance(RID in_probe) const {
	const ReflectionProbe *reflection_probe = reflection_probe_owner.get_or_null(in_probe);
	RETURN_VALUE_IF_NULL(reflection_probe, 0);

	return reflection_probe->blend_distance;
}

bool LightStorage::reflection_probe_is_interior(RID in_probe) const {
	const ReflectionProbe *reflection_probe = reflection_probe_owner.get_or_null(in_probe);
	RETURN_VALUE_IF_NULL(reflection_probe, false);

	return reflection_probe->interior;
}

bool LightStorage::reflection_probe_is_box_projection(RID in_probe) const {
	const ReflectionProbe *reflection_probe = reflection_probe_owner.get_or_null(in_probe);
	RETURN_VALUE_IF_NULL(reflection_probe, false);

	return reflection_probe->box_projection;
}

RenderingSystemEnums::ReflectionProbeAmbientMode LightStorage::reflection_probe_get_ambient_mode(RID in_probe) const {
	const ReflectionProbe *reflection_probe = reflection_probe_owner.get_or_null(in_probe);
	RETURN_VALUE_IF_NULL(reflection_probe, RenderingSystemEnums::REFLECTION_PROBE_AMBIENT_DISABLED);
	return reflection_probe->ambient_mode;
}

Color LightStorage::reflection_probe_get_ambient_color(RID in_probe) const {
	const ReflectionProbe *reflection_probe = reflection_probe_owner.get_or_null(in_probe);
	RETURN_VALUE_IF_NULL(reflection_probe, Color());

	return reflection_probe->ambient_color;
}
float LightStorage::reflection_probe_get_ambient_color_energy(RID in_probe) const {
	const ReflectionProbe *reflection_probe = reflection_probe_owner.get_or_null(in_probe);
	RETURN_VALUE_IF_NULL(reflection_probe, 0);

	return reflection_probe->ambient_color_energy;
}

Dependency *LightStorage::reflection_probe_get_dependency(RID in_probe) const {
	ReflectionProbe *reflection_probe = reflection_probe_owner.get_or_null(in_probe);
	RETURN_VALUE_IF_NULL(reflection_probe, nullptr);

	return &reflection_probe->dependency;
}

/* REFLECTION ATLAS */

RID LightStorage::reflection_atlas_create() {
	ReflectionAtlas ra;
	ra.count = GET_PROJECT_SETTING("rendering/reflections/reflection_atlas/reflection_count");
	ra.size = GET_PROJECT_SETTING("rendering/reflections/reflection_atlas/reflection_size");
	ra.cluster_builder = nullptr;

	return reflection_atlas_owner.make_rid(ra);
}

void LightStorage::reflection_atlas_free(RID in_ref_atlas) {
	reflection_atlas_set_size(in_ref_atlas, 0, 0);
	ReflectionAtlas *ra = reflection_atlas_owner.get_or_null(in_ref_atlas);
	heap_delete(ra->cluster_builder);
	reflection_atlas_owner.free(in_ref_atlas);
}

void LightStorage::_reflection_atlas_clear(ReflectionAtlas *in_reflection_atlas) {
	RenderingDevice::get_singleton()->free_rid(in_reflection_atlas->reflection);
	in_reflection_atlas->reflection = RID();

	RenderingDevice::get_singleton()->free_rid(in_reflection_atlas->color_buffer);
	in_reflection_atlas->color_buffer = RID();

	RenderingDevice::get_singleton()->free_rid(in_reflection_atlas->depth_fb);
	in_reflection_atlas->depth_fb = RID();

	RenderingDevice::get_singleton()->free_rid(in_reflection_atlas->depth_buffer);
	in_reflection_atlas->depth_buffer = RID();

	for (int i = 0; i < in_reflection_atlas->reflections.size(); i++) {
		in_reflection_atlas->reflections.write[i].data.clear_reflection_data();
		if (in_reflection_atlas->reflections[i].owner.is_null()) {
			continue;
		}

		reflection_probe_release_atlas_index(in_reflection_atlas->reflections[i].owner);
	}

	in_reflection_atlas->reflections.clear();
}

void LightStorage::reflection_atlas_set_size(RID in_ref_atlas, int in_reflection_size, int in_reflection_count) {
	ReflectionAtlas *ra = reflection_atlas_owner.get_or_null(in_ref_atlas);
	RETURN_IF_NULL(ra);

	if (ra->size == in_reflection_size && ra->count == in_reflection_count) {
		return; //no changes
	}

	if (ra->cluster_builder) {
		// only if we're using our cluster
		ra->cluster_builder->setup(Size2i(ra->size, ra->size), max_cluster_elements, RID(), RID(), RID());
	}

	ra->size = in_reflection_size;
	ra->count = in_reflection_count;

	if (ra->reflection.is_valid()) {
		_reflection_atlas_clear(ra);
	}

	if (ra->render_buffers.is_valid()) {
		ra->render_buffers->cleanup();
	}
}

int LightStorage::reflection_atlas_get_size(RID in_ref_atlas) const {
	ReflectionAtlas *ra = reflection_atlas_owner.get_or_null(in_ref_atlas);
	RETURN_VALUE_IF_NULL(ra, 0);

	return ra->size;
}

/* REFLECTION PROBE INSTANCE */

RID LightStorage::reflection_probe_instance_create(RID in_probe) {
	ReflectionProbeInstance rpi;
	rpi.probe = in_probe;
	rpi.forward_id = ForwardIDStorage::get_singleton()->allocate_forward_id(FORWARD_ID_TYPE_REFLECTION_PROBE);

	return reflection_probe_instance_owner.make_rid(rpi);
}

void LightStorage::reflection_probe_instance_free(RID in_instance) {
	ReflectionProbeInstance *rpi = reflection_probe_instance_owner.get_or_null(in_instance);
	ForwardIDStorage::get_singleton()->free_forward_id(FORWARD_ID_TYPE_REFLECTION_PROBE, rpi->forward_id);
	reflection_probe_release_atlas_index(in_instance);
	reflection_probe_instance_owner.free(in_instance);
}

void LightStorage::reflection_probe_instance_set_transform(RID in_instance, const Transform3D &in_transform) {
	ReflectionProbeInstance *rpi = reflection_probe_instance_owner.get_or_null(in_instance);
	RETURN_IF_NULL(rpi);

	rpi->transform = in_transform;
	rpi->dirty = true;
}

bool LightStorage::reflection_probe_has_atlas_index(RID in_instance) {
	ReflectionProbeInstance *rpi = reflection_probe_instance_owner.get_or_null(in_instance);
	RETURN_VALUE_IF_NULL(rpi, false);

	if (rpi->atlas.is_null()) {
		return false;
	}

	return rpi->atlas_index >= 0;
}

void LightStorage::reflection_probe_release_atlas_index(RID in_instance) {
	ReflectionProbeInstance *rpi = reflection_probe_instance_owner.get_or_null(in_instance);
	RETURN_IF_NULL(rpi);

	if (rpi->atlas.is_null()) {
		return; //nothing to release
	}
	ReflectionAtlas *atlas = reflection_atlas_owner.get_or_null(rpi->atlas);
	RETURN_IF_NULL(atlas);
	RETURN_IF_BAD_INDEX(rpi->atlas_index, atlas->reflections.size());
	atlas->reflections.write[rpi->atlas_index].owner = RID();

	// TODO investigate if this is enough? shouldn't we be freeing our textures and framebuffers?

	if (rpi->rendering) {
		// We were cancelled mid rendering, trigger refresh.
		rpi->rendering = false;
		rpi->dirty = true;
		rpi->processing_layer = 1;
	}

	rpi->atlas_index = -1;
	rpi->atlas = RID();
}

bool LightStorage::reflection_probe_instance_needs_redraw(RID in_instance) {
	ReflectionProbeInstance *rpi = reflection_probe_instance_owner.get_or_null(in_instance);
	RETURN_VALUE_IF_NULL(rpi, false);

	if (rpi->rendering) {
		return false;
	}

	if (rpi->dirty) {
		return true;
	}

	if (LightStorage::get_singleton()->reflection_probe_get_update_mode(rpi->probe) == RenderingSystemEnums::REFLECTION_PROBE_UPDATE_ALWAYS) {
		return true;
	}

	return rpi->atlas_index == -1;
}

bool LightStorage::reflection_probe_instance_has_reflection(RID in_instance) {
	ReflectionProbeInstance *rpi = reflection_probe_instance_owner.get_or_null(in_instance);
	RETURN_VALUE_IF_NULL(rpi, false);

	return rpi->atlas.is_valid();
}

bool LightStorage::reflection_probe_instance_begin_render(RID in_instance, RID in_reflection_atlas) {
	ReflectionAtlas *atlas = reflection_atlas_owner.get_or_null(in_reflection_atlas);

	RETURN_VALUE_IF_NULL(atlas, false);

	RETURN_VALUE_IF_MSG(atlas->size < 2, false, "Attempted to render to a reflection atlas of invalid resolution.");
	RETURN_VALUE_IF_MSG(atlas->count < 1, false, "Attempted to render to a reflection atlas of size < 1.");

	ReflectionProbeInstance *rpi = reflection_probe_instance_owner.get_or_null(in_instance);
	RETURN_VALUE_IF_NULL(rpi, false);

	if (atlas->render_buffers.is_null()) {
		atlas->render_buffers.instantiate();
	}

	RenderingDevice::get_singleton()->draw_command_begin_label("Reflection Probe Render");

	const bool update_always = LightStorage::get_singleton()->reflection_probe_get_update_mode(rpi->probe) == RenderingSystemEnums::REFLECTION_PROBE_UPDATE_ALWAYS;
	if (update_always && atlas->reflection.is_valid() && atlas->size != 256) {
		PRINT_WARNING("ReflectionProbes set to UPDATE_ALWAYS must have an atlas size of 256. Please update the atlas size in the ProjectSettings.");
		reflection_atlas_set_size(in_reflection_atlas, 256, atlas->count);
	}

	// Reflection atlas only allows recreating the texture at a lower resolution when going from not real time to real time,
	// but not the other way around. This can lead to situations where the reflection atlas will be stuck on a lower resolution
	// even if no real-time probes are present. This is intentional behavior until a future solution can accommodate for both
	// quality levels being used simultaneously.
	const int required_real_time_mipmaps = 7;
	const bool switched_to_real_time = !atlas->update_always && update_always && atlas->reflection.is_valid();
	const bool real_time_mipmaps_different = update_always && atlas->reflection.is_valid() && atlas->reflections[0].data.layers[0].mipmaps.size() != required_real_time_mipmaps;
	if (switched_to_real_time || real_time_mipmaps_different) {
		_reflection_atlas_clear(atlas);
	}

	if (atlas->reflection.is_null()) {
		RendererRD::CopyEffects *copy_effects = RendererRD::CopyEffects::get_singleton();
		RETURN_VALUE_IF_NULL_MSG(copy_effects, false, "Effects haven't been initialized");

		int mipmaps = MIN(RendererSceneRenderRD::get_singleton()->get_sky()->roughness_layers, Image::get_image_required_mipmaps(atlas->size, atlas->size, Image::FORMAT_RGBAH) + 1);
		mipmaps = update_always ? required_real_time_mipmaps : mipmaps;

		// Double size to approximate texel density of cubemaps + add border for proper filtering/mipmapping.
		uint32_t padding_pixels = (1 << (mipmaps - 1));
		atlas->reflection_texture_size = atlas->size * 2 + padding_pixels * 2;
		atlas->uv_border_size = float(padding_pixels) / float(atlas->reflection_texture_size);

		bool use_storage = !copy_effects->get_raster_effects().has_flag(CopyEffects::RASTER_EFFECT_OCTMAP);
		{
			RenderingDevice::TextureFormat tf;
			tf.array_layers = atlas->count;
			tf.format = get_reflection_probe_color_format();
			tf.texture_type = RenderingDevice::TEXTURE_TYPE_2D_ARRAY;
			tf.mipmaps = mipmaps;
			tf.width = atlas->reflection_texture_size;
			tf.height = atlas->reflection_texture_size;
			tf.usage_bits = get_reflection_probe_color_usage_bits(use_storage);
			atlas->reflection = RenderingDevice::get_singleton()->texture_create(tf, RenderingDevice::TextureView());
		}
		{
			RenderingDevice::TextureFormat tf;
			tf.array_layers = 6;
			tf.format = get_reflection_probe_color_format();
			tf.texture_type = RenderingDevice::TEXTURE_TYPE_CUBE;
			tf.width = atlas->size;
			tf.height = atlas->size;
			tf.usage_bits = get_reflection_probe_color_usage_bits(use_storage);
			atlas->color_buffer = RenderingDevice::get_singleton()->texture_create(tf, RenderingDevice::TextureView());
		}
		{
			RenderingDevice::TextureFormat tf;
			tf.format = get_reflection_probe_depth_format();
			tf.width = atlas->size;
			tf.height = atlas->size;
			tf.usage_bits = get_reflection_probe_depth_usage_bits();
			atlas->depth_buffer = RenderingDevice::get_singleton()->texture_create(tf, RenderingDevice::TextureView());
		}
		atlas->reflections.resize(atlas->count);
		for (int i = 0; i < atlas->count; i++) {
			atlas->reflections.write[i].data.update_reflection_data(atlas->reflection_texture_size, mipmaps, false, atlas->reflection, i, update_always, RendererSceneRenderRD::get_singleton()->get_sky()->roughness_layers, RendererSceneRenderRD::get_singleton()->_render_buffers_get_preferred_color_format(), atlas->uv_border_size);
		}

		for (int i = 0; i < 6; i++) {
			atlas->color_views[i] = RenderingDevice::get_singleton()->texture_create_shared_from_slice(RenderingDevice::TextureView(), atlas->color_buffer, i, 0);
			atlas->color_fbs[i] = RendererSceneRenderRD::get_singleton()->reflection_probe_create_framebuffer(atlas->color_views[i], atlas->depth_buffer);
		}

		Vector<RID> fbs;
		fbs.push_back(atlas->depth_buffer);
		atlas->depth_fb = RenderingDevice::get_singleton()->framebuffer_create(fbs);

		atlas->render_buffers->configure_for_reflections(Size2i(atlas->size, atlas->size));
		atlas->update_always = update_always;
	}

	if (rpi->atlas_index == -1) {
		for (int i = 0; i < atlas->reflections.size(); i++) {
			if (atlas->reflections[i].owner.is_null()) {
				rpi->atlas_index = i;
				break;
			}
		}
		//find the one used last
		if (rpi->atlas_index == -1) {
			//everything is in use, find the one least used via LRU
			uint64_t pass_min = 0;

			for (int i = 0; i < atlas->reflections.size(); i++) {
				ReflectionProbeInstance *rpi2 = reflection_probe_instance_owner.get_or_null(atlas->reflections[i].owner);
				if (rpi2->last_pass < pass_min) {
					pass_min = rpi2->last_pass;
					rpi->atlas_index = i;
				}
			}
		}
	}

	if (rpi->atlas_index != -1) { // should we fail if this is still -1 ?
		atlas->reflections.write[rpi->atlas_index].owner = in_instance;
	}

	rpi->atlas = in_reflection_atlas;
	rpi->rendering = true;
	rpi->dirty = false;
	rpi->processing_layer = 1;

	RenderingDevice::get_singleton()->draw_command_end_label();

	return true;
}

bool LightStorage::reflection_probe_instance_end_render(RID in_instance, RID in_reflection_atlas) {
	RendererRD::CopyEffects *copy_effects = RendererRD::CopyEffects::get_singleton();
	RETURN_VALUE_IF_NULL_MSG(copy_effects, false, "Effects haven't been initialized");

	ReflectionAtlas *atlas = reflection_atlas_owner.get_or_null(in_reflection_atlas);
	RETURN_VALUE_IF_NULL(atlas, false);

	ReflectionProbeInstance *rpi = reflection_probe_instance_owner.get_or_null(in_instance);
	RETURN_VALUE_IF_NULL(rpi, false);

	RenderingDevice::get_singleton()->draw_command_begin_label("Convert reflection probe to octahedral");
	copy_effects->copy_cubemap_to_octmap(atlas->color_buffer, atlas->reflections.write[rpi->atlas_index].data.layers[0].mipmaps[0].framebuffer, atlas->uv_border_size);
	RenderingDevice::get_singleton()->draw_command_end_label();

	return true;
}

Ref<RenderSceneBuffers> LightStorage::reflection_probe_atlas_get_render_buffers(RID in_reflection_atlas) {
	ReflectionAtlas *atlas = reflection_atlas_owner.get_or_null(in_reflection_atlas);
	RETURN_VALUE_IF_NULL(atlas, Ref<RenderSceneBuffersRD>());

	return atlas->render_buffers;
}

bool LightStorage::reflection_probe_instance_postprocess_step(RID in_instance) {
	ReflectionProbeInstance *rpi = reflection_probe_instance_owner.get_or_null(in_instance);
	RETURN_VALUE_IF_NULL(rpi, false);
	RETURN_VALUE_IF(!rpi->rendering, false);

	ReflectionAtlas *atlas = reflection_atlas_owner.get_or_null(rpi->atlas);
	if (!atlas || rpi->atlas_index == -1) {
		// Does not belong to an atlas anymore, cancel (was removed from atlas or atlas changed while rendering).
		rpi->rendering = false;
		return false;
	}

	if (LightStorage::get_singleton()->reflection_probe_get_update_mode(rpi->probe) == RenderingSystemEnums::REFLECTION_PROBE_UPDATE_ALWAYS) {
		// Using real time reflections, all roughness is done in one step
		atlas->reflections.write[rpi->atlas_index].data.create_reflection_fast_filter(false);
		rpi->rendering = false;
		rpi->processing_layer = 1;
		return true;
	}

	atlas->reflections.write[rpi->atlas_index].data.create_reflection_importance_sample(false, rpi->processing_layer, RendererSceneRenderRD::get_singleton()->get_sky()->sky_ggx_samples_quality);

	rpi->processing_layer++;
	if (rpi->processing_layer == (int)atlas->reflections[rpi->atlas_index].data.layers[0].mipmaps.size()) {
		rpi->rendering = false;
		rpi->processing_layer = 1;
		return true;
	}

	return false;
}

uint32_t LightStorage::reflection_probe_instance_get_resolution(RID in_instance) {
	ReflectionProbeInstance *rpi = reflection_probe_instance_owner.get_or_null(in_instance);
	RETURN_VALUE_IF_NULL(rpi, 0);

	ReflectionAtlas *atlas = reflection_atlas_owner.get_or_null(rpi->atlas);
	RETURN_VALUE_IF_NULL(atlas, 0);
	return atlas->size;
}

RID LightStorage::reflection_probe_instance_get_framebuffer(RID in_instance, int in_index) {
	ReflectionProbeInstance *rpi = reflection_probe_instance_owner.get_or_null(in_instance);
	RETURN_VALUE_IF_NULL(rpi, RID());
	RETURN_VALUE_IF_BAD_INDEX(in_index, 6, RID());

	ReflectionAtlas *atlas = reflection_atlas_owner.get_or_null(rpi->atlas);
	RETURN_VALUE_IF_NULL(atlas, RID());
	RETURN_VALUE_IF_MSG(rpi->atlas_index < 0, RID(), "Reflection probe atlas index invalid. Maximum amount of reflection probes in use (" + itos(atlas->count) + ") may have been exceeded, reflections will not display properly. Consider increasing Rendering > Reflections > Reflection Atlas > Reflection Count in the Project Settings.");

	return atlas->color_fbs[in_index];
}

RID LightStorage::reflection_probe_instance_get_depth_framebuffer(RID in_instance, int in_index) {
	ReflectionProbeInstance *rpi = reflection_probe_instance_owner.get_or_null(in_instance);
	RETURN_VALUE_IF_NULL(rpi, RID());
	RETURN_VALUE_IF_BAD_INDEX(in_index, 6, RID());

	ReflectionAtlas *atlas = reflection_atlas_owner.get_or_null(rpi->atlas);
	RETURN_VALUE_IF_NULL(atlas, RID());
	return atlas->depth_fb;
}

ClusterBuilderRD *LightStorage::reflection_probe_instance_get_cluster_builder(RID in_instance, ClusterBuilderSharedDataRD *in_cluster_builder_shared) {
	ReflectionProbeInstance *rpi = reflection_probe_instance_owner.get_or_null(in_instance);
	ReflectionAtlas *ra = reflection_atlas_owner.get_or_null(rpi->atlas);
	if (!ra) {
		PRINT_ERROR("reflection probe has no reflection atlas! Bug?");
		return nullptr;
	} else {
		if (ra->cluster_builder == nullptr) {
			ra->cluster_builder = heap_new(ClusterBuilderRD);
			ra->cluster_builder->set_shared(in_cluster_builder_shared);
			ra->cluster_builder->setup(Size2i(ra->size, ra->size), get_max_cluster_elements(), RID(), RID(), RID());
		}
		return ra->cluster_builder;
	}
}

/* REFLECTION DATA */

void LightStorage::free_reflection_data() {
	if (reflection_buffer.is_valid()) {
		RenderingDevice::get_singleton()->free_rid(reflection_buffer);
		reflection_buffer = RID();
	}

	if (reflections != nullptr) {
		heap_delete_array(reflections);
		reflections = nullptr;
	}

	if (reflection_sort != nullptr) {
		heap_delete_array(reflection_sort);
		reflection_sort = nullptr;
	}
}

void LightStorage::set_max_reflection_probes(const uint32_t in_max_reflection_probes) {
	max_reflections = in_max_reflection_probes;
	reflections = heap_new_array(ReflectionData, max_reflections);
	reflection_sort = heap_new_array(ReflectionProbeInstanceSort, max_reflections);
	reflection_buffer = RenderingDevice::get_singleton()->storage_buffer_create(sizeof(ReflectionData) * max_reflections);
}

void LightStorage::update_reflection_probe_buffer(RenderDataRD *in_render_data, const PagedArray<RID> &in_reflections, const Transform3D &in_camera_inverse_transform, RID in_environment) {
	ForwardIDStorage *forward_id_storage = ForwardIDStorage::get_singleton();

	reflection_count = 0;

	for (uint32_t i = 0; i < (uint32_t)in_reflections.size(); i++) {
		if (reflection_count == max_reflections) {
			break;
		}

		ReflectionProbeInstance *rpi = reflection_probe_instance_owner.get_or_null(in_reflections[i]);
		if (!rpi) {
			continue;
		}
		ReflectionProbe *probe = reflection_probe_owner.get_or_null(rpi->probe);
		Vector3 extents = probe->size / 2;
		float probe_size = extents.length();

		reflection_sort[reflection_count].probe_instance = rpi;
		reflection_sort[reflection_count].size = -probe_size;
		reflection_count++;
	}

	if (reflection_count > 0) {
		SortArray<ReflectionProbeInstanceSort> sort_array;
		sort_array.sort(reflection_sort, reflection_count);
	}

	bool using_forward_ids = forward_id_storage->uses_forward_ids();
	for (uint32_t i = 0; i < reflection_count; i++) {
		ReflectionProbeInstance *rpi = reflection_sort[i].probe_instance;

		rpi->last_pass = RSG::rasterizer->get_frame_number();

		if (using_forward_ids) {
			forward_id_storage->map_forward_id(FORWARD_ID_TYPE_REFLECTION_PROBE, rpi->forward_id, i, rpi->last_pass);
		}

		ReflectionProbe *probe = reflection_probe_owner.get_or_null(rpi->probe);

		ReflectionData &reflection_ubo = reflections[i];

		Vector3 extents = probe->size / 2;

		rpi->cull_mask = probe->reflection_mask;

		reflection_ubo.box_extents[0] = extents.x;
		reflection_ubo.box_extents[1] = extents.y;
		reflection_ubo.box_extents[2] = extents.z;
		reflection_ubo.index = rpi->atlas_index;

		Vector3 origin_offset = probe->origin_offset;

		reflection_ubo.box_offset[0] = origin_offset.x;
		reflection_ubo.box_offset[1] = origin_offset.y;
		reflection_ubo.box_offset[2] = origin_offset.z;
		reflection_ubo.mask = probe->reflection_mask;

		reflection_ubo.intensity = probe->intensity;
		reflection_ubo.blend_distance = probe->blend_distance;
		reflection_ubo.ambient_mode = probe->ambient_mode;

		reflection_ubo.exterior = !probe->interior;
		reflection_ubo.box_project = probe->box_projection;
		reflection_ubo.exposure_normalization = 1.0;

		if (in_render_data->camera_attributes.is_valid()) {
			float exposure = RSG::camera_attributes->camera_attributes_get_exposure_normalization_factor(in_render_data->camera_attributes);
			reflection_ubo.exposure_normalization = exposure / probe->baked_exposure;
		}

		Color ambient_linear = probe->ambient_color.srgb_to_linear();
		float interior_ambient_energy = probe->ambient_color_energy;
		reflection_ubo.ambient[0] = ambient_linear.r * interior_ambient_energy;
		reflection_ubo.ambient[1] = ambient_linear.g * interior_ambient_energy;
		reflection_ubo.ambient[2] = ambient_linear.b * interior_ambient_energy;

		Transform3D transform = rpi->transform;
		Transform3D proj = (in_camera_inverse_transform * transform).inverse();
		MaterialStorage::store_transform(proj, reflection_ubo.local_matrix);

		// hook for subclass to do further processing.
		RendererSceneRenderRD::get_singleton()->setup_added_reflection_probe(transform, extents);
	}

	if (reflection_count) {
		RenderingDevice::get_singleton()->buffer_update(reflection_buffer, 0, reflection_count * sizeof(ReflectionData), reflections);
	}
}

RenderingDevice::DataFormat LightStorage::get_reflection_probe_color_format() {
	return RendererSceneRenderRD::get_singleton()->_render_buffers_get_preferred_color_format();
}

uint32_t LightStorage::get_reflection_probe_color_usage_bits(bool in_storage_arg) {
	return RenderingDevice::TEXTURE_USAGE_COLOR_ATTACHMENT_BIT | RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | (in_storage_arg ? RenderingDevice::TEXTURE_USAGE_STORAGE_BIT : 0);
}

RenderingDevice::DataFormat LightStorage::get_reflection_probe_depth_format() {
	return RenderingDevice::get_singleton()->texture_is_format_supported_for_usage(RenderingDevice::DATA_FORMAT_D32_SFLOAT, RenderingDevice::TEXTURE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT) ? RenderingDevice::DATA_FORMAT_D32_SFLOAT : RenderingDevice::DATA_FORMAT_X8_D24_UNORM_PACK32;
}

uint32_t LightStorage::get_reflection_probe_depth_usage_bits() {
	return RenderingDevice::TEXTURE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT;
}

/* LIGHTMAP API */

RID LightStorage::lightmap_allocate() {
	return lightmap_owner.allocate_rid();
}

void LightStorage::lightmap_initialize(RID in_lightmap) {
	lightmap_owner.initialize_rid(in_lightmap, Lightmap());
}

void LightStorage::lightmap_free(RID in_rid) {
	lightmap_set_textures(in_rid, RID(), false);
	Lightmap *lightmap = lightmap_owner.get_or_null(in_rid);
	lightmap->dependency.deleted_notify(in_rid);
	lightmap_owner.free(in_rid);
}

void LightStorage::lightmap_set_textures(RID in_lightmap, RID in_light, bool in_uses_spherical_haromics) {
	TextureStorage *texture_storage = TextureStorage::get_singleton();

	Lightmap *lm = lightmap_owner.get_or_null(in_lightmap);
	RETURN_IF_NULL(lm);

	lightmap_array_version++;

	//erase lightmap users
	if (lm->light_texture.is_valid()) {
		TextureStorage::Texture *t = texture_storage->get_texture(lm->light_texture);
		if (t) {
			t->lightmap_users.erase(in_lightmap);
		}
	}

	TextureStorage::Texture *t = texture_storage->get_texture(in_light);
	lm->light_texture = in_light;
	lm->uses_spherical_harmonics = in_uses_spherical_haromics;

	RID default_2d_array = texture_storage->texture_rd_get_default(TextureStorage::DEFAULT_RD_TEXTURE_2D_ARRAY_WHITE);
	if (!t) {
		if (using_lightmap_array) {
			if (lm->array_index >= 0) {
				lightmap_textures.write[lm->array_index] = default_2d_array;
				lm->array_index = -1;
			}
		}

		return;
	}

	t->lightmap_users.insert(in_lightmap);
	lm->light_texture_size = Vector2i(t->width, t->height);

	if (using_lightmap_array) {
		if (lm->array_index < 0) {
			//not in array, try to put in array
			for (int i = 0; i < lightmap_textures.size(); i++) {
				if (lightmap_textures[i] == default_2d_array) {
					lm->array_index = i;
					break;
				}
			}
		}
		RETURN_IF_MSG(lm->array_index < 0, "Maximum amount of lightmaps in use (" + itos(lightmap_textures.size()) + ") has been exceeded, lightmap will not display properly.");

		lightmap_textures.write[lm->array_index] = t->rd_texture;
	}
}

void LightStorage::lightmap_set_probe_bounds(RID in_lightmap, const AABB &in_bounds_arg) {
	Lightmap *lm = lightmap_owner.get_or_null(in_lightmap);
	RETURN_IF_NULL(lm);
	lm->bounds = in_bounds_arg;
}

void LightStorage::lightmap_set_probe_interior(RID in_lightmap, bool in_interior) {
	Lightmap *lm = lightmap_owner.get_or_null(in_lightmap);
	RETURN_IF_NULL(lm);
	lm->interior = in_interior;
}

void LightStorage::lightmap_set_probe_capture_data(RID in_lightmap, const PackedVector3Array &in_points_arg, const PackedColorArray &in_point_sh, const PackedInt32Array &in_tetrahedra, const PackedInt32Array &in_bsp_tree) {
	Lightmap *lm = lightmap_owner.get_or_null(in_lightmap);
	RETURN_IF_NULL(lm);

	if (in_points_arg.size()) {
		RETURN_IF(in_points_arg.size() * 9 != in_point_sh.size());
		RETURN_IF((in_tetrahedra.size() % 4) != 0);
		RETURN_IF((in_bsp_tree.size() % 6) != 0);
	}

	lm->points = in_points_arg;
	lm->bsp_tree = in_bsp_tree;
	lm->point_sh = in_point_sh;
	lm->tetrahedra = in_tetrahedra;
}

void LightStorage::lightmap_set_baked_exposure_normalization(RID in_lightmap, float in_exposure) {
	Lightmap *lm = lightmap_owner.get_or_null(in_lightmap);
	RETURN_IF_NULL(lm);

	lm->baked_exposure = in_exposure;
}

PackedVector3Array LightStorage::lightmap_get_probe_capture_points(RID in_lightmap) const {
	Lightmap *lm = lightmap_owner.get_or_null(in_lightmap);
	RETURN_VALUE_IF_NULL(lm, PackedVector3Array());

	return lm->points;
}

PackedColorArray LightStorage::lightmap_get_probe_capture_sh(RID in_lightmap) const {
	Lightmap *lm = lightmap_owner.get_or_null(in_lightmap);
	RETURN_VALUE_IF_NULL(lm, PackedColorArray());
	return lm->point_sh;
}

PackedInt32Array LightStorage::lightmap_get_probe_capture_tetrahedra(RID in_lightmap) const {
	Lightmap *lm = lightmap_owner.get_or_null(in_lightmap);
	RETURN_VALUE_IF_NULL(lm, PackedInt32Array());
	return lm->tetrahedra;
}

PackedInt32Array LightStorage::lightmap_get_probe_capture_bsp_tree(RID in_lightmap) const {
	Lightmap *lm = lightmap_owner.get_or_null(in_lightmap);
	RETURN_VALUE_IF_NULL(lm, PackedInt32Array());
	return lm->bsp_tree;
}

void LightStorage::lightmap_set_probe_capture_update_speed(float in_speed) {
	lightmap_probe_capture_update_speed = in_speed;
}

Dependency *LightStorage::lightmap_get_dependency(RID in_lightmap) const {
	Lightmap *lm = lightmap_owner.get_or_null(in_lightmap);
	RETURN_VALUE_IF_NULL(lm, nullptr);

	return &lm->dependency;
}

void LightStorage::lightmap_tap_sh_light(RID in_lightmap, const Vector3 &in_point, Color *out_sh) {
	Lightmap *lm = lightmap_owner.get_or_null(in_lightmap);
	RETURN_IF_NULL(lm);

	for (int i = 0; i < 9; i++) {
		out_sh[i] = Color(0, 0, 0, 0);
	}

	if (!lm->points.size() || !lm->bsp_tree.size() || !lm->tetrahedra.size()) {
		return;
	}

	static_assert(sizeof(Lightmap::BSP) == 24);

	const Lightmap::BSP *bsp = (const Lightmap::BSP *)lm->bsp_tree.ptr();
	int32_t node = 0;
	while (node >= 0) {
		if (Plane(bsp[node].plane[0], bsp[node].plane[1], bsp[node].plane[2], bsp[node].plane[3]).is_point_over(in_point)) {
#ifdef DEBUG_ENABLED
			RETURN_IF(bsp[node].over >= 0 && bsp[node].over < node);
#endif

			node = bsp[node].over;
		} else {
#ifdef DEBUG_ENABLED
			RETURN_IF(bsp[node].under >= 0 && bsp[node].under < node);
#endif
			node = bsp[node].under;
		}
	}

	if (node == Lightmap::BSP::EMPTY_LEAF) {
		return; //nothing could be done
	}

	node = Math::abs(node) - 1;

	uint32_t *tetrahedron = (uint32_t *)&lm->tetrahedra[node * 4];
	Vector3 points[4] = { lm->points[tetrahedron[0]], lm->points[tetrahedron[1]], lm->points[tetrahedron[2]], lm->points[tetrahedron[3]] };
	const Color *sh_colors[4]{ &lm->point_sh[tetrahedron[0] * 9], &lm->point_sh[tetrahedron[1] * 9], &lm->point_sh[tetrahedron[2] * 9], &lm->point_sh[tetrahedron[3] * 9] };
	Color barycentric = Geometry3D::tetrahedron_get_barycentric_coords(points[0], points[1], points[2], points[3], in_point);

	for (int i = 0; i < 4; i++) {
		float c = CLAMP(barycentric[i], 0.0, 1.0);
		for (int j = 0; j < 9; j++) {
			out_sh[j] += sh_colors[i][j] * c;
		}
	}
}

bool LightStorage::lightmap_is_interior(RID in_lightmap) const {
	const Lightmap *lm = lightmap_owner.get_or_null(in_lightmap);
	RETURN_VALUE_IF_NULL(lm, false);
	return lm->interior;
}

AABB LightStorage::lightmap_get_aabb(RID in_lightmap) const {
	const Lightmap *lm = lightmap_owner.get_or_null(in_lightmap);
	RETURN_VALUE_IF_NULL(lm, AABB());
	return lm->bounds;
}

void LightStorage::lightmap_set_shadowmask_textures(RID in_lightmap, RID in_shadow) {
	TextureStorage *texture_storage = TextureStorage::get_singleton();

	Lightmap *lm = lightmap_owner.get_or_null(in_lightmap);
	RETURN_IF_NULL(lm);

	// Erase lightmap users from shadow texture.
	if (lm->shadow_texture.is_valid()) {
		TextureStorage::Texture *t = texture_storage->get_texture(lm->shadow_texture);
		if (t) {
			t->lightmap_users.erase(in_lightmap);
		}
	}

	TextureStorage::Texture *t = texture_storage->get_texture(in_shadow);
	lm->shadow_texture = in_shadow;

	RID default_2d_array = texture_storage->texture_rd_get_default(TextureStorage::DEFAULT_RD_TEXTURE_2D_ARRAY_WHITE);
	if (!t) {
		if (lm->array_index >= 0) {
			shadowmask_textures.write[lm->array_index] = default_2d_array;
			lm->array_index = -1;
		}

		return;
	}

	t->lightmap_users.insert(in_lightmap);

	if (lm->array_index < 0) {
		// Not in array, try to put in array.
		for (int i = 0; i < shadowmask_textures.size(); i++) {
			if (shadowmask_textures[i] == default_2d_array) {
				lm->array_index = i;
				break;
			}
		}
	}

	RETURN_IF_MSG(lm->array_index < 0, vformat("Maximum amount of shadowmasks in use (%d) has been exceeded, shadowmask will not display properly.", shadowmask_textures.size()));

	shadowmask_textures.write[lm->array_index] = t->rd_texture;
}

RenderingSystemEnums::ShadowmaskMode LightStorage::lightmap_get_shadowmask_mode(RID in_lightmap) {
	Lightmap *lm = lightmap_owner.get_or_null(in_lightmap);
	RETURN_VALUE_IF_NULL(lm, RenderingSystemEnums::SHADOWMASK_MODE_NONE);

	return lm->shadowmask_mode;
}

void LightStorage::lightmap_set_shadowmask_mode(RID in_lightmap, RenderingSystemEnums::ShadowmaskMode in_mode) {
	Lightmap *lm = lightmap_owner.get_or_null(in_lightmap);
	RETURN_IF_NULL(lm);

	lm->shadowmask_mode = in_mode;
}

float LightStorage::lightmap_get_specular_intensity(RID in_lightmap) {
	Lightmap *lm = lightmap_owner.get_or_null(in_lightmap);
	RETURN_VALUE_IF_NULL(lm, 0.0f);

	return lm->specular_intensity;
}

void LightStorage::lightmap_set_specular_intensity(RID in_lightmap, float in_intensity) {
	Lightmap *lm = lightmap_owner.get_or_null(in_lightmap);
	RETURN_IF_NULL(lm);

	lm->specular_intensity = in_intensity;
}

/* LIGHTMAP INSTANCE */

RID LightStorage::lightmap_instance_create(RID in_lightmap) {
	LightmapInstance li;
	li.lightmap = in_lightmap;
	return lightmap_instance_owner.make_rid(li);
}

void LightStorage::lightmap_instance_free(RID in_lightmap) {
	lightmap_instance_owner.free(in_lightmap);
}

void LightStorage::lightmap_instance_set_transform(RID in_lightmap, const Transform3D &in_transform) {
	LightmapInstance *li = lightmap_instance_owner.get_or_null(in_lightmap);
	RETURN_IF_NULL(li);
	li->transform = in_transform;
}

/* SHADOW ATLAS API */

RID LightStorage::shadow_atlas_create() {
	return shadow_atlas_owner.make_rid(ShadowAtlas());
}

void LightStorage::shadow_atlas_free(RID in_atlas) {
	shadow_atlas_set_size(in_atlas, 0);
	shadow_atlas_owner.free(in_atlas);
}

void LightStorage::_update_shadow_atlas(ShadowAtlas *shadow_atlas) {
	if (shadow_atlas->size > 0 && shadow_atlas->depth.is_null()) {
		RenderingDevice::TextureFormat tf;
		tf.format = get_shadow_atlas_depth_format(shadow_atlas->use_16_bits);
		tf.width = shadow_atlas->size;
		tf.height = shadow_atlas->size;
		tf.usage_bits = get_shadow_atlas_depth_usage_bits();

		shadow_atlas->depth = RenderingDevice::get_singleton()->texture_create(tf, RenderingDevice::TextureView());
		Vector<RID> fb_tex;
		fb_tex.push_back(shadow_atlas->depth);
		shadow_atlas->fb = RenderingDevice::get_singleton()->framebuffer_create(fb_tex);
	}
}

void LightStorage::shadow_atlas_set_size(RID in_atlas, int in_size_arg, bool in_16_bits) {
	ShadowAtlas *shadow_atlas = shadow_atlas_owner.get_or_null(in_atlas);
	RETURN_IF_NULL(shadow_atlas);
	RETURN_IF(in_size_arg < 0);
	in_size_arg = Math::next_power_of_2((uint32_t)in_size_arg);

	if (in_size_arg == shadow_atlas->size && in_16_bits == shadow_atlas->use_16_bits) {
		return;
	}

	// erasing atlas
	if (shadow_atlas->depth.is_valid()) {
		RenderingDevice::get_singleton()->free_rid(shadow_atlas->depth);
		shadow_atlas->depth = RID();
	}
	for (int i = 0; i < 4; i++) {
		//clear subdivisions
		shadow_atlas->quadrants[i].shadows.clear();
		shadow_atlas->quadrants[i].shadows.resize(int64_t(shadow_atlas->quadrants[i].subdivision * shadow_atlas->quadrants[i].subdivision));
	}

	//erase shadow atlas reference from lights
	for (const KeyValue<RID, uint32_t> &E : shadow_atlas->shadow_owners) {
		LightInstance *li = light_instance_owner.get_or_null(E.key);
		CONTINUE_IF(!li);
		li->shadow_atlases.erase(in_atlas);
	}

	//clear owners
	shadow_atlas->shadow_owners.clear();

	shadow_atlas->size = in_size_arg;
	shadow_atlas->use_16_bits = in_16_bits;
}

void LightStorage::shadow_atlas_set_quadrant_subdivision(RID in_atlas, int in_quadrant, int in_subdivision) {
	ShadowAtlas *shadow_atlas = shadow_atlas_owner.get_or_null(in_atlas);
	RETURN_IF_NULL(shadow_atlas);
	RETURN_IF_BAD_INDEX(in_quadrant, 4);
	RETURN_IF_BAD_INDEX(in_subdivision, 16384);

	uint32_t subdiv = Math::next_power_of_2((uint32_t)in_subdivision);
	if (subdiv & 0xaaaaaaaa) { //sqrt(subdiv) must be integer
		subdiv <<= 1;
	}

	subdiv = int(Math::sqrt((float)subdiv));

	//obtain the number that will be x*x

	if (shadow_atlas->quadrants[in_quadrant].subdivision == subdiv) {
		return;
	}

	//erase all data from quadrant
	for (int i = 0; i < shadow_atlas->quadrants[in_quadrant].shadows.size(); i++) {
		if (shadow_atlas->quadrants[in_quadrant].shadows[i].owner.is_valid()) {
			shadow_atlas->shadow_owners.erase(shadow_atlas->quadrants[in_quadrant].shadows[i].owner);
			LightInstance *li = light_instance_owner.get_or_null(shadow_atlas->quadrants[in_quadrant].shadows[i].owner);
			CONTINUE_IF(!li);
			li->shadow_atlases.erase(in_atlas);
		}
	}

	shadow_atlas->quadrants[in_quadrant].shadows.clear();
	shadow_atlas->quadrants[in_quadrant].shadows.resize(subdiv * subdiv);
	shadow_atlas->quadrants[in_quadrant].subdivision = subdiv;

	//cache the smallest subdiv (for faster allocation in light update)

	shadow_atlas->smallest_subdiv = 1 << 30;

	for (int i = 0; i < 4; i++) {
		if (shadow_atlas->quadrants[i].subdivision) {
			shadow_atlas->smallest_subdiv = MIN(shadow_atlas->smallest_subdiv, shadow_atlas->quadrants[i].subdivision);
		}
	}

	if (shadow_atlas->smallest_subdiv == 1 << 30) {
		shadow_atlas->smallest_subdiv = 0;
	}

	//resort the size orders, simple bublesort for 4 elements..

	int swaps = 0;
	do {
		swaps = 0;

		for (int i = 0; i < 3; i++) {
			if (shadow_atlas->quadrants[shadow_atlas->size_order[i]].subdivision < shadow_atlas->quadrants[shadow_atlas->size_order[i + 1]].subdivision) {
				SWAP(shadow_atlas->size_order[i], shadow_atlas->size_order[i + 1]);
				swaps++;
			}
		}
	} while (swaps > 0);
}

bool LightStorage::_shadow_atlas_find_shadow(ShadowAtlas *shadow_atlas, int *in_in_quadrants, int in_quadrant_count, int in_current_subdiv, uint64_t in_tick, int &out_quadrant, int &out_shadow) {
	for (int i = in_quadrant_count - 1; i >= 0; i--) {
		int qidx = in_in_quadrants[i];

		if (shadow_atlas->quadrants[qidx].subdivision == (uint32_t)in_current_subdiv) {
			return false;
		}

		//look for an empty space
		int sc = shadow_atlas->quadrants[qidx].shadows.size();
		const ShadowAtlas::Quadrant::Shadow *sarr = shadow_atlas->quadrants[qidx].shadows.ptr();

		int found_free_idx = -1; //found a free one
		int found_used_idx = -1; //found existing one, must steal it
		uint64_t min_pass = 0; // pass of the existing one, try to use the least recently used one (LRU fashion)

		for (int j = 0; j < sc; j++) {
			if (!sarr[j].owner.is_valid()) {
				found_free_idx = j;
				break;
			}

			LightInstance *sli = light_instance_owner.get_or_null(sarr[j].owner);
			CONTINUE_IF(!sli);

			if (sli->last_scene_pass != RendererSceneRenderRD::get_singleton()->get_scene_pass()) {
				//was just allocated, don't kill it so soon, wait a bit..
				if (in_tick - sarr[j].alloc_tick < shadow_atlas_realloc_tolerance_msec) {
					continue;
				}

				if (found_used_idx == -1 || sli->last_scene_pass < min_pass) {
					found_used_idx = j;
					min_pass = sli->last_scene_pass;
				}
			}
		}

		if (found_free_idx == -1 && found_used_idx == -1) {
			continue; //nothing found
		}

		if (found_free_idx == -1 && found_used_idx != -1) {
			found_free_idx = found_used_idx;
		}

		out_quadrant = qidx;
		out_shadow = found_free_idx;

		return true;
	}

	return false;
}

bool LightStorage::_shadow_atlas_find_omni_shadows(ShadowAtlas *shadow_atlas, int *in_in_quadrants, int in_quadrant_count, int in_current_subdiv, uint64_t in_tick, int &out_quadrant, int &out_shadow) {
	for (int i = in_quadrant_count - 1; i >= 0; i--) {
		int qidx = in_in_quadrants[i];

		if (shadow_atlas->quadrants[qidx].subdivision == (uint32_t)in_current_subdiv) {
			return false;
		}

		//look for an empty space
		int sc = shadow_atlas->quadrants[qidx].shadows.size();
		const ShadowAtlas::Quadrant::Shadow *sarr = shadow_atlas->quadrants[qidx].shadows.ptr();

		int found_idx = -1;
		uint64_t min_pass = 0; // sum of currently selected spots, try to get the least recently used pair

		for (int j = 0; j < sc - 1; j++) {
			uint64_t pass = 0;

			if (sarr[j].owner.is_valid()) {
				LightInstance *sli = light_instance_owner.get_or_null(sarr[j].owner);
				CONTINUE_IF(!sli);

				if (sli->last_scene_pass == RendererSceneRenderRD::get_singleton()->get_scene_pass()) {
					continue;
				}

				//was just allocated, don't kill it so soon, wait a bit..
				if (in_tick - sarr[j].alloc_tick < shadow_atlas_realloc_tolerance_msec) {
					continue;
				}
				pass += sli->last_scene_pass;
			}

			if (sarr[j + 1].owner.is_valid()) {
				LightInstance *sli = light_instance_owner.get_or_null(sarr[j + 1].owner);
				CONTINUE_IF(!sli);

				if (sli->last_scene_pass == RendererSceneRenderRD::get_singleton()->get_scene_pass()) {
					continue;
				}

				//was just allocated, don't kill it so soon, wait a bit..
				if (in_tick - sarr[j + 1].alloc_tick < shadow_atlas_realloc_tolerance_msec) {
					continue;
				}
				pass += sli->last_scene_pass;
			}

			if (found_idx == -1 || pass < min_pass) {
				found_idx = j;
				min_pass = pass;

				// we found two empty spots, no need to check the rest
				if (pass == 0) {
					break;
				}
			}
		}

		if (found_idx == -1) {
			continue; //nothing found
		}

		out_quadrant = qidx;
		out_shadow = found_idx;

		return true;
	}

	return false;
}

bool LightStorage::shadow_atlas_update_light(RID in_atlas, RID in_light_instance, float in_coverage, uint64_t in_light_version) {
	ShadowAtlas *shadow_atlas = shadow_atlas_owner.get_or_null(in_atlas);
	RETURN_VALUE_IF_NULL(shadow_atlas, false);

	LightInstance *li = light_instance_owner.get_or_null(in_light_instance);
	RETURN_VALUE_IF_NULL(li, false);

	if (shadow_atlas->size == 0 || shadow_atlas->smallest_subdiv == 0) {
		return false;
	}

	uint32_t quad_size = shadow_atlas->size >> 1;
	int desired_fit = MIN(quad_size / shadow_atlas->smallest_subdiv, Math::next_power_of_2(uint32_t(quad_size * in_coverage)));

	int valid_quadrants[4];
	int valid_quadrant_count = 0;
	int best_size = -1; //best size found
	int best_subdiv = -1; //subdiv for the best size

	//find the quadrants this fits into, and the best possible size it can fit into
	for (int i = 0; i < 4; i++) {
		int q = shadow_atlas->size_order[i];
		int sd = shadow_atlas->quadrants[q].subdivision;
		if (sd == 0) {
			continue; //unused
		}

		int max_fit = quad_size / sd;

		if (best_size != -1 && max_fit > best_size) {
			break; //too large
		}

		valid_quadrants[valid_quadrant_count++] = q;
		best_subdiv = sd;

		if (max_fit >= desired_fit) {
			best_size = max_fit;
		}
	}

	RETURN_VALUE_IF(valid_quadrant_count == 0, false);

	uint64_t tick = OS::get_singleton()->get_ticks_msec();

	uint32_t old_key = SHADOW_INVALID;
	uint32_t old_quadrant = SHADOW_INVALID;
	uint32_t old_shadow = SHADOW_INVALID;
	int old_subdivision = -1;

	bool should_realloc = false;
	bool should_redraw = false;

	if (shadow_atlas->shadow_owners.has(in_light_instance)) {
		old_key = shadow_atlas->shadow_owners[in_light_instance];
		old_quadrant = (old_key >> QUADRANT_SHIFT) & 0x3;
		old_shadow = old_key & SHADOW_INDEX_MASK;

		should_realloc = shadow_atlas->quadrants[old_quadrant].subdivision != (uint32_t)best_subdiv && (tick - shadow_atlas->quadrants[old_quadrant].shadows[old_shadow].alloc_tick > shadow_atlas_realloc_tolerance_msec);
		should_redraw = shadow_atlas->quadrants[old_quadrant].shadows[old_shadow].version != in_light_version;

		if (!should_realloc) {
			shadow_atlas->quadrants[old_quadrant].shadows.write[old_shadow].version = in_light_version;
			//already existing, see if it should redraw or it's just OK
			return should_redraw;
		}

		old_subdivision = shadow_atlas->quadrants[old_quadrant].subdivision;
	}

	bool is_omni = li->light_type == RenderingSystemEnums::LIGHT_OMNI;
	bool found_shadow = false;
	int new_quadrant = -1;
	int new_shadow = -1;

	if (is_omni) {
		found_shadow = _shadow_atlas_find_omni_shadows(shadow_atlas, valid_quadrants, valid_quadrant_count, old_subdivision, tick, new_quadrant, new_shadow);
	} else {
		found_shadow = _shadow_atlas_find_shadow(shadow_atlas, valid_quadrants, valid_quadrant_count, old_subdivision, tick, new_quadrant, new_shadow);
	}

	if (found_shadow) {
		if (old_quadrant != SHADOW_INVALID) {
			shadow_atlas->quadrants[old_quadrant].shadows.write[old_shadow].version = 0;
			shadow_atlas->quadrants[old_quadrant].shadows.write[old_shadow].owner = RID();

			if (old_key & OMNI_LIGHT_FLAG) {
				shadow_atlas->quadrants[old_quadrant].shadows.write[old_shadow + 1].version = 0;
				shadow_atlas->quadrants[old_quadrant].shadows.write[old_shadow + 1].owner = RID();
			}
		}

		uint32_t new_key = new_quadrant << QUADRANT_SHIFT;
		new_key |= new_shadow;

		ShadowAtlas::Quadrant::Shadow *sh = &shadow_atlas->quadrants[new_quadrant].shadows.write[new_shadow];
		_shadow_atlas_invalidate_shadow(sh, in_atlas, shadow_atlas, new_quadrant, new_shadow);

		sh->owner = in_light_instance;
		sh->alloc_tick = tick;
		sh->version = in_light_version;

		if (is_omni) {
			new_key |= OMNI_LIGHT_FLAG;

			int new_omni_shadow = new_shadow + 1;
			ShadowAtlas::Quadrant::Shadow *extra_sh = &shadow_atlas->quadrants[new_quadrant].shadows.write[new_omni_shadow];
			_shadow_atlas_invalidate_shadow(extra_sh, in_atlas, shadow_atlas, new_quadrant, new_omni_shadow);

			extra_sh->owner = in_light_instance;
			extra_sh->alloc_tick = tick;
			extra_sh->version = in_light_version;
		}

		li->shadow_atlases.insert(in_atlas);

		//update it in map
		shadow_atlas->shadow_owners[in_light_instance] = new_key;
		//make it dirty, as it should redraw anyway
		return true;
	}

	return should_redraw;
}

void LightStorage::_shadow_atlas_invalidate_shadow(ShadowAtlas::Quadrant::Shadow *in_shadow, RID in_atlas, ShadowAtlas *in_shadow_atlas, uint32_t in_quadrant, uint32_t in_shadow_idx) {
	if (in_shadow->owner.is_valid()) {
		LightInstance *sli = light_instance_owner.get_or_null(in_shadow->owner);
		uint32_t old_key = in_shadow_atlas->shadow_owners[in_shadow->owner];

		if (old_key & OMNI_LIGHT_FLAG) {
			uint32_t s = old_key & SHADOW_INDEX_MASK;
			uint32_t omni_shadow_idx = in_shadow_idx + (s == (uint32_t)in_shadow_idx ? 1 : -1);
			ShadowAtlas::Quadrant::Shadow *omni_shadow = &in_shadow_atlas->quadrants[in_quadrant].shadows.write[omni_shadow_idx];
			omni_shadow->version = 0;
			omni_shadow->owner = RID();
		}

		in_shadow_atlas->shadow_owners.erase(in_shadow->owner);
		in_shadow->version = 0;
		in_shadow->owner = RID();
		sli->shadow_atlases.erase(in_atlas);
	}
}

void LightStorage::shadow_atlas_update(RID in_atlas) {
	ShadowAtlas *shadow_atlas = shadow_atlas_owner.get_or_null(in_atlas);
	RETURN_IF_NULL(shadow_atlas);

	_update_shadow_atlas(shadow_atlas);
}

RenderingDevice::DataFormat LightStorage::get_shadow_atlas_depth_format(bool in_16_bits) {
	return in_16_bits ? RenderingDevice::DATA_FORMAT_D16_UNORM : RenderingDevice::DATA_FORMAT_D32_SFLOAT;
}

uint32_t LightStorage::get_shadow_atlas_depth_usage_bits() {
	return RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
}

/* DIRECTIONAL SHADOW */

void LightStorage::update_directional_shadow_atlas() {
	if (directional_shadow.depth.is_null() && directional_shadow.size > 0) {
		RenderingDevice::TextureFormat tf;
		tf.format = get_shadow_atlas_depth_format(directional_shadow.use_16_bits);
		tf.width = directional_shadow.size;
		tf.height = directional_shadow.size;
		tf.usage_bits = get_shadow_atlas_depth_usage_bits();

		directional_shadow.depth = RenderingDevice::get_singleton()->texture_create(tf, RenderingDevice::TextureView());
		Vector<RID> fb_tex;
		fb_tex.push_back(directional_shadow.depth);
		directional_shadow.fb = RenderingDevice::get_singleton()->framebuffer_create(fb_tex);
	}
}
void LightStorage::directional_shadow_atlas_set_size(int in_size_arg, bool in_16_bits) {
	in_size_arg = Math::nearest_power_of_2_templated(in_size_arg);

	if (directional_shadow.size == in_size_arg && directional_shadow.use_16_bits == in_16_bits) {
		return;
	}

	directional_shadow.size = in_size_arg;
	directional_shadow.use_16_bits = in_16_bits;

	if (directional_shadow.depth.is_valid()) {
		RenderingDevice::get_singleton()->free_rid(directional_shadow.depth);
		directional_shadow.depth = RID();
		RendererSceneRenderRD::get_singleton()->base_uniforms_changed();
	}
}

void LightStorage::set_directional_shadow_count(int in_count) {
	directional_shadow.light_count = in_count;
	directional_shadow.current_light = 0;
}

static Rect2i _get_directional_shadow_rect(int in_size_arg, int in_shadow_count, int in_shadow_index) {
	int split_h = 1;
	int split_v = 1;

	while (split_h * split_v < in_shadow_count) {
		if (split_h == split_v) {
			split_h <<= 1;
		} else {
			split_v <<= 1;
		}
	}

	Rect2i rect(0, 0, in_size_arg, in_size_arg);
	rect.size.width /= split_h;
	rect.size.height /= split_v;

	rect.position.x = rect.size.width * (in_shadow_index % split_h);
	rect.position.y = rect.size.height * (in_shadow_index / split_h);

	return rect;
}

Rect2i LightStorage::get_directional_shadow_rect() {
	return _get_directional_shadow_rect(directional_shadow.size, directional_shadow.light_count, directional_shadow.current_light);
}

int LightStorage::get_directional_light_shadow_size(RID in_light_instance) {
	RETURN_VALUE_IF(directional_shadow.light_count == 0, 0);

	Rect2i r = _get_directional_shadow_rect(directional_shadow.size, directional_shadow.light_count, 0);

	LightInstance *light_instance = light_instance_owner.get_or_null(in_light_instance);
	RETURN_VALUE_IF_NULL(light_instance, 0);

	switch (light_directional_get_shadow_mode(light_instance->light)) {
		case RenderingSystemEnums::LIGHT_DIRECTIONAL_SHADOW_ORTHOGONAL:
			break; //none
		case RenderingSystemEnums::LIGHT_DIRECTIONAL_SHADOW_PARALLEL_2_SPLITS:
			r.size.height /= 2;
			break;
		case RenderingSystemEnums::LIGHT_DIRECTIONAL_SHADOW_PARALLEL_4_SPLITS:
			r.size /= 2;
			break;
	}

	return MAX(r.size.width, r.size.height);
}

/* SHADOW CUBEMAPS */

LightStorage::ShadowCubemap *LightStorage::_get_shadow_cubemap(int in_size_arg) {
	if (!shadow_cubemaps.has(in_size_arg)) {
		ShadowCubemap sc;
		{
			RenderingDevice::TextureFormat tf;
			tf.format = get_cubemap_depth_format();
			tf.width = in_size_arg;
			tf.height = in_size_arg;
			tf.texture_type = RenderingDevice::TEXTURE_TYPE_CUBE;
			tf.array_layers = 6;
			tf.usage_bits = get_cubemap_depth_usage_bits();
			sc.cubemap = RenderingDevice::get_singleton()->texture_create(tf, RenderingDevice::TextureView());
		}

		for (int i = 0; i < 6; i++) {
			RID side_texture = RenderingDevice::get_singleton()->texture_create_shared_from_slice(RenderingDevice::TextureView(), sc.cubemap, i, 0);
			Vector<RID> fbtex;
			fbtex.push_back(side_texture);
			sc.side_fb[i] = RenderingDevice::get_singleton()->framebuffer_create(fbtex);
		}

		shadow_cubemaps[in_size_arg] = sc;
	}

	return &shadow_cubemaps[in_size_arg];
}

RID LightStorage::get_cubemap(int in_size_arg) {
	ShadowCubemap *cubemap = _get_shadow_cubemap(in_size_arg);

	return cubemap->cubemap;
}

RID LightStorage::get_cubemap_fb(int in_size_arg, int in_pass) {
	ShadowCubemap *cubemap = _get_shadow_cubemap(in_size_arg);

	return cubemap->side_fb[in_pass];
}

RenderingDevice::DataFormat LightStorage::get_cubemap_depth_format() {
	return RenderingDevice::get_singleton()->texture_is_format_supported_for_usage(RenderingDevice::DATA_FORMAT_D32_SFLOAT, RenderingDevice::TEXTURE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT) ? RenderingDevice::DATA_FORMAT_D32_SFLOAT : RenderingDevice::DATA_FORMAT_X8_D24_UNORM_PACK32;
}

uint32_t LightStorage::get_cubemap_depth_usage_bits() {
	return RenderingDevice::TEXTURE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT;
}

bool LightStorage::get_shadow_cubemaps_used() const {
	return shadow_cubemaps_used;
}

bool LightStorage::get_shadow_dual_paraboloid_used() const {
	return shadow_dual_paraboloid_used;
}
