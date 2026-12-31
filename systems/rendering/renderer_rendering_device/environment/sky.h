/**************************************************************************/
/*  sky.h                                                                 */

#pragma once

#include "core/containers/rid_owner.h"
#include "systems/rendering/renderer_rendering_device/effects/sky_occlusion.h"
#include "systems/rendering/renderer_rendering_device/pipeline_cache_rendering_device.h"
#include "systems/rendering/renderer_rendering_device/shaders/environment/sky.glsl.gen.h"
#include "systems/rendering/renderer_rendering_device/storage_rendering_device/material_storage.h"
#include "systems/rendering/renderer_scene_render.h"
#include "systems/rendering/rendering_device.h"
#include "systems/rendering/rendering_system_types.h"
#include "systems/rendering/shader_compiler.h"

// Forward declare RendererSceneRenderRD so we can pass it into some of our methods, these classes are pretty tightly bound
class RendererSceneRenderRD;
class RenderDataRD;
class RenderSceneBuffersRD;

namespace RendererRD {

class SkyRD {
public:
	enum SkySet {
		SKY_SET_UNIFORMS,
		SKY_SET_MATERIAL,
		SKY_SET_TEXTURES,
		SKY_SET_FOG,
	};

	const int SAMPLERS_BINDING_FIRST_INDEX = 4;

	// Skys need less info from Directional Lights than the normal shaders
	struct SkyDirectionalLightData {
		float direction[3];
		float energy;
		float color[3];
		float size;
		uint32_t enabled;
		uint32_t pad[3];
	};

private:
	RenderingDevice::DataFormat texture_format = RenderingDevice::DATA_FORMAT_R16G16B16A16_SFLOAT;

	enum SkyTextureSetVersion {
		SKY_TEXTURE_SET_BACKGROUND,
		SKY_TEXTURE_SET_HALF_RES,
		SKY_TEXTURE_SET_QUARTER_RES,
		SKY_TEXTURE_SET_OCTMAP,
		SKY_TEXTURE_SET_OCTMAP_HALF_RES,
		SKY_TEXTURE_SET_OCTMAP_QUARTER_RES,
		SKY_TEXTURE_SET_MAX
	};

	enum SkyVersion {
		SKY_VERSION_BACKGROUND,
		SKY_VERSION_HALF_RES,
		SKY_VERSION_QUARTER_RES,
		SKY_VERSION_OCTMAP,
		SKY_VERSION_OCTMAP_HALF_RES,
		SKY_VERSION_OCTMAP_QUARTER_RES,

		SKY_VERSION_BACKGROUND_MULTIVIEW,
		SKY_VERSION_HALF_RES_MULTIVIEW,
		SKY_VERSION_QUARTER_RES_MULTIVIEW,

		SKY_VERSION_MAX
	};

	struct SkyPushConstant {
		float orientation[12]; // 48 - 48
		float projection[4]; // 16 - 64
		float position[3]; // 12 - 76
		float time; // 4 - 80
		float border_size[2]; // 8 - 88
		float luminance_multiplier; // 4 - 92
		float brightness_multiplier; // 4 - 96
		// 128 is the max size of a push constant. We can replace "pad" but we can't add any more.
	};

	struct SkyShaderData : public RendererRD::MaterialStorage::ShaderData {
		bool valid = false;
		RID version;

		PipelineCacheRD pipelines[SKY_VERSION_MAX];
		Vector<ShaderCompiler::GeneratedCode::Texture> texture_uniforms;

		Vector<uint32_t> ubo_offsets;
		uint32_t ubo_size = 0;

		String code;

		bool uses_time = false;
		bool uses_position = false;
		bool uses_half_res = false;
		bool uses_quarter_res = false;
		bool uses_light = false;

		virtual void set_code(const String &in_Code);
		virtual bool is_animated() const;
		virtual bool casts_shadows() const;
		virtual RenderingSystemTypes::ShaderNativeSourceCode get_native_source_code() const;
		virtual Pair<ShaderRD *, RID> get_native_shader_and_version() const;

		SkyShaderData() {}
		virtual ~SkyShaderData();
	};

	void _render_sky(RenderingDevice::DrawListID in_list_arg, float in_time, RID in_fb, PipelineCacheRD *in_pipeline, RID in_uniform_set, RID in_texture_set, const Projection &in_projection, const Basis &in_orientation, const Vector3 &in_position, float in_luminance_multiplier, float in_brightness_modifier, float in_border_size = 0.0);

public:
	struct SkySceneState {
		struct UBO {
			float combined_reprojection[RendererSceneRender::MAX_RENDER_VIEWS][16]; // 2 x 64 - 128
			float view_inv_projections[RendererSceneRender::MAX_RENDER_VIEWS][16]; // 2 x 64 - 256
			float view_eye_offsets[RendererSceneRender::MAX_RENDER_VIEWS][4]; // 2 x 16 - 288

			uint32_t volumetric_fog_enabled; // 4 - 292
			float volumetric_fog_inv_length; // 4 - 296
			float volumetric_fog_detail_spread; // 4 - 300
			float volumetric_fog_sky_affect; // 4 - 304

			uint32_t fog_enabled; // 4 - 308
			float fog_sky_affect; // 4 - 312
			float fog_density; // 4 - 316
			float fog_sun_scatter; // 4 - 320

			float fog_light_color[3]; // 12 - 332
			float fog_aerial_perspective; // 4 - 336

			float z_far; // 4 - 340
			uint32_t directional_light_count; // 4 - 344
			uint32_t fog_use_legacy_blending; // 4 - 348
			uint32_t pad1; // 4 - 352
		};

		UBO ubo;

		uint32_t view_count = 1;
		Transform3D cam_transform;
		Projection cam_projection;

		SkyDirectionalLightData *directional_lights = nullptr;
		SkyDirectionalLightData *last_frame_directional_lights = nullptr;
		uint32_t max_directional_lights;
		uint32_t last_frame_directional_light_count;
		RID directional_light_buffer;
		RID uniform_set;
		RID uniform_buffer;
		RID fog_uniform_set;
		RID default_fog_uniform_set;

		RID fog_shader;
		RID fog_material;

		// These are lazily initialized, use "get_fog_only_texture_uniform_set" instead.
		RID fog_only_texture_uniform_set;
		RID fog_only_texture_multiview_uniform_set;

		RID get_fog_only_texture_uniform_set(RID in_default_shader_rd, bool in_is_multiview);
	} sky_scene_state;

	struct ReflectionData {
		struct Layer {
			struct Mipmap {
				RID framebuffer;
				RID view;
				Size2i size;
			};
			LocalVector<Mipmap> mipmaps;
		};

		struct DownsampleLayer {
			struct Mipmap {
				RID view;
				Size2i size;

				// Used only for the raster version.
				RID octmap_view;
				RID framebuffer;
			};
			LocalVector<Mipmap> mipmaps;
		};

		RID radiance_base_octmap;
		RID downsampled_radiance_octmap;
		DownsampleLayer downsampled_layer;
		RID coefficient_buffer;

		bool dirty = true;
		float uv_border_size = 0.0; // Border size in UV space.

		LocalVector<Layer> layers;

		void clear_reflection_data();
		void update_reflection_data(int in_size_arg, int in_mipmaps, bool in_use_array, RID in_base_oct, int in_base_layer, bool in_low_quality, int in_roughness_layers, RenderingDevice::DataFormat in_texture_format, float in_border_size);
		void create_reflection_fast_filter(bool in_use_arrays);
		void create_reflection_importance_sample(bool in_use_arrays, int in_base_layer, uint32_t in_sky_ggx_samples_quality);
		void update_reflection_mipmaps(int in_start, int in_end_arg);
	};

	/* Sky shader */

	struct SkyShader {
		SkyShaderRD shader;
		ShaderCompiler compiler;

		RID default_shader;
		RID default_material;
		RID default_shader_rd;
		RID default_multiview_shader_rd; // This is lazily initialized, use "get_default_shader_rd" instead.

		RID get_default_shader_rd(bool in_is_multiview = false);
	} sky_shader;

	struct SkyMaterialData : public RendererRD::MaterialStorage::MaterialData {
		SkyShaderData *shader_data = nullptr;
		RID uniform_set;
		bool uniform_set_updated;

		virtual void set_render_priority(int in_priority) {}
		virtual void set_next_pass(RID in_pass) {}
		virtual bool update_parameters(const HashMap<StringName, Variant> &in_parameters, bool in_uniform_dirty, bool in_textures_dirty);
		virtual ~SkyMaterialData();
	};

private:
	SkyMaterialData *_get_sky_material_data(RID in_env);
	SkyMaterialData *_get_flat_color_sky_material_data(RID in_env);

public:
	struct Sky {
		static inline const int REAL_TIME_SIZE = 256;
		static inline const int REAL_TIME_ROUGHNESS_LAYERS = 7;

		RID radiance;
		RID radiance_first_layer_slice;
		RID quarter_res_pass;
		RID quarter_res_framebuffer;
		Size2i screen_size;

		RID uniform_set;

		RID material;
		RID uniform_buffer;

		int radiance_size = REAL_TIME_SIZE;
		float uv_border_size = 0.0; // Border size in UV space.

		RenderingSystemEnums::SkyMode mode = RenderingSystemEnums::SKY_MODE_AUTOMATIC;
		RenderingSystemEnums::SkyMode internal_mode = RenderingSystemEnums::SKY_MODE_INCREMENTAL; // When using SKY_MODE_AUTOMATIC, this is the mode used internally.

		ReflectionData reflection;
		bool dirty = false;
		int processing_layer = 0;
		Sky *dirty_list = nullptr;
		float baked_exposure = 1.0;

		// State to track when radiance octmap needs updating.
		SkyMaterialData *prev_material_data = nullptr;
		Vector3 prev_position;
		float prev_time;
		float prev_fog_aerial_perspective = 0.0;
		Color prev_fog_light_color;
		float prev_fog_sun_scatter = 0.0;
		bool prev_fog_enabled = false;
		float prev_fog_density = 0.0;
		float prev_fog_sky_affect = 0.0;
		float prev_fog_light_energy = 0.0;

		void free_radiance();

		void free();

		RID get_textures(SkyTextureSetVersion in_version_arg, RID in_default_shader_rd, bool in_is_multiview, Ref<RenderSceneBuffersRD> in_render_buffers);
		bool set_radiance_size(int in_radiance_size);
		int get_radiance_size() const;
		bool set_mode(RenderingSystemEnums::SkyMode in_mode);
		bool set_material(RID in_material);
		Ref<Image> bake_panorama(float in_energy, int in_roughness_layers, bool in_use_array, const Size2i &in_size_arg);
	};

	uint32_t sky_ggx_samples_quality;
	bool sky_use_octmap_array;

	Sky *dirty_sky_list = nullptr;
	mutable RID_Owner<Sky, true> sky_owner;
	int roughness_layers;
	RendererRD::SkyOcclusion *occlusion = nullptr;

	RendererRD::MaterialStorage::ShaderData *_create_sky_shader_func();
	static RendererRD::MaterialStorage::ShaderData *_create_sky_shader_funcs();

	RendererRD::MaterialStorage::MaterialData *_create_sky_material_func(SkyShaderData *in_shader);
	static RendererRD::MaterialStorage::MaterialData *_create_sky_material_funcs(RendererRD::MaterialStorage::ShaderData *in_shader);

	SkyRD();
	void init();
	void set_texture_format(RenderingDevice::DataFormat in_texture_format);
	~SkyRD();

	void setup_sky(const RenderDataRD *in_render_data, const Size2i in_screen_size);
	void update_radiance_buffers(Ref<RenderSceneBuffersRD> in_render_buffers, RID in_env, const Vector3 &in_global_pos, double in_time, float in_luminance_multiplier = 1.0, float in_brightness_multiplier = 1.0);
	// Given the world's depth, the half size pass skips the sky that is hidden behind it.
	// It takes one more parameter, not an options object, to keep the shape of those around it.
	void update_res_buffers(Ref<RenderSceneBuffersRD> in_render_buffers, RID in_env, double in_time, float in_luminance_multiplier = 1.0, float in_brightness_multiplier = 1.0, RID in_scene_depth = RID());
	void draw_sky(RenderingDevice::DrawListID in_draw_list, Ref<RenderSceneBuffersRD> in_render_buffers, RID in_env, RID in_fb, double in_time, float in_luminance_multiplier = 1.0, float in_brightness_multiplier = 1.0);

	void invalidate_sky(Sky *in_sky);
	void update_dirty_skys();

	RID sky_get_material(RID in_sky) const;
	RID sky_get_radiance_texture_rd(RID in_sky) const;
	float sky_get_baked_exposure(RID in_sky) const;

	RID allocate_sky_rid();
	void initialize_sky_rid(RID in_rid);
	Sky *get_sky(RID in_sky) const;
	void free_sky(RID in_sky);
	void sky_set_radiance_size(RID in_sky, int in_radiance_size);
	int sky_get_radiance_size(RID in_sky) const;
	void sky_set_mode(RID in_sky, RenderingSystemEnums::SkyMode in_mode);
	void sky_set_material(RID in_sky, RID in_material);
	Ref<Image> sky_bake_panorama(RID in_sky, float in_energy, bool in_bake_irradiance, const Size2i &in_size_arg);
	float sky_get_uv_border_size(RID in_sky);
};

} // namespace RendererRD
