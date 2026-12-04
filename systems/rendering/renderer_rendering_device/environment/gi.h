/**************************************************************************/
/*  gi.h                                                                  */

#pragma once

#include "core/containers/local_vector.h"
#include "core/containers/rid_owner.h"
#include "systems/rendering/environment/renderer_gi.h"
#include "systems/rendering/renderer_compositor.h"
#include "systems/rendering/renderer_rendering_device/environment/sky.h"
#include "systems/rendering/renderer_rendering_device/pipeline_deferred_rendering_device.h"
#include "systems/rendering/renderer_rendering_device/shaders/environment/gi.glsl.gen.h"
#include "systems/rendering/renderer_rendering_device/shaders/environment/sdfgi_debug.glsl.gen.h"
#include "systems/rendering/renderer_rendering_device/shaders/environment/sdfgi_debug_probes.glsl.gen.h"
#include "systems/rendering/renderer_rendering_device/shaders/environment/sdfgi_direct_light.glsl.gen.h"
#include "systems/rendering/renderer_rendering_device/shaders/environment/sdfgi_integrate.glsl.gen.h"
#include "systems/rendering/renderer_rendering_device/shaders/environment/sdfgi_preprocess.glsl.gen.h"
#include "systems/rendering/renderer_rendering_device/shaders/environment/voxel_gi.glsl.gen.h"
#include "systems/rendering/renderer_rendering_device/shaders/environment/voxel_gi_debug.glsl.gen.h"
#include "systems/rendering/renderer_rendering_device/storage_rendering_device/render_buffer_custom_data_rendering_device.h"
#include "systems/rendering/renderer_scene_render.h"
#include "systems/rendering/rendering_device.h"
#include "systems/rendering/storage/utilities.h"

#define RB_SCOPE_GI CACHED_NAME("rbgi")
#define RB_SCOPE_SDFGI CACHED_NAME("sdfgi")

#define RB_TEX_AMBIENT CACHED_NAME("ambient")
#define RB_TEX_REFLECTION CACHED_NAME("reflection")

// Forward declare RenderDataRD and RendererSceneRenderRD so we can pass it into some of our methods, these classes are pretty tightly bound
class RenderDataRD;
class RendererSceneRenderRD;

namespace RendererRD {

class GI : public RendererGI {
public:
	/* VOXEL GI STORAGE */

	struct VoxelGI {
		RID octree_buffer;
		RID data_buffer;
		RID sdf_texture;

		uint32_t octree_buffer_size = 0;
		uint32_t data_buffer_size = 0;

		Vector<int> level_counts;

		int cell_count = 0;

		Transform3D to_cell_xform;
		AABB bounds;
		Vector3i octree_size;

		float dynamic_range = 2.0;
		float energy = 1.0;
		float baked_exposure = 1.0;
		float bias = 1.4;
		float normal_bias = 0.0;
		float propagation = 0.5;
		bool interior = false;
		bool use_two_bounces = true;

		uint32_t version = 1;
		uint32_t data_version = 1;

		Dependency dependency;
	};

	/* VOXEL_GI INSTANCE */

	//@TODO VoxelGIInstance is still directly used in the render code, we'll address this when we refactor the render code itself.

	struct VoxelGIInstance {
		// access to our containers
		GI *gi = nullptr;

		RID probe;
		RID texture;
		RID write_buffer;

		struct Mipmap {
			RID texture;
			RID uniform_set;
			RID second_bounce_uniform_set;
			RID write_uniform_set;
			uint32_t level;
			uint32_t cell_offset;
			uint32_t cell_count;
		};
		Vector<Mipmap> mipmaps;

		struct DynamicMap {
			RID texture; //color normally, or emission on first pass
			RID fb_depth; //actual depth buffer for the first pass, float depth for later passes
			RID depth; //actual depth buffer for the first pass, float depth for later passes
			RID normal; //normal buffer for the first pass
			RID albedo; //emission buffer for the first pass
			RID orm; //orm buffer for the first pass
			RID fb; //used for rendering, only valid on first map
			RID uniform_set;
			uint32_t size;
			int mipmap; // mipmap to write to, -1 if no mipmap assigned
		};

		Vector<DynamicMap> dynamic_maps;

		int slot = -1;
		uint32_t last_probe_version = 0;
		uint32_t last_probe_data_version = 0;

		//uint64_t last_pass = 0;
		uint32_t render_index = 0;

		bool has_dynamic_object_data = false;

		Transform3D transform;

		void update(bool in_update_light_instances, const Vector<RID> &in_light_instances, const PagedArray<RenderGeometryInstance *> &in_dynamic_objects);
		void debug(RenderingDevice::DrawListID in_draw_list, RID in_framebuffer, const Projection &in_camera_with_transform, bool in_lighting, bool in_emission, float in_alpha);
		void free_resources();
	};

private:
	static GI *singleton;

	/* VOXEL GI STORAGE */

	mutable RID_Owner<VoxelGI, true> voxel_gi_owner;

	/* VOXEL_GI INSTANCE */

	mutable RID_Owner<VoxelGIInstance> voxel_gi_instance_owner;

	struct VoxelGILight {
		uint32_t type;
		float energy;
		float radius;
		float attenuation;

		float color[3];
		float cos_spot_angle;

		float position[3];
		float inv_spot_attenuation;

		float direction[3];
		uint32_t has_shadow;

		float area_width[4];
		float area_height[4];
		float area_projector_rect[4];
	};

	struct VoxelGIPushConstant {
		int32_t limits[3];
		uint32_t stack_size;

		float emission_scale;
		float propagation;
		float dynamic_range;
		uint32_t light_count;

		uint32_t cell_offset;
		uint32_t cell_count;
		float aniso_strength;
		float cell_size;
	};

	struct VoxelGIDynamicPushConstant {
		int32_t limits[3];
		uint32_t light_count;
		int32_t x_dir[3];
		float z_base;
		int32_t y_dir[3];
		float z_sign;
		int32_t z_dir[3];
		float pos_multiplier;
		uint32_t rect_pos[2];
		uint32_t rect_size[2];
		uint32_t prev_rect_ofs[2];
		uint32_t prev_rect_size[2];
		uint32_t flip_x;
		uint32_t flip_y;
		float dynamic_range;
		uint32_t on_mipmap;
		float propagation;
		float cell_size;
		float pad[2];
	};

	VoxelGILight *voxel_gi_lights = nullptr;
	uint32_t voxel_gi_max_lights = 32;
	RID voxel_gi_lights_uniform;

	enum {
		VOXEL_GI_SHADER_VERSION_COMPUTE_LIGHT,
		VOXEL_GI_SHADER_VERSION_COMPUTE_SECOND_BOUNCE,
		VOXEL_GI_SHADER_VERSION_COMPUTE_MIPMAP,
		VOXEL_GI_SHADER_VERSION_WRITE_TEXTURE,
		VOXEL_GI_SHADER_VERSION_DYNAMIC_OBJECT_LIGHTING,
		VOXEL_GI_SHADER_VERSION_DYNAMIC_SHRINK_WRITE,
		VOXEL_GI_SHADER_VERSION_DYNAMIC_SHRINK_PLOT,
		VOXEL_GI_SHADER_VERSION_DYNAMIC_SHRINK_WRITE_PLOT,
		VOXEL_GI_SHADER_VERSION_MAX
	};

	VoxelGiShaderRD voxel_gi_shader;
	RID voxel_gi_lighting_shader_version;
	RID voxel_gi_lighting_shader_version_shaders[VOXEL_GI_SHADER_VERSION_MAX];
	PipelineDeferredRD voxel_gi_lighting_shader_version_pipelines[VOXEL_GI_SHADER_VERSION_MAX];

	enum {
		VOXEL_GI_DEBUG_COLOR,
		VOXEL_GI_DEBUG_LIGHT,
		VOXEL_GI_DEBUG_EMISSION,
		VOXEL_GI_DEBUG_LIGHT_FULL,
		VOXEL_GI_DEBUG_MAX
	};

	struct VoxelGIDebugPushConstant {
		float projection[16];
		uint32_t cell_offset;
		float dynamic_range;
		float alpha;
		uint32_t level;
		int32_t bounds[3];
		uint32_t pad;
	};

	VoxelGiDebugShaderRD voxel_gi_debug_shader;
	RID voxel_gi_debug_shader_version;
	RID voxel_gi_debug_shader_version_shaders[VOXEL_GI_DEBUG_MAX];
	PipelineCacheRD voxel_gi_debug_shader_version_pipelines[VOXEL_GI_DEBUG_MAX];
	RID voxel_gi_debug_uniform_set;

	/* SDFGI */

	struct SDFGIShader {
		enum SDFGIPreprocessShaderVersion {
			PRE_PROCESS_SCROLL,
			PRE_PROCESS_SCROLL_OCCLUSION,
			PRE_PROCESS_JUMP_FLOOD_INITIALIZE,
			PRE_PROCESS_JUMP_FLOOD_INITIALIZE_HALF,
			PRE_PROCESS_JUMP_FLOOD,
			PRE_PROCESS_JUMP_FLOOD_OPTIMIZED,
			PRE_PROCESS_JUMP_FLOOD_UPSCALE,
			PRE_PROCESS_OCCLUSION,
			PRE_PROCESS_STORE,
			PRE_PROCESS_MAX
		};

		struct PreprocessPushConstant {
			int32_t scroll[3];
			int32_t grid_size;

			int32_t probe_offset[3];
			int32_t step_size;

			int32_t half_size;
			uint32_t occlusion_index;
			int32_t cascade;
			uint32_t pad;
		};

		SdfgiPreprocessShaderRD preprocess;
		RID preprocess_shader;
		PipelineDeferredRD preprocess_pipeline[PRE_PROCESS_MAX];

		struct DebugPushConstant {
			float grid_size[3];
			uint32_t max_cascades;

			int32_t screen_size[2];
			float y_mult;

			float z_near;

			float inv_projection[3][4];
			float cam_basis[3][3];
			float cam_origin[3];
		};

		SdfgiDebugShaderRD debug;
		RID debug_shader;
		RID debug_shader_version;
		PipelineDeferredRD debug_pipeline;

		enum ProbeDebugMode {
			PROBE_DEBUG_PROBES,
			PROBE_DEBUG_PROBES_MULTIVIEW,
			PROBE_DEBUG_VISIBILITY,
			PROBE_DEBUG_VISIBILITY_MULTIVIEW,
			PROBE_DEBUG_MAX
		};

		struct DebugProbesSceneData {
			float projection[2][16];
		};

		struct DebugProbesPushConstant {
			uint32_t band_power;
			uint32_t sections_in_band;
			uint32_t band_mask;
			float section_arc;

			float grid_size[3];
			uint32_t cascade;

			uint32_t pad;
			float y_mult;
			int32_t probe_debug_index;
			int32_t probe_axis_size;
		};

		SdfgiDebugProbesShaderRD debug_probes;
		RID debug_probes_shader;
		RID debug_probes_shader_version;

		PipelineCacheRD debug_probes_pipeline[PROBE_DEBUG_MAX];

		struct Light {
			float color[3];
			float energy;

			float direction[3];
			uint32_t has_shadow;

			float position[3];
			float attenuation;

			uint32_t type;
			float cos_spot_angle;
			float inv_spot_attenuation;
			float radius;

			float area_width[4];
			float area_height[4];
			float area_projector_rect[4];
		};

		struct DirectLightPushConstant {
			float grid_size[3];
			uint32_t max_cascades;

			uint32_t cascade;
			uint32_t light_count;
			uint32_t process_offset;
			uint32_t process_increment;

			int32_t probe_axis_size;
			float bounce_feedback;
			float y_mult;
			uint32_t use_occlusion;
		};

		enum {
			DIRECT_LIGHT_MODE_STATIC,
			DIRECT_LIGHT_MODE_DYNAMIC,
			DIRECT_LIGHT_MODE_MAX
		};
		SdfgiDirectLightShaderRD direct_light;
		RID direct_light_shader;
		PipelineDeferredRD direct_light_pipeline[DIRECT_LIGHT_MODE_MAX];

		enum {
			INTEGRATE_MODE_PROCESS,
			INTEGRATE_MODE_STORE,
			INTEGRATE_MODE_SCROLL,
			INTEGRATE_MODE_SCROLL_STORE,
			INTEGRATE_MODE_MAX
		};
		struct IntegratePushConstant {
			enum {
				SKY_FLAGS_MODE_COLOR = 0x01,
				SKY_FLAGS_MODE_SKY = 0x02,
				SKY_FLAGS_ORIENTATION_SIGN = 0x04,
			};

			float grid_size[3];
			uint32_t max_cascades;

			uint32_t probe_axis_size;
			uint32_t cascade;
			uint32_t history_index;
			uint32_t history_size;

			uint32_t ray_count;
			float ray_bias;
			int32_t image_size[2];

			int32_t world_offset[3];
			uint32_t sky_flags;

			int32_t scroll[3];
			float sky_energy;

			float sky_color_or_orientation[3];
			float y_mult;

			float sky_irradiance_border_size[2];
			uint32_t store_ambient_texture;
			uint32_t pad;
		};

		SdfgiIntegrateShaderRD integrate;
		RID integrate_shader;
		PipelineDeferredRD integrate_pipeline[INTEGRATE_MODE_MAX];

		RID integrate_default_sky_uniform_set;

	} sdfgi_shader;

public:
	static GI *get_singleton() { return singleton; }

	/* GI */

	enum {
		MAX_VOXEL_GI_INSTANCES = 8
	};

	// Struct for use in render buffer
	class RenderBuffersGI : public RenderBufferCustomDataRD {
		ORBLIT_CLASS(RenderBuffersGI, RenderBufferCustomDataRD)

	private:
		RID voxel_gi_buffer;

	public:
		RID voxel_gi_textures[MAX_VOXEL_GI_INSTANCES];

		RID full_buffer;
		RID full_dispatch;
		RID full_mask;

		/* GI buffers */
		bool using_half_size_gi = false;

		RID uniform_set[RendererSceneRender::MAX_RENDER_VIEWS];
		RID scene_data_ubo;

		RID get_voxel_gi_buffer();

		virtual void configure(RenderSceneBuffersRD *in_render_buffers) override {}
		virtual void free_data() override;
	};

	/* VOXEL GI API */

	bool owns_voxel_gi(RID in_rid) { return voxel_gi_owner.owns(in_rid); }

	virtual RID voxel_gi_allocate() override;
	virtual void voxel_gi_free(RID in_voxel_gi) override;
	virtual void voxel_gi_initialize(RID in_voxel_gi) override;

	virtual void voxel_gi_allocate_data(RID in_voxel_gi, const Transform3D &in_to_cell_xform, const AABB &in_aabb_arg, const Vector3i &in_octree_size, const Vector<uint8_t> &in_octree_cells, const Vector<uint8_t> &in_data_cells, const Vector<uint8_t> &in_distance_field, const Vector<int> &in_level_counts) override;

	virtual AABB voxel_gi_get_bounds(RID in_voxel_gi) const override;
	virtual Vector3i voxel_gi_get_octree_size(RID in_voxel_gi) const override;
	virtual Vector<uint8_t> voxel_gi_get_octree_cells(RID in_voxel_gi) const override;
	virtual Vector<uint8_t> voxel_gi_get_data_cells(RID in_voxel_gi) const override;
	virtual Vector<uint8_t> voxel_gi_get_distance_field(RID in_voxel_gi) const override;

	virtual Vector<int> voxel_gi_get_level_counts(RID in_voxel_gi) const override;
	virtual Transform3D voxel_gi_get_to_cell_xform(RID in_voxel_gi) const override;

	virtual void voxel_gi_set_dynamic_range(RID in_voxel_gi, float in_range_arg) override;
	virtual float voxel_gi_get_dynamic_range(RID in_voxel_gi) const override;

	virtual void voxel_gi_set_propagation(RID in_voxel_gi, float in_range_arg) override;
	virtual float voxel_gi_get_propagation(RID in_voxel_gi) const override;

	virtual void voxel_gi_set_energy(RID in_voxel_gi, float in_energy) override;
	virtual float voxel_gi_get_energy(RID in_voxel_gi) const override;

	virtual void voxel_gi_set_baked_exposure_normalization(RID in_voxel_gi, float in_baked_exposure) override;
	virtual float voxel_gi_get_baked_exposure_normalization(RID in_voxel_gi) const override;

	virtual void voxel_gi_set_bias(RID in_voxel_gi, float in_bias) override;
	virtual float voxel_gi_get_bias(RID in_voxel_gi) const override;

	virtual void voxel_gi_set_normal_bias(RID in_voxel_gi, float in_range_arg) override;
	virtual float voxel_gi_get_normal_bias(RID in_voxel_gi) const override;

	virtual void voxel_gi_set_interior(RID in_voxel_gi, bool in_enable) override;
	virtual bool voxel_gi_is_interior(RID in_voxel_gi) const override;

	virtual void voxel_gi_set_use_two_bounces(RID in_voxel_gi, bool in_enable) override;
	virtual bool voxel_gi_is_using_two_bounces(RID in_voxel_gi) const override;

	virtual uint32_t voxel_gi_get_version(RID in_probe) const override;
	uint32_t voxel_gi_get_data_version(RID in_probe);

	RID voxel_gi_get_octree_buffer(RID in_voxel_gi) const;
	RID voxel_gi_get_data_buffer(RID in_voxel_gi) const;

	RID voxel_gi_get_sdf_texture(RID in_voxel_gi);

	Dependency *voxel_gi_get_dependency(RID in_voxel_gi) const;

	/* VOXEL_GI INSTANCE */

	_FORCE_INLINE_ RID voxel_gi_instance_get_texture(RID in_probe) {
		VoxelGIInstance *voxel_gi = voxel_gi_instance_owner.get_or_null(in_probe);
		RETURN_VALUE_IF_NULL(voxel_gi, RID());
		return voxel_gi->texture;
	}

	_FORCE_INLINE_ void voxel_gi_instance_set_render_index(RID in_probe, uint32_t in_index) {
		VoxelGIInstance *voxel_gi = voxel_gi_instance_owner.get_or_null(in_probe);
		RETURN_IF_NULL(voxel_gi);

		voxel_gi->render_index = in_index;
	}

	bool voxel_gi_instance_owns(RID in_rid) const {
		return voxel_gi_instance_owner.owns(in_rid);
	}

	void voxel_gi_instance_free(RID in_rid);

	RenderingSystemEnums::VoxelGIQuality voxel_gi_quality = RenderingSystemEnums::VOXEL_GI_QUALITY_LOW;

	/* SDFGI */

	class SDFGI : public RenderBufferCustomDataRD {
		ORBLIT_CLASS(SDFGI, RenderBufferCustomDataRD)

	public:
		enum {
			MAX_CASCADES = 8,
			CASCADE_SIZE = 128,
			PROBE_DIVISOR = 16,
			ANISOTROPY_SIZE = 6,
			MAX_DYNAMIC_LIGHTS = 128,
			MAX_STATIC_LIGHTS = 1024,
			LIGHTPROBE_OCT_SIZE = 6,
			SH_SIZE = 16
		};

		struct Cascade {
			struct UBO {
				float offset[3];
				float to_cell;
				int32_t probe_offset[3];
				uint32_t pad;
				float pad2[4];
			};

			//cascade blocks are full-size for volume (128^3), half size for albedo/emission
			RID sdf_tex;
			RID light_tex;
			RID light_aniso_0_tex;
			RID light_aniso_1_tex;

			RID light_data;
			RID light_aniso_0_data;
			RID light_aniso_1_data;

			struct SolidCell { // this struct is unused, but remains as reference for size
				uint32_t position;
				uint32_t albedo;
				uint32_t static_light;
				uint32_t static_light_aniso;
			};

			// Buffers for indirect compute dispatch.
			RID solid_cell_dispatch_buffer_storage;
			RID solid_cell_dispatch_buffer_call;
			RID solid_cell_buffer;

			RID lightprobe_history_tex;
			RID lightprobe_average_tex;

			float cell_size;
			Vector3i position;

			static const Vector3i DIRTY_ALL;
			Vector3i dirty_regions; //(0,0,0 is not dirty, negative is refresh from the end, DIRTY_ALL is refresh all.

			RID sdf_store_uniform_set;
			RID sdf_direct_light_static_uniform_set;
			RID sdf_direct_light_dynamic_uniform_set;
			RID scroll_uniform_set;
			RID scroll_occlusion_uniform_set;
			RID integrate_uniform_set;
			RID lights_buffer;

			float baked_exposure_normalization = 1.0;

			bool all_dynamic_lights_dirty = true;
		};

		// access to our containers
		GI *gi = nullptr;

		// used for rendering (voxelization)
		RID render_albedo;
		RID render_emission;
		RID render_emission_aniso;
		RID render_occlusion[8];
		RID render_geom_facing;

		RID render_sdf[2];
		RID render_sdf_half[2];

		// used for ping pong processing in cascades
		RID sdf_initialize_uniform_set;
		RID sdf_initialize_half_uniform_set;
		RID jump_flood_uniform_set[2];
		RID jump_flood_half_uniform_set[2];
		RID sdf_upscale_uniform_set;
		int upscale_jfa_uniform_set_index;
		RID occlusion_uniform_set;

		uint32_t cascade_size = 128;

		LocalVector<Cascade> cascades;

		RID lightprobe_texture;
		RID lightprobe_data;
		RID occlusion_texture;
		RID occlusion_data;
		RID ambient_texture; //integrates with volumetric fog

		RID lightprobe_history_scroll; //used for scrolling lightprobes
		RID lightprobe_average_scroll; //used for scrolling lightprobes

		uint32_t history_size = 0;
		float solid_cell_ratio = 0;
		uint32_t solid_cell_count = 0;

		int num_cascades = 6;
		float min_cell_size = 0;
		uint32_t probe_axis_count = 0; //amount of probes per axis, this is an odd number because it encloses endpoints

		RID debug_uniform_set[RendererSceneRender::MAX_RENDER_VIEWS];
		RID debug_probes_scene_data_ubo;
		RID debug_probes_uniform_set;
		RID cascades_ubo;

		bool uses_occlusion = false;
		float bounce_feedback = 0.5;
		bool reads_sky = true;
		float energy = 1.0;
		float normal_bias = 1.1;
		float probe_bias = 1.1;
		RenderingSystemEnums::EnvironmentSDFGIYScale y_scale_mode = RenderingSystemEnums::ENV_SDFGI_Y_SCALE_75_PERCENT;

		float y_mult = 1.0;

		uint32_t version = 0;
		uint32_t render_pass = 0;

		int32_t cascade_dynamic_light_count[SDFGI::MAX_CASCADES]; //used dynamically
		RID integrate_sky_uniform_set;

		virtual void configure(RenderSceneBuffersRD *in_render_buffers) override {}
		virtual void free_data() override;
		~SDFGI();

		void create(RID in_env, const Vector3 &in_world_position, uint32_t in_requested_history_size, GI *in_gi);
		void update(RID in_env, const Vector3 &in_world_position);
		void update_light();
		void update_probes(RID in_env, RendererRD::SkyRD::Sky *in_sky);
		void store_probes();
		int get_pending_region_data(int in_region_arg, Vector3i &out_local_offset, Vector3i &out_local_size, AABB &out_bounds) const;
		void update_cascades();

		void debug_draw(uint32_t in_view_count, const Projection *in_projections, const Transform3D &in_transform, int in_width_arg, int in_height_arg, RID in_render_target, RID in_texture, const Vector<RID> &in_texture_views);
		void debug_probes(RID in_framebuffer, const uint32_t in_view_count, const Projection *in_camera_with_transforms);

		void pre_process_gi(const Transform3D &in_transform, RenderDataRD *in_render_data);
		void render_region(Ref<RenderSceneBuffersRD> in_render_buffers, int in_region_arg, const PagedArray<RenderGeometryInstance *> &in_instances, float in_exposure_normalization);
		void render_static_lights(RenderDataRD *in_render_data, Ref<RenderSceneBuffersRD> in_render_buffers, uint32_t in_cascade_count, const uint32_t *in_cascade_indices, const PagedArray<RID> *in_positional_light_cull_result);
	};

	RenderingSystemEnums::EnvironmentSDFGIRayCount sdfgi_ray_count = RenderingSystemEnums::ENV_SDFGI_RAY_COUNT_16;
	RenderingSystemEnums::EnvironmentSDFGIFramesToConverge sdfgi_frames_to_converge = RenderingSystemEnums::ENV_SDFGI_CONVERGE_IN_30_FRAMES;
	RenderingSystemEnums::EnvironmentSDFGIFramesToUpdateLight sdfgi_frames_to_update_light = RenderingSystemEnums::ENV_SDFGI_UPDATE_LIGHT_IN_4_FRAMES;

	float sdfgi_solid_cell_ratio = 0.25;
	Vector3 sdfgi_debug_probe_pos;
	Vector3 sdfgi_debug_probe_dir;
	bool sdfgi_debug_probe_enabled = false;
	Vector3i sdfgi_debug_probe_index;
	uint32_t sdfgi_current_version = 0;

	/* SDFGI UPDATE */

	int sdfgi_get_lightprobe_octahedron_size() const { return SDFGI::LIGHTPROBE_OCT_SIZE; }

	virtual void sdfgi_reset() override;

	struct SDFGIData {
		float grid_size[3];
		uint32_t max_cascades;

		uint32_t use_occlusion;
		int32_t probe_axis_size;
		float probe_to_uvw;
		float normal_bias;

		float lightprobe_tex_pixel_size[3];
		float energy;

		float lightprobe_uv_offset[3];
		float y_mult;

		float occlusion_clamp[3];
		uint32_t pad3;

		float occlusion_renormalize[3];
		uint32_t pad4;

		float cascade_probe_size[3];
		uint32_t pad5;

		struct ProbeCascadeData {
			float position[3]; //offset of (0,0,0) in world coordinates
			float to_probe; // 1/bounds * grid_size
			int32_t probe_world_offset[3];
			float to_cell; // 1/bounds * grid_size
			float pad[3];
			float exposure_normalization;
		};

		ProbeCascadeData cascades[SDFGI::MAX_CASCADES];
	};

	struct VoxelGIData {
		float xform[16]; // 64 - 64

		float bounds[3]; // 12 - 76
		float dynamic_range; // 4 - 80

		float bias; // 4 - 84
		float normal_bias; // 4 - 88
		uint32_t blend_ambient; // 4 - 92
		uint32_t mipmaps; // 4 - 96

		float pad[3]; // 12 - 108
		float exposure_normalization; // 4 - 112
	};

	struct SceneData {
		float inv_projection[2][16];
		float cam_transform[16];
		float eye_offset[2][4];

		int32_t screen_size[2];
		float pad1;
		float pad2;
	};

	struct PushConstant {
		uint32_t max_voxel_gi_instances;
		uint32_t high_quality_vct;
		uint32_t orthogonal;
		uint32_t view_index;

		float proj_info[4];

		float z_near;
		float z_far;
		float pad2;
		float pad3;
	};

	RID sdfgi_ubo;

	enum Group {
		GROUP_NORMAL,
		GROUP_VRS,
	};

	enum Mode {
		MODE_VOXEL_GI,
		MODE_VOXEL_GI_WITHOUT_SAMPLER,
		MODE_SDFGI,
		MODE_COMBINED,
		MODE_COMBINED_WITHOUT_SAMPLER,
		MODE_MAX
	};

	enum ShaderSpecializations {
		SHADER_SPECIALIZATION_HALF_RES = 1 << 0,
		SHADER_SPECIALIZATION_USE_FULL_PROJECTION_MATRIX = 1 << 1,
		SHADER_SPECIALIZATION_USE_VRS = 1 << 2,
		SHADER_SPECIALIZATION_VARIATIONS = 8,
	};

	RID default_voxel_gi_buffer;

	bool half_resolution = false;
	GiShaderRD shader;
	RID shader_version;
	PipelineDeferredRD pipelines[SHADER_SPECIALIZATION_VARIATIONS][MODE_MAX];

	GI();
	~GI();

	void init(RendererRD::SkyRD *in_sky);
	void free();

	Ref<SDFGI> create_sdfgi(RID in_env, const Vector3 &in_world_position, uint32_t in_requested_history_size);

	void setup_voxel_gi_instances(RenderDataRD *in_render_data, Ref<RenderSceneBuffersRD> in_render_buffers, const Transform3D &in_transform, const PagedArray<RID> &in_voxel_gi_instances, uint32_t &out_voxel_gi_instances_used);
	void process_gi(Ref<RenderSceneBuffersRD> in_render_buffers, const RID *in_normal_roughness_slices, const RID *in_voxel_gi_buffer_slices, RID in_environment, uint32_t in_view_count, const Projection *in_projections, const Vector3 *in_eye_offsets, const Transform3D &in_cam_transform, const PagedArray<RID> &in_voxel_gi_instances);

	RID voxel_gi_instance_create(RID in_base);
	void voxel_gi_instance_set_transform_to_data(RID in_probe, const Transform3D &in_xform);
	bool voxel_gi_needs_update(RID in_probe) const;
	void voxel_gi_update(RID in_probe, bool in_update_light_instances, const Vector<RID> &in_light_instances, const PagedArray<RenderGeometryInstance *> &in_dynamic_objects);
	void debug_voxel_gi(RID in_voxel_gi, RenderingDevice::DrawListID in_draw_list, RID in_framebuffer, const Projection &in_camera_with_transform, bool in_lighting, bool in_emission, float in_alpha);

	void enable_vrs_shader_group();
};

} // namespace RendererRD
