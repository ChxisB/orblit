/**************************************************************************/
/*  render_forward_mobile.h                                               */

#pragma once

#include "core/containers/paged_allocator.h"
#include "systems/rendering/multi_uma_buffer.h"
#include "systems/rendering/renderer_rendering_device/effects/multimesh_cull.h"
#include "systems/rendering/renderer_rendering_device/forward_mobile/scene_shader_forward_mobile.h"
#include "systems/rendering/renderer_rendering_device/renderer_scene_render_rendering_device.h"

#define RB_SCOPE_MOBILE CACHED_NAME("mobile")

namespace RendererSceneRenderImplementation {

class RenderForwardMobile : public RendererSceneRenderRD {
	friend SceneShaderForwardMobile;

protected:
	struct GeometryInstanceSurfaceDataCache;

private:
	static RenderForwardMobile *singleton;

	/* Scene Shader */

	enum {
		SCENE_UNIFORM_SET = 0,
		RENDER_PASS_UNIFORM_SET = 1,
		TRANSFORMS_UNIFORM_SET = 2,
		MATERIAL_UNIFORM_SET = 3,
	};

	enum {
		MAX_LIGHTMAPS = 8,
		MAX_RDL_CULL = 8, // maximum number of reflection probes, decals or lights we can cull per geometry instance
		INSTANCE_DATA_BUFFER_MIN_SIZE = 4096
	};

	enum RenderListType {
		RENDER_LIST_OPAQUE, //used for opaque objects
		RENDER_LIST_ALPHA, //used for transparent objects
		RENDER_LIST_SECONDARY, //used for shadows and other objects
		RENDER_LIST_MAX
	};

	/* Scene Shader */

	SceneShaderForwardMobile scene_shader;
	bool disable_ubershaders = false;

	/* Render Buffer */

	class RenderBufferDataForwardMobile : public RenderBufferCustomDataRD {
		ORBLIT_CLASS(RenderBufferDataForwardMobile, RenderBufferCustomDataRD);

	public:
		enum FramebufferConfigType {
			FB_CONFIG_RENDER_PASS, // Single pass framebuffer for normal rendering.
			FB_CONFIG_RENDER_AND_POST_PASS, // Two subpasses, one for normal rendering, one for post processing.
			FB_CONFIG_MAX
		};

		RID get_vrs_texture();
		RID get_color_fbs(FramebufferConfigType in_config_type, bool in_resolve_depth = false);
		virtual void free_data() override;
		virtual void configure(RenderSceneBuffersRD *in_render_buffers) override;

		RID get_motion_vectors_fb();

	private:
		RenderSceneBuffersRD *render_buffers = nullptr;
	};

	virtual void setup_render_buffer_data(Ref<RenderSceneBuffersRD> in_render_buffers) override;

	struct LTC {
		RID lut1_texture;
		RID lut2_texture;
	} ltc;

	/* Rendering */

	enum PassMode {
		PASS_MODE_COLOR,
		// PASS_MODE_COLOR_SPECULAR,
		PASS_MODE_COLOR_TRANSPARENT,
		PASS_MODE_SHADOW,
		PASS_MODE_SHADOW_DP,
		// PASS_MODE_DEPTH,
		// PASS_MODE_DEPTH_NORMAL_ROUGHNESS,
		// PASS_MODE_DEPTH_NORMAL_ROUGHNESS_VOXEL_GI,
		PASS_MODE_DEPTH_MATERIAL,
		// PASS_MODE_SDF,
		PASS_MODE_MOTION_VECTORS,
	};

	struct RenderElementInfo;

	struct RenderListParameters {
		GeometryInstanceSurfaceDataCache **elements = nullptr;
		RenderElementInfo *element_info = nullptr;
		int element_count = 0;
		bool reverse_cull = false;
		PassMode pass_mode = PASS_MODE_COLOR;
		// bool no_gi = false;
		uint32_t view_count = 1;
		RID render_pass_uniform_set;
		bool force_wireframe = false;
		Vector2 uv_offset;
		SceneShaderForwardMobile::ShaderSpecialization base_specialization;
		float lod_distance_multiplier = 0.0;
		float screen_mesh_lod_threshold = 0.0;
		RenderingDevice::FramebufferFormatID framebuffer_format = 0;
		uint32_t element_offset = 0;
		uint32_t subpass = 0;
		bool use_material_feedback = false;
		// Which view of a culled multimesh these draws read. A run of 0 reads none.
		uint32_t cull_slot = 0;
		uint64_t cull_run = 0;

		RenderListParameters(GeometryInstanceSurfaceDataCache **in_elements, RenderElementInfo *in_element_info, int in_element_count, bool in_reverse_cull, PassMode in_pass_mode, RID in_render_pass_uniform_set, SceneShaderForwardMobile::ShaderSpecialization in_base_specialization, bool in_force_wireframe = false, const Vector2 &in_uv_offset = Vector2(), float in_lod_distance_multiplier = 0.0, float in_screen_mesh_lod_threshold = 0.0, uint32_t in_view_count = 1, uint32_t in_element_offset = 0, bool in_use_material_feedback = false) {
			elements = in_elements;
			element_info = in_element_info;
			element_count = in_element_count;
			reverse_cull = in_reverse_cull;
			pass_mode = in_pass_mode;
			// no_gi = in_no_gi;
			view_count = in_view_count;
			render_pass_uniform_set = in_render_pass_uniform_set;
			force_wireframe = in_force_wireframe;
			uv_offset = in_uv_offset;
			lod_distance_multiplier = in_lod_distance_multiplier;
			screen_mesh_lod_threshold = in_screen_mesh_lod_threshold;
			element_offset = in_element_offset;
			base_specialization = in_base_specialization;
			use_material_feedback = in_use_material_feedback;
		}
	};

	/* Render shadows */

	void _render_shadow_pass(RID in_light, RID in_shadow_atlas, int in_pass, const PagedArray<RenderGeometryInstance *> &in_instances, float in_lod_distance_multiplier = 0, float in_screen_mesh_lod_threshold = 0.0, bool in_open_pass = true, bool in_close_pass = true, bool in_clear_region = true, RenderingSystemTypes::RenderInfo *in_render_info = nullptr, const Transform3D &in_main_cam_transform = Transform3D());
	void _render_shadow_begin();
	void _render_shadow_append(RID in_framebuffer, const PagedArray<RenderGeometryInstance *> &in_instances, const Projection &in_projection, const Transform3D &in_transform, float in_zfar, float in_bias, float in_normal_bias, bool in_use_dp, bool in_use_dp_flip, bool in_use_pancake, float in_lod_distance_multiplier = 0.0, float in_screen_mesh_lod_threshold = 0.0, const Rect2i &in_rect_arg = Rect2i(), bool in_flip_y = false, bool in_clear_region = true, bool in_begin = true, bool in_end_arg = true, RenderingSystemTypes::RenderInfo *in_render_info = nullptr, const Transform3D &in_main_cam_transform = Transform3D());
	void _render_shadow_process();
	void _render_shadow_end();

	/* Render Scene */

	RID _setup_render_pass_uniform_set(RenderListType in_render_list, const RenderDataRD *in_render_data, bool in_is_multiview, RID in_radiance_texture, const RendererRD::MaterialStorage::Samplers &in_samplers, bool in_use_directional_shadow_atlas = false, uint32_t in_pass_offset = 0u);
	void _pre_opaque_render(RenderDataRD *in_render_data);

	uint64_t lightmap_texture_array_version = 0xFFFFFFFF;

	void _update_render_base_uniform_set();

	void _fill_instance_data(RenderListType in_render_list, uint32_t in_offset_arg = 0, int32_t in_max_elements = -1, bool in_update_buffer = true);
	void _fill_render_list(RenderListType in_render_list, const RenderDataRD *in_render_data, PassMode in_pass_mode, bool in_append = false);

	void _setup_environment(const RenderDataRD *in_render_data, bool in_no_fog, const Size2i &in_screen_size, const Size2 &in_viewport_size, const Color &in_default_bg_color, bool in_opaque_render_buffers = false, bool in_pancake_shadows = false);
	void _setup_lightmaps(const RenderDataRD *in_render_data, const PagedArray<RID> &in_lightmaps, const Transform3D &in_cam_transform);

	RID render_base_uniform_set;

	/* Light map */

	struct LightmapData {
		float normal_xform_and_specular_intensity[12];
		float texture_size[2];
		float exposure_normalization;
		uint32_t flags;
	};

	struct LightmapCaptureData {
		float sh[9 * 4];
	};

	/* Scene state */

	struct SceneState {
		MultiUmaBuffer<1u> uniform_buffers = MultiUmaBuffer<1u>("SceneState::uniform_buffers");

		struct PushConstantUbershader {
			SceneShaderForwardMobile::ShaderSpecialization specialization;
			SceneShaderForwardMobile::UbershaderConstants constants;
		};

		struct PushConstant {
			uint32_t uv_offset;
			uint32_t base_index;
			uint32_t multimesh_motion_vectors_current_offset;
			uint32_t multimesh_motion_vectors_previous_offset;
			PushConstantUbershader ubershader;
		};

		struct InstanceData {
			float transform[12];
			float compressed_aabb_position[4];
			float compressed_aabb_size[3];
			uint32_t material_feedback_index; // Index into the material feedback buffer.
			float uv_scale[4];
			uint32_t flags;
			uint32_t instance_uniforms_ofs; // Base offset in global buffer for instance variables.
			uint32_t gi_offset; // GI information when using lightmapping (VCT or lightmap index).
			uint32_t layer_mask;
			float prev_transform[12];
			float lightmap_uv_scale[4]; // Doubles as uv_offset when needed.
			uint32_t reflection_probes[2]; // Packed reflection probes.
			uint32_t omni_lights[2]; // Packed omni lights.
			uint32_t spot_lights[2]; // Packed spot lights.
			uint32_t area_lights[2]; // Packed area lights.
			uint32_t decals[2]; // Packed spot lights.
			uint32_t padding[2];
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

		MultiUmaBuffer<1u> instance_buffer[RENDER_LIST_MAX] = { MultiUmaBuffer<1u>("RENDER_LIST_OPAQUE"), MultiUmaBuffer<1u>("RENDER_LIST_ALPHA"), MultiUmaBuffer<1u>("RENDER_LIST_SECONDARY") };
		InstanceData *curr_gpu_ptr[RENDER_LIST_MAX] = {};

		// !BAS! We need to change lightmaps, we're not going to do this with a buffer but pushing the used lightmap in
		LightmapData lightmaps[MAX_LIGHTMAPS];
		RID lightmap_ids[MAX_LIGHTMAPS];
		bool lightmap_has_sh[MAX_LIGHTMAPS];
		bool lightmap_has_specular[MAX_LIGHTMAPS];
		uint32_t lightmaps_used = 0;
		uint32_t max_lightmaps;
		RID lightmap_buffer;

		LightmapCaptureData *lightmap_captures = nullptr;
		uint32_t max_lightmap_captures;
		RID lightmap_capture_buffer;

		bool used_screen_texture = false;
		bool used_depth_texture = false;
		bool used_lightmap = false;
		bool used_opaque_stencil = false;

		struct ShadowPass {
			uint32_t element_from;
			uint32_t element_count;
			bool flip_cull;
			PassMode pass_mode;

			RID rp_uniform_set;
			float lod_distance_multiplier;
			float screen_mesh_lod_threshold;

			RID framebuffer;
			Rect2i rect;
			bool clear_depth;
			uint32_t cull_slot;
		};

		LocalVector<ShadowPass> shadow_passes;

		void grow_instance_buffer(RenderListType in_render_list, uint32_t in_req_element_count, bool in_append);
	} scene_state;

	/* Render List */

	// !BAS! Render list can probably be reused between clustered and mobile?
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

		struct SortByKeyAndStencil {
			_FORCE_INLINE_ bool operator()(const GeometryInstanceSurfaceDataCache *A, const GeometryInstanceSurfaceDataCache *B) const {
				bool a_stencil = A->flags & GeometryInstanceSurfaceDataCache::FLAG_USES_STENCIL;
				bool b_stencil = B->flags & GeometryInstanceSurfaceDataCache::FLAG_USES_STENCIL;
				if (a_stencil != b_stencil) {
					return a_stencil < b_stencil;
				}
				return (A->sort.sort_key2 == B->sort.sort_key2) ? (A->sort.sort_key1 < B->sort.sort_key1) : (A->sort.sort_key2 < B->sort.sort_key2);
			}
		};

		void sort_by_key_and_stencil() {
			SortArray<GeometryInstanceSurfaceDataCache *, SortByKeyAndStencil> sorter;
			sorter.sort(elements.ptr(), elements.size());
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
	};

	struct RenderElementInfo {
		union {
			struct {
				uint32_t lod_index : 8;
				uint32_t uses_lightmap : 1;
				uint32_t uses_lightmap_specular : 1;
				uint32_t reserved : 22;
			};
			uint32_t value;
		};
	};

	static_assert(std::is_trivially_destructible_v<RenderElementInfo>);
	static_assert(std::is_trivially_constructible_v<RenderElementInfo>);

	template <PassMode in_pass_mode>
	_FORCE_INLINE_ void _render_list_template(RenderingDevice::DrawListID in_draw_list, RenderingDevice::FramebufferFormatID in_framebuffer_Format, RenderListParameters *in_params, uint32_t in_from_element, uint32_t in_to_element);
	void _render_list(RenderingDevice::DrawListID in_draw_list, RenderingDevice::FramebufferFormatID in_framebuffer_Format, RenderListParameters *in_params, uint32_t in_from_element, uint32_t in_to_element);
	void _render_list_with_draw_list(RenderListParameters *in_params, RID in_framebuffer, BitField<RenderingDevice::DrawFlags> in_clear_colors = RenderingDevice::DRAW_DEFAULT_ALL, const Vector<Color> &in_clear_color_values = Vector<Color>(), float in_clear_depth_value = 0.0, uint32_t in_clear_stencil_value = 0, const Rect2 &in_region_arg = Rect2());

	RenderList render_list[RENDER_LIST_MAX];

protected:
	/* setup */
	virtual void _update_shader_quality_settings() override;

	virtual RenderingDevice::DataFormat _render_buffers_get_preferred_color_format() override;
	virtual bool _render_buffers_can_be_storage() override;

	virtual RID _render_buffers_get_normal_texture(Ref<RenderSceneBuffersRD> in_render_buffers) override;
	virtual RID _render_buffers_get_velocity_texture(Ref<RenderSceneBuffersRD> in_render_buffers) override;

	virtual void environment_set_ssao_quality(RenderingSystemEnums::EnvironmentSSAOQuality in_quality, bool in_half_size, float in_adaptive_target, int in_blur_passes, float in_fadeout_from, float in_fadeout_to) override {}
	virtual void environment_set_ssil_quality(RenderingSystemEnums::EnvironmentSSILQuality in_quality, bool in_half_size, float in_adaptive_target, int in_blur_passes, float in_fadeout_from, float in_fadeout_to) override {}
	virtual void environment_set_ssr_half_size(bool in_half_size) override {}

	virtual void sub_surface_scattering_set_quality(RenderingSystemEnums::SubSurfaceScatteringQuality in_quality) override {}
	virtual void sub_surface_scattering_set_scale(float in_scale, float in_depth_scale) override {}

	/* Geometry instance */

	class GeometryInstanceForwardMobile;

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
	};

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
			FLAG_USES_STENCIL = 131072,
		};

		union {
			struct {
				uint64_t sort_key1;
				uint64_t sort_key2;
			};
			struct {
				// Needs to be grouped together to be used in RenderElementInfo, as the value is masked directly.
				uint64_t lod_index : 8;
				uint64_t uses_lightmap : 1;
				uint64_t uses_lightmap_specular : 1;
				uint64_t pad : 2;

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

		void *surface = nullptr;
		RID material_uniform_set;
		SceneShaderForwardMobile::ShaderData *shader = nullptr;
		SceneShaderForwardMobile::MaterialData *material = nullptr;

		void *surface_shadow = nullptr;
		RID material_uniform_set_shadow;
		SceneShaderForwardMobile::ShaderData *shader_shadow = nullptr;

		GeometryInstanceSurfaceDataCache *next = nullptr;
		GeometryInstanceForwardMobile *owner = nullptr;

		SelfList<GeometryInstanceSurfaceDataCache> compilation_dirty_element;
		SelfList<GeometryInstanceSurfaceDataCache> compilation_all_element;

		GeometryInstanceSurfaceDataCache() :
				compilation_dirty_element(this), compilation_all_element(this) {}
	};

	class GeometryInstanceForwardMobile : public RenderGeometryInstanceBase {
	public:
		//used during rendering
		RID transforms_uniform_set;
		bool use_projector = false;
		bool use_soft_shadow = false;
		bool store_transform_cache = true; // If true we copy our transform into our per-draw buffer, if false we use our transforms UBO and clear our per-draw transform.
		uint32_t instance_count = 0;
		uint32_t trail_steps = 1;

		uint64_t prev_transform_change_frame = UINT_MAX;
		bool prev_transform_dirty = true;
		Transform3D prev_transform;

		// lightmap
		uint32_t gi_offset_cache = 0; // !BAS! Should rename this to lightmap_offset_cache, in forward clustered this was shared between gi and lightmap
		RID lightmap_instance;
		Rect2 lightmap_uv_scale;
		uint32_t lightmap_slice_index;
		GeometryInstanceLightmapSH *lightmap_sh = nullptr;

		// culled light info
		uint32_t reflection_probe_count = 0;
		RendererRD::ForwardID reflection_probes[MAX_RDL_CULL];
		uint32_t omni_light_count = 0;
		RendererRD::ForwardID omni_lights[MAX_RDL_CULL];
		uint32_t spot_light_count = 0;
		RendererRD::ForwardID spot_lights[MAX_RDL_CULL];
		uint32_t area_light_count = 0;
		RendererRD::ForwardID area_lights[MAX_RDL_CULL];
		uint32_t decals_count = 0;
		RendererRD::ForwardID decals[MAX_RDL_CULL];

		GeometryInstanceSurfaceDataCache *surface_caches = nullptr;
		// Allocated the first time the GPU culls this multimesh.
		RendererRD::MultiMeshCull::Views *cull_views = nullptr;

		// do we use this?
		SelfList<GeometryInstanceForwardMobile> dirty_list_element;

		GeometryInstanceForwardMobile() :
				dirty_list_element(this) {}

		virtual void _mark_dirty() override;

		virtual void set_transform(const Transform3D &in_transform, const AABB &in_aabb_arg, const AABB &in_transformed_aabb) override;
		virtual void set_use_lightmap(RID in_lightmap_instance, const Rect2 &in_lightmap_uv_scale, int in_lightmap_slice_index) override;
		virtual void set_lightmap_capture(const Color *in_sh9) override;

		virtual void clear_light_instances() override;
		virtual void pair_light_instance(const RID in_light_instance, RenderingSystemEnums::LightType light_type, uint32_t placement_idx) override;
		virtual void pair_reflection_probe_instances(const RID *in_reflection_probe_instances, uint32_t in_reflection_probe_instance_count) override;
		virtual void pair_decal_instances(const RID *in_decal_instances, uint32_t in_decal_instance_count) override;
		virtual void pair_voxel_gi_instances(const RID *in_voxel_gi_instances, uint32_t in_voxel_gi_instance_count) override {}

		virtual void set_softshadow_projector_pairing(bool in_softshadow, bool in_projector) override;
	};

	/* GPU culling of multimesh instances */

	// Null when the GPU does not cull multimeshes.
	RendererRD::MultiMeshCull *multimesh_cull = nullptr;

	[[nodiscard]] static bool _is_gpu_culled(const GeometryInstanceForwardMobile *p_instance);
	[[nodiscard]] RendererRD::MultiMeshCull::Request _build_cull_request(const GeometryInstanceForwardMobile *p_instance, const RendererRD::MultiMeshCull::CullView &p_view) const;
	void _queue_multimesh_culling(RenderListType p_render_list, uint32_t p_from, uint32_t p_count, const RendererRD::MultiMeshCull::CullView &p_view);
	// These two queue work and return what its draws need to read it, or 0.
	[[nodiscard]] uint64_t _cull_camera_multimeshes(const RenderSceneDataRD &p_scene_data);
	[[nodiscard]] uint32_t _queue_shadow_culling(uint32_t p_from, uint32_t p_count, const Vector<Plane> &p_planes);
	[[nodiscard]] const RendererRD::MultiMeshCull::View *_find_culled_view(const GeometryInstanceForwardMobile *p_instance, const SceneShaderForwardMobile::ShaderData *p_shader, const RenderListParameters &p_params, uint32_t p_command) const;

	virtual uint32_t get_max_lights_total() override;
	virtual uint32_t get_max_lights_per_mesh() override;

	/* Rendering */

	virtual void _render_scene(RenderDataRD *in_render_data, const Color &in_default_bg_color) override;

	virtual void _render_material(const Transform3D &in_cam_transform, const Projection &in_cam_projection, bool in_cam_orthogonal, const PagedArray<RenderGeometryInstance *> &in_instances, RID in_framebuffer, const Rect2i &in_region_arg, float in_exposure_normalization) override;
	virtual void _render_uv2(const PagedArray<RenderGeometryInstance *> &in_instances, RID in_framebuffer, const Rect2i &in_region_arg) override;
	virtual void _render_sdfgi(Ref<RenderSceneBuffersRD> in_render_buffers, const Vector3i &in_from, const Vector3i &in_size_arg, const AABB &in_bounds_arg, const PagedArray<RenderGeometryInstance *> &in_instances, const RID &in_albedo_texture, const RID &in_emission_texture, const RID &in_emission_aniso_texture, const RID &in_geom_facing_texture, float in_exposure_normalization) override;
	virtual void _render_particle_collider_heightfield(RID in_fb, const Transform3D &in_cam_transform, const Projection &in_cam_projection, const PagedArray<RenderGeometryInstance *> &in_instances) override;

	/* Forward ID */

	class ForwardIDStorageMobile : public RendererRD::ForwardIDStorage {
	public:
		struct ForwardIDAllocator {
			LocalVector<bool> allocations;
			LocalVector<uint8_t> map;
			LocalVector<uint64_t> last_pass;
		};

		ForwardIDAllocator forward_id_allocators[RendererRD::FORWARD_ID_MAX];

	public:
		virtual RendererRD::ForwardID allocate_forward_id(RendererRD::ForwardIDType in_type_arg) override;
		virtual void free_forward_id(RendererRD::ForwardIDType in_type_arg, RendererRD::ForwardID in_id_arg) override;
		virtual void map_forward_id(RendererRD::ForwardIDType in_type_arg, RendererRD::ForwardID in_id_arg, uint32_t in_index, uint64_t in_last_pass) override;
		virtual bool uses_forward_ids() const override { return true; }
	};

	ForwardIDStorageMobile *forward_id_storage_mobile = nullptr;

	void fill_push_constant_instance_indices(SceneState::InstanceData *in_instance_data, const GeometryInstanceForwardMobile *in_instance);

	virtual RendererRD::ForwardIDStorage *create_forward_id_storage() override {
		forward_id_storage_mobile = heap_new(ForwardIDStorageMobile);
		return forward_id_storage_mobile;
	}

	struct ForwardIDByMapSort {
		uint8_t map;
		RendererRD::ForwardID forward_id;
		bool operator<(const ForwardIDByMapSort &in_sort) const {
			return map > in_sort.map;
		}
	};

public:
	static RenderForwardMobile *get_singleton() { return singleton; }

	virtual RID reflection_probe_create_framebuffer(RID in_color, RID in_depth) override;

	/* SDFGI UPDATE */

	virtual void sdfgi_update(const Ref<RenderSceneBuffers> &in_render_buffers, RID in_environment, const Vector3 &in_world_position) override {}
	virtual int sdfgi_get_pending_region_count(const Ref<RenderSceneBuffers> &in_render_buffers) const override { return 0; }
	virtual AABB sdfgi_get_pending_region_bounds(const Ref<RenderSceneBuffers> &in_render_buffers, int in_region_arg) const override { return AABB(); }
	virtual uint32_t sdfgi_get_pending_region_cascade(const Ref<RenderSceneBuffers> &in_render_buffers, int in_region_arg) const override { return 0; }

	/* GEOMETRY INSTANCE */

	static void _geometry_instance_dependency_changed(Dependency::DependencyChangedNotification in_notification, DependencyTracker *in_tracker);
	static void _geometry_instance_dependency_deleted(const RID &in_dependency, DependencyTracker *in_tracker);

	SelfList<GeometryInstanceForwardMobile>::List geometry_instance_dirty_list;
	SelfList<GeometryInstanceSurfaceDataCache>::List geometry_surface_compilation_dirty_list;
	SelfList<GeometryInstanceSurfaceDataCache>::List geometry_surface_compilation_all_list;

	PagedAllocator<GeometryInstanceForwardMobile> geometry_instance_alloc;
	PagedAllocator<GeometryInstanceSurfaceDataCache> geometry_instance_surface_alloc;
	PagedAllocator<GeometryInstanceLightmapSH> geometry_instance_lightmap_sh;

	struct SurfacePipelineData {
		void *mesh_surface = nullptr;
		void *mesh_surface_shadow = nullptr;
		SceneShaderForwardMobile::ShaderData *shader = nullptr;
		SceneShaderForwardMobile::ShaderData *shader_shadow = nullptr;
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
				uint32_t target_samples : 3;
				uint32_t use_reflection_probes : 1;
				uint32_t use_lightmaps : 1;
				uint32_t use_multiview : 1;
				uint32_t use_16_bit_shadows : 1;
				uint32_t use_32_bit_shadows : 1;
				uint32_t use_shadow_cubemaps : 1;
				uint32_t use_shadow_dual_paraboloid : 1;
				uint32_t use_vrs : 1;
				uint32_t use_subpass_post_pass : 1;
				uint32_t use_separate_post_pass : 1;
				uint32_t use_hdr_render_target : 1;
				uint32_t use_ldr_render_target : 1;
			};
		};
	};

	GlobalPipelineData global_pipeline_data_compiled = {};
	GlobalPipelineData global_pipeline_data_required = {};

	typedef Pair<SceneShaderForwardMobile::ShaderData *, SceneShaderForwardMobile::ShaderData::PipelineKey> ShaderPipelinePair;

	void _update_global_pipeline_data_requirements_from_project();
	void _update_global_pipeline_data_requirements_from_light_storage();
	void _geometry_instance_add_surface_with_material(GeometryInstanceForwardMobile *ginstance, uint32_t in_surface, SceneShaderForwardMobile::MaterialData *in_material, uint32_t in_material_id, uint32_t in_shader_id, RID in_mesh);
	void _geometry_instance_add_surface_with_material_chain(GeometryInstanceForwardMobile *ginstance, uint32_t in_surface, SceneShaderForwardMobile::MaterialData *in_material, RID in_mat_src, RID in_mesh);
	void _geometry_instance_add_surface(GeometryInstanceForwardMobile *ginstance, uint32_t in_surface, RID in_material, RID in_mesh);
	void _geometry_instance_update(RenderGeometryInstance *in_geometry_instance);
	void _mesh_compile_pipeline_for_surface(SceneShaderForwardMobile::ShaderData *in_shader, void *in_mesh_surface, bool in_instanced_surface, RenderingSystemEnums::PipelineSource in_source, SceneShaderForwardMobile::ShaderData::PipelineKey &out_pipeline_key, Vector<ShaderPipelinePair> *out_pipeline_pairs = nullptr);
	void _mesh_compile_pipelines_for_surface(const SurfacePipelineData &in_surface, const GlobalPipelineData &in_global, RenderingSystemEnums::PipelineSource in_source, Vector<ShaderPipelinePair> *out_pipeline_pairs = nullptr);
	void _mesh_generate_all_pipelines_for_surface_cache(GeometryInstanceSurfaceDataCache *in_surface_cache, const GlobalPipelineData &in_global);
	void _update_dirty_geometry_instances();
	void _update_dirty_geometry_pipelines();

	// Global data about the scene that can be used to pre-allocate resources without relying on culling.
	struct GlobalSurfaceData {
		bool screen_texture_used = false;
		bool depth_texture_used = false;
	} global_surface_data;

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

	virtual void base_uniforms_changed() override;

	virtual bool is_dynamic_gi_supported() const override;
	virtual bool is_volumetric_supported() const override;
	virtual uint32_t get_max_elements() const override;

	RenderForwardMobile();
	~RenderForwardMobile();
};
} // namespace RendererSceneRenderImplementation
