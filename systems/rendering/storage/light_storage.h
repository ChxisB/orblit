/**************************************************************************/
/*  light_storage.h                                                       */

#pragma once

#include "systems/rendering/rendering_system_enums.h"
#include "systems/rendering/storage/render_scene_buffers.h"

class RendererLightStorage {
public:
	virtual ~RendererLightStorage() {}

	/* Light API */

	virtual RID directional_light_allocate() = 0;
	virtual void directional_light_initialize(RID in_rid) = 0;

	virtual RID omni_light_allocate() = 0;
	virtual void omni_light_initialize(RID in_rid) = 0;

	virtual RID spot_light_allocate() = 0;
	virtual void spot_light_initialize(RID in_rid) = 0;

	virtual RID area_light_allocate() = 0;
	virtual void area_light_initialize(RID in_rid) = 0;

	virtual void light_free(RID in_rid) = 0;

	virtual void light_set_color(RID in_light, const Color &in_color) = 0;
	virtual void light_set_param(RID in_light, RenderingSystemEnums::LightParam in_param, float in_value) = 0;
	virtual void light_set_shadow(RID in_light, bool in_enabled) = 0;
	virtual void light_set_projector(RID in_light, RID in_texture) = 0;
	virtual void light_set_negative(RID in_light, bool in_enable) = 0;
	virtual void light_set_cull_mask(RID in_light, uint32_t in_mask_arg) = 0;
	virtual void light_set_distance_fade(RID in_light, bool in_enabled, float in_begin, float in_shadow, float in_length_arg) = 0;
	virtual void light_set_reverse_cull_face_mode(RID in_light, bool in_enabled) = 0;
	virtual void light_set_shadow_caster_mask(RID in_light, uint32_t in_caster_mask) = 0;
	virtual uint32_t light_get_shadow_caster_mask(RID in_light) const = 0;
	virtual void light_set_bake_mode(RID in_light, RenderingSystemEnums::LightBakeMode in_bake_mode) = 0;
	virtual void light_set_max_sdfgi_cascade(RID in_light, uint32_t in_cascade) = 0;
	virtual void light_set_allow_contact_shadows(RID in_light, bool in_enable) = 0;
	virtual bool light_get_allow_contact_shadows(RID in_light) const = 0;

	virtual void light_omni_set_shadow_mode(RID in_light, RenderingSystemEnums::LightOmniShadowMode in_mode) = 0;

	virtual void light_directional_set_shadow_mode(RID in_light, RenderingSystemEnums::LightDirectionalShadowMode in_mode) = 0;
	virtual void light_directional_set_blend_splits(RID in_light, bool in_enable) = 0;
	virtual bool light_directional_get_blend_splits(RID in_light) const = 0;
	virtual void light_directional_set_sky_mode(RID in_light, RenderingSystemEnums::LightDirectionalSkyMode in_mode) = 0;
	virtual RenderingSystemEnums::LightDirectionalSkyMode light_directional_get_sky_mode(RID in_light) const = 0;

	virtual RenderingSystemEnums::LightDirectionalShadowMode light_directional_get_shadow_mode(RID in_light) = 0;
	virtual RenderingSystemEnums::LightOmniShadowMode light_omni_get_shadow_mode(RID in_light) = 0;

	virtual void light_area_set_size(RID in_light, const Vector2 &in_size_arg) = 0;
	virtual Vector2 light_area_get_size(RID in_light) const = 0;
	virtual void light_area_set_normalize_energy(RID in_light, bool in_enabled) = 0;
	virtual bool light_area_get_normalize_energy(RID in_light) const = 0;
	virtual void light_area_set_texture(RID in_light, RID in_texture) = 0;
	virtual RID light_area_get_texture(RID in_light) const = 0;

	virtual bool light_has_shadow(RID in_light) const = 0;

	virtual bool light_has_projector(RID in_light) const = 0;

	virtual RenderingSystemEnums::LightType light_get_type(RID in_light) const = 0;
	virtual AABB light_get_aabb(RID in_light) const = 0;
	virtual float light_get_param(RID in_light, RenderingSystemEnums::LightParam in_param) = 0;
	virtual Color light_get_color(RID in_light) = 0;
	virtual bool light_get_reverse_cull_face_mode(RID in_light) const = 0;
	virtual RenderingSystemEnums::LightBakeMode light_get_bake_mode(RID in_light) = 0;
	virtual uint32_t light_get_max_sdfgi_cascade(RID in_light) = 0;
	virtual uint64_t light_get_version(RID in_light) const = 0;
	virtual uint32_t light_get_cull_mask(RID in_light) const = 0;

	/* LIGHT INSTANCE API */

	virtual RID light_instance_create(RID in_light) = 0;
	virtual void light_instance_free(RID in_light_instance) = 0;
	virtual void light_instance_set_transform(RID in_light_instance, const Transform3D &in_transform) = 0;
	virtual void light_instance_set_aabb(RID in_light_instance, const AABB &in_aabb_arg) = 0;
	virtual void light_instance_set_shadow_transform(RID in_light_instance, const Projection &in_projection, const Transform3D &in_transform, float in_far, float in_split, int in_pass, float in_shadow_texel_size, float in_bias_scale = 1.0, float in_range_begin = 0, const Vector2 &in_uv_scale = Vector2()) = 0;
	virtual void light_instance_mark_visible(RID in_light_instance) = 0;
	virtual bool light_instances_can_render_shadow_cube() const {
		return true;
	}
	virtual bool light_instance_is_shadow_visible_at_position(RID in_light, const Vector3 &in_position) const = 0;

	/* PROBE API */

	virtual RID reflection_probe_allocate() = 0;
	virtual void reflection_probe_initialize(RID in_rid) = 0;
	virtual void reflection_probe_free(RID in_rid) = 0;

	virtual void reflection_probe_set_update_mode(RID in_probe, RenderingSystemEnums::ReflectionProbeUpdateMode in_mode) = 0;
	virtual void reflection_probe_set_intensity(RID in_probe, float in_intensity) = 0;
	virtual void reflection_probe_set_blend_distance(RID in_probe, float in_blend_distance) = 0;
	virtual void reflection_probe_set_ambient_mode(RID in_probe, RenderingSystemEnums::ReflectionProbeAmbientMode in_mode) = 0;
	virtual void reflection_probe_set_ambient_color(RID in_probe, const Color &in_color) = 0;
	virtual void reflection_probe_set_ambient_energy(RID in_probe, float in_energy) = 0;
	virtual void reflection_probe_set_max_distance(RID in_probe, float in_distance) = 0;
	virtual void reflection_probe_set_size(RID in_probe, const Vector3 &in_size_arg) = 0;
	virtual void reflection_probe_set_origin_offset(RID in_probe, const Vector3 &in_offset_arg) = 0;
	virtual void reflection_probe_set_as_interior(RID in_probe, bool in_enable) = 0;
	virtual void reflection_probe_set_enable_box_projection(RID in_probe, bool in_enable) = 0;
	virtual void reflection_probe_set_enable_shadows(RID in_probe, bool in_enable) = 0;
	virtual void reflection_probe_set_cull_mask(RID in_probe, uint32_t in_layers) = 0;
	virtual void reflection_probe_set_reflection_mask(RID in_probe, uint32_t in_layers) = 0;
	virtual void reflection_probe_set_mesh_lod_threshold(RID in_probe, float in_ratio) = 0;

	virtual AABB reflection_probe_get_aabb(RID in_probe) const = 0;
	virtual RenderingSystemEnums::ReflectionProbeUpdateMode reflection_probe_get_update_mode(RID in_probe) const = 0;
	virtual uint32_t reflection_probe_get_cull_mask(RID in_probe) const = 0;
	virtual uint32_t reflection_probe_get_reflection_mask(RID in_probe) const = 0;
	virtual Vector3 reflection_probe_get_size(RID in_probe) const = 0;
	virtual Vector3 reflection_probe_get_origin_offset(RID in_probe) const = 0;
	virtual float reflection_probe_get_origin_max_distance(RID in_probe) const = 0;
	virtual bool reflection_probe_renders_shadows(RID in_probe) const = 0;
	virtual float reflection_probe_get_mesh_lod_threshold(RID in_probe) const = 0;

	/* REFLECTION ATLAS */

	virtual RID reflection_atlas_create() = 0;
	virtual void reflection_atlas_free(RID in_ref_atlas) = 0;
	virtual void reflection_atlas_set_size(RID in_ref_atlas, int in_reflection_size, int in_reflection_count) = 0;
	virtual int reflection_atlas_get_size(RID in_ref_atlas) const = 0;

	/* REFLECTION PROBE INSTANCE */

	virtual RID reflection_probe_instance_create(RID in_probe) = 0;
	virtual void reflection_probe_instance_free(RID in_instance) = 0;
	virtual void reflection_probe_instance_set_transform(RID in_instance, const Transform3D &in_transform) = 0;
	virtual bool reflection_probe_has_atlas_index(RID in_instance) = 0;
	virtual void reflection_probe_release_atlas_index(RID in_instance) = 0;
	virtual bool reflection_probe_instance_needs_redraw(RID in_instance) = 0;
	virtual bool reflection_probe_instance_has_reflection(RID in_instance) = 0;
	virtual bool reflection_probe_instance_begin_render(RID in_instance, RID in_reflection_atlas) = 0;
	virtual bool reflection_probe_instance_end_render(RID in_instance, RID in_reflection_atlas) = 0;
	virtual Ref<RenderSceneBuffers> reflection_probe_atlas_get_render_buffers(RID in_reflection_atlas) = 0;
	virtual bool reflection_probe_instance_postprocess_step(RID in_instance) = 0;

	/* LIGHTMAP  */

	virtual RID lightmap_allocate() = 0;
	virtual void lightmap_initialize(RID in_rid) = 0;
	virtual void lightmap_free(RID in_rid) = 0;

	virtual void lightmap_set_textures(RID in_lightmap, RID in_light, bool in_uses_spherical_haromics) = 0;
	virtual void lightmap_set_probe_bounds(RID in_lightmap, const AABB &in_bounds_arg) = 0;
	virtual void lightmap_set_probe_interior(RID in_lightmap, bool in_interior) = 0;
	virtual void lightmap_set_probe_capture_data(RID in_lightmap, const PackedVector3Array &in_points_arg, const PackedColorArray &in_point_sh, const PackedInt32Array &in_tetrahedra, const PackedInt32Array &in_bsp_tree) = 0;
	virtual void lightmap_set_baked_exposure_normalization(RID in_lightmap, float in_exposure) = 0;
	virtual PackedVector3Array lightmap_get_probe_capture_points(RID in_lightmap) const = 0;
	virtual PackedColorArray lightmap_get_probe_capture_sh(RID in_lightmap) const = 0;
	virtual PackedInt32Array lightmap_get_probe_capture_tetrahedra(RID in_lightmap) const = 0;
	virtual PackedInt32Array lightmap_get_probe_capture_bsp_tree(RID in_lightmap) const = 0;
	virtual AABB lightmap_get_aabb(RID in_lightmap) const = 0;
	virtual void lightmap_tap_sh_light(RID in_lightmap, const Vector3 &in_point, Color *out_sh) = 0;
	virtual bool lightmap_is_interior(RID in_lightmap) const = 0;
	virtual void lightmap_set_probe_capture_update_speed(float in_speed) = 0;
	virtual float lightmap_get_probe_capture_update_speed() const = 0;

	virtual void lightmap_set_shadowmask_textures(RID in_lightmap, RID in_shadow) = 0;
	virtual RenderingSystemEnums::ShadowmaskMode lightmap_get_shadowmask_mode(RID in_lightmap) = 0;
	virtual void lightmap_set_shadowmask_mode(RID in_lightmap, RenderingSystemEnums::ShadowmaskMode in_mode) = 0;
	virtual float lightmap_get_specular_intensity(RID in_lightmap) = 0;
	virtual void lightmap_set_specular_intensity(RID in_lightmap, float in_intensity) = 0;

	/* LIGHTMAP INSTANCE */

	virtual RID lightmap_instance_create(RID in_lightmap) = 0;
	virtual void lightmap_instance_free(RID in_lightmap) = 0;
	virtual void lightmap_instance_set_transform(RID in_lightmap, const Transform3D &in_transform) = 0;

	/* SHADOW ATLAS */

	virtual RID shadow_atlas_create() = 0;
	virtual void shadow_atlas_free(RID in_atlas) = 0;

	virtual void shadow_atlas_set_size(RID in_atlas, int in_size_arg, bool in_use_16_bits = true) = 0;
	virtual void shadow_atlas_set_quadrant_subdivision(RID in_atlas, int in_quadrant, int in_subdivision) = 0;
	virtual bool shadow_atlas_update_light(RID in_atlas, RID in_light_instance, float in_coverage, uint64_t in_light_version) = 0;

	virtual void shadow_atlas_update(RID in_atlas) = 0;

	virtual void directional_shadow_atlas_set_size(int in_size_arg, bool in_16_bits = true) = 0;
	virtual int get_directional_light_shadow_size(RID in_light_instance) = 0;
	virtual void set_directional_shadow_count(int in_count) = 0;
};
