/**************************************************************************/
/*  light_storage.h                                                       */

#pragma once

#ifdef GLES3_ENABLED

#include "backends/opengl/storage/texture_storage.h"
#include "core/containers/local_vector.h"
#include "core/containers/rid_owner.h"
#include "systems/rendering/storage/light_storage.h"
#include "systems/rendering/storage/utilities.h"

#include <platform_gl.h>

class RenderSceneBuffersGLES3;

namespace GLES3 {

/* LIGHT */

struct Light {
	RenderingSystemEnums::LightType type;
	float param[RenderingSystemEnums::LIGHT_PARAM_MAX];
	Color color = Color(1, 1, 1, 1);
	RID projector;
	bool shadow = false;
	bool negative = false;
	bool reverse_cull = false;
	RenderingSystemEnums::LightBakeMode bake_mode = RenderingSystemEnums::LIGHT_BAKE_DYNAMIC;
	uint32_t max_sdfgi_cascade = 2;
	uint32_t cull_mask = 0xFFFFFFFF;
	uint32_t shadow_caster_mask = 0xFFFFFFFF;
	bool distance_fade = false;
	real_t distance_fade_begin = 40.0;
	real_t distance_fade_shadow = 50.0;
	real_t distance_fade_length = 10.0;
	RenderingSystemEnums::LightOmniShadowMode omni_shadow_mode = RenderingSystemEnums::LIGHT_OMNI_SHADOW_DUAL_PARABOLOID;
	RenderingSystemEnums::LightDirectionalShadowMode directional_shadow_mode = RenderingSystemEnums::LIGHT_DIRECTIONAL_SHADOW_ORTHOGONAL;
	bool directional_blend_splits = false;
	RenderingSystemEnums::LightDirectionalSkyMode directional_sky_mode = RenderingSystemEnums::LIGHT_DIRECTIONAL_SKY_MODE_LIGHT_AND_SKY;
	Vector2 area_size = Vector2(1, 1);
	bool area_normalize_energy = true;
	RID area_texture;
	uint64_t version = 0;
	bool allow_contact_shadows = true;

	Dependency dependency;
};

/* Light instance */
struct LightInstance {
	struct ShadowTransform {
		Projection camera;
		Transform3D transform;
		float farplane;
		float split;
		float bias_scale;
		float shadow_texel_size;
		float range_begin;
		Rect2 atlas_rect;
		Vector2 uv_scale;
	};

	ShadowTransform shadow_transform[6];
	RenderingSystemEnums::LightType light_type = RenderingSystemEnums::LIGHT_DIRECTIONAL;

	AABB aabb;
	RID self;
	RID light;
	Transform3D transform;

	uint64_t shadow_pass = 0;
	uint64_t last_scene_pass = 0;
	uint64_t last_scene_shadow_pass = 0;
	uint64_t last_pass = 0;
	uint32_t cull_mask = 0;
	uint32_t light_directional_index = 0;

	Rect2 directional_rect;

	HashSet<RID> shadow_atlases; // Shadow atlases where this light is registered.

	int32_t gl_id = -1;
	int32_t shadow_id = -1;

	LightInstance() {}
};

/* REFLECTION PROBE */

struct ReflectionProbe {
	RenderingSystemEnums::ReflectionProbeUpdateMode update_mode = RenderingSystemEnums::REFLECTION_PROBE_UPDATE_ONCE;
	float intensity = 1.0;
	float blend_distance = 1.0;
	RenderingSystemEnums::ReflectionProbeAmbientMode ambient_mode = RenderingSystemEnums::REFLECTION_PROBE_AMBIENT_ENVIRONMENT;
	Color ambient_color;
	float ambient_color_energy = 1.0;
	float max_distance = 0;
	Vector3 size = Vector3(20, 20, 20);
	Vector3 origin_offset;
	bool interior = false;
	bool box_projection = false;
	bool enable_shadows = false;
	uint32_t cull_mask = (1 << 20) - 1;
	uint32_t reflection_mask = (1 << 20) - 1;
	float mesh_lod_threshold = 0.01;
	float baked_exposure = 1.0;

	Dependency dependency;
};

/* REFLECTION ATLAS */

struct ReflectionAtlas {
	int count = 0;
	int size = 0;

	int mipmap_count = 1; // number of mips, including original
	int mipmap_size[8];
	GLuint depth = 0;

	struct Reflection {
		RID owner;
		GLuint color = 0;
		GLuint radiance = 0;
		GLuint fbos[7];
	};
	Vector<Reflection> reflections;

	Ref<RenderSceneBuffersGLES3> render_buffers; // Further render buffers used.
};

/* REFLECTION PROBE INSTANCE */

struct ReflectionProbeInstance {
	RID probe;
	int atlas_index = -1;
	RID atlas;

	bool dirty = true;
	bool rendering = false;
	int processing_layer = 0;

	uint64_t last_pass = 0;
	uint32_t cull_mask = 0;

	Transform3D transform;
};

/* LIGHTMAP */

struct Lightmap {
	RID light_texture;
	RID shadow_texture;
	bool uses_spherical_harmonics = false;
	bool interior = false;
	AABB bounds = AABB(Vector3(), Vector3(1, 1, 1));
	float baked_exposure = 1.0;
	Vector2i light_texture_size;
	int32_t array_index = -1; //unassigned
	RenderingSystemEnums::ShadowmaskMode shadowmask_mode = RenderingSystemEnums::SHADOWMASK_MODE_NONE;
	PackedVector3Array points;
	PackedColorArray point_sh;
	PackedInt32Array tetrahedra;
	PackedInt32Array bsp_tree;
	float specular_intensity = 0.0f;

	struct BSP {
		static const int32_t EMPTY_LEAF = INT32_MIN;
		float plane[4];
		int32_t over = EMPTY_LEAF, under = EMPTY_LEAF;
	};

	Dependency dependency;
};

struct LightmapInstance {
	RID lightmap;
	Transform3D transform;
};

class LightStorage : public RendererLightStorage {
public:
	enum ShadowAtlastQuadrant : uint32_t {
		QUADRANT_SHIFT = 27,
		OMNI_LIGHT_FLAG = 1 << 26,
		SHADOW_INDEX_MASK = OMNI_LIGHT_FLAG - 1,
		SHADOW_INVALID = 0xFFFFFFFF
	};

private:
	static LightStorage *singleton;

	/* LIGHT */
	mutable RID_Owner<Light, true> light_owner;

	/* Light instance */
	mutable RID_Owner<LightInstance> light_instance_owner;

	/* REFLECTION PROBE */
	mutable RID_Owner<ReflectionProbe, true> reflection_probe_owner;

	/* REFLECTION ATLAS */
	mutable RID_Owner<ReflectionAtlas> reflection_atlas_owner;

	/* REFLECTION PROBE INSTANCE */

	mutable RID_Owner<ReflectionProbeInstance> reflection_probe_instance_owner;

	/* LIGHTMAP */
	float lightmap_probe_capture_update_speed = 4;

	mutable RID_Owner<Lightmap, true> lightmap_owner;

	/* LIGHTMAP INSTANCE */

	mutable RID_Owner<LightmapInstance> lightmap_instance_owner;

	/* SHADOW ATLAS */

	// Note: The ShadowAtlas in the OpenGL is virtual. Each light gets assigned its
	// own texture which is the same size as it would be if it were in a real atlas.
	// This allows us to maintain the same behavior as the other renderers.

	struct ShadowAtlas {
		struct Quadrant {
			uint32_t subdivision = 0;

			struct Shadow {
				RID owner;
				bool owner_is_omni = false;
				uint64_t version = 0;
				uint64_t alloc_tick = 0;

				Shadow() {}
			};

			Vector<Shadow> shadows;
			LocalVector<GLuint> textures;
			LocalVector<GLuint> fbos;

			Quadrant() {}
		} quadrants[4];

		// Ordered from smallest (worst) shadow size to largest (best).
		int size_order[4] = { 0, 1, 2, 3 };
		uint32_t smallest_subdiv = 0;

		int size = 0;
		bool use_16_bits = true;

		GLuint debug_texture = 0;
		GLuint debug_fbo = 0;

		HashMap<RID, uint32_t> shadow_owners;
	};

	uint64_t shadow_atlas_realloc_tolerance_msec = 500;
	RID_Owner<ShadowAtlas> shadow_atlas_owner;

	void _shadow_atlas_invalidate_shadow(ShadowAtlas::Quadrant::Shadow *in_shadow, RID in_atlas, ShadowAtlas *in_shadow_atlas, uint32_t in_quadrant, uint32_t in_shadow_idx);
	bool _shadow_atlas_find_shadow(ShadowAtlas *shadow_atlas, int *in_in_quadrants, int in_quadrant_count, int in_current_subdiv, uint64_t in_tick, bool in_omni, int &out_quadrant, int &out_shadow);

	/* DIRECTIONAL SHADOW */

	struct DirectionalShadow {
		GLuint depth = 0;
		GLuint fbo = 0;

		int light_count = 0;
		int size = 0;
		bool use_16_bits = true;
		int current_light = 0;
	} directional_shadow;

public:
	static LightStorage *get_singleton();

	LightStorage();
	virtual ~LightStorage();

	/* Light API */

	Light *get_light(RID in_rid) { return light_owner.get_or_null(in_rid); }
	bool owns_light(RID in_rid) { return light_owner.owns(in_rid); }

	void _light_initialize(RID in_rid, RenderingSystemEnums::LightType in_type_arg);

	virtual RID directional_light_allocate() override;
	virtual void directional_light_initialize(RID in_rid) override;
	virtual RID omni_light_allocate() override;
	virtual void omni_light_initialize(RID in_rid) override;
	virtual RID spot_light_allocate() override;
	virtual void spot_light_initialize(RID in_rid) override;
	virtual RID area_light_allocate() override;
	virtual void area_light_initialize(RID in_rid) override;

	virtual void light_free(RID in_rid) override;

	virtual void light_set_color(RID in_light, const Color &in_color) override;
	virtual void light_set_param(RID in_light, RenderingSystemEnums::LightParam in_param, float in_value) override;
	virtual void light_set_shadow(RID in_light, bool in_enabled) override;
	virtual void light_set_projector(RID in_light, RID in_texture) override;
	virtual void light_set_negative(RID in_light, bool in_enable) override;
	virtual void light_set_cull_mask(RID in_light, uint32_t in_mask_arg) override;
	virtual void light_set_distance_fade(RID in_light, bool in_enabled, float in_begin, float in_shadow, float in_length_arg) override;
	virtual void light_set_reverse_cull_face_mode(RID in_light, bool in_enabled) override;
	virtual void light_set_shadow_caster_mask(RID in_light, uint32_t in_caster_mask) override;
	virtual uint32_t light_get_shadow_caster_mask(RID in_light) const override;
	virtual void light_set_bake_mode(RID in_light, RenderingSystemEnums::LightBakeMode in_bake_mode) override;
	virtual void light_set_max_sdfgi_cascade(RID in_light, uint32_t in_cascade) override {}
	virtual void light_set_allow_contact_shadows(RID in_light, bool in_enable) override {}
	virtual bool light_get_allow_contact_shadows(RID in_light) const override { return false; }

	virtual void light_omni_set_shadow_mode(RID in_light, RenderingSystemEnums::LightOmniShadowMode in_mode) override;

	virtual void light_directional_set_shadow_mode(RID in_light, RenderingSystemEnums::LightDirectionalShadowMode in_mode) override;
	virtual void light_directional_set_blend_splits(RID in_light, bool in_enable) override;
	virtual bool light_directional_get_blend_splits(RID in_light) const override;
	virtual void light_directional_set_sky_mode(RID in_light, RenderingSystemEnums::LightDirectionalSkyMode in_mode) override;
	virtual RenderingSystemEnums::LightDirectionalSkyMode light_directional_get_sky_mode(RID in_light) const override;

	virtual void light_area_set_size(RID in_light, const Vector2 &in_size_arg) override;
	virtual Vector2 light_area_get_size(RID in_light) const override;

	virtual void light_area_set_normalize_energy(RID in_light, bool in_enabled) override;
	virtual bool light_area_get_normalize_energy(RID in_light) const override;
	virtual void light_area_set_texture(RID in_light, RID in_texture) override;
	virtual RID light_area_get_texture(RID in_light) const override;

	virtual RenderingSystemEnums::LightDirectionalShadowMode light_directional_get_shadow_mode(RID in_light) override;
	virtual RenderingSystemEnums::LightOmniShadowMode light_omni_get_shadow_mode(RID in_light) override;
	virtual RenderingSystemEnums::LightType light_get_type(RID in_light) const override {
		const Light *light = light_owner.get_or_null(in_light);
		RETURN_VALUE_IF_NULL(light, RenderingSystemEnums::LIGHT_DIRECTIONAL);

		return light->type;
	}
	virtual AABB light_get_aabb(RID in_light) const override;

	virtual float light_get_param(RID in_light, RenderingSystemEnums::LightParam in_param) override {
		const Light *light = light_owner.get_or_null(in_light);
		RETURN_VALUE_IF_NULL(light, 0);

		return light->param[in_param];
	}

	_FORCE_INLINE_ RID light_get_projector(RID in_light) {
		const Light *light = light_owner.get_or_null(in_light);
		RETURN_VALUE_IF_NULL(light, RID());

		return light->projector;
	}

	virtual Color light_get_color(RID in_light) override {
		const Light *light = light_owner.get_or_null(in_light);
		RETURN_VALUE_IF_NULL(light, Color());

		return light->color;
	}

	_FORCE_INLINE_ bool light_is_distance_fade_enabled(RID in_light) {
		const Light *light = light_owner.get_or_null(in_light);
		return light->distance_fade;
	}

	_FORCE_INLINE_ float light_get_distance_fade_begin(RID in_light) {
		const Light *light = light_owner.get_or_null(in_light);
		return light->distance_fade_begin;
	}

	_FORCE_INLINE_ float light_get_distance_fade_shadow(RID in_light) {
		const Light *light = light_owner.get_or_null(in_light);
		return light->distance_fade_shadow;
	}

	_FORCE_INLINE_ float light_get_distance_fade_length(RID in_light) {
		const Light *light = light_owner.get_or_null(in_light);
		return light->distance_fade_length;
	}

	virtual bool light_has_shadow(RID in_light) const override {
		const Light *light = light_owner.get_or_null(in_light);
		RETURN_VALUE_IF_NULL(light, RenderingSystemEnums::LIGHT_DIRECTIONAL);

		return light->shadow;
	}

	virtual bool light_has_projector(RID in_light) const override {
		const Light *light = light_owner.get_or_null(in_light);
		RETURN_VALUE_IF_NULL(light, RenderingSystemEnums::LIGHT_DIRECTIONAL);

		return TextureStorage::get_singleton()->owns_texture(light->projector);
	}

	_FORCE_INLINE_ bool light_is_negative(RID in_light) const {
		const Light *light = light_owner.get_or_null(in_light);
		RETURN_VALUE_IF_NULL(light, RenderingSystemEnums::LIGHT_DIRECTIONAL);

		return light->negative;
	}

	_FORCE_INLINE_ float light_get_transmittance_bias(RID in_light) const {
		const Light *light = light_owner.get_or_null(in_light);
		RETURN_VALUE_IF_NULL(light, 0.0);

		return light->param[RenderingSystemEnums::LIGHT_PARAM_TRANSMITTANCE_BIAS];
	}

	virtual bool light_get_reverse_cull_face_mode(RID in_light) const override {
		const Light *light = light_owner.get_or_null(in_light);
		RETURN_VALUE_IF_NULL(light, false);

		return light->reverse_cull;
	}

	virtual RenderingSystemEnums::LightBakeMode light_get_bake_mode(RID in_light) override;
	virtual uint32_t light_get_max_sdfgi_cascade(RID in_light) override { return 0; }
	virtual uint64_t light_get_version(RID in_light) const override;
	virtual uint32_t light_get_cull_mask(RID in_light) const override;

	/* LIGHT INSTANCE API */

	LightInstance *get_light_instance(RID in_rid) { return light_instance_owner.get_or_null(in_rid); }
	bool owns_light_instance(RID in_rid) { return light_instance_owner.owns(in_rid); }

	virtual RID light_instance_create(RID in_light) override;
	virtual void light_instance_free(RID in_light_instance) override;

	virtual void light_instance_set_transform(RID in_light_instance, const Transform3D &in_transform) override;
	virtual void light_instance_set_aabb(RID in_light_instance, const AABB &in_aabb_arg) override;
	virtual void light_instance_set_shadow_transform(RID in_light_instance, const Projection &in_projection, const Transform3D &in_transform, float in_far, float in_split, int in_pass, float in_shadow_texel_size, float in_bias_scale = 1.0, float in_range_begin = 0, const Vector2 &in_uv_scale = Vector2()) override;
	virtual void light_instance_mark_visible(RID in_light_instance) override;

	virtual bool light_instance_is_shadow_visible_at_position(RID in_light_instance, const Vector3 &in_position) const override {
		const LightInstance *light_instance = light_instance_owner.get_or_null(in_light_instance);
		RETURN_VALUE_IF_NULL(light_instance, false);
		const Light *light = light_owner.get_or_null(light_instance->light);
		RETURN_VALUE_IF_NULL(light, false);

		if (!light->shadow) {
			return false;
		}

		if (!light->distance_fade) {
			return true;
		}

		real_t distance = in_position.distance_to(light_instance->transform.origin);

		if (distance > light->distance_fade_shadow + light->distance_fade_length) {
			return false;
		}

		return true;
	}

	_FORCE_INLINE_ RID light_instance_get_base_light(RID in_light_instance) {
		LightInstance *li = light_instance_owner.get_or_null(in_light_instance);
		return li->light;
	}

	_FORCE_INLINE_ Transform3D light_instance_get_base_transform(RID in_light_instance) {
		LightInstance *li = light_instance_owner.get_or_null(in_light_instance);
		return li->transform;
	}

	_FORCE_INLINE_ AABB light_instance_get_base_aabb(RID in_light_instance) {
		LightInstance *li = light_instance_owner.get_or_null(in_light_instance);
		return li->aabb;
	}

	_FORCE_INLINE_ void light_instance_set_cull_mask(RID in_light_instance, uint32_t in_cull_mask) {
		LightInstance *li = light_instance_owner.get_or_null(in_light_instance);
		li->cull_mask = in_cull_mask;
	}

	_FORCE_INLINE_ uint32_t light_instance_get_cull_mask(RID in_light_instance) {
		LightInstance *li = light_instance_owner.get_or_null(in_light_instance);
		return li->cull_mask;
	}

	_FORCE_INLINE_ GLuint light_instance_get_shadow_texture(RID in_light_instance, RID in_shadow_atlas) {
#ifdef DEBUG_ENABLED
		LightInstance *li = light_instance_owner.get_or_null(in_light_instance);
		RETURN_VALUE_IF(!li->shadow_atlases.has(in_shadow_atlas), 0);
#endif
		ShadowAtlas *shadow_atlas = shadow_atlas_owner.get_or_null(in_shadow_atlas);
		RETURN_VALUE_IF_NULL(shadow_atlas, 0);
#ifdef DEBUG_ENABLED
		RETURN_VALUE_IF(!shadow_atlas->shadow_owners.has(in_light_instance), 0);
#endif
		uint32_t key = shadow_atlas->shadow_owners[in_light_instance];

		uint32_t quadrant = (key >> QUADRANT_SHIFT) & 0x3;
		uint32_t shadow = key & SHADOW_INDEX_MASK;

		RETURN_VALUE_IF(shadow >= (uint32_t)shadow_atlas->quadrants[quadrant].shadows.size(), 0);

		return shadow_atlas_get_quadrant_shadow_texture(in_shadow_atlas, quadrant, shadow);
	}

	_FORCE_INLINE_ bool light_instance_has_shadow_atlas(RID in_light_instance, RID in_shadow_atlas) {
		LightInstance *li = light_instance_owner.get_or_null(in_light_instance);
		return li->shadow_atlases.has(in_shadow_atlas);
	}

	_FORCE_INLINE_ float light_instance_get_shadow_texel_size(RID in_light_instance, RID in_shadow_atlas) {
#ifdef DEBUG_ENABLED
		LightInstance *li = light_instance_owner.get_or_null(in_light_instance);
		RETURN_VALUE_IF(!li->shadow_atlases.has(in_shadow_atlas), 0);
#endif
		ShadowAtlas *shadow_atlas = shadow_atlas_owner.get_or_null(in_shadow_atlas);
		RETURN_VALUE_IF_NULL(shadow_atlas, 0);
#ifdef DEBUG_ENABLED
		RETURN_VALUE_IF(!shadow_atlas->shadow_owners.has(in_light_instance), 0);
#endif
		uint32_t key = shadow_atlas->shadow_owners[in_light_instance];

		uint32_t quadrant = (key >> QUADRANT_SHIFT) & 0x3;

		uint32_t quadrant_size = shadow_atlas->size >> 1;

		uint32_t shadow_size = (quadrant_size / shadow_atlas->quadrants[quadrant].subdivision);

		return float(1.0) / shadow_size;
	}

	_FORCE_INLINE_ Projection light_instance_get_shadow_camera(RID in_light_instance, int in_index) {
		LightInstance *li = light_instance_owner.get_or_null(in_light_instance);
		return li->shadow_transform[in_index].camera;
	}

	_FORCE_INLINE_ Transform3D light_instance_get_shadow_transform(RID in_light_instance, int in_index) {
		LightInstance *li = light_instance_owner.get_or_null(in_light_instance);
		return li->shadow_transform[in_index].transform;
	}
	_FORCE_INLINE_ float light_instance_get_shadow_bias_scale(RID in_light_instance, int in_index) {
		LightInstance *li = light_instance_owner.get_or_null(in_light_instance);
		return li->shadow_transform[in_index].bias_scale;
	}
	_FORCE_INLINE_ float light_instance_get_shadow_range(RID in_light_instance, int in_index) {
		LightInstance *li = light_instance_owner.get_or_null(in_light_instance);
		return li->shadow_transform[in_index].farplane;
	}
	_FORCE_INLINE_ float light_instance_get_shadow_range_begin(RID in_light_instance, int in_index) {
		LightInstance *li = light_instance_owner.get_or_null(in_light_instance);
		return li->shadow_transform[in_index].range_begin;
	}

	_FORCE_INLINE_ Vector2 light_instance_get_shadow_uv_scale(RID in_light_instance, int in_index) {
		LightInstance *li = light_instance_owner.get_or_null(in_light_instance);
		return li->shadow_transform[in_index].uv_scale;
	}

	_FORCE_INLINE_ void light_instance_set_directional_shadow_atlas_rect(RID in_light_instance, int in_index, const Rect2 in_atlas_rect) {
		LightInstance *li = light_instance_owner.get_or_null(in_light_instance);
		li->shadow_transform[in_index].atlas_rect = in_atlas_rect;
	}

	_FORCE_INLINE_ Rect2 light_instance_get_directional_shadow_atlas_rect(RID in_light_instance, int in_index) {
		LightInstance *li = light_instance_owner.get_or_null(in_light_instance);
		return li->shadow_transform[in_index].atlas_rect;
	}

	_FORCE_INLINE_ float light_instance_get_directional_shadow_split(RID in_light_instance, int in_index) {
		LightInstance *li = light_instance_owner.get_or_null(in_light_instance);
		return li->shadow_transform[in_index].split;
	}

	_FORCE_INLINE_ float light_instance_get_directional_shadow_texel_size(RID in_light_instance, int in_index) {
		LightInstance *li = light_instance_owner.get_or_null(in_light_instance);
		return li->shadow_transform[in_index].shadow_texel_size;
	}

	_FORCE_INLINE_ void light_instance_set_render_pass(RID in_light_instance, uint64_t in_pass) {
		LightInstance *li = light_instance_owner.get_or_null(in_light_instance);
		li->last_pass = in_pass;
	}

	_FORCE_INLINE_ uint64_t light_instance_get_render_pass(RID in_light_instance) {
		LightInstance *li = light_instance_owner.get_or_null(in_light_instance);
		return li->last_pass;
	}

	_FORCE_INLINE_ void light_instance_set_shadow_pass(RID in_light_instance, uint64_t in_pass) {
		LightInstance *li = light_instance_owner.get_or_null(in_light_instance);
		li->last_scene_shadow_pass = in_pass;
	}

	_FORCE_INLINE_ uint64_t light_instance_get_shadow_pass(RID in_light_instance) {
		LightInstance *li = light_instance_owner.get_or_null(in_light_instance);
		return li->last_scene_shadow_pass;
	}

	_FORCE_INLINE_ void light_instance_set_directional_rect(RID in_light_instance, const Rect2 &in_directional_rect) {
		LightInstance *li = light_instance_owner.get_or_null(in_light_instance);
		li->directional_rect = in_directional_rect;
	}

	_FORCE_INLINE_ Rect2 light_instance_get_directional_rect(RID in_light_instance) {
		LightInstance *li = light_instance_owner.get_or_null(in_light_instance);
		return li->directional_rect;
	}

	_FORCE_INLINE_ RenderingSystemEnums::LightType light_instance_get_type(RID in_light_instance) {
		LightInstance *li = light_instance_owner.get_or_null(in_light_instance);
		return li->light_type;
	}

	_FORCE_INLINE_ int32_t light_instance_get_gl_id(RID in_light_instance) {
		LightInstance *li = light_instance_owner.get_or_null(in_light_instance);
		return li->gl_id;
	}

	_FORCE_INLINE_ int32_t light_instance_get_shadow_id(RID in_light_instance) {
		LightInstance *li = light_instance_owner.get_or_null(in_light_instance);
		return li->shadow_id;
	}

	/* PROBE API */

	ReflectionProbe *get_reflection_probe(RID in_rid) { return reflection_probe_owner.get_or_null(in_rid); }
	bool owns_reflection_probe(RID in_rid) { return reflection_probe_owner.owns(in_rid); }

	virtual RID reflection_probe_allocate() override;
	virtual void reflection_probe_initialize(RID in_rid) override;
	virtual void reflection_probe_free(RID in_rid) override;

	virtual void reflection_probe_set_update_mode(RID in_probe, RenderingSystemEnums::ReflectionProbeUpdateMode in_mode) override;
	virtual void reflection_probe_set_intensity(RID in_probe, float in_intensity) override;
	virtual void reflection_probe_set_blend_distance(RID in_probe, float in_blend_distance) override;
	virtual void reflection_probe_set_ambient_mode(RID in_probe, RenderingSystemEnums::ReflectionProbeAmbientMode in_mode) override;
	virtual void reflection_probe_set_ambient_color(RID in_probe, const Color &in_color) override;
	virtual void reflection_probe_set_ambient_energy(RID in_probe, float in_energy) override;
	virtual void reflection_probe_set_max_distance(RID in_probe, float in_distance) override;
	virtual void reflection_probe_set_size(RID in_probe, const Vector3 &in_size_arg) override;
	virtual void reflection_probe_set_origin_offset(RID in_probe, const Vector3 &in_offset_arg) override;
	virtual void reflection_probe_set_as_interior(RID in_probe, bool in_enable) override;
	virtual void reflection_probe_set_enable_box_projection(RID in_probe, bool in_enable) override;
	virtual void reflection_probe_set_enable_shadows(RID in_probe, bool in_enable) override;
	virtual void reflection_probe_set_cull_mask(RID in_probe, uint32_t in_layers) override;
	virtual void reflection_probe_set_reflection_mask(RID in_probe, uint32_t in_layers) override;
	virtual void reflection_probe_set_mesh_lod_threshold(RID in_probe, float in_ratio) override;
	virtual float reflection_probe_get_mesh_lod_threshold(RID in_probe) const override;

	virtual AABB reflection_probe_get_aabb(RID in_probe) const override;
	virtual RenderingSystemEnums::ReflectionProbeUpdateMode reflection_probe_get_update_mode(RID in_probe) const override;
	virtual uint32_t reflection_probe_get_cull_mask(RID in_probe) const override;
	virtual uint32_t reflection_probe_get_reflection_mask(RID in_probe) const override;
	virtual Vector3 reflection_probe_get_size(RID in_probe) const override;
	virtual Vector3 reflection_probe_get_origin_offset(RID in_probe) const override;
	virtual float reflection_probe_get_origin_max_distance(RID in_probe) const override;
	virtual bool reflection_probe_renders_shadows(RID in_probe) const override;

	Dependency *reflection_probe_get_dependency(RID in_probe) const;

	/* REFLECTION ATLAS */

	bool owns_reflection_atlas(RID in_rid) { return reflection_atlas_owner.owns(in_rid); }

	virtual RID reflection_atlas_create() override;
	virtual void reflection_atlas_free(RID in_ref_atlas) override;
	virtual int reflection_atlas_get_size(RID in_ref_atlas) const override;
	virtual void reflection_atlas_set_size(RID in_ref_atlas, int in_reflection_size, int in_reflection_count) override;

	/* REFLECTION PROBE INSTANCE */

	bool owns_reflection_probe_instance(RID in_rid) { return reflection_probe_instance_owner.owns(in_rid); }

	virtual RID reflection_probe_instance_create(RID in_probe) override;
	virtual void reflection_probe_instance_free(RID in_instance) override;
	virtual void reflection_probe_instance_set_transform(RID in_instance, const Transform3D &in_transform) override;
	virtual bool reflection_probe_has_atlas_index(RID in_instance) override;
	virtual void reflection_probe_release_atlas_index(RID in_instance) override;
	virtual bool reflection_probe_instance_needs_redraw(RID in_instance) override;
	virtual bool reflection_probe_instance_has_reflection(RID in_instance) override;
	virtual bool reflection_probe_instance_begin_render(RID in_instance, RID in_reflection_atlas) override;
	virtual bool reflection_probe_instance_end_render(RID in_instance, RID in_reflection_atlas) override;
	virtual Ref<RenderSceneBuffers> reflection_probe_atlas_get_render_buffers(RID in_reflection_atlas) override;
	virtual bool reflection_probe_instance_postprocess_step(RID in_instance) override;

	_FORCE_INLINE_ RID reflection_probe_instance_get_probe(RID in_instance) {
		ReflectionProbeInstance *rpi = reflection_probe_instance_owner.get_or_null(in_instance);
		RETURN_VALUE_IF_NULL(rpi, RID());

		return rpi->probe;
	}
	_FORCE_INLINE_ RID reflection_probe_instance_get_atlas(RID in_instance) {
		ReflectionProbeInstance *rpi = reflection_probe_instance_owner.get_or_null(in_instance);
		RETURN_VALUE_IF_NULL(rpi, RID());

		return rpi->atlas;
	}
	Transform3D reflection_probe_instance_get_transform(RID in_instance) {
		ReflectionProbeInstance *rpi = reflection_probe_instance_owner.get_or_null(in_instance);
		RETURN_VALUE_IF_NULL(rpi, Transform3D());

		return rpi->transform;
	}
	GLuint reflection_probe_instance_get_texture(RID in_instance);
	GLuint reflection_probe_instance_get_framebuffer(RID in_instance, int in_index);

	/* LIGHTMAP CAPTURE */

	Lightmap *get_lightmap(RID in_rid) { return lightmap_owner.get_or_null(in_rid); }
	bool owns_lightmap(RID in_rid) { return lightmap_owner.owns(in_rid); }

	virtual RID lightmap_allocate() override;
	virtual void lightmap_initialize(RID in_rid) override;
	virtual void lightmap_free(RID in_rid) override;

	virtual void lightmap_set_textures(RID in_lightmap, RID in_light, bool in_uses_spherical_haromics) override;
	virtual void lightmap_set_probe_bounds(RID in_lightmap, const AABB &in_bounds_arg) override;
	virtual void lightmap_set_probe_interior(RID in_lightmap, bool in_interior) override;
	virtual void lightmap_set_probe_capture_data(RID in_lightmap, const PackedVector3Array &in_points_arg, const PackedColorArray &in_point_sh, const PackedInt32Array &in_tetrahedra, const PackedInt32Array &in_bsp_tree) override;
	virtual void lightmap_set_baked_exposure_normalization(RID in_lightmap, float in_exposure) override;
	virtual PackedVector3Array lightmap_get_probe_capture_points(RID in_lightmap) const override;
	virtual PackedColorArray lightmap_get_probe_capture_sh(RID in_lightmap) const override;
	virtual PackedInt32Array lightmap_get_probe_capture_tetrahedra(RID in_lightmap) const override;
	virtual PackedInt32Array lightmap_get_probe_capture_bsp_tree(RID in_lightmap) const override;
	virtual AABB lightmap_get_aabb(RID in_lightmap) const override;
	virtual void lightmap_tap_sh_light(RID in_lightmap, const Vector3 &in_point, Color *out_sh) override;
	virtual bool lightmap_is_interior(RID in_lightmap) const override;
	virtual void lightmap_set_probe_capture_update_speed(float in_speed) override;
	virtual float lightmap_get_probe_capture_update_speed() const override;

	virtual void lightmap_set_shadowmask_textures(RID in_lightmap, RID in_shadow) override;
	virtual RenderingSystemEnums::ShadowmaskMode lightmap_get_shadowmask_mode(RID in_lightmap) override;
	virtual void lightmap_set_shadowmask_mode(RID in_lightmap, RenderingSystemEnums::ShadowmaskMode in_mode) override;
	virtual float lightmap_get_specular_intensity(RID in_lightmap) override;
	virtual void lightmap_set_specular_intensity(RID in_lightmap, float in_intensity) override;

	/* LIGHTMAP INSTANCE */

	LightmapInstance *get_lightmap_instance(RID in_rid) { return lightmap_instance_owner.get_or_null(in_rid); }
	bool owns_lightmap_instance(RID in_rid) { return lightmap_instance_owner.owns(in_rid); }

	virtual RID lightmap_instance_create(RID in_lightmap) override;
	virtual void lightmap_instance_free(RID in_lightmap) override;
	virtual void lightmap_instance_set_transform(RID in_lightmap, const Transform3D &in_transform) override;

	/* SHADOW ATLAS API */
	bool owns_shadow_atlas(RID in_rid) { return shadow_atlas_owner.owns(in_rid); }

	virtual RID shadow_atlas_create() override;
	virtual void shadow_atlas_free(RID in_atlas) override;
	virtual void shadow_atlas_set_size(RID in_atlas, int in_size_arg, bool in_16_bits = true) override;
	virtual void shadow_atlas_set_quadrant_subdivision(RID in_atlas, int in_quadrant, int in_subdivision) override;
	virtual bool shadow_atlas_update_light(RID in_atlas, RID in_light_instance, float in_coverage, uint64_t in_light_version) override;

	_FORCE_INLINE_ bool shadow_atlas_owns_light_instance(RID in_atlas, RID in_light_instance) {
		ShadowAtlas *atlas = shadow_atlas_owner.get_or_null(in_atlas);
		RETURN_VALUE_IF_NULL(atlas, false);
		return atlas->shadow_owners.has(in_light_instance);
	}
	_FORCE_INLINE_ uint32_t shadow_atlas_get_light_instance_key(RID in_atlas, RID in_light_instance) {
		ShadowAtlas *atlas = shadow_atlas_owner.get_or_null(in_atlas);
		RETURN_VALUE_IF_NULL(atlas, -1);
		return atlas->shadow_owners[in_light_instance];
	}

	_FORCE_INLINE_ int shadow_atlas_get_size(RID in_atlas) {
		ShadowAtlas *atlas = shadow_atlas_owner.get_or_null(in_atlas);
		RETURN_VALUE_IF_NULL(atlas, 0);
		return atlas->size;
	}

	_FORCE_INLINE_ GLuint shadow_atlas_get_debug_fb(RID in_atlas) {
		ShadowAtlas *atlas = shadow_atlas_owner.get_or_null(in_atlas);
		RETURN_VALUE_IF_NULL(atlas, 0);

		if (atlas->debug_fbo != 0) {
			return atlas->debug_fbo;
		}
		glGenFramebuffers(1, &atlas->debug_fbo);
		glBindFramebuffer(GL_FRAMEBUFFER, atlas->debug_fbo);

		if (atlas->debug_texture == 0) {
			atlas->debug_texture = shadow_atlas_get_debug_texture(in_atlas);
		}

		glActiveTexture(GL_TEXTURE0);
		glBindTexture(GL_TEXTURE_2D, atlas->debug_texture);

		glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, atlas->debug_texture, 0);

		glBindFramebuffer(GL_FRAMEBUFFER, GLES3::TextureStorage::system_fbo);

		return atlas->debug_fbo;
	}

	_FORCE_INLINE_ GLuint shadow_atlas_get_debug_texture(RID in_atlas) {
		ShadowAtlas *atlas = shadow_atlas_owner.get_or_null(in_atlas);
		RETURN_VALUE_IF_NULL(atlas, 0);

		if (atlas->debug_texture != 0) {
			return atlas->debug_texture;
		}

		glGenTextures(1, &atlas->debug_texture);
		glActiveTexture(GL_TEXTURE0);
		glBindTexture(GL_TEXTURE_2D, atlas->debug_texture);

		glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, atlas->size, atlas->size, 0, GL_RED, GL_UNSIGNED_INT, nullptr);

		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_SWIZZLE_R, GL_RED);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_SWIZZLE_G, GL_RED);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_SWIZZLE_B, GL_RED);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_SWIZZLE_A, GL_ONE);

		glBindTexture(GL_TEXTURE_2D, 0);

		return atlas->debug_texture;
	}

	_FORCE_INLINE_ int shadow_atlas_get_quadrant_shadows_length(RID in_atlas, uint32_t in_quadrant) {
		ShadowAtlas *atlas = shadow_atlas_owner.get_or_null(in_atlas);
		RETURN_VALUE_IF_NULL(atlas, 0);
		RETURN_VALUE_IF_BAD_UNSIGNED_INDEX(in_quadrant, 4, 0);
		return atlas->quadrants[in_quadrant].shadows.size();
	}

	_FORCE_INLINE_ uint32_t shadow_atlas_get_quadrant_shadows_allocated(RID in_atlas, uint32_t in_quadrant) {
		ShadowAtlas *atlas = shadow_atlas_owner.get_or_null(in_atlas);
		RETURN_VALUE_IF_NULL(atlas, 0);
		RETURN_VALUE_IF_BAD_UNSIGNED_INDEX(in_quadrant, 4, 0);
		return atlas->quadrants[in_quadrant].textures.size();
	}

	_FORCE_INLINE_ uint32_t shadow_atlas_get_quadrant_subdivision(RID in_atlas, uint32_t in_quadrant) {
		ShadowAtlas *atlas = shadow_atlas_owner.get_or_null(in_atlas);
		RETURN_VALUE_IF_NULL(atlas, 0);
		RETURN_VALUE_IF_BAD_UNSIGNED_INDEX(in_quadrant, 4, 0);
		return atlas->quadrants[in_quadrant].subdivision;
	}

	_FORCE_INLINE_ GLuint shadow_atlas_get_quadrant_shadow_texture(RID in_atlas, uint32_t in_quadrant, uint32_t in_shadow) {
		ShadowAtlas *atlas = shadow_atlas_owner.get_or_null(in_atlas);
		RETURN_VALUE_IF_NULL(atlas, 0);
		RETURN_VALUE_IF_BAD_UNSIGNED_INDEX(in_quadrant, 4, 0);
		RETURN_VALUE_IF_BAD_UNSIGNED_INDEX(in_shadow, atlas->quadrants[in_quadrant].textures.size(), 0);
		return atlas->quadrants[in_quadrant].textures[in_shadow];
	}

	_FORCE_INLINE_ GLuint shadow_atlas_get_quadrant_shadow_fb(RID in_atlas, uint32_t in_quadrant, uint32_t in_shadow) {
		ShadowAtlas *atlas = shadow_atlas_owner.get_or_null(in_atlas);
		RETURN_VALUE_IF_NULL(atlas, 0);
		RETURN_VALUE_IF_BAD_UNSIGNED_INDEX(in_quadrant, 4, 0);
		RETURN_VALUE_IF_BAD_UNSIGNED_INDEX(in_shadow, atlas->quadrants[in_quadrant].fbos.size(), 0);
		return atlas->quadrants[in_quadrant].fbos[in_shadow];
	}

	_FORCE_INLINE_ int shadow_atlas_get_quadrant_shadow_size(RID in_atlas, uint32_t in_quadrant) {
		ShadowAtlas *atlas = shadow_atlas_owner.get_or_null(in_atlas);
		RETURN_VALUE_IF_NULL(atlas, 0);
		RETURN_VALUE_IF_BAD_UNSIGNED_INDEX(in_quadrant, 4, 0);
		return (atlas->size >> 1) / atlas->quadrants[in_quadrant].subdivision;
	}

	_FORCE_INLINE_ bool shadow_atlas_get_quadrant_shadow_is_omni(RID in_atlas, uint32_t in_quadrant, uint32_t in_shadow) {
		ShadowAtlas *atlas = shadow_atlas_owner.get_or_null(in_atlas);
		RETURN_VALUE_IF_NULL(atlas, false);
		RETURN_VALUE_IF_BAD_UNSIGNED_INDEX(in_quadrant, 4, false);
		RETURN_VALUE_IF_BAD_UNSIGNED_INDEX(in_shadow, (uint32_t)atlas->quadrants[in_quadrant].shadows.size(), false);
		return atlas->quadrants[in_quadrant].shadows[in_shadow].owner_is_omni;
	}

	virtual void shadow_atlas_update(RID in_atlas) override;

	virtual void directional_shadow_atlas_set_size(int in_size_arg, bool in_16_bits = true) override;
	virtual int get_directional_light_shadow_size(RID in_light_instance) override;
	virtual void set_directional_shadow_count(int in_count) override;

	Rect2i get_directional_shadow_rect();
	void update_directional_shadow_atlas();

	_FORCE_INLINE_ GLuint directional_shadow_get_texture() {
		return directional_shadow.depth;
	}

	_FORCE_INLINE_ int directional_shadow_get_size() {
		return directional_shadow.size;
	}

	_FORCE_INLINE_ GLuint direction_shadow_get_fb() {
		return directional_shadow.fbo;
	}

	_FORCE_INLINE_ void directional_shadow_increase_current_light() {
		directional_shadow.current_light++;
	}
};

} // namespace GLES3

#endif // GLES3_ENABLED
