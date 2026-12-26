/**************************************************************************/
/*  rasterizer_scene_dummy.h                                              */

#pragma once

#include "core/containers/paged_allocator.h"
#include "systems/rendering/dummy/storage/utilities.h"
#include "systems/rendering/renderer_scene_render.h"

class Image;

template <typename T>
class TypedArray;

class RasterizerSceneDummy : public RendererSceneRender {
public:
	class GeometryInstanceDummy : public RenderGeometryInstance {
	public:
		GeometryInstanceDummy() {}

		virtual void _mark_dirty() override {}

		virtual void set_skeleton(RID in_skeleton) override {}
		virtual void set_material_override(RID in_override) override {}
		virtual void set_material_overlay(RID in_overlay) override {}
		virtual void set_surface_materials(const Vector<RID> &in_materials) override {}
		virtual void set_mesh_instance(RID in_mesh_instance) override {}
		virtual void set_transform(const Transform3D &in_transform, const AABB &in_aabb_arg, const AABB &in_transformed_aabb) override {}
		virtual void reset_motion_vectors() override {}
		virtual void set_pivot_data(float in_sorting_offset, bool in_use_aabb_center) override {}
		virtual void set_lod_bias(float in_lod_bias) override {}
		virtual void set_extra_cull_margin(float in_margin) override {}
		virtual void set_layer_mask(uint32_t in_layer_mask) override {}
		virtual void set_fade_range(bool in_enable_near, float in_near_begin, float in_near_end, bool in_enable_far, float in_far_begin, float in_far_end) override {}
		virtual void set_parent_fade_alpha(float in_alpha) override {}
		virtual void set_transparency(float in_transparency) override {}
		virtual void set_use_baked_light(bool in_enable) override {}
		virtual void set_use_dynamic_gi(bool in_enable) override {}
		virtual void set_use_lightmap(RID in_lightmap_instance, const Rect2 &in_lightmap_uv_scale, int in_lightmap_slice_index) override {}
		virtual void set_lightmap_capture(const Color *in_sh9) override {}
		virtual void set_instance_shader_uniforms_offset(int32_t in_offset_arg) override {}
		virtual void set_cast_double_sided_shadows(bool in_enable) override {}

		virtual Transform3D get_transform() override { return Transform3D(); }
		virtual AABB get_aabb() override { return AABB(); }

		virtual void clear_light_instances() override {}
		virtual void pair_light_instance(const RID in_light_instance, RenderingSystemEnums::LightType light_type, uint32_t placement_idx) override {}
		virtual void pair_reflection_probe_instances(const RID *in_reflection_probe_instances, uint32_t in_reflection_probe_instance_count) override {}
		virtual void pair_decal_instances(const RID *in_decal_instances, uint32_t in_decal_instance_count) override {}
		virtual void pair_voxel_gi_instances(const RID *in_voxel_gi_instances, uint32_t in_voxel_gi_instance_count) override {}

		virtual void set_softshadow_projector_pairing(bool in_softshadow, bool in_projector) override {}
	};

	PagedAllocator<GeometryInstanceDummy> geometry_instance_alloc;

public:
	RenderGeometryInstance *geometry_instance_create(RID in_base) override {
		RenderingSystemEnums::InstanceType type = RendererDummy::Utilities::get_singleton()->get_base_type(in_base);
		RETURN_VALUE_IF(!((1 << type) & RenderingSystemEnums::INSTANCE_GEOMETRY_MASK), nullptr);

		GeometryInstanceDummy *ginstance = geometry_instance_alloc.alloc();

		return ginstance;
	}

	void geometry_instance_free(RenderGeometryInstance *in_geometry_instance) override {
		GeometryInstanceDummy *ginstance = static_cast<GeometryInstanceDummy *>(in_geometry_instance);
		RETURN_IF_NULL(ginstance);

		geometry_instance_alloc.free(ginstance);
	}

	uint32_t geometry_instance_get_pair_mask() override { return 0; }

	virtual uint32_t get_max_lights_total() override { return 0; }
	virtual uint32_t get_max_lights_per_mesh() override { return 0; }

	/* PIPELINES */

	virtual void mesh_generate_pipelines(RID in_mesh, bool in_background_compilation) override {}
	virtual uint32_t get_pipeline_compilations(RenderingSystemEnums::PipelineSource in_source) override { return 0; }

	/* SDFGI UPDATE */

	void sdfgi_update(const Ref<RenderSceneBuffers> &in_render_buffers, RID in_environment, const Vector3 &in_world_position) override {}
	int sdfgi_get_pending_region_count(const Ref<RenderSceneBuffers> &in_render_buffers) const override { return 0; }
	AABB sdfgi_get_pending_region_bounds(const Ref<RenderSceneBuffers> &in_render_buffers, int in_region_arg) const override { return AABB(); }
	uint32_t sdfgi_get_pending_region_cascade(const Ref<RenderSceneBuffers> &in_render_buffers, int in_region_arg) const override { return 0; }

	/* SKY API */

	RID sky_allocate() override { return RID(); }
	void sky_initialize(RID in_rid) override {}
	void sky_set_radiance_size(RID in_sky, int in_radiance_size) override {}
	void sky_set_mode(RID in_sky, RenderingSystemEnums::SkyMode in_samples_arg) override {}
	void sky_set_material(RID in_sky, RID in_material) override {}
	Ref<Image> sky_bake_panorama(RID in_sky, float in_energy, bool in_bake_irradiance, const Size2i &in_size_arg) override { return Ref<Image>(); }

	/* ENVIRONMENT API */

	void environment_glow_set_use_bicubic_upscale(bool in_enable) override {}

	void environment_set_ssr_half_size(bool in_half_size) override {}

	void environment_set_ssao_quality(RenderingSystemEnums::EnvironmentSSAOQuality in_quality, bool in_half_size, float in_adaptive_target, int in_blur_passes, float in_fadeout_from, float in_fadeout_to) override {}

	void environment_set_ssil_quality(RenderingSystemEnums::EnvironmentSSILQuality in_quality, bool in_half_size, float in_adaptive_target, int in_blur_passes, float in_fadeout_from, float in_fadeout_to) override {}

	void environment_set_sdfgi_ray_count(RenderingSystemEnums::EnvironmentSDFGIRayCount in_ray_count) override {}
	void environment_set_sdfgi_frames_to_converge(RenderingSystemEnums::EnvironmentSDFGIFramesToConverge in_frames) override {}
	void environment_set_sdfgi_frames_to_update_light(RenderingSystemEnums::EnvironmentSDFGIFramesToUpdateLight in_update) override {}

	void environment_set_volumetric_fog_volume_size(int in_size_arg, int in_depth) override {}
	void environment_set_volumetric_fog_filter_active(bool in_enable) override {}

	Ref<Image> environment_bake_panorama(RID in_env, bool in_bake_irradiance, const Size2i &in_size_arg) override { return Ref<Image>(); }

	void positional_soft_shadow_filter_set_quality(RenderingSystemEnums::ShadowQuality in_quality) override {}
	void directional_soft_shadow_filter_set_quality(RenderingSystemEnums::ShadowQuality in_quality) override {}

	RID fog_volume_instance_create(RID in_fog_volume) override { return RID(); }
	void fog_volume_instance_set_transform(RID in_fog_volume_instance, const Transform3D &in_transform) override {}
	void fog_volume_instance_set_active(RID in_fog_volume_instance, bool in_active) override {}
	RID fog_volume_instance_get_volume(RID in_fog_volume_instance) const override { return RID(); }
	Vector3 fog_volume_instance_get_position(RID in_fog_volume_instance) const override { return Vector3(); }

	RID voxel_gi_instance_create(RID in_voxel_gi) override { return RID(); }
	void voxel_gi_instance_set_transform_to_data(RID in_probe, const Transform3D &in_xform) override {}
	bool voxel_gi_needs_update(RID in_probe) const override { return false; }
	void voxel_gi_update(RID in_probe, bool in_update_light_instances, const Vector<RID> &in_light_instances, const PagedArray<RenderGeometryInstance *> &in_dynamic_objects) override {}

	void voxel_gi_set_quality(RenderingSystemEnums::VoxelGIQuality) override {}

	void render_scene(const Ref<RenderSceneBuffers> &in_render_buffers, const CameraData *in_camera_data, const CameraData *in_prev_camera_data, const PagedArray<RenderGeometryInstance *> &in_instances, const PagedArray<RID> &in_lights, const PagedArray<RID> &in_reflection_probes, const PagedArray<RID> &in_voxel_gi_instances, const PagedArray<RID> &in_decals, const PagedArray<RID> &in_lightmaps, const PagedArray<RID> &in_fog_volumes, RID in_environment, RID in_camera_attributes, RID in_compositor, RID in_shadow_atlas, RID in_occluder_debug_tex, RID in_reflection_atlas, RID in_reflection_probe, int in_reflection_probe_pass, float in_screen_mesh_lod_threshold, const RenderShadowData *in_render_shadows, int in_render_shadow_count, const RenderSDFGIData *in_render_sdfgi_regions, int in_render_sdfgi_region_count, float in_window_output_max_value, const RenderSDFGIUpdateData *in_sdfgi_update_data = nullptr, RenderingSystemTypes::RenderInfo *out_info_arg = nullptr) override {}
	void render_material(const Transform3D &in_cam_transform, const Projection &in_cam_projection, bool in_cam_orthogonal, const PagedArray<RenderGeometryInstance *> &in_instances, RID in_framebuffer, const Rect2i &in_region_arg) override {}
	void render_particle_collider_heightfield(RID in_collider, const Transform3D &in_transform, const PagedArray<RenderGeometryInstance *> &in_instances) override {}

	void set_scene_pass(uint64_t in_pass) override {}
	void set_time(double in_time, double in_step_arg) override {}
	void set_debug_draw_mode(RenderingSystemEnums::ViewportDebugDraw in_debug_draw) override {}

	Ref<RenderSceneBuffers> render_buffers_create() override { return Ref<RenderSceneBuffers>(); }
	void gi_set_use_half_resolution(bool in_enable) override {}

	void screen_space_roughness_limiter_set_active(bool in_enable, float in_amount, float in_curve) override {}
	bool screen_space_roughness_limiter_is_active() const override { return false; }

	void sub_surface_scattering_set_quality(RenderingSystemEnums::SubSurfaceScatteringQuality in_quality) override {}
	void sub_surface_scattering_set_scale(float in_scale, float in_depth_scale) override {}

	TypedArray<Image> bake_render_uv2(RID in_base, const TypedArray<RID> &in_material_overrides, const Size2i &in_image_size) override;
	PackedByteArray bake_render_area_light_atlas(const TypedArray<RID> &in_area_light_textures, const TypedArray<Rect2> &in_area_light_atlas_texture_rects, const Size2i &in_size_arg, int in_mipmaps) override { return PackedByteArray(); }

	bool free(RID in_rid) override;
	void update() override {}
	void sdfgi_set_debug_probe_select(const Vector3 &in_position, const Vector3 &in_dir_arg) override {}

	virtual void decals_set_filter(RenderingSystemEnums::DecalFilter in_filter) override {}
	virtual void light_projectors_set_filter(RenderingSystemEnums::LightProjectorFilter in_filter) override {}
	virtual void lightmaps_set_bicubic_filter(bool in_enable) override {}
	virtual void material_set_use_debanding(bool in_enable) override {}

	RasterizerSceneDummy() {}
	~RasterizerSceneDummy() {}
};
