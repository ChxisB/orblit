/**************************************************************************/
/*  renderer_scene_render_rendering_device.h                                            */

#pragma once

#include "systems/rendering/renderer_compositor.h"
#include "systems/rendering/renderer_rendering_device/effects/bokeh_dof.h"
#include "systems/rendering/renderer_rendering_device/effects/copy_effects.h"
#include "systems/rendering/renderer_rendering_device/effects/debug_effects.h"
#include "systems/rendering/renderer_rendering_device/effects/fsr.h"
#include "systems/rendering/renderer_rendering_device/effects/luminance.h"
#include "systems/rendering/renderer_rendering_device/effects/resolve.h"
#include "systems/rendering/renderer_rendering_device/effects/smaa.h"
#include "systems/rendering/renderer_rendering_device/effects/tone_mapper.h"
#include "systems/rendering/renderer_rendering_device/effects/vrs.h"
#include "systems/rendering/renderer_rendering_device/environment/gi.h"
#include "systems/rendering/renderer_rendering_device/environment/sky.h"
#include "systems/rendering/renderer_rendering_device/storage_rendering_device/light_storage.h"
#include "systems/rendering/renderer_rendering_device/storage_rendering_device/render_data_rendering_device.h"
#include "systems/rendering/renderer_rendering_device/storage_rendering_device/render_scene_buffers_rendering_device.h"
#include "systems/rendering/renderer_scene_render.h"
#include "systems/rendering/rendering_device.h"
#include "systems/rendering/rendering_shader_library.h"
#include "systems/rendering/rendering_system_types.h"

#ifdef METAL_ENABLED
#include "systems/rendering/renderer_rendering_device/effects/metal_fx.h"
#endif

class RendererSceneRenderRD : public RendererSceneRender, public RenderingShaderLibrary {
	friend RendererRD::SkyRD;
	friend RendererRD::GI;

protected:
	RendererRD::ForwardIDStorage *forward_id_storage = nullptr;
	RendererRD::BokehDOF *bokeh_dof = nullptr;
	RendererRD::CopyEffects *copy_effects = nullptr;
	RendererRD::DebugEffects *debug_effects = nullptr;
	RendererRD::Luminance *luminance = nullptr;
	RendererRD::SMAA *smaa = nullptr;
	RendererRD::ToneMapper *tone_mapper = nullptr;
	RendererRD::FSR *fsr = nullptr;
	RendererRD::VRS *vrs = nullptr;
	RendererRD::Resolve *resolve_effects = nullptr;
#ifdef METAL_ENABLED
	RendererRD::MFXSpatialEffect *mfx_spatial = nullptr;
#endif
	double time = 0.0;
	double time_step = 0.0;

	/* ENVIRONMENT */

	bool glow_bicubic_upscale = false;

	bool use_physical_light_units = false;

	////////////////////////////////

	virtual RendererRD::ForwardIDStorage *create_forward_id_storage() { return heap_new(RendererRD::ForwardIDStorage); }

	void _update_vrs(Ref<RenderSceneBuffersRD> in_render_buffers);

	virtual void setup_render_buffer_data(Ref<RenderSceneBuffersRD> in_render_buffers) = 0;

	virtual void _render_scene(RenderDataRD *in_render_data, const Color &in_default_color) = 0;
	virtual void _render_buffers_debug_draw(const RenderDataRD *in_render_data);

	virtual void _render_material(const Transform3D &in_cam_transform, const Projection &in_cam_projection, bool in_cam_orthogonal, const PagedArray<RenderGeometryInstance *> &in_instances, RID in_framebuffer, const Rect2i &in_region_arg, float in_exposure_normalization) = 0;
	virtual void _render_uv2(const PagedArray<RenderGeometryInstance *> &in_instances, RID in_framebuffer, const Rect2i &in_region_arg) = 0;
	virtual void _render_sdfgi(Ref<RenderSceneBuffersRD> in_render_buffers, const Vector3i &in_from, const Vector3i &in_size_arg, const AABB &in_bounds_arg, const PagedArray<RenderGeometryInstance *> &in_instances, const RID &in_albedo_texture, const RID &in_emission_texture, const RID &in_emission_aniso_texture, const RID &in_geom_facing_texture, float in_exposure_normalization) = 0;
	virtual void _render_particle_collider_heightfield(RID in_fb, const Transform3D &in_cam_transform, const Projection &in_cam_projection, const PagedArray<RenderGeometryInstance *> &in_instances) = 0;

	void _debug_sdfgi_probes(Ref<RenderSceneBuffersRD> in_render_buffers, RID in_framebuffer, uint32_t in_view_count, const Projection *in_camera_with_transforms);

	virtual RID _render_buffers_get_normal_texture(Ref<RenderSceneBuffersRD> in_render_buffers) = 0;
	virtual RID _render_buffers_get_velocity_texture(Ref<RenderSceneBuffersRD> in_render_buffers) = 0;

	bool _needs_post_prepass_render(RenderDataRD *in_render_data, bool in_use_gi);
	void _post_prepass_render(RenderDataRD *in_render_data, bool in_use_gi);

	bool _compositor_effects_has_flag(const RenderDataRD *in_render_data, RenderingSystemEnums::CompositorEffectFlags p_flag, RenderingSystemEnums::CompositorEffectCallbackType in_callback_type = RenderingSystemEnums::COMPOSITOR_EFFECT_CALLBACK_TYPE_ANY);
	bool _has_compositor_effect(RenderingSystemEnums::CompositorEffectCallbackType in_callback_type, const RenderDataRD *in_render_data);
	void _process_compositor_effects(RenderingSystemEnums::CompositorEffectCallbackType in_callback_type, const RenderDataRD *in_render_data);
	void _render_buffers_ensure_screen_texture(const RenderDataRD *in_render_data);
	void _render_buffers_copy_screen_texture(const RenderDataRD *in_render_data);
	void _render_buffers_ensure_depth_texture(const RenderDataRD *in_render_data);
	void _render_buffers_copy_depth_texture(const RenderDataRD *in_render_data, bool in_use_msaa = false);
	void _render_buffers_post_process_and_tonemap(const RenderDataRD *in_render_data, bool in_use_msaa = false);
	void _post_process_subpass(RID in_source_texture, RID in_framebuffer, const RenderDataRD *in_render_data);
	void _disable_clear_request(const RenderDataRD *in_render_data);

	// needed for a single argument calls (material and uv2)
	PagedArrayPool<RenderGeometryInstance *> cull_argument_pool;
	PagedArray<RenderGeometryInstance *> cull_argument; //need this to exist

	RendererRD::SkyRD sky;
	RendererRD::GI gi;

	virtual void _update_shader_quality_settings() {}
	static bool _debug_draw_can_use_effects(RenderingSystemEnums::ViewportDebugDraw in_debug_draw);

private:
	RenderingSystemEnums::ViewportDebugDraw debug_draw = RenderingSystemEnums::VIEWPORT_DEBUG_DRAW_DISABLED;
	static RendererSceneRenderRD *singleton;

	/* Shadow atlas */
	RenderingSystemEnums::ShadowQuality shadows_quality = RenderingSystemEnums::SHADOW_QUALITY_MAX; //So it always updates when first set
	RenderingSystemEnums::ShadowQuality directional_shadow_quality = RenderingSystemEnums::SHADOW_QUALITY_MAX;
	float shadows_quality_radius = 1.0;
	float directional_shadow_quality_radius = 1.0;

	float *directional_penumbra_shadow_kernel = nullptr;
	float *directional_soft_shadow_kernel = nullptr;
	float *penumbra_shadow_kernel = nullptr;
	float *soft_shadow_kernel = nullptr;
	bool lightmap_filter_bicubic = false;
	int directional_penumbra_shadow_samples = 0;
	int directional_soft_shadow_samples = 0;
	int penumbra_shadow_samples = 0;
	int soft_shadow_samples = 0;
	RenderingSystemEnums::DecalFilter decals_filter = RenderingSystemEnums::DECAL_FILTER_LINEAR_MIPMAPS;
	RenderingSystemEnums::LightProjectorFilter light_projectors_filter = RenderingSystemEnums::LIGHT_PROJECTOR_FILTER_LINEAR_MIPMAPS;
	bool material_use_debanding = false;

	/* RENDER BUFFERS */

	/* GI */
	bool screen_space_roughness_limiter = false;
	float screen_space_roughness_limiter_amount = 0.25;
	float screen_space_roughness_limiter_limit = 0.18;

	/* Light data */

	uint64_t scene_pass = 0;

	uint32_t max_cluster_elements = 512;

	/* Fog */
	bool fog_use_legacy_blending = false;

	/* Volumetric Fog */

	uint32_t volumetric_fog_size = 128;
	uint32_t volumetric_fog_depth = 128;
	bool volumetric_fog_filter_active = true;

public:
	static RendererSceneRenderRD *get_singleton() { return singleton; }

	/* LIGHTING */

	virtual void setup_added_reflection_probe(const Transform3D &in_transform, const Vector3 &in_half_size) {}
	virtual void setup_added_light(const RenderingSystemEnums::LightType in_type_arg, const Transform3D &in_transform, float in_radius, float in_spot_aperture, const Vector2 &in_area_size) {}
	virtual void setup_added_decal(const Transform3D &in_transform, const Vector3 &in_half_size) {}

	/* GI */

	RendererRD::GI *get_gi() { return &gi; }

	/* SKY */

	RendererRD::SkyRD *get_sky() { return &sky; }

	/* SKY API */

	virtual RID sky_allocate() override;
	virtual void sky_initialize(RID in_rid) override;

	virtual void sky_set_radiance_size(RID in_sky, int in_radiance_size) override;
	virtual void sky_set_mode(RID in_sky, RenderingSystemEnums::SkyMode in_mode) override;
	virtual void sky_set_material(RID in_sky, RID in_material) override;
	virtual Ref<Image> sky_bake_panorama(RID in_sky, float in_energy, bool in_bake_irradiance, const Size2i &in_size_arg) override;

	/* ENVIRONMENT API */

	virtual void environment_glow_set_use_bicubic_upscale(bool in_enable) override;

	virtual void environment_set_volumetric_fog_volume_size(int in_size_arg, int in_depth) override;
	virtual void environment_set_volumetric_fog_filter_active(bool in_enable) override;

	virtual void environment_set_sdfgi_ray_count(RenderingSystemEnums::EnvironmentSDFGIRayCount in_ray_count) override;
	virtual void environment_set_sdfgi_frames_to_converge(RenderingSystemEnums::EnvironmentSDFGIFramesToConverge in_frames) override;
	virtual void environment_set_sdfgi_frames_to_update_light(RenderingSystemEnums::EnvironmentSDFGIFramesToUpdateLight in_update) override;

	virtual Ref<Image> environment_bake_panorama(RID in_env, bool in_bake_irradiance, const Size2i &in_size_arg) override;

	_FORCE_INLINE_ bool is_using_physical_light_units() {
		return use_physical_light_units;
	}

	/* REFLECTION PROBE */

	virtual RID reflection_probe_create_framebuffer(RID in_color, RID in_depth);

	/* FOG VOLUMES */

	uint32_t get_volumetric_fog_size() const { return volumetric_fog_size; }
	uint32_t get_volumetric_fog_depth() const { return volumetric_fog_depth; }
	bool get_volumetric_fog_filter_active() const { return volumetric_fog_filter_active; }

	virtual RID fog_volume_instance_create(RID in_fog_volume) override;
	virtual void fog_volume_instance_set_transform(RID in_fog_volume_instance, const Transform3D &in_transform) override;
	virtual void fog_volume_instance_set_active(RID in_fog_volume_instance, bool in_active) override;
	virtual RID fog_volume_instance_get_volume(RID in_fog_volume_instance) const override;
	virtual Vector3 fog_volume_instance_get_position(RID in_fog_volume_instance) const override;

	/* gi light probes */

	virtual RID voxel_gi_instance_create(RID in_base) override;
	virtual void voxel_gi_instance_set_transform_to_data(RID in_probe, const Transform3D &in_xform) override;
	virtual bool voxel_gi_needs_update(RID in_probe) const override;
	virtual void voxel_gi_update(RID in_probe, bool in_update_light_instances, const Vector<RID> &in_light_instances, const PagedArray<RenderGeometryInstance *> &in_dynamic_objects) override;
	virtual void voxel_gi_set_quality(RenderingSystemEnums::VoxelGIQuality in_quality) override { gi.voxel_gi_quality = in_quality; }

	/* render buffers */
	virtual RenderingDevice::DataFormat _render_buffers_get_preferred_color_format();
	virtual bool _render_buffers_can_be_storage();
	virtual Ref<RenderSceneBuffers> render_buffers_create() override;
	virtual void gi_set_use_half_resolution(bool in_enable) override;

	RID render_buffers_get_default_voxel_gi_buffer();

	virtual void base_uniforms_changed() = 0;

	virtual void render_scene(const Ref<RenderSceneBuffers> &in_render_buffers, const CameraData *in_camera_data, const CameraData *in_prev_camera_data, const PagedArray<RenderGeometryInstance *> &in_instances, const PagedArray<RID> &in_lights, const PagedArray<RID> &in_reflection_probes, const PagedArray<RID> &in_voxel_gi_instances, const PagedArray<RID> &in_decals, const PagedArray<RID> &in_lightmaps, const PagedArray<RID> &in_fog_volumes, RID in_environment, RID in_camera_attributes, RID in_compositor, RID in_shadow_atlas, RID in_occluder_debug_tex, RID in_reflection_atlas, RID in_reflection_probe, int in_reflection_probe_pass, float in_screen_mesh_lod_threshold, const RenderShadowData *in_render_shadows, int in_render_shadow_count, const RenderSDFGIData *in_render_sdfgi_regions, int in_render_sdfgi_region_count, float in_window_output_max_value, const RenderSDFGIUpdateData *in_sdfgi_update_data = nullptr, RenderingSystemTypes::RenderInfo *out_render_info = nullptr) override;

	virtual void render_material(const Transform3D &in_cam_transform, const Projection &in_cam_projection, bool in_cam_orthogonal, const PagedArray<RenderGeometryInstance *> &in_instances, RID in_framebuffer, const Rect2i &in_region_arg) override;

	virtual void render_particle_collider_heightfield(RID in_collider, const Transform3D &in_transform, const PagedArray<RenderGeometryInstance *> &in_instances) override;

	virtual void set_scene_pass(uint64_t in_pass) override {
		scene_pass = in_pass;
	}
	_FORCE_INLINE_ uint64_t get_scene_pass() {
		return scene_pass;
	}

	virtual void screen_space_roughness_limiter_set_active(bool in_enable, float in_amount, float in_limit) override;
	virtual bool screen_space_roughness_limiter_is_active() const override;
	virtual float screen_space_roughness_limiter_get_amount() const;
	virtual float screen_space_roughness_limiter_get_limit() const;

	virtual void positional_soft_shadow_filter_set_quality(RenderingSystemEnums::ShadowQuality in_quality) override;
	virtual void directional_soft_shadow_filter_set_quality(RenderingSystemEnums::ShadowQuality in_quality) override;

	virtual void decals_set_filter(RenderingSystemEnums::DecalFilter in_filter) override;
	virtual void light_projectors_set_filter(RenderingSystemEnums::LightProjectorFilter in_filter) override;
	virtual void lightmaps_set_bicubic_filter(bool in_enable) override;
	virtual void material_set_use_debanding(bool in_enable) override;

	_FORCE_INLINE_ RenderingSystemEnums::ShadowQuality shadows_quality_get() const {
		return shadows_quality;
	}
	_FORCE_INLINE_ RenderingSystemEnums::ShadowQuality directional_shadow_quality_get() const {
		return directional_shadow_quality;
	}
	_FORCE_INLINE_ float shadows_quality_radius_get() const {
		return shadows_quality_radius;
	}
	_FORCE_INLINE_ float directional_shadow_quality_radius_get() const {
		return directional_shadow_quality_radius;
	}

	_FORCE_INLINE_ float *directional_penumbra_shadow_kernel_get() {
		return directional_penumbra_shadow_kernel;
	}
	_FORCE_INLINE_ float *directional_soft_shadow_kernel_get() {
		return directional_soft_shadow_kernel;
	}
	_FORCE_INLINE_ float *penumbra_shadow_kernel_get() {
		return penumbra_shadow_kernel;
	}
	_FORCE_INLINE_ float *soft_shadow_kernel_get() {
		return soft_shadow_kernel;
	}

	_FORCE_INLINE_ int directional_penumbra_shadow_samples_get() const {
		return directional_penumbra_shadow_samples;
	}
	_FORCE_INLINE_ bool lightmap_filter_bicubic_get() const {
		return lightmap_filter_bicubic;
	}
	_FORCE_INLINE_ int directional_soft_shadow_samples_get() const {
		return directional_soft_shadow_samples;
	}
	_FORCE_INLINE_ int penumbra_shadow_samples_get() const {
		return penumbra_shadow_samples;
	}
	_FORCE_INLINE_ int soft_shadow_samples_get() const {
		return soft_shadow_samples;
	}

	_FORCE_INLINE_ RenderingSystemEnums::LightProjectorFilter light_projectors_get_filter() const {
		return light_projectors_filter;
	}
	_FORCE_INLINE_ RenderingSystemEnums::DecalFilter decals_get_filter() const {
		return decals_filter;
	}

	_FORCE_INLINE_ bool material_use_debanding_get() const {
		return material_use_debanding;
	}

	_FORCE_INLINE_ bool fog_use_legacy_blending_get() const {
		return fog_use_legacy_blending;
	}

	int get_roughness_layers() const;
	bool is_using_radiance_octmap_array() const;

	virtual TypedArray<Image> bake_render_uv2(RID in_base, const TypedArray<RID> &in_material_overrides, const Size2i &in_image_size) override;
	virtual PackedByteArray bake_render_area_light_atlas(const TypedArray<RID> &in_area_light_textures, const TypedArray<Rect2> &in_area_light_atlas_texture_rects, const Size2i &in_size_arg, int in_mipmaps) override;

	virtual bool free(RID in_rid) override;

	virtual void update() override;

	virtual void set_debug_draw_mode(RenderingSystemEnums::ViewportDebugDraw in_debug_draw) override;
	_FORCE_INLINE_ RenderingSystemEnums::ViewportDebugDraw get_debug_draw_mode() const {
		return debug_draw;
	}

	virtual void set_time(double in_time, double in_step_arg) override;

	virtual void sdfgi_set_debug_probe_select(const Vector3 &in_position, const Vector3 &in_dir_arg) override;

	virtual bool is_vrs_supported() const;
	virtual bool is_dynamic_gi_supported() const;
	virtual bool is_volumetric_supported() const;
	virtual uint32_t get_max_elements() const;

	void init();

	RendererSceneRenderRD();
	~RendererSceneRenderRD();
};
