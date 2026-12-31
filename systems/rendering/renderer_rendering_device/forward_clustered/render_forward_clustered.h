/**************************************************************************/
/*  render_forward_clustered.h                                            */

#pragma once

#include "core/containers/paged_allocator.h"
#include "systems/rendering/multi_uma_buffer.h"
#include "systems/rendering/renderer_rendering_device/cluster_builder_rendering_device.h"
#include "systems/rendering/renderer_rendering_device/effects/fsr2.h"
#include "systems/rendering/renderer_rendering_device/effects/motion_vectors_store.h"
#include "systems/rendering/renderer_rendering_device/effects/multimesh_cull.h"
#include "systems/rendering/renderer_rendering_device/effects/ss_effects.h"
#include "systems/rendering/renderer_rendering_device/effects/taa.h"
#include "systems/rendering/renderer_rendering_device/forward_clustered/scene_shader_forward_clustered.h"
#include "systems/rendering/renderer_rendering_device/renderer_scene_render_rendering_device.h"
#include "systems/rendering/renderer_rendering_device/shaders/forward_clustered/best_fit_normal.glsl.gen.h"
#include "systems/rendering/renderer_rendering_device/shaders/forward_clustered/integrate_dfg.glsl.gen.h"

#ifdef METAL_ENABLED
#include "systems/rendering/renderer_rendering_device/effects/metal_fx.h"
#endif

#define RB_SCOPE_FORWARD_CLUSTERED CACHED_NAME("forward_clustered")

#define RB_TEX_SPECULAR CACHED_NAME("specular")
#define RB_TEX_SPECULAR_MSAA CACHED_NAME("specular_msaa")
#define RB_TEX_NORMAL_ROUGHNESS CACHED_NAME("normal_roughness")
#define RB_TEX_NORMAL_ROUGHNESS_MSAA CACHED_NAME("normal_roughness_msaa")
#define RB_TEX_VOXEL_GI CACHED_NAME("voxel_gi")
#define RB_TEX_VOXEL_GI_MSAA CACHED_NAME("voxel_gi_msaa")

namespace RendererSceneRenderImplementation {

class RenderForwardClustered : public RendererSceneRenderRD {
	friend SceneShaderForwardClustered;

	enum {
		SCENE_UNIFORM_SET = 0,
		RENDER_PASS_UNIFORM_SET = 1,
		TRANSFORMS_UNIFORM_SET = 2,
		MATERIAL_UNIFORM_SET = 3,
	};

	enum {
		SDFGI_MAX_CASCADES = 8,
		MAX_VOXEL_GI_INSTANCESS = 8,
		MAX_LIGHTMAPS = 8,
		MAX_VOXEL_GI_INSTANCESS_PER_INSTANCE = 2,
		INSTANCE_DATA_BUFFER_MIN_SIZE = 4096
	};

	enum RenderListType {
		RENDER_LIST_OPAQUE, //used for opaque objects
		RENDER_LIST_MOTION, //used for opaque objects with motion
		RENDER_LIST_ALPHA, //used for transparent objects
		RENDER_LIST_SECONDARY, //used for shadows and other objects
		RENDER_LIST_MAX
	};

	/* Scene Shader */

	SceneShaderForwardClustered scene_shader;

public:
	/* Framebuffer */

	class RenderBufferDataForwardClustered : public RenderBufferCustomDataRD {
		ORBLIT_CLASS(RenderBufferDataForwardClustered, RenderBufferCustomDataRD)

	private:
		RenderSceneBuffersRD *render_buffers = nullptr;
		RendererRD::FSR2Context *fsr2_context = nullptr;
#ifdef METAL_MFXTEMPORAL_ENABLED
		RendererRD::MFXTemporalContext *mfx_temporal_context = nullptr;
#endif

	public:
		ClusterBuilderRD *cluster_builder = nullptr;

		struct SSEffectsData {
			Projection ssil_last_frame_projections[RendererSceneRender::MAX_RENDER_VIEWS];
			Transform3D ssil_last_frame_transform;

			Projection ssr_last_frame_projections[RendererSceneRender::MAX_RENDER_VIEWS];
			Transform3D ssr_last_frame_transform;

			RendererRD::SSEffects::SSILRenderBuffers ssil;
			RendererRD::SSEffects::SSAORenderBuffers ssao;
			RendererRD::SSEffects::SSRRenderBuffers ssr;
			RendererRD::SSEffects::SSCSRenderBuffers sscs;
		} ss_effects_data;

		enum DepthFrameBufferType {
			DEPTH_FB,
			DEPTH_FB_ROUGHNESS,
			DEPTH_FB_ROUGHNESS_VOXELGI
		};

		RID render_sdfgi_uniform_set;

		void ensure_specular();
		bool has_specular() const { return render_buffers->has_texture(RB_SCOPE_FORWARD_CLUSTERED, RB_TEX_SPECULAR); }
		RID get_specular() const { return render_buffers->get_texture(RB_SCOPE_FORWARD_CLUSTERED, RB_TEX_SPECULAR); }
		RID get_specular(uint32_t in_layer) { return render_buffers->get_texture_slice(RB_SCOPE_FORWARD_CLUSTERED, RB_TEX_SPECULAR, in_layer, 0); }
		RID get_specular_msaa(uint32_t in_layer) { return render_buffers->get_texture_slice(RB_SCOPE_FORWARD_CLUSTERED, RB_TEX_SPECULAR_MSAA, in_layer, 0); }

		void ensure_normal_roughness_texture();
		bool has_normal_roughness() const { return render_buffers->has_texture(RB_SCOPE_FORWARD_CLUSTERED, RB_TEX_NORMAL_ROUGHNESS); }
		RID get_normal_roughness() const { return render_buffers->get_texture(RB_SCOPE_FORWARD_CLUSTERED, RB_TEX_NORMAL_ROUGHNESS); }
		RID get_normal_roughness(uint32_t in_layer) { return render_buffers->get_texture_slice(RB_SCOPE_FORWARD_CLUSTERED, RB_TEX_NORMAL_ROUGHNESS, in_layer, 0); }
		RID get_normal_roughness_msaa() const { return render_buffers->get_texture(RB_SCOPE_FORWARD_CLUSTERED, RB_TEX_NORMAL_ROUGHNESS_MSAA); }
		RID get_normal_roughness_msaa(uint32_t in_layer) { return render_buffers->get_texture_slice(RB_SCOPE_FORWARD_CLUSTERED, RB_TEX_NORMAL_ROUGHNESS_MSAA, in_layer, 0); }

		void ensure_voxelgi();
		bool has_voxelgi() const { return render_buffers->has_texture(RB_SCOPE_FORWARD_CLUSTERED, RB_TEX_VOXEL_GI); }
		RID get_voxelgi() const { return render_buffers->get_texture(RB_SCOPE_FORWARD_CLUSTERED, RB_TEX_VOXEL_GI); }
		RID get_voxelgi(uint32_t in_layer) { return render_buffers->get_texture_slice(RB_SCOPE_FORWARD_CLUSTERED, RB_TEX_VOXEL_GI, in_layer, 0); }
		RID get_voxelgi_msaa(uint32_t in_layer) { return render_buffers->get_texture_slice(RB_SCOPE_FORWARD_CLUSTERED, RB_TEX_VOXEL_GI_MSAA, in_layer, 0); }

		void ensure_fsr2(RendererRD::FSR2Effect *in_effect);
		RendererRD::FSR2Context *get_fsr2_context() const { return fsr2_context; }

#ifdef METAL_MFXTEMPORAL_ENABLED
		bool ensure_mfx_temporal(RendererRD::MFXTemporalEffect *in_effect);
		RendererRD::MFXTemporalContext *get_mfx_temporal_context() const { return mfx_temporal_context; }
#endif

		RID get_color_only_fb();
		RID get_color_pass_fb(uint32_t in_color_pass_flags);
		RID get_depth_fb(DepthFrameBufferType in_type_arg = DEPTH_FB);
		RID get_specular_only_fb();
		RID get_velocity_only_fb();

		virtual void configure(RenderSceneBuffersRD *in_render_buffers) override;
		virtual void free_data() override;

		static RenderingDevice::DataFormat get_specular_format();
		static uint32_t get_specular_usage_bits(bool in_resolve, bool in_msaa, bool in_storage_arg);
		static RenderingDevice::DataFormat get_normal_roughness_format();
		static uint32_t get_normal_roughness_usage_bits(bool in_resolve, bool in_msaa, bool in_storage_arg);
		static RenderingDevice::DataFormat get_voxelgi_format();
		static uint32_t get_voxelgi_usage_bits(bool in_resolve, bool in_msaa, bool in_storage_arg);
	};

private:
	virtual void setup_render_buffer_data(Ref<RenderSceneBuffersRD> in_render_buffers) override;

	RID render_base_uniform_set;

	uint64_t lightmap_texture_array_version = 0xFFFFFFFF;

	void _update_render_base_uniform_set();
	RID _setup_sdfgi_render_pass_uniform_set(RID in_albedo_texture, RID in_emission_texture, RID in_emission_aniso_texture, RID in_geom_facing_texture, const RendererRD::MaterialStorage::Samplers &in_samplers, uint32_t in_uniform_buffer_index);
	RID _setup_render_pass_uniform_set(RenderListType in_render_list, const RenderDataRD *in_render_data, bool in_is_multiview, RID in_radiance_texture, const RendererRD::MaterialStorage::Samplers &in_samplers, uint32_t in_uniform_buffer_index, bool in_use_directional_shadow_atlas = false);

	struct BestFitNormal {
		BestFitNormalShaderRD shader;
		RID shader_version;
		RID pipeline;
		RID texture;
	} best_fit_normal;

	struct IntegrateDFG {
		IntegrateDfgShaderRD shader;
		RID shader_version;
		RID pipeline;
		RID texture;
	} dfg_lut;

	struct LTC {
		RID lut1_texture;
		RID lut2_texture;
	} ltc;

	enum PassMode {
		PASS_MODE_COLOR,
		PASS_MODE_SHADOW,
		PASS_MODE_SHADOW_DP,
		PASS_MODE_DEPTH,
		PASS_MODE_DEPTH_NORMAL_ROUGHNESS,
		PASS_MODE_DEPTH_NORMAL_ROUGHNESS_VOXEL_GI,
		PASS_MODE_DEPTH_MATERIAL,
		PASS_MODE_SDF,
		PASS_MODE_MAX
	};

	enum ColorPassFlags {
		COLOR_PASS_FLAG_TRANSPARENT = 1 << 0,
		COLOR_PASS_FLAG_SEPARATE_SPECULAR = 1 << 1,
		COLOR_PASS_FLAG_MULTIVIEW = 1 << 2,
		COLOR_PASS_FLAG_MOTION_VECTORS = 1 << 3,
	};

	struct GeometryInstanceSurfaceDataCache;
	struct RenderElementInfo;

	struct RenderListParameters {
		GeometryInstanceSurfaceDataCache **elements = nullptr;
		RenderElementInfo *element_info = nullptr;
		int element_count = 0;
		bool reverse_cull = false;
		PassMode pass_mode = PASS_MODE_COLOR;
		uint32_t color_pass_flags = 0;
		bool no_gi = false;
		uint32_t view_count = 1;
		RID render_pass_uniform_set;
		bool force_wireframe = false;
		Vector2 uv_offset;
		float lod_distance_multiplier = 0.0;
		float screen_mesh_lod_threshold = 0.0;
		RenderingDevice::FramebufferFormatID framebuffer_format = 0;
		uint32_t element_offset = 0;
		bool use_directional_soft_shadow = false;
		SceneShaderForwardClustered::ShaderSpecialization base_specialization = {};
		bool use_material_feedback = false;
		// The culled views the draws may use. A run of 0 draws every instance.
		uint32_t cull_slot = 0;
		uint64_t cull_run = 0;

		RenderListParameters(GeometryInstanceSurfaceDataCache **in_elements, RenderElementInfo *in_element_info, int in_element_count, bool in_reverse_cull, PassMode in_pass_mode, uint32_t in_color_pass_flags, bool in_no_gi, bool in_use_directional_soft_shadows, RID in_render_pass_uniform_set, bool in_force_wireframe = false, const Vector2 &in_uv_offset = Vector2(), float in_lod_distance_multiplier = 0.0, float in_screen_mesh_lod_threshold = 0.0, uint32_t in_view_count = 1, uint32_t in_element_offset = 0, SceneShaderForwardClustered::ShaderSpecialization in_base_specialization = {}, bool in_use_material_feedback = false) {
			elements = in_elements;
			element_info = in_element_info;
			element_count = in_element_count;
			reverse_cull = in_reverse_cull;
			pass_mode = in_pass_mode;
			color_pass_flags = in_color_pass_flags;
			no_gi = in_no_gi;
			view_count = in_view_count;
			render_pass_uniform_set = in_render_pass_uniform_set;
			force_wireframe = in_force_wireframe;
			uv_offset = in_uv_offset;
			lod_distance_multiplier = in_lod_distance_multiplier;
			screen_mesh_lod_threshold = in_screen_mesh_lod_threshold;
			element_offset = in_element_offset;
			use_directional_soft_shadow = in_use_directional_soft_shadows;
			base_specialization = in_base_specialization;
			use_material_feedback = in_use_material_feedback;
		}
	};

	struct LightmapData {
		float normal_xform_and_specular_intensity[12];
		float texture_size[2];
		float exposure_normalization;
		uint32_t flags;
	};

	struct LightmapCaptureData {
		float sh[9 * 4];
	};

	// When changing any of these enums, remember to change the corresponding enums in the shader files as well.
	enum {
		INSTANCE_DATA_FLAG_MULTIMESH_INDIRECT = 1 << 2,
		INSTANCE_DATA_FLAGS_DYNAMIC = 1 << 3,
		INSTANCE_DATA_FLAGS_NON_UNIFORM_SCALE = 1 << 4,
		INSTANCE_DATA_FLAG_USE_GI_BUFFERS = 1 << 5,
		INSTANCE_DATA_FLAG_USE_SDFGI = 1 << 6,
		INSTANCE_DATA_FLAG_USE_LIGHTMAP_CAPTURE = 1 << 7,
		INSTANCE_DATA_FLAG_USE_LIGHTMAP = 1 << 8,
		INSTANCE_DATA_FLAG_USE_SH_LIGHTMAP = 1 << 9,
		INSTANCE_DATA_FLAG_USE_VOXEL_GI = 1 << 10,
		INSTANCE_DATA_FLAG_PARTICLES = 1 << 11,
		INSTANCE_DATA_FLAG_MULTIMESH = 1 << 12,
		INSTANCE_DATA_FLAG_MULTIMESH_FORMAT_2D = 1 << 13,
		INSTANCE_DATA_FLAG_MULTIMESH_HAS_COLOR = 1 << 14,
		INSTANCE_DATA_FLAG_MULTIMESH_HAS_CUSTOM_DATA = 1 << 15,
		INSTANCE_DATA_FLAGS_PARTICLE_TRAIL_SHIFT = 16,
		INSTANCE_DATA_FLAGS_PARTICLE_TRAIL_MASK = 0xFF,
		INSTANCE_DATA_FLAGS_FADE_SHIFT = 24,
		INSTANCE_DATA_FLAGS_FADE_MASK = 0xFFUL << INSTANCE_DATA_FLAGS_FADE_SHIFT
	};

	// When changing any of these enums, remember to change the corresponding enums in the shader files as well.
	enum {
		SCREEN_SPACE_EFFECTS_FLAGS_USE_SSAO = (1 << 0),
		SCREEN_SPACE_EFFECTS_FLAGS_USE_SSIL = (1 << 1),
		SCREEN_SPACE_EFFECTS_FLAGS_USE_SSR = (1 << 2),
		SCREEN_SPACE_EFFECTS_FLAGS_RESOLVE_SSR = (1 << 3),
		SCREEN_SPACE_EFFECTS_FLAGS_USE_SSCS = (1 << 4),
	};

	struct SceneState {
		// This struct is loaded into Set 1 - Binding 1, populated at start of rendering a frame, must match with shader code
		struct UBO {
			uint32_t cluster_shift;
			uint32_t cluster_width;
			uint32_t cluster_type_size;
			uint32_t max_cluster_element_count_div_32;

			uint32_t ss_effects_flags;
			float ssao_light_affect;
			float ssao_ao_affect;
			uint32_t pad1;

			float sdf_to_bounds[16];

			int32_t sdf_offset[3];
			uint32_t pad2;

			int32_t sdf_size[3];
			uint32_t gi_upscale_for_msaa;

			uint32_t volumetric_fog_enabled;
			float volumetric_fog_inv_length;
			float volumetric_fog_detail_spread;
			uint32_t volumetric_fog_pad;
		};

		struct PushConstantUbershader {
			SceneShaderForwardClustered::ShaderSpecialization specialization;
			SceneShaderForwardClustered::UbershaderConstants constants;
		};

		struct PushConstant {
			uint32_t base_index; //
			uint32_t uv_offset; //packed
			uint32_t multimesh_motion_vectors_current_offset;
			uint32_t multimesh_motion_vectors_previous_offset;
			PushConstantUbershader ubershader;
		};

		struct InstanceData {
			float transform[12];
			float compressed_aabb_position[4];
			float compressed_aabb_size[3];
			uint32_t material_feedback_index;
			float uv_scale[4];
			uint32_t flags;
			uint32_t instance_uniforms_ofs; //base offset in global buffer for instance variables
			uint32_t gi_offset; //GI information when using lightmapping (VCT or lightmap index)
			uint32_t layer_mask;
			float prev_transform[12];
			float lightmap_uv_scale[4];
#ifdef REAL_T_IS_DOUBLE
			float model_precision[4];
			float prev_model_precision[4];
#endif

			// These setters allow us to copy the data over with operation when using floats.
			inline void set_lightmap_uv_scale(const Rect2 &in_rect_arg) {
#ifdef REAL_T_IS_DOUBLE
				lightmap_uv_scale[0] = in_rect_arg.position.x;
				lightmap_uv_scale[1] = in_rect_arg.position.y;
				lightmap_uv_scale[2] = in_rect_arg.size.x;
				lightmap_uv_scale[3] = in_rect_arg.size.y;
#else
				Rect2 *rect = reinterpret_cast<Rect2 *>(lightmap_uv_scale);
				*rect = in_rect_arg;
#endif
			}

			inline void set_compressed_aabb(const AABB &in_aabb_arg) {
#ifdef REAL_T_IS_DOUBLE
				compressed_aabb_position[0] = in_aabb_arg.position.x;
				compressed_aabb_position[1] = in_aabb_arg.position.y;
				compressed_aabb_position[2] = in_aabb_arg.position.z;

				compressed_aabb_size[0] = in_aabb_arg.size.x;
				compressed_aabb_size[1] = in_aabb_arg.size.y;
				compressed_aabb_size[2] = in_aabb_arg.size.z;
#else
				Vector3 *compressed_aabb_position_vec3 = reinterpret_cast<Vector3 *>(compressed_aabb_position);
				Vector3 *compressed_aabb_size_vec3 = reinterpret_cast<Vector3 *>(compressed_aabb_size);
				*compressed_aabb_position_vec3 = in_aabb_arg.position;
				*compressed_aabb_size_vec3 = in_aabb_arg.size;
#endif
			}

			inline void set_uv_scale(const Vector4 &in_uv_scale) {
#ifdef REAL_T_IS_DOUBLE
				uv_scale[0] = in_uv_scale.x;
				uv_scale[1] = in_uv_scale.y;
				uv_scale[2] = in_uv_scale.z;
				uv_scale[3] = in_uv_scale.w;
#else
				Vector4 *uv_scale_vec4 = reinterpret_cast<Vector4 *>(uv_scale);
				*uv_scale_vec4 = in_uv_scale;
#endif
			}
		};

		static_assert(std::is_trivially_destructible_v<InstanceData>);
		static_assert(std::is_trivially_constructible_v<InstanceData>);

		UBO ubo;

		LocalVector<RID> uniform_buffers;
		LocalVector<RID> implementation_uniform_buffers;
		uint32_t used_uniform_buffer_count = 0;

		LightmapData lightmaps[MAX_LIGHTMAPS];
		RID lightmap_ids[MAX_LIGHTMAPS];
		bool lightmap_has_sh[MAX_LIGHTMAPS];
		bool lightmap_has_specular[MAX_LIGHTMAPS];
		uint32_t lightmaps_used = 0;
		uint32_t max_lightmaps;
		RID lightmap_buffer;

		MultiUmaBuffer<1u> instance_buffer[RENDER_LIST_MAX] = { MultiUmaBuffer<1u>("RENDER_LIST_OPAQUE"), MultiUmaBuffer<1u>("RENDER_LIST_MOTION"), MultiUmaBuffer<1u>("RENDER_LIST_ALPHA"), MultiUmaBuffer<1u>("RENDER_LIST_SECONDARY") };
		InstanceData *curr_gpu_ptr[RENDER_LIST_MAX] = {};

		LightmapCaptureData *lightmap_captures = nullptr;
		uint32_t max_lightmap_captures;
		RID lightmap_capture_buffer;

		RID voxelgi_ids[MAX_VOXEL_GI_INSTANCESS];
		uint32_t voxelgis_used = 0;

		bool used_screen_texture = false;
		bool used_normal_texture = false;
		bool used_depth_texture = false;
		bool used_sss = false;
		bool used_lightmap = false;
		bool used_opaque_stencil = false;

		struct ShadowPass {
			uint32_t element_from;
			uint32_t element_count;
			PassMode pass_mode;

			RID rp_uniform_set;
			float lod_distance_multiplier;
			float screen_mesh_lod_threshold;

			RID framebuffer;
			Rect2i rect;
			bool clear_depth;
			bool flip_cull;

			uint32_t uniform_buffer_index;
			uint32_t cull_slot = 0;
		};

		LocalVector<ShadowPass> shadow_passes;

		void grow_instance_buffer(RenderListType in_render_list, uint32_t in_req_element_count, bool in_append);
	} scene_state;

	static RenderForwardClustered *singleton;

	uint32_t _setup_environment(const RenderDataRD *in_render_data, bool in_no_fog, const Size2i &in_screen_size, const Size2 &in_viewport_size, const Color &in_default_bg_color, bool in_opaque_render_buffers = false, bool in_apply_alpha_multiplier = false, bool in_pancake_shadows = false);
	void _setup_voxelgis(const PagedArray<RID> &in_voxelgis);
	void _setup_lightmaps(const RenderDataRD *in_render_data, const PagedArray<RID> &in_lightmaps, const Transform3D &in_cam_transform);

	struct RenderElementInfo {
		enum { MAX_REPEATS = (1 << 20) - 1 };
		union {
			struct {
				uint32_t lod_index : 8;
				uint32_t uses_softshadow : 1;
				uint32_t uses_projector : 1;
				uint32_t uses_forward_gi : 1;
				uint32_t uses_lightmap : 1;

				// This value is not part of the sort key as there are no more available bits.
				uint32_t uses_lightmap_specular : 1;
			};
			uint32_t value;
		};
		uint32_t repeat;
	};

	static_assert(std::is_trivially_destructible_v<RenderElementInfo>);
	static_assert(std::is_trivially_constructible_v<RenderElementInfo>);

	template <PassMode in_pass_mode, uint32_t in_color_pass_flags = 0>
	_FORCE_INLINE_ void _render_list_template(RenderingDevice::DrawListID in_draw_list, RenderingDevice::FramebufferFormatID in_framebuffer_Format, RenderListParameters *in_params, uint32_t in_from_element, uint32_t in_to_element);
	void _render_list(RenderingDevice::DrawListID in_draw_list, RenderingDevice::FramebufferFormatID in_framebuffer_Format, RenderListParameters *in_params, uint32_t in_from_element, uint32_t in_to_element);
	void _render_list_with_draw_list(RenderListParameters *in_params, RID in_framebuffer, BitField<RenderingDevice::DrawFlags> in_draw_flags = RenderingDevice::DRAW_DEFAULT_ALL, const Vector<Color> &in_clear_color_values = Vector<Color>(), float in_clear_depth_value = 0.0, uint32_t in_clear_stencil_value = 0, const Rect2 &in_region_arg = Rect2());

	void _fill_instance_data(RenderListType in_render_list, int *in_render_info = nullptr, uint32_t in_offset_arg = 0, int32_t in_max_elements = -1, bool in_update_buffer = true);
	void _fill_render_list(RenderListType in_render_list, const RenderDataRD *in_render_data, PassMode in_pass_mode, bool in_using_sdfgi = false, bool in_using_opaque_gi = false, bool in_using_motion_pass = false, bool in_append = false);

	HashMap<Size2i, RID> sdfgi_framebuffer_size_cache;

	struct GeometryInstanceData;
	class GeometryInstanceForwardClustered;

	struct GeometryInstanceLightmapSH {
		Color sh[9];
	};

	// Cached data for drawing surfaces
	struct GeometryInstanceSurfaceDataCache {
		enum {
			FLAG_PASS_DEPTH = 1,
			FLAG_PASS_OPAQUE = 2,
			FLAG_PASS_ALPHA = 4,
			FLAG_PASS_SHADOW = 8,
			FLAG_USES_SHARED_SHADOW_MATERIAL = 128,
			FLAG_USES_SUBSURFACE_SCATTERING = 2048,
			FLAG_USES_SCREEN_TEXTURE = 4096,
			FLAG_USES_DEPTH_TEXTURE = 8192,
			FLAG_USES_NORMAL_TEXTURE = 16384,
			FLAG_USES_DOUBLE_SIDED_SHADOWS = 32768,
			FLAG_USES_PARTICLE_TRAILS = 65536,
			FLAG_USES_MOTION_VECTOR = 131072,
			FLAG_USES_STENCIL = 262144,
			FLAG_USES_SMOOTHED_CUTOUT = 524288,
		};

		union {
			struct {
				uint64_t sort_key1;
				uint64_t sort_key2;
			};
			struct {
				// Needs to be grouped together to be used in RenderElementInfo, as the value is masked directly.
				uint64_t lod_index : 8;
				uint64_t uses_softshadow : 1;
				uint64_t uses_projector : 1;
				uint64_t uses_forward_gi : 1;
				uint64_t uses_lightmap : 1;
				// "uses_lightmap_specular" is excluded as there are no more available bits.

				// Sorted based on optimal order for respecting priority and reducing the amount of rebinding of shaders, materials,
				// and geometry. This current order was found to be the most optimal in large projects. If you wish to measure
				// differences, refer to RenderingDeviceGraph and the methods available to print statistics for draw lists.
				uint64_t depth_layer : 4;
				uint64_t surface_index : 8;
				uint64_t geometry_id : 32;
				uint64_t material_id_hi : 8;

				uint64_t material_id_lo : 24;
				uint64_t shader_id : 32;
				uint64_t priority : 8;
			};
		} sort;

		RenderingSystemEnums::PrimitiveType primitive = RenderingSystemEnums::PRIMITIVE_MAX;
		uint32_t flags = 0;
		uint32_t surface_index = 0;
		bool uses_lightmap_specular = false;
		uint32_t color_pass_inclusion_mask = 0;
		bool draws_before_screen_copy = false;

		void *surface = nullptr;
		RID material_uniform_set;
		SceneShaderForwardClustered::ShaderData *shader = nullptr;
		SceneShaderForwardClustered::MaterialData *material = nullptr;

		void *surface_shadow = nullptr;
		RID material_uniform_set_shadow;
		SceneShaderForwardClustered::ShaderData *shader_shadow = nullptr;

		GeometryInstanceSurfaceDataCache *next = nullptr;
		GeometryInstanceForwardClustered *owner = nullptr;
		SelfList<GeometryInstanceSurfaceDataCache> compilation_dirty_element;
		SelfList<GeometryInstanceSurfaceDataCache> compilation_all_element;

		GeometryInstanceSurfaceDataCache() :
				compilation_dirty_element(this), compilation_all_element(this) {}
	};

	class GeometryInstanceForwardClustered : public RenderGeometryInstanceBase {
	public:
		// lightmap
		RID lightmap_instance;
		Rect2 lightmap_uv_scale;
		uint32_t lightmap_slice_index;
		GeometryInstanceLightmapSH *lightmap_sh = nullptr;

		//used during rendering

		uint32_t gi_offset_cache = 0;
		bool store_transform_cache = true;
		RID transforms_uniform_set;
		uint32_t instance_count = 0;
		uint32_t trail_steps = 1;
		bool can_sdfgi = false;
		bool using_projectors = false;
		bool using_softshadows = false;
		// Allocated the first time the GPU culls this multimesh.
		RendererRD::MultiMeshCull::Views *cull_views = nullptr;

		//used during setup
		uint64_t prev_transform_change_frame = 0xFFFFFFFF;
		enum TransformStatus {
			NONE,
			MOVED,
			TELEPORTED,
		} transform_status = TransformStatus::MOVED;
		Transform3D prev_transform;
		RID voxel_gi_instances[MAX_VOXEL_GI_INSTANCESS_PER_INSTANCE];
		GeometryInstanceSurfaceDataCache *surface_caches = nullptr;
		SelfList<GeometryInstanceForwardClustered> dirty_list_element;

		GeometryInstanceForwardClustered() :
				dirty_list_element(this) {}

		virtual void _mark_dirty() override;

		virtual void set_transform(const Transform3D &in_transform, const AABB &in_aabb_arg, const AABB &in_transformed_aabb) override;
		virtual void reset_motion_vectors() override;
		virtual void set_use_lightmap(RID in_lightmap_instance, const Rect2 &in_lightmap_uv_scale, int in_lightmap_slice_index) override;
		virtual void set_lightmap_capture(const Color *in_sh9) override;

		virtual void clear_light_instances() override {}
		virtual void pair_light_instance(const RID in_light_instance, RenderingSystemEnums::LightType light_type, uint32_t placement_idx) override {}
		virtual void pair_reflection_probe_instances(const RID *in_reflection_probe_instances, uint32_t in_reflection_probe_instance_count) override {}
		virtual void pair_decal_instances(const RID *in_decal_instances, uint32_t in_decal_instance_count) override {}
		virtual void pair_voxel_gi_instances(const RID *in_voxel_gi_instances, uint32_t in_voxel_gi_instance_count) override;

		virtual void set_softshadow_projector_pairing(bool in_softshadow, bool in_projector) override;
	};

	/* GPU culling of multimesh instances */

	// Null when the GPU does not cull multimeshes.
	RendererRD::MultiMeshCull *multimesh_cull = nullptr;

	[[nodiscard]] static bool _is_gpu_culled(const GeometryInstanceForwardClustered *p_instance);
	[[nodiscard]] RendererRD::MultiMeshCull::Request _build_cull_request(const GeometryInstanceForwardClustered *p_instance, const RendererRD::MultiMeshCull::CullView &p_view) const;
	void _queue_multimesh_culling(RenderListType p_render_list, uint32_t p_from, uint32_t p_count, const RendererRD::MultiMeshCull::CullView &p_view);
	// These two queue work and return what its draws need to read it, or 0.
	[[nodiscard]] uint64_t _cull_camera_multimeshes(const RenderSceneDataRD &p_scene_data);
	[[nodiscard]] uint32_t _queue_shadow_culling(uint32_t p_from, uint32_t p_count, const Vector<Plane> &p_planes);
	[[nodiscard]] const RendererRD::MultiMeshCull::View *_find_culled_view(const GeometryInstanceForwardClustered *p_instance, const SceneShaderForwardClustered::ShaderData *p_shader, const RenderListParameters &p_params, uint32_t p_command) const;

	// These are not used in the Forward+ path, it has different light clustering tech.
	virtual uint32_t get_max_lights_total() override { return 0; }
	virtual uint32_t get_max_lights_per_mesh() override { return 0; }

	static void _geometry_instance_dependency_changed(Dependency::DependencyChangedNotification in_notification, DependencyTracker *in_tracker);
	static void _geometry_instance_dependency_deleted(const RID &in_dependency, DependencyTracker *in_tracker);

	SelfList<GeometryInstanceForwardClustered>::List geometry_instance_dirty_list;
	SelfList<GeometryInstanceSurfaceDataCache>::List geometry_surface_compilation_dirty_list;
	SelfList<GeometryInstanceSurfaceDataCache>::List geometry_surface_compilation_all_list;

	PagedAllocator<GeometryInstanceForwardClustered> geometry_instance_alloc;
	PagedAllocator<GeometryInstanceSurfaceDataCache> geometry_instance_surface_alloc;
	PagedAllocator<GeometryInstanceLightmapSH> geometry_instance_lightmap_sh;

	struct SurfacePipelineData {
		void *mesh_surface = nullptr;
		void *mesh_surface_shadow = nullptr;
		SceneShaderForwardClustered::ShaderData *shader = nullptr;
		SceneShaderForwardClustered::ShaderData *shader_shadow = nullptr;
		bool instanced = false;
		bool uses_opaque = false;
		bool uses_transparent = false;
		bool uses_depth = false;
		bool can_use_lightmap = false;
	};

	struct GlobalPipelineData {
		union {
			uint32_t key;

			struct {
				uint32_t texture_samples : 3;
				uint32_t use_reflection_probes : 1;
				uint32_t use_separate_specular : 1;
				uint32_t use_motion_vectors : 1;
				uint32_t use_normal_and_roughness : 1;
				uint32_t use_lightmaps : 1;
				uint32_t use_voxelgi : 1;
				uint32_t use_sdfgi : 1;
				uint32_t use_multiview : 1;
				uint32_t use_16_bit_shadows : 1;
				uint32_t use_32_bit_shadows : 1;
				uint32_t use_shadow_cubemaps : 1;
				uint32_t use_shadow_dual_paraboloid : 1;
			};
		};
	};

	GlobalPipelineData global_pipeline_data_compiled = {};
	GlobalPipelineData global_pipeline_data_required = {};

	typedef Pair<SceneShaderForwardClustered::ShaderData *, SceneShaderForwardClustered::ShaderData::PipelineKey> ShaderPipelinePair;

	void _update_global_pipeline_data_requirements_from_project();
	void _update_global_pipeline_data_requirements_from_light_storage();
	void _geometry_instance_add_surface_with_material(GeometryInstanceForwardClustered *ginstance, uint32_t in_surface, SceneShaderForwardClustered::MaterialData *in_material, uint32_t in_material_id, uint32_t in_shader_id, RID in_mesh);
	void _geometry_instance_add_surface_with_material_chain(GeometryInstanceForwardClustered *ginstance, uint32_t in_surface, SceneShaderForwardClustered::MaterialData *in_material, RID in_mat_src, RID in_mesh);
	void _geometry_instance_add_surface(GeometryInstanceForwardClustered *ginstance, uint32_t in_surface, RID in_material, RID in_mesh);
	void _geometry_instance_update(RenderGeometryInstance *in_geometry_instance);
	void _mesh_compile_pipeline_for_surface(SceneShaderForwardClustered::ShaderData *in_shader, void *in_mesh_surface, bool in_ubershader, bool in_instanced_surface, RenderingSystemEnums::PipelineSource in_source, SceneShaderForwardClustered::ShaderData::PipelineKey &out_pipeline_key, Vector<ShaderPipelinePair> *out_pipeline_pairs = nullptr);
	void _mesh_compile_pipelines_for_surface(const SurfacePipelineData &in_surface, const GlobalPipelineData &in_global, RenderingSystemEnums::PipelineSource in_source, Vector<ShaderPipelinePair> *out_pipeline_pairs = nullptr);
	void _mesh_generate_all_pipelines_for_surface_cache(GeometryInstanceSurfaceDataCache *in_surface_cache, const GlobalPipelineData &in_global);
	void _update_dirty_geometry_instances();
	void _update_dirty_geometry_pipelines();

	// Global data about the scene that can be used to pre-allocate resources without relying on culling.
	struct GlobalSurfaceData {
		bool screen_texture_used = false;
		bool normal_texture_used = false;
		bool depth_texture_used = false;
		bool sss_used = false;
	} global_surface_data;

	/* Render List */

	struct RenderList {
		LocalVector<GeometryInstanceSurfaceDataCache *> elements;
		LocalVector<RenderElementInfo> element_info;

		void clear() {
			elements.clear();
			element_info.clear();
		}

		//should eventually be replaced by radix

		struct SortByKey {
			_FORCE_INLINE_ bool operator()(const GeometryInstanceSurfaceDataCache *A, const GeometryInstanceSurfaceDataCache *B) const {
				return (A->sort.sort_key2 == B->sort.sort_key2) ? (A->sort.sort_key1 < B->sort.sort_key1) : (A->sort.sort_key2 < B->sort.sort_key2);
			}
		};

		void sort_by_key() {
			SortArray<GeometryInstanceSurfaceDataCache *, SortByKey> sorter;
			sorter.sort(elements.ptr(), elements.size());
		}

		void sort_by_key_range(uint32_t in_from, uint32_t in_size_arg) {
			SortArray<GeometryInstanceSurfaceDataCache *, SortByKey> sorter;
			sorter.sort(elements.ptr() + in_from, in_size_arg);
		}

		struct SortByDepth {
			_FORCE_INLINE_ bool operator()(const GeometryInstanceSurfaceDataCache *A, const GeometryInstanceSurfaceDataCache *B) const {
				return (A->owner->depth < B->owner->depth);
			}
		};

		void sort_by_depth() { //used for shadows

			SortArray<GeometryInstanceSurfaceDataCache *, SortByDepth> sorter;
			sorter.sort(elements.ptr(), elements.size());
		}

		struct SortByReverseDepthAndPriority {
			_FORCE_INLINE_ bool operator()(const GeometryInstanceSurfaceDataCache *A, const GeometryInstanceSurfaceDataCache *B) const {
				return (A->sort.priority == B->sort.priority) ? (A->owner->depth > B->owner->depth) : (A->sort.priority < B->sort.priority);
			}
		};

		void sort_by_reverse_depth_and_priority() { //used for alpha

			SortArray<GeometryInstanceSurfaceDataCache *, SortByReverseDepthAndPriority> sorter;
			sorter.sort(elements.ptr(), elements.size());
		}

		_FORCE_INLINE_ void add_element(GeometryInstanceSurfaceDataCache *in_element) {
			elements.push_back(in_element);
		}

		// Puts the elements drawn before the screen copy first, both halves in their order. Gives their count.
		uint32_t bring_early_draws_to_front() {
			LocalVector<GeometryInstanceSurfaceDataCache *> rest;
			uint32_t early = 0;
			for (uint32_t i = 0; i < elements.size(); i++) {
				if (elements[i]->draws_before_screen_copy) {
					elements[early++] = elements[i];
				} else {
					rest.push_back(elements[i]);
				}
			}
			for (uint32_t i = 0; i < rest.size(); i++) {
				elements[early + i] = rest[i];
			}
			return early;
		}
	};

	RenderList render_list[RENDER_LIST_MAX];

	virtual void _update_shader_quality_settings() override;

	/* Effects */

	RendererRD::TAA *taa = nullptr;
	RendererRD::FSR2Effect *fsr2_effect = nullptr;
	RendererRD::SSEffects *ss_effects = nullptr;

#ifdef METAL_MFXTEMPORAL_ENABLED
	RendererRD::MFXTemporalEffect *mfx_temporal_effect = nullptr;
#endif
	RendererRD::MotionVectorsStore *motion_vectors_store = nullptr;

	/* Cluster builder */

	ClusterBuilderSharedDataRD cluster_builder_shared;
	ClusterBuilderRD *current_cluster_builder = nullptr;

	/* SDFGI */
	void _update_sdfgi(RenderDataRD *in_render_data);

	/* Volumetric fog */
	RID shadow_sampler;

	void _update_volumetric_fog(Ref<RenderSceneBuffersRD> in_render_buffers, RID in_environment, const Projection &in_cam_projection, const Transform3D &in_cam_transform, const Transform3D &in_prev_cam_inv_transform, RID in_shadow_atlas, int in_directional_light_count, bool in_use_directional_shadows, int in_positional_light_count, int in_voxel_gi_count, const PagedArray<RID> &in_fog_volumes);

	/* Render shadows */

	void _render_shadow_pass(RID in_light, RID in_shadow_atlas, int in_pass, const PagedArray<RenderGeometryInstance *> &in_instances, float in_lod_distance_multiplier = 0, float in_screen_mesh_lod_threshold = 0.0, bool in_open_pass = true, bool in_close_pass = true, bool in_clear_region = true, RenderingSystemTypes::RenderInfo *in_render_info = nullptr, const Size2i &in_viewport_size = Size2i(1, 1), const Transform3D &in_main_cam_transform = Transform3D());
	void _render_shadow_begin();
	void _render_shadow_append(RID in_framebuffer, const PagedArray<RenderGeometryInstance *> &in_instances, const Projection &in_projection, const Transform3D &in_transform, float in_zfar, float in_bias, float in_normal_bias, bool in_reverse_cull_face, bool in_use_dp, bool in_use_dp_flip, bool in_use_pancake, float in_lod_distance_multiplier = 0.0, float in_screen_mesh_lod_threshold = 0.0, const Rect2i &in_rect_arg = Rect2i(), bool in_flip_y = false, bool in_clear_region = true, bool in_begin = true, bool in_end_arg = true, RenderingSystemTypes::RenderInfo *in_render_info = nullptr, const Size2i &in_viewport_size = Size2i(1, 1), const Transform3D &in_main_cam_transform = Transform3D());
	void _render_shadow_process();
	void _render_shadow_end();

	/* Render Scene */
	void _process_ssao(Ref<RenderSceneBuffersRD> in_render_buffers, RID in_environment, const RID *in_normal_buffers, const Projection *in_projections);
	void _process_ssil(Ref<RenderSceneBuffersRD> in_render_buffers, RID in_environment, const RID *in_normal_buffers, const Projection *in_projections, const Transform3D &in_transform);
	void _process_ssr(Ref<RenderSceneBuffersRD> in_render_buffers, RID in_environment, const RID *in_normal_slices, const Projection *in_projections, const Vector3 *in_eye_offsets, const Transform3D &in_transform);
	void _process_sscs(Ref<RenderSceneBuffersRD> in_render_buffers, const Projection *in_projections, const Transform3D &in_transform, const LocalVector<int> &in_contact_shadows, const RenderShadowData *in_render_shadows, float in_taa_frame_count);
	void _copy_framebuffer_to_ss_effects(Ref<RenderSceneBuffersRD> in_render_buffers, bool in_use_ssil, bool in_use_ssr);
	void _pre_opaque_render(RenderDataRD *in_render_data, bool in_use_ssao, bool in_use_ssil, bool in_use_ssr, bool in_use_sscs, bool in_use_gi, const RID *in_normal_roughness_slices, const RID *in_voxel_gi_buffer_slices);
	void _process_sss(Ref<RenderSceneBuffersRD> in_render_buffers, const Projection &in_camera);

	/* Debug */
	void _debug_draw_cluster(Ref<RenderSceneBuffersRD> in_render_buffers);

protected:
	/* setup */

	virtual RID _render_buffers_get_normal_texture(Ref<RenderSceneBuffersRD> in_render_buffers) override;
	virtual RID _render_buffers_get_velocity_texture(Ref<RenderSceneBuffersRD> in_render_buffers) override;

	virtual void environment_set_ssao_quality(RenderingSystemEnums::EnvironmentSSAOQuality in_quality, bool in_half_size, float in_adaptive_target, int in_blur_passes, float in_fadeout_from, float in_fadeout_to) override;
	virtual void environment_set_ssil_quality(RenderingSystemEnums::EnvironmentSSILQuality in_quality, bool in_half_size, float in_adaptive_target, int in_blur_passes, float in_fadeout_from, float in_fadeout_to) override;
	virtual void environment_set_ssr_half_size(bool in_half_size) override;

	virtual void sub_surface_scattering_set_quality(RenderingSystemEnums::SubSurfaceScatteringQuality in_quality) override;
	virtual void sub_surface_scattering_set_scale(float in_scale, float in_depth_scale) override;

	/* Rendering */

	virtual void _render_scene(RenderDataRD *in_render_data, const Color &in_default_bg_color) override;
	virtual void _render_buffers_debug_draw(const RenderDataRD *in_render_data) override;

	virtual void _render_material(const Transform3D &in_cam_transform, const Projection &in_cam_projection, bool in_cam_orthogonal, const PagedArray<RenderGeometryInstance *> &in_instances, RID in_framebuffer, const Rect2i &in_region_arg, float in_exposure_normalization) override;
	virtual void _render_uv2(const PagedArray<RenderGeometryInstance *> &in_instances, RID in_framebuffer, const Rect2i &in_region_arg) override;
	virtual void _render_sdfgi(Ref<RenderSceneBuffersRD> in_render_buffers, const Vector3i &in_from, const Vector3i &in_size_arg, const AABB &in_bounds_arg, const PagedArray<RenderGeometryInstance *> &in_instances, const RID &in_albedo_texture, const RID &in_emission_texture, const RID &in_emission_aniso_texture, const RID &in_geom_facing_texture, float in_exposure_normalization) override;
	virtual void _render_particle_collider_heightfield(RID in_fb, const Transform3D &in_cam_transform, const Projection &in_cam_projection, const PagedArray<RenderGeometryInstance *> &in_instances) override;

public:
	static RenderForwardClustered *get_singleton() { return singleton; }

	ClusterBuilderSharedDataRD *get_cluster_builder_shared() { return &cluster_builder_shared; }
	RendererRD::SSEffects *get_ss_effects() { return ss_effects; }

	/* callback from updating our lighting UBOs, used to populate cluster builder */
	virtual void setup_added_reflection_probe(const Transform3D &in_transform, const Vector3 &in_half_size) override;
	virtual void setup_added_light(const RenderingSystemEnums::LightType in_type_arg, const Transform3D &in_transform, float in_radius, float in_spot_aperture, const Vector2 &in_area_size) override;
	virtual void setup_added_decal(const Transform3D &in_transform, const Vector3 &in_half_size) override;

	virtual void base_uniforms_changed() override;

	/* SDFGI UPDATE */

	virtual void sdfgi_update(const Ref<RenderSceneBuffers> &in_render_buffers, RID in_environment, const Vector3 &in_world_position) override;
	virtual int sdfgi_get_pending_region_count(const Ref<RenderSceneBuffers> &in_render_buffers) const override;
	virtual AABB sdfgi_get_pending_region_bounds(const Ref<RenderSceneBuffers> &in_render_buffers, int in_region_arg) const override;
	virtual uint32_t sdfgi_get_pending_region_cascade(const Ref<RenderSceneBuffers> &in_render_buffers, int in_region_arg) const override;
	RID sdfgi_get_ubo() const { return gi.sdfgi_ubo; }

	/* GEOMETRY INSTANCE */

	virtual RenderGeometryInstance *geometry_instance_create(RID in_base) override;
	virtual void geometry_instance_free(RenderGeometryInstance *in_geometry_instance) override;

	virtual uint32_t geometry_instance_get_pair_mask() override;

	/* PIPELINES */

	virtual void mesh_generate_pipelines(RID in_mesh, bool in_background_compilation) override;
	virtual uint32_t get_pipeline_compilations(RenderingSystemEnums::PipelineSource in_source) override;

	/* SHADER LIBRARY */

	virtual void enable_features(BitField<FeatureBits> in_feature_bits) override;
	virtual String get_name() const override;

	virtual bool free(RID in_rid) override;

	virtual void update() override;

	RenderForwardClustered();
	~RenderForwardClustered();
};
} // namespace RendererSceneRenderImplementation
