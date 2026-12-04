/**************************************************************************/
/*  ss_effects.cpp                                                        */

#include "ss_effects.h"

#include "core/config/project_settings.h"
#include "systems/rendering/renderer_rendering_device/effects/copy_effects.h"
#include "systems/rendering/renderer_rendering_device/storage_rendering_device/material_storage.h"
#include "systems/rendering/renderer_rendering_device/storage_rendering_device/render_scene_buffers_rendering_device.h"
#include "systems/rendering/renderer_rendering_device/uniform_set_cache_rendering_device.h"

using namespace RendererRD;

SSEffects *SSEffects::singleton = nullptr;

static _FORCE_INLINE_ void store_camera(const Projection &in_mtx, float *in_array) {
	for (int i = 0; i < 4; i++) {
		for (int j = 0; j < 4; j++) {
			in_array[i * 4 + j] = in_mtx.columns[i][j];
		}
	}
}

SSEffects::SSEffects() {
	singleton = this;

	// Initialize depth buffer for screen space effects
	{
		Vector<String> downsampler_modes;
		downsampler_modes.push_back("\n");
		downsampler_modes.push_back("\n#define USE_HALF_SIZE\n");
		downsampler_modes.push_back("\n#define GENERATE_MIPS\n");
		downsampler_modes.push_back("\n#define GENERATE_MIPS\n#define USE_HALF_SIZE\n");
		downsampler_modes.push_back("\n#define USE_HALF_BUFFERS\n");
		downsampler_modes.push_back("\n#define USE_HALF_BUFFERS\n#define USE_HALF_SIZE\n");
		downsampler_modes.push_back("\n#define GENERATE_MIPS\n#define GENERATE_FULL_MIPS");

		ss_effects.downsample_shader.initialize(downsampler_modes);

		ss_effects.downsample_shader_version = ss_effects.downsample_shader.version_create();

		for (int i = 0; i < SS_EFFECTS_MAX; i++) {
			ss_effects.pipelines[i].create_compute_pipeline(ss_effects.downsample_shader.version_get_shader(ss_effects.downsample_shader_version, i));
		}

		ss_effects.gather_constants_buffer = RenderingDevice::get_singleton()->uniform_buffer_create(sizeof(SSEffectsGatherConstants));
		SSEffectsGatherConstants gather_constants;

		const int sub_pass_count = 5;
		for (int pass = 0; pass < 4; pass++) {
			for (int subPass = 0; subPass < sub_pass_count; subPass++) {
				int a = pass;

				int spmap[5]{ 0, 1, 4, 3, 2 };
				int b = spmap[subPass];

				float ca, sa;
				float angle0 = (float(a) + float(b) / float(sub_pass_count)) * Math::PI * 0.5f;

				ca = Math::cos(angle0);
				sa = Math::sin(angle0);

				float scale = 1.0f + (a - 1.5f + (b - (sub_pass_count - 1.0f) * 0.5f) / float(sub_pass_count)) * 0.07f;

				gather_constants.rotation_matrices[pass * 20 + subPass * 4 + 0] = scale * ca;
				gather_constants.rotation_matrices[pass * 20 + subPass * 4 + 1] = scale * -sa;
				gather_constants.rotation_matrices[pass * 20 + subPass * 4 + 2] = -scale * sa;
				gather_constants.rotation_matrices[pass * 20 + subPass * 4 + 3] = -scale * ca;
			}
		}

		RenderingDevice::get_singleton()->buffer_update(ss_effects.gather_constants_buffer, 0, sizeof(SSEffectsGatherConstants), &gather_constants);
	}

	// Initialize Screen Space Indirect Lighting (SSIL)
	ssil_set_quality(RenderingSystemEnums::EnvironmentSSILQuality(int(GET_PROJECT_SETTING("rendering/environment/ssil/quality"))), GET_PROJECT_SETTING("rendering/environment/ssil/half_size"), GET_PROJECT_SETTING("rendering/environment/ssil/adaptive_target"), GET_PROJECT_SETTING("rendering/environment/ssil/blur_passes"), GET_PROJECT_SETTING("rendering/environment/ssil/fadeout_from"), GET_PROJECT_SETTING("rendering/environment/ssil/fadeout_to"));

	{
		Vector<String> ssil_modes;
		ssil_modes.push_back("\n");
		ssil_modes.push_back("\n#define SSIL_BASE\n");
		ssil_modes.push_back("\n#define ADAPTIVE\n");

		ssil.gather_shader.initialize(ssil_modes);

		ssil.gather_shader_version = ssil.gather_shader.version_create();

		for (int i = SSIL_GATHER; i <= SSIL_GATHER_ADAPTIVE; i++) {
			ssil.pipelines[i].create_compute_pipeline(ssil.gather_shader.version_get_shader(ssil.gather_shader_version, i));
		}
		ssil.projection_uniform_buffer = RenderingDevice::get_singleton()->uniform_buffer_create(sizeof(SSILProjectionUniforms));
	}

	{
		Vector<String> ssil_modes;
		ssil_modes.push_back("\n#define GENERATE_MAP\n");
		ssil_modes.push_back("\n#define PROCESS_MAPA\n");
		ssil_modes.push_back("\n#define PROCESS_MAPB\n");

		ssil.importance_map_shader.initialize(ssil_modes);

		ssil.importance_map_shader_version = ssil.importance_map_shader.version_create();

		for (int i = SSIL_GENERATE_IMPORTANCE_MAP; i <= SSIL_PROCESS_IMPORTANCE_MAPB; i++) {
			ssil.pipelines[i].create_compute_pipeline(ssil.importance_map_shader.version_get_shader(ssil.importance_map_shader_version, i - SSIL_GENERATE_IMPORTANCE_MAP));
		}
		ssil.importance_map_load_counter = RenderingDevice::get_singleton()->storage_buffer_create(sizeof(uint32_t));
		int zero[1] = { 0 };
		RenderingDevice::get_singleton()->buffer_update(ssil.importance_map_load_counter, 0, sizeof(uint32_t), &zero);
		RenderingDevice::get_singleton()->set_resource_name(ssil.importance_map_load_counter, "Importance Map Load Counter");

		Vector<RenderingDevice::Uniform> uniforms;
		{
			RenderingDevice::Uniform u;
			u.uniform_type = RenderingDevice::UNIFORM_TYPE_STORAGE_BUFFER;
			u.binding = 0;
			u.append_id(ssil.importance_map_load_counter);
			uniforms.push_back(u);
		}
		ssil.counter_uniform_set = RenderingDevice::get_singleton()->uniform_set_create(uniforms, ssil.importance_map_shader.version_get_shader(ssil.importance_map_shader_version, 2), 2);
		RenderingDevice::get_singleton()->set_resource_name(ssil.counter_uniform_set, "Load Counter Uniform Set");
	}

	{
		Vector<String> ssil_modes;
		ssil_modes.push_back("\n#define MODE_NON_SMART\n");
		ssil_modes.push_back("\n#define MODE_SMART\n");
		ssil_modes.push_back("\n#define MODE_WIDE\n");

		ssil.blur_shader.initialize(ssil_modes);

		ssil.blur_shader_version = ssil.blur_shader.version_create();
		for (int i = SSIL_BLUR_PASS; i <= SSIL_BLUR_PASS_WIDE; i++) {
			ssil.pipelines[i].create_compute_pipeline(ssil.blur_shader.version_get_shader(ssil.blur_shader_version, i - SSIL_BLUR_PASS));
		}
	}

	{
		Vector<String> ssil_modes;
		ssil_modes.push_back("\n#define MODE_NON_SMART\n");
		ssil_modes.push_back("\n#define MODE_SMART\n");
		ssil_modes.push_back("\n#define MODE_HALF\n");

		ssil.interleave_shader.initialize(ssil_modes);

		ssil.interleave_shader_version = ssil.interleave_shader.version_create();
		for (int i = SSIL_INTERLEAVE; i <= SSIL_INTERLEAVE_HALF; i++) {
			ssil.pipelines[i].create_compute_pipeline(ssil.interleave_shader.version_get_shader(ssil.interleave_shader_version, i - SSIL_INTERLEAVE));
		}
	}

	// Initialize Screen Space Ambient Occlusion (SSAO)
	ssao_set_quality(RenderingSystemEnums::EnvironmentSSAOQuality(int(GET_PROJECT_SETTING("rendering/environment/ssao/quality"))), GET_PROJECT_SETTING("rendering/environment/ssao/half_size"), GET_PROJECT_SETTING("rendering/environment/ssao/adaptive_target"), GET_PROJECT_SETTING("rendering/environment/ssao/blur_passes"), GET_PROJECT_SETTING("rendering/environment/ssao/fadeout_from"), GET_PROJECT_SETTING("rendering/environment/ssao/fadeout_to"));

	{
		RenderingDevice::SamplerState sampler;
		sampler.mag_filter = RenderingDevice::SAMPLER_FILTER_NEAREST;
		sampler.min_filter = RenderingDevice::SAMPLER_FILTER_NEAREST;
		sampler.mip_filter = RenderingDevice::SAMPLER_FILTER_NEAREST;
		sampler.repeat_u = RenderingDevice::SAMPLER_REPEAT_MODE_MIRRORED_REPEAT;
		sampler.repeat_v = RenderingDevice::SAMPLER_REPEAT_MODE_MIRRORED_REPEAT;
		sampler.repeat_w = RenderingDevice::SAMPLER_REPEAT_MODE_MIRRORED_REPEAT;
		sampler.max_lod = 4;

		uint32_t pipeline = 0;
		{
			Vector<String> ssao_modes;

			ssao_modes.push_back("\n");
			ssao_modes.push_back("\n#define SSAO_BASE\n");
			ssao_modes.push_back("\n#define ADAPTIVE\n");

			ssao.gather_shader.initialize(ssao_modes);

			ssao.gather_shader_version = ssao.gather_shader.version_create();

			for (int i = 0; i <= SSAO_GATHER_ADAPTIVE; i++) {
				ssao.pipelines[pipeline].create_compute_pipeline(ssao.gather_shader.version_get_shader(ssao.gather_shader_version, i));
				pipeline++;
			}
		}

		{
			Vector<String> ssao_modes;
			ssao_modes.push_back("\n#define GENERATE_MAP\n");
			ssao_modes.push_back("\n#define PROCESS_MAPA\n");
			ssao_modes.push_back("\n#define PROCESS_MAPB\n");

			ssao.importance_map_shader.initialize(ssao_modes);

			ssao.importance_map_shader_version = ssao.importance_map_shader.version_create();

			for (int i = SSAO_GENERATE_IMPORTANCE_MAP; i <= SSAO_PROCESS_IMPORTANCE_MAPB; i++) {
				ssao.pipelines[pipeline].create_compute_pipeline(ssao.importance_map_shader.version_get_shader(ssao.importance_map_shader_version, i - SSAO_GENERATE_IMPORTANCE_MAP));

				pipeline++;
			}

			ssao.importance_map_load_counter = RenderingDevice::get_singleton()->storage_buffer_create(sizeof(uint32_t));
			int zero[1] = { 0 };
			RenderingDevice::get_singleton()->buffer_update(ssao.importance_map_load_counter, 0, sizeof(uint32_t), &zero);
			RenderingDevice::get_singleton()->set_resource_name(ssao.importance_map_load_counter, "Importance Map Load Counter");

			Vector<RenderingDevice::Uniform> uniforms;
			{
				RenderingDevice::Uniform u;
				u.uniform_type = RenderingDevice::UNIFORM_TYPE_STORAGE_BUFFER;
				u.binding = 0;
				u.append_id(ssao.importance_map_load_counter);
				uniforms.push_back(u);
			}
			ssao.counter_uniform_set = RenderingDevice::get_singleton()->uniform_set_create(uniforms, ssao.importance_map_shader.version_get_shader(ssao.importance_map_shader_version, 2), 2);
			RenderingDevice::get_singleton()->set_resource_name(ssao.counter_uniform_set, "Load Counter Uniform Set");
		}

		{
			Vector<String> ssao_modes;
			ssao_modes.push_back("\n#define MODE_NON_SMART\n");
			ssao_modes.push_back("\n#define MODE_SMART\n");
			ssao_modes.push_back("\n#define MODE_WIDE\n");

			ssao.blur_shader.initialize(ssao_modes);

			ssao.blur_shader_version = ssao.blur_shader.version_create();

			for (int i = SSAO_BLUR_PASS; i <= SSAO_BLUR_PASS_WIDE; i++) {
				ssao.pipelines[pipeline].create_compute_pipeline(ssao.blur_shader.version_get_shader(ssao.blur_shader_version, i - SSAO_BLUR_PASS));

				pipeline++;
			}
		}

		{
			Vector<String> ssao_modes;
			ssao_modes.push_back("\n#define MODE_NON_SMART\n");
			ssao_modes.push_back("\n#define MODE_SMART\n");
			ssao_modes.push_back("\n#define MODE_HALF\n");

			ssao.interleave_shader.initialize(ssao_modes);

			ssao.interleave_shader_version = ssao.interleave_shader.version_create();
			for (int i = SSAO_INTERLEAVE; i <= SSAO_INTERLEAVE_HALF; i++) {
				ssao.pipelines[pipeline].create_compute_pipeline(ssao.interleave_shader.version_get_shader(ssao.interleave_shader_version, i - SSAO_INTERLEAVE));
				pipeline++;
			}
		}

		RETURN_IF(pipeline != SSAO_MAX);

		ss_effects.mirror_sampler = RenderingDevice::get_singleton()->sampler_create(sampler);
	}

	// Screen Space Reflections
	ssr_half_size = GET_PROJECT_SETTING("rendering/environment/screen_space_reflection/half_size");

	{
		{
			Vector<String> ssr_downsample_modes;
			ssr_downsample_modes.push_back("\n"); // SCREEN_SPACE_REFLECTION_DOWNSAMPLE_DEFAULT
			ssr_downsample_modes.push_back("\n#define MODE_ODD_WIDTH\n"); // SCREEN_SPACE_REFLECTION_DOWNSAMPLE_ODD_WIDTH
			ssr_downsample_modes.push_back("\n#define MODE_ODD_HEIGHT\n"); // SCREEN_SPACE_REFLECTION_DOWNSAMPLE_ODD_HEIGHT
			ssr_downsample_modes.push_back("\n#define MODE_ODD_WIDTH\n#define MODE_ODD_HEIGHT\n"); // SCREEN_SPACE_REFLECTION_DOWNSAMPLE_ODD_WIDTH_AND_HEIGHT

			ssr.downsample_shader.initialize(ssr_downsample_modes);
			ssr.downsample_shader_version = ssr.downsample_shader.version_create();

			for (uint32_t i = 0; i < SCREEN_SPACE_REFLECTION_DOWNSAMPLE_MAX; i++) {
				ssr.downsample_pipelines[i].create_compute_pipeline(ssr.downsample_shader.version_get_shader(ssr.downsample_shader_version, i));
			}
		}

		{
			Vector<String> ssr_hiz_modes;
			ssr_hiz_modes.push_back("\n"); // SCREEN_SPACE_REFLECTION_HIZ_DEFAULT
			ssr_hiz_modes.push_back("\n#define MODE_ODD_WIDTH\n"); // SCREEN_SPACE_REFLECTION_HIZ_ODD_WIDTH
			ssr_hiz_modes.push_back("\n#define MODE_ODD_HEIGHT\n"); // SCREEN_SPACE_REFLECTION_HIZ_ODD_HEIGHT
			ssr_hiz_modes.push_back("\n#define MODE_ODD_WIDTH\n#define MODE_ODD_HEIGHT\n"); // SCREEN_SPACE_REFLECTION_HIZ_ODD_WIDTH_AND_HEIGHT

			ssr.hiz_shader.initialize(ssr_hiz_modes);
			ssr.hiz_shader_version = ssr.hiz_shader.version_create();

			for (uint32_t i = 0; i < SCREEN_SPACE_REFLECTION_HIZ_MAX; i++) {
				ssr.hiz_pipelines[i].create_compute_pipeline(ssr.hiz_shader.version_get_shader(ssr.hiz_shader_version, i));
			}
		}

		{
			Vector<String> ssr_modes;
			ssr_modes.push_back("\n");

			ssr.ssr_shader.initialize(ssr_modes);
			ssr.ssr_shader_version = ssr.ssr_shader.version_create();

			ssr.ssr_pipeline.create_compute_pipeline(ssr.ssr_shader.version_get_shader(ssr.ssr_shader_version, 0));
		}

		{
			Vector<String> ssr_filter_modes;
			ssr_filter_modes.push_back("\n");

			ssr.filter_shader.initialize(ssr_filter_modes);
			ssr.filter_shader_version = ssr.filter_shader.version_create();

			ssr.filter_pipeline.create_compute_pipeline(ssr.filter_shader.version_get_shader(ssr.filter_shader_version, 0));
		}

		{
			Vector<String> ssr_resolve_modes;
			ssr_resolve_modes.push_back("\n");

			ssr.resolve_shader.initialize(ssr_resolve_modes);
			ssr.resolve_shader_version = ssr.resolve_shader.version_create();

			ssr.resolve_pipeline.create_compute_pipeline(ssr.resolve_shader.version_get_shader(ssr.resolve_shader_version, 0));
		}
	}

	// Screen Space Shadows
	{
		RenderingDevice::SamplerState sampler_state;
		sampler_state.mag_filter = RenderingDevice::SAMPLER_FILTER_NEAREST;
		sampler_state.min_filter = RenderingDevice::SAMPLER_FILTER_NEAREST;
		sampler_state.repeat_u = RenderingDevice::SAMPLER_REPEAT_MODE_CLAMP_TO_BORDER;
		sampler_state.repeat_v = RenderingDevice::SAMPLER_REPEAT_MODE_CLAMP_TO_BORDER;
		sampler_state.border_color = RenderingDevice::SAMPLER_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK; // = 0.0
		RID border_sampler = RenderingDevice::get_singleton()->sampler_create(sampler_state);

		{
			Vector<String> sscs_modes;
			sscs_modes.push_back("\n#define READ_COUNT 2\n");
			sscs_modes.push_back("\n#define READ_COUNT 3\n");
			sscs_modes.push_back("\n#define READ_COUNT 4\n");
			sscs.sscs_shader.initialize(sscs_modes);
			sscs.sscs_shader_version = sscs.sscs_shader.version_create();

			for (uint32_t i = 0; i < SCREEN_SPACE_CONTACT_SHADOWS_MAX; i++) {
				sscs.sscs_pipelines[i].create_compute_pipeline(sscs.sscs_shader.version_get_shader(sscs.sscs_shader_version, i));
			}

			sscs.border_sampler = border_sampler;
		}
	}

	// Subsurface scattering
	sss_quality = RenderingSystemEnums::SubSurfaceScatteringQuality(int(GET_PROJECT_SETTING("rendering/environment/subsurface_scattering/subsurface_scattering_quality")));
	sss_scale = GET_PROJECT_SETTING("rendering/environment/subsurface_scattering/subsurface_scattering_scale");
	sss_depth_scale = GET_PROJECT_SETTING("rendering/environment/subsurface_scattering/subsurface_scattering_depth_scale");

	{
		Vector<String> sss_modes;
		sss_modes.push_back("\n#define USE_11_SAMPLES\n");
		sss_modes.push_back("\n#define USE_17_SAMPLES\n");
		sss_modes.push_back("\n#define USE_25_SAMPLES\n");

		sss.shader.initialize(sss_modes);

		sss.shader_version = sss.shader.version_create();

		for (int i = 0; i < SUBSURFACE_SCATTERING_MODE_MAX; i++) {
			sss.pipelines[i].create_compute_pipeline(sss.shader.version_get_shader(sss.shader_version, i));
		}
	}
}

void SSEffects::allocate_last_frame_buffer(Ref<RenderSceneBuffersRD> in_render_buffers, bool in_use_ssil, bool in_use_ssr) {
	Size2i last_frame_size = in_render_buffers->get_internal_size();
	uint32_t mipmaps = 1;
	uint32_t view_count = in_render_buffers->get_view_count();

	if (!in_use_ssil && in_use_ssr && ssr_half_size) {
		last_frame_size /= 2;
	}

	if (in_use_ssil) {
		mipmaps = 6;
	}

	bool should_create = true;
	bool has_texture = in_render_buffers->has_texture(RB_SCOPE_SSLF, RB_LAST_FRAME);

	if (has_texture) {
		RID last_frame_texture = in_render_buffers->get_texture(RB_SCOPE_SSLF, RB_LAST_FRAME);
		RenderingDevice::TextureFormat texture_format = RenderingDevice::get_singleton()->texture_get_format(last_frame_texture);
		should_create = texture_format.width != (uint32_t)last_frame_size.width || texture_format.height != (uint32_t)last_frame_size.height || texture_format.mipmaps != mipmaps || texture_format.array_layers != view_count;
	}

	if (should_create) {
		if (has_texture) {
			in_render_buffers->clear_context(RB_SCOPE_SSLF);
		}

		RID last_frame_texture = in_render_buffers->create_texture(RB_SCOPE_SSLF, RB_LAST_FRAME, RenderingDevice::DATA_FORMAT_R16G16B16A16_SFLOAT, RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_STORAGE_BIT | RenderingDevice::TEXTURE_USAGE_CAN_COPY_TO_BIT, RenderingDevice::TEXTURE_SAMPLES_1, last_frame_size, view_count, mipmaps);
		RenderingDevice::get_singleton()->texture_clear(last_frame_texture, Color(0, 0, 0, 0), 0, mipmaps, 0, view_count);
	}
}

void SSEffects::copy_internal_texture_to_last_frame(Ref<RenderSceneBuffersRD> in_render_buffers, CopyEffects &in_copy_effects) {
	uint32_t mipmaps = in_render_buffers->get_texture_format(RB_SCOPE_SSLF, RB_LAST_FRAME).mipmaps;
	for (uint32_t v = 0; v < in_render_buffers->get_view_count(); v++) {
		for (uint32_t m = 0; m < mipmaps; m++) {
			RID source;
			if (m == 0) {
				source = in_render_buffers->get_internal_texture(v);
			} else {
				source = in_render_buffers->get_texture_slice(RB_SCOPE_SSLF, RB_LAST_FRAME, v, m - 1);
			}

			RID dest = in_render_buffers->get_texture_slice(RB_SCOPE_SSLF, RB_LAST_FRAME, v, m);

			Size2i source_size = RenderingDevice::get_singleton()->texture_size(source);
			Size2i dest_size = RenderingDevice::get_singleton()->texture_size(dest);

			if (m == 0 && source_size == dest_size) {
				in_copy_effects.copy_to_rect(source, dest, Rect2i(Vector2i(), source_size), false, false, false, false, false, true);
			} else {
				in_copy_effects.make_mipmap(source, dest, dest_size);
			}
		}
	}
}

SSEffects::~SSEffects() {
	{
		// Cleanup SS Reflections
		for (int i = 0; i < SCREEN_SPACE_REFLECTION_DOWNSAMPLE_MAX; i++) {
			ssr.downsample_pipelines[i].free();
		}
		for (int i = 0; i < SCREEN_SPACE_REFLECTION_HIZ_MAX; i++) {
			ssr.hiz_pipelines[i].free();
		}
		ssr.ssr_pipeline.free();
		ssr.filter_pipeline.free();
		ssr.resolve_pipeline.free();

		ssr.downsample_shader.version_free(ssr.downsample_shader_version);
		ssr.hiz_shader.version_free(ssr.hiz_shader_version);
		ssr.ssr_shader.version_free(ssr.ssr_shader_version);
		ssr.filter_shader.version_free(ssr.filter_shader_version);
		ssr.resolve_shader.version_free(ssr.resolve_shader_version);

		if (ssr.ubo.is_valid()) {
			RenderingDevice::get_singleton()->free_rid(ssr.ubo);
		}
	}

	{
		for (int i = 0; i < SCREEN_SPACE_CONTACT_SHADOWS_MAX; i++) {
			sscs.sscs_pipelines[i].free();
		}
		sscs.sscs_shader.version_free(sscs.sscs_shader_version);

		RenderingDevice::get_singleton()->free_rid(sscs.border_sampler);
	}

	{
		// Cleanup SS downsampler
		for (int i = 0; i < SS_EFFECTS_MAX; i++) {
			ss_effects.pipelines[i].free();
		}

		ss_effects.downsample_shader.version_free(ss_effects.downsample_shader_version);

		RenderingDevice::get_singleton()->free_rid(ss_effects.mirror_sampler);
		RenderingDevice::get_singleton()->free_rid(ss_effects.gather_constants_buffer);
	}

	{
		// Cleanup SSIL
		for (int i = 0; i < SSIL_MAX; i++) {
			ssil.pipelines[i].free();
		}

		ssil.blur_shader.version_free(ssil.blur_shader_version);
		ssil.gather_shader.version_free(ssil.gather_shader_version);
		ssil.interleave_shader.version_free(ssil.interleave_shader_version);
		ssil.importance_map_shader.version_free(ssil.importance_map_shader_version);

		RenderingDevice::get_singleton()->free_rid(ssil.importance_map_load_counter);
		RenderingDevice::get_singleton()->free_rid(ssil.projection_uniform_buffer);
	}

	{
		// Cleanup SSAO
		for (int i = 0; i < SSAO_MAX; i++) {
			ssao.pipelines[i].free();
		}

		ssao.blur_shader.version_free(ssao.blur_shader_version);
		ssao.gather_shader.version_free(ssao.gather_shader_version);
		ssao.interleave_shader.version_free(ssao.interleave_shader_version);
		ssao.importance_map_shader.version_free(ssao.importance_map_shader_version);

		RenderingDevice::get_singleton()->free_rid(ssao.importance_map_load_counter);
	}

	{
		// Cleanup Subsurface scattering
		for (int i = 0; i < SUBSURFACE_SCATTERING_MODE_MAX; i++) {
			sss.pipelines[i].free();
		}

		sss.shader.version_free(sss.shader_version);
	}

	singleton = nullptr;
}

/* SS Downsampler */

void SSEffects::downsample_depth(Ref<RenderSceneBuffersRD> in_render_buffers, uint32_t in_view, const Projection &in_projection) {
	UniformSetCacheRD *uniform_set_cache = UniformSetCacheRD::get_singleton();
	RETURN_IF_NULL(uniform_set_cache);
	MaterialStorage *material_storage = MaterialStorage::get_singleton();
	RETURN_IF_NULL(material_storage);

	uint32_t view_count = in_render_buffers->get_view_count();
	Size2i full_screen_size = in_render_buffers->get_internal_size();
	Size2i size((full_screen_size.x + 1) / 2, (full_screen_size.y + 1) / 2);

	// Make sure our buffers exist, buffers are automatically cleared if view count or size changes.
	if (!in_render_buffers->has_texture(RB_SCOPE_SSDS, RB_LINEAR_DEPTH)) {
		in_render_buffers->create_texture(RB_SCOPE_SSDS, RB_LINEAR_DEPTH, RenderingDevice::DATA_FORMAT_R16_SFLOAT, RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_STORAGE_BIT, RenderingDevice::TEXTURE_SAMPLES_1, size, view_count * 4, 5);
	}

	// Downsample and deinterleave the depth buffer for SSAO and SSIL
	RenderingDevice::ComputeListID compute_list = RenderingDevice::get_singleton()->compute_list_begin();

	int downsample_mode = SS_EFFECTS_DOWNSAMPLE;
	bool use_mips = ssao_quality > RenderingSystemEnums::ENV_SSAO_QUALITY_MEDIUM || ssil_quality > RenderingSystemEnums::ENV_SSIL_QUALITY_MEDIUM;

	if (ssao_quality == RenderingSystemEnums::ENV_SSAO_QUALITY_VERY_LOW && ssil_quality == RenderingSystemEnums::ENV_SSIL_QUALITY_VERY_LOW) {
		downsample_mode = SS_EFFECTS_DOWNSAMPLE_HALF;
	} else if (use_mips) {
		downsample_mode = SS_EFFECTS_DOWNSAMPLE_MIPMAP;
	}

	bool use_half_size = false;
	bool use_full_mips = false;

	if (ssao_half_size && ssil_half_size) {
		downsample_mode++;
		use_half_size = true;
	} else if (ssao_half_size != ssil_half_size) {
		if (use_mips) {
			downsample_mode = SS_EFFECTS_DOWNSAMPLE_FULL_MIPS;
			use_full_mips = true;
		} else {
			// Only need the first two mipmaps, but the cost to generate the next two is trivial
			// TODO investigate the benefit of a shader version to generate only 2 mips
			downsample_mode = SS_EFFECTS_DOWNSAMPLE_MIPMAP;
			use_mips = true;
		}
	}

	RID shader = ss_effects.downsample_shader.version_get_shader(ss_effects.downsample_shader_version, downsample_mode);
	int depth_index = use_half_size ? 1 : 0;

	RenderingDevice::get_singleton()->draw_command_begin_label("Downsample Depth");

	RID downsample_uniform_set;
	if (use_mips) {
		// Grab our downsample uniform set from cache, these are automatically cleaned up if the depth textures are cleared.
		// This also ensures we can switch between left eye and right eye uniform sets without recreating the uniform twice a frame.
		thread_local LocalVector<RenderingDevice::Uniform> u_depths;
		u_depths.clear();

		// Note, use_full_mips is true if either SSAO or SSIL uses half size, but the other full size and we're using mips.
		// That means we're filling all 5 levels.
		// In this scenario `depth_index` will be 0.
		for (int i = 0; i < (use_full_mips ? 4 : 3); i++) {
			RID depth_mipmap = in_render_buffers->get_texture_slice(RB_SCOPE_SSDS, RB_LINEAR_DEPTH, in_view * 4, depth_index + i + 1, 4, 1);

			RenderingDevice::Uniform u_depth;
			u_depth.uniform_type = RenderingDevice::UNIFORM_TYPE_IMAGE;
			u_depth.binding = i;
			u_depth.append_id(depth_mipmap);
			u_depths.push_back(u_depth);
		}

		// This before only used SS_EFFECTS_DOWNSAMPLE_MIPMAP or SS_EFFECTS_DOWNSAMPLE_FULL_MIPS
		downsample_uniform_set = uniform_set_cache->get_cache_vec(shader, 2, u_depths);
	}

	Projection correction;
	correction.set_depth_correction(false);
	Projection temp = correction * in_projection;

	float depth_linearize_mul = -temp.columns[3][2];
	float depth_linearize_add = temp.columns[2][2];
	if (depth_linearize_mul * depth_linearize_add < 0) {
		depth_linearize_add = -depth_linearize_add;
	}

	ss_effects.downsample_push_constant.orthogonal = in_projection.is_orthogonal();
	ss_effects.downsample_push_constant.z_near = depth_linearize_mul;
	ss_effects.downsample_push_constant.z_far = depth_linearize_add;
	if (ss_effects.downsample_push_constant.orthogonal) {
		ss_effects.downsample_push_constant.z_near = in_projection.get_z_near();
		ss_effects.downsample_push_constant.z_far = in_projection.get_z_far();
	}
	ss_effects.downsample_push_constant.pixel_size[0] = 1.0 / full_screen_size.x;
	ss_effects.downsample_push_constant.pixel_size[1] = 1.0 / full_screen_size.y;
	ss_effects.downsample_push_constant.radius_sq = 1.0;

	RID default_sampler = material_storage->sampler_rd_get_default(RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_LINEAR, RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED);

	RID depth_texture = in_render_buffers->get_depth_texture(in_view);
	RID depth_mipmap = in_render_buffers->get_texture_slice(RB_SCOPE_SSDS, RB_LINEAR_DEPTH, in_view * 4, depth_index, 4, 1);

	RenderingDevice::Uniform u_depth_buffer(RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 0, Vector<RID>({ default_sampler, depth_texture }));
	RenderingDevice::Uniform u_depth_mipmap(RenderingDevice::UNIFORM_TYPE_IMAGE, 0, Vector<RID>({ depth_mipmap }));

	RenderingDevice::get_singleton()->compute_list_bind_compute_pipeline(compute_list, ss_effects.pipelines[downsample_mode].get_rid());
	RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(shader, 0, u_depth_buffer), 0);
	RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(shader, 1, u_depth_mipmap), 1);
	if (use_mips) {
		RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, downsample_uniform_set, 2);
	}
	RenderingDevice::get_singleton()->compute_list_set_push_constant(compute_list, &ss_effects.downsample_push_constant, sizeof(SSEffectsDownsamplePushConstant));

	if (use_half_size) {
		size = Size2i(size.x >> 1, size.y >> 1).maxi(1);
	}

	RenderingDevice::get_singleton()->compute_list_dispatch_threads(compute_list, size.x, size.y, 1);
	RenderingDevice::get_singleton()->draw_command_end_label();
	RenderingDevice::get_singleton()->compute_list_end();

	ss_effects.used_full_mips_last_frame = use_full_mips;
	ss_effects.used_half_size_last_frame = use_half_size;
	ss_effects.used_mips_last_frame = use_mips;
}

/* SSIL */

void SSEffects::ssil_set_quality(RenderingSystemEnums::EnvironmentSSILQuality in_quality, bool in_half_size, float in_adaptive_target, int in_blur_passes, float in_fadeout_from, float in_fadeout_to) {
	ssil_quality = in_quality;
	ssil_half_size = in_half_size;
	ssil_adaptive_target = in_adaptive_target;
	ssil_blur_passes = in_blur_passes;
	ssil_fadeout_from = in_fadeout_from;
	ssil_fadeout_to = in_fadeout_to;
}

void SSEffects::gather_ssil(RenderingDevice::ComputeListID in_compute_list, const RID *in_ssil_slices, const RID *in_edges_slices, const SSILSettings &in_settings, bool in_adaptive_base_pass, RID in_gather_uniform_set, RID in_importance_map_uniform_set, RID in_projection_uniform_set) {
	UniformSetCacheRD *uniform_set_cache = UniformSetCacheRD::get_singleton();
	RETURN_IF_NULL(uniform_set_cache);

	RenderingDevice::get_singleton()->compute_list_bind_uniform_set(in_compute_list, in_gather_uniform_set, 0);
	if ((ssil_quality == RenderingSystemEnums::ENV_SSIL_QUALITY_ULTRA) && !in_adaptive_base_pass) {
		RenderingDevice::get_singleton()->compute_list_bind_uniform_set(in_compute_list, in_importance_map_uniform_set, 1);
	}
	RenderingDevice::get_singleton()->compute_list_bind_uniform_set(in_compute_list, in_projection_uniform_set, 3);

	RID shader = ssil.gather_shader.version_get_shader(ssil.gather_shader_version, 0);

	for (int i = 0; i < 4; i++) {
		if ((ssil_quality == RenderingSystemEnums::ENV_SSIL_QUALITY_VERY_LOW) && ((i == 1) || (i == 2))) {
			continue;
		}

		RenderingDevice::Uniform u_ssil_slice(RenderingDevice::UNIFORM_TYPE_IMAGE, 0, Vector<RID>({ in_ssil_slices[i] }));
		RenderingDevice::Uniform u_edges_slice(RenderingDevice::UNIFORM_TYPE_IMAGE, 1, Vector<RID>({ in_edges_slices[i] }));

		ssil.gather_push_constant.pass_coord_offset[0] = i % 2;
		ssil.gather_push_constant.pass_coord_offset[1] = i / 2;
		ssil.gather_push_constant.pass_uv_offset[0] = ((i % 2) - 0.0) / in_settings.full_screen_size.x;
		ssil.gather_push_constant.pass_uv_offset[1] = ((i / 2) - 0.0) / in_settings.full_screen_size.y;
		ssil.gather_push_constant.pass = i;
		RenderingDevice::get_singleton()->compute_list_bind_uniform_set(in_compute_list, uniform_set_cache->get_cache(shader, 2, u_ssil_slice, u_edges_slice), 2);
		RenderingDevice::get_singleton()->compute_list_set_push_constant(in_compute_list, &ssil.gather_push_constant, sizeof(SSILGatherPushConstant));

		Size2i size;
		// Calculate size same way as we created the buffer
		if (ssil_half_size) {
			size.x = (in_settings.full_screen_size.x + 3) / 4;
			size.y = (in_settings.full_screen_size.y + 3) / 4;
		} else {
			size.x = (in_settings.full_screen_size.x + 1) / 2;
			size.y = (in_settings.full_screen_size.y + 1) / 2;
		}

		RenderingDevice::get_singleton()->compute_list_dispatch_threads(in_compute_list, size.x, size.y, 1);
	}
	RenderingDevice::get_singleton()->compute_list_add_barrier(in_compute_list);
}

void SSEffects::ssil_allocate_buffers(Ref<RenderSceneBuffersRD> in_render_buffers, SSILRenderBuffers &in_ssil_buffers, const SSILSettings &in_settings) {
	if (in_ssil_buffers.half_size != ssil_half_size) {
		in_render_buffers->clear_context(RB_SCOPE_SSIL);
	}

	in_ssil_buffers.half_size = ssil_half_size;
	if (in_ssil_buffers.half_size) {
		in_ssil_buffers.buffer_width = (in_settings.full_screen_size.x + 3) / 4;
		in_ssil_buffers.buffer_height = (in_settings.full_screen_size.y + 3) / 4;
		in_ssil_buffers.half_buffer_width = (in_settings.full_screen_size.x + 7) / 8;
		in_ssil_buffers.half_buffer_height = (in_settings.full_screen_size.y + 7) / 8;
	} else {
		in_ssil_buffers.buffer_width = (in_settings.full_screen_size.x + 1) / 2;
		in_ssil_buffers.buffer_height = (in_settings.full_screen_size.y + 1) / 2;
		in_ssil_buffers.half_buffer_width = (in_settings.full_screen_size.x + 3) / 4;
		in_ssil_buffers.half_buffer_height = (in_settings.full_screen_size.y + 3) / 4;
	}

	uint32_t view_count = in_render_buffers->get_view_count();
	Size2i full_size = Size2i(in_ssil_buffers.buffer_width, in_ssil_buffers.buffer_height);
	Size2i half_size = Size2i(in_ssil_buffers.half_buffer_width, in_ssil_buffers.half_buffer_height);

	// We create our intermediate and final results as render buffers.
	// These are automatically cached and cleaned up when our viewport resizes
	// or when our viewport gets destroyed.

	if (!in_render_buffers->has_texture(RB_SCOPE_SSIL, RB_FINAL)) { // We don't strictly have to check if it exists but we only want to clear it when we create it...
		RID final = in_render_buffers->create_texture(RB_SCOPE_SSIL, RB_FINAL, RenderingDevice::DATA_FORMAT_R16G16B16A16_SFLOAT, RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_STORAGE_BIT | RenderingDevice::TEXTURE_USAGE_CAN_COPY_TO_BIT);
		RenderingDevice::get_singleton()->texture_clear(final, Color(0, 0, 0, 0), 0, 1, 0, view_count);
	}

	// As we're not clearing these, and render buffers will return the cached texture if it already exists,
	// we don't first check has_texture here

	in_render_buffers->create_texture(RB_SCOPE_SSIL, RB_DEINTERLEAVED, RenderingDevice::DATA_FORMAT_R16G16B16A16_SFLOAT, RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_STORAGE_BIT, RenderingDevice::TEXTURE_SAMPLES_1, full_size, 4 * view_count);
	in_render_buffers->create_texture(RB_SCOPE_SSIL, RB_DEINTERLEAVED_PONG, RenderingDevice::DATA_FORMAT_R16G16B16A16_SFLOAT, RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_STORAGE_BIT, RenderingDevice::TEXTURE_SAMPLES_1, full_size, 4 * view_count);
	in_render_buffers->create_texture(RB_SCOPE_SSIL, RB_EDGES, RenderingDevice::DATA_FORMAT_R8_UNORM, RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_STORAGE_BIT, RenderingDevice::TEXTURE_SAMPLES_1, full_size, 4 * view_count);
	in_render_buffers->create_texture(RB_SCOPE_SSIL, RB_IMPORTANCE_MAP, RenderingDevice::DATA_FORMAT_R8_UNORM, RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_STORAGE_BIT, RenderingDevice::TEXTURE_SAMPLES_1, half_size);
	in_render_buffers->create_texture(RB_SCOPE_SSIL, RB_IMPORTANCE_PONG, RenderingDevice::DATA_FORMAT_R8_UNORM, RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_STORAGE_BIT, RenderingDevice::TEXTURE_SAMPLES_1, half_size);
}

void SSEffects::screen_space_indirect_lighting(Ref<RenderSceneBuffersRD> in_render_buffers, SSILRenderBuffers &in_ssil_buffers, uint32_t in_view, RID in_normal_buffer, const Projection &in_projection, const Projection &in_last_projection, const SSILSettings &in_settings) {
	UniformSetCacheRD *uniform_set_cache = UniformSetCacheRD::get_singleton();
	RETURN_IF_NULL(uniform_set_cache);
	MaterialStorage *material_storage = MaterialStorage::get_singleton();
	RETURN_IF_NULL(material_storage);

	RenderingDevice::get_singleton()->draw_command_begin_label("Process Screen-Space Indirect Lighting");

	// Obtain our (cached) buffer slices for the view we are rendering.
	RID last_frame = in_render_buffers->get_texture_slice(RB_SCOPE_SSLF, RB_LAST_FRAME, in_view, 0, 1, 6);
	RID deinterleaved = in_render_buffers->get_texture_slice(RB_SCOPE_SSIL, RB_DEINTERLEAVED, in_view * 4, 0, 4, 1);
	RID deinterleaved_pong = in_render_buffers->get_texture_slice(RB_SCOPE_SSIL, RB_DEINTERLEAVED_PONG, 4 * in_view, 0, 4, 1);
	RID edges = in_render_buffers->get_texture_slice(RB_SCOPE_SSIL, RB_EDGES, 4 * in_view, 0, 4, 1);
	RID importance_map = in_render_buffers->get_texture_slice(RB_SCOPE_SSIL, RB_IMPORTANCE_MAP, in_view, 0);
	RID importance_pong = in_render_buffers->get_texture_slice(RB_SCOPE_SSIL, RB_IMPORTANCE_PONG, in_view, 0);

	RID deinterleaved_slices[4];
	RID deinterleaved_pong_slices[4];
	RID edges_slices[4];
	for (uint32_t i = 0; i < 4; i++) {
		deinterleaved_slices[i] = in_render_buffers->get_texture_slice(RB_SCOPE_SSIL, RB_DEINTERLEAVED, in_view * 4 + i, 0);
		deinterleaved_pong_slices[i] = in_render_buffers->get_texture_slice(RB_SCOPE_SSIL, RB_DEINTERLEAVED_PONG, in_view * 4 + i, 0);
		edges_slices[i] = in_render_buffers->get_texture_slice(RB_SCOPE_SSIL, RB_EDGES, in_view * 4 + i, 0);
	}

	//Store projection info before starting the compute list
	SSILProjectionUniforms projection_uniforms;
	store_camera(in_last_projection, projection_uniforms.inv_last_frame_projection_matrix);

	RenderingDevice::get_singleton()->buffer_update(ssil.projection_uniform_buffer, 0, sizeof(SSILProjectionUniforms), &projection_uniforms);

	memset(&ssil.gather_push_constant, 0, sizeof(SSILGatherPushConstant));

	RID shader = ssil.gather_shader.version_get_shader(ssil.gather_shader_version, SSIL_GATHER);
	RID default_sampler = material_storage->sampler_rd_get_default(RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_LINEAR, RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED);
	RID default_mipmap_sampler = material_storage->sampler_rd_get_default(RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_LINEAR_WITH_MIPMAPS, RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED);

	RenderingDevice::ComputeListID compute_list = RenderingDevice::get_singleton()->compute_list_begin();
	{
		RenderingDevice::get_singleton()->draw_command_begin_label("Gather Samples");
		ssil.gather_push_constant.screen_size[0] = in_settings.full_screen_size.x;
		ssil.gather_push_constant.screen_size[1] = in_settings.full_screen_size.y;

		ssil.gather_push_constant.half_screen_pixel_size[0] = 2.0 / in_settings.full_screen_size.x;
		ssil.gather_push_constant.half_screen_pixel_size[1] = 2.0 / in_settings.full_screen_size.y;
		if (ssil_half_size) {
			ssil.gather_push_constant.half_screen_pixel_size[0] *= 2.0;
			ssil.gather_push_constant.half_screen_pixel_size[1] *= 2.0;
		}
		ssil.gather_push_constant.half_screen_pixel_size_x025[0] = ssil.gather_push_constant.half_screen_pixel_size[0] * 0.75;
		ssil.gather_push_constant.half_screen_pixel_size_x025[1] = ssil.gather_push_constant.half_screen_pixel_size[1] * 0.75;
		float tan_half_fov_x = 1.0 / in_projection.columns[0][0];
		float tan_half_fov_y = 1.0 / in_projection.columns[1][1];
		ssil.gather_push_constant.NDC_to_view_mul[0] = tan_half_fov_x * 2.0;
		ssil.gather_push_constant.NDC_to_view_mul[1] = tan_half_fov_y * -2.0;
		ssil.gather_push_constant.NDC_to_view_add[0] = tan_half_fov_x * -1.0;
		ssil.gather_push_constant.NDC_to_view_add[1] = tan_half_fov_y;
		ssil.gather_push_constant.z_near = in_projection.get_z_near();
		ssil.gather_push_constant.z_far = in_projection.get_z_far();
		ssil.gather_push_constant.is_orthogonal = in_projection.is_orthogonal();

		ssil.gather_push_constant.radius = in_settings.radius;
		float radius_near_limit = (in_settings.radius * 1.2f);
		if (ssil_quality <= RenderingSystemEnums::ENV_SSIL_QUALITY_LOW) {
			radius_near_limit *= 1.50f;

			if (ssil_quality == RenderingSystemEnums::ENV_SSIL_QUALITY_VERY_LOW) {
				ssil.gather_push_constant.radius *= 0.8f;
			}
		}
		radius_near_limit /= tan_half_fov_y;
		ssil.gather_push_constant.intensity = in_settings.intensity * Math::PI;
		ssil.gather_push_constant.fade_out_mul = -1.0 / (ssil_fadeout_to - ssil_fadeout_from);
		ssil.gather_push_constant.fade_out_add = ssil_fadeout_from / (ssil_fadeout_to - ssil_fadeout_from) + 1.0;
		ssil.gather_push_constant.inv_radius_near_limit = 1.0f / radius_near_limit;
		ssil.gather_push_constant.neg_inv_radius = -1.0 / ssil.gather_push_constant.radius;
		ssil.gather_push_constant.normal_rejection_amount = in_settings.normal_rejection;

		ssil.gather_push_constant.load_counter_avg_div = 9.0 / float((in_ssil_buffers.half_buffer_width) * (in_ssil_buffers.half_buffer_height) * 255);
		ssil.gather_push_constant.adaptive_sample_limit = ssil_adaptive_target;

		ssil.gather_push_constant.quality = MAX(0, ssil_quality - 1);
		ssil.gather_push_constant.size_multiplier = ssil_half_size ? 2 : 1;

		// We are using our uniform cache so our uniform sets are automatically freed when our textures are freed.
		// It also ensures that we're reusing the right cached entry in a multiview situation without us having to
		// remember each instance of the uniform set.

		RID projection_uniform_set;
		{
			RenderingDevice::Uniform u_last_frame;
			u_last_frame.uniform_type = RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE;
			u_last_frame.binding = 0;
			u_last_frame.append_id(default_mipmap_sampler);
			u_last_frame.append_id(last_frame);

			RenderingDevice::Uniform u_projection;
			u_projection.uniform_type = RenderingDevice::UNIFORM_TYPE_UNIFORM_BUFFER;
			u_projection.binding = 1;
			u_projection.append_id(ssil.projection_uniform_buffer);

			projection_uniform_set = uniform_set_cache->get_cache(shader, 3, u_last_frame, u_projection);
		}

		RID gather_uniform_set;
		{
			RID depth_texture_view = in_render_buffers->get_texture_slice(RB_SCOPE_SSDS, RB_LINEAR_DEPTH, in_view * 4, ssil_half_size ? 1 : 0, 4, 4);

			RenderingDevice::Uniform u_depth_texture_view;
			u_depth_texture_view.uniform_type = RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE;
			u_depth_texture_view.binding = 0;
			u_depth_texture_view.append_id(ss_effects.mirror_sampler);
			u_depth_texture_view.append_id(depth_texture_view);

			RenderingDevice::Uniform u_normal_buffer;
			u_normal_buffer.uniform_type = RenderingDevice::UNIFORM_TYPE_IMAGE;
			u_normal_buffer.binding = 1;
			u_normal_buffer.append_id(in_normal_buffer);

			RenderingDevice::Uniform u_gather_constants_buffer;
			u_gather_constants_buffer.uniform_type = RenderingDevice::UNIFORM_TYPE_UNIFORM_BUFFER;
			u_gather_constants_buffer.binding = 2;
			u_gather_constants_buffer.append_id(ss_effects.gather_constants_buffer);

			gather_uniform_set = uniform_set_cache->get_cache(shader, 0, u_depth_texture_view, u_normal_buffer, u_gather_constants_buffer);
		}

		RID importance_map_uniform_set;
		{
			RenderingDevice::Uniform u_pong;
			u_pong.uniform_type = RenderingDevice::UNIFORM_TYPE_IMAGE;
			u_pong.binding = 0;
			u_pong.append_id(deinterleaved_pong);

			RenderingDevice::Uniform u_importance_map;
			u_importance_map.uniform_type = RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE;
			u_importance_map.binding = 1;
			u_importance_map.append_id(default_sampler);
			u_importance_map.append_id(importance_map);

			RenderingDevice::Uniform u_load_counter;
			u_load_counter.uniform_type = RenderingDevice::UNIFORM_TYPE_STORAGE_BUFFER;
			u_load_counter.binding = 2;
			u_load_counter.append_id(ssil.importance_map_load_counter);

			RID shader_adaptive = ssil.gather_shader.version_get_shader(ssil.gather_shader_version, SSIL_GATHER_ADAPTIVE);
			importance_map_uniform_set = uniform_set_cache->get_cache(shader_adaptive, 1, u_pong, u_importance_map, u_load_counter);
		}

		if (ssil_quality == RenderingSystemEnums::ENV_SSIL_QUALITY_ULTRA) {
			RenderingDevice::get_singleton()->draw_command_begin_label("Generate Importance Map");
			ssil.importance_map_push_constant.half_screen_pixel_size[0] = 1.0 / in_ssil_buffers.buffer_width;
			ssil.importance_map_push_constant.half_screen_pixel_size[1] = 1.0 / in_ssil_buffers.buffer_height;
			ssil.importance_map_push_constant.intensity = in_settings.intensity * Math::PI;

			//base pass
			RenderingDevice::get_singleton()->compute_list_bind_compute_pipeline(compute_list, ssil.pipelines[SSIL_GATHER_BASE].get_rid());
			gather_ssil(compute_list, deinterleaved_pong_slices, edges_slices, in_settings, true, gather_uniform_set, importance_map_uniform_set, projection_uniform_set);

			//generate importance map
			RID gen_imp_shader = ssil.importance_map_shader.version_get_shader(ssil.importance_map_shader_version, 0);
			RenderingDevice::Uniform u_ssil_pong_with_sampler(RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 0, Vector<RID>({ default_sampler, deinterleaved_pong }));
			RenderingDevice::Uniform u_importance_map(RenderingDevice::UNIFORM_TYPE_IMAGE, 0, Vector<RID>({ importance_map }));

			RenderingDevice::get_singleton()->compute_list_bind_compute_pipeline(compute_list, ssil.pipelines[SSIL_GENERATE_IMPORTANCE_MAP].get_rid());
			RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(gen_imp_shader, 0, u_ssil_pong_with_sampler), 0);
			RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(gen_imp_shader, 1, u_importance_map), 1);
			RenderingDevice::get_singleton()->compute_list_set_push_constant(compute_list, &ssil.importance_map_push_constant, sizeof(SSILImportanceMapPushConstant));
			RenderingDevice::get_singleton()->compute_list_dispatch_threads(compute_list, in_ssil_buffers.half_buffer_width, in_ssil_buffers.half_buffer_height, 1);
			RenderingDevice::get_singleton()->compute_list_add_barrier(compute_list);

			// process Importance Map A
			RID proc_imp_shader_a = ssil.importance_map_shader.version_get_shader(ssil.importance_map_shader_version, 1);
			RenderingDevice::Uniform u_importance_map_with_sampler(RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 0, Vector<RID>({ default_sampler, importance_map }));
			RenderingDevice::Uniform u_importance_map_pong(RenderingDevice::UNIFORM_TYPE_IMAGE, 0, Vector<RID>({ importance_pong }));

			RenderingDevice::get_singleton()->compute_list_bind_compute_pipeline(compute_list, ssil.pipelines[SSIL_PROCESS_IMPORTANCE_MAPA].get_rid());
			RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(proc_imp_shader_a, 0, u_importance_map_with_sampler), 0);
			RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(proc_imp_shader_a, 1, u_importance_map_pong), 1);
			RenderingDevice::get_singleton()->compute_list_set_push_constant(compute_list, &ssil.importance_map_push_constant, sizeof(SSILImportanceMapPushConstant));
			RenderingDevice::get_singleton()->compute_list_dispatch_threads(compute_list, in_ssil_buffers.half_buffer_width, in_ssil_buffers.half_buffer_height, 1);
			RenderingDevice::get_singleton()->compute_list_add_barrier(compute_list);

			// process Importance Map B
			RID proc_imp_shader_b = ssil.importance_map_shader.version_get_shader(ssil.importance_map_shader_version, 2);
			RenderingDevice::Uniform u_importance_map_pong_with_sampler(RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 0, Vector<RID>({ default_sampler, importance_pong }));

			RenderingDevice::get_singleton()->compute_list_bind_compute_pipeline(compute_list, ssil.pipelines[SSIL_PROCESS_IMPORTANCE_MAPB].get_rid());
			RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(proc_imp_shader_b, 0, u_importance_map_pong_with_sampler), 0);
			RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(proc_imp_shader_b, 1, u_importance_map), 1);
			RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, ssil.counter_uniform_set, 2);
			RenderingDevice::get_singleton()->compute_list_set_push_constant(compute_list, &ssil.importance_map_push_constant, sizeof(SSILImportanceMapPushConstant));
			RenderingDevice::get_singleton()->compute_list_dispatch_threads(compute_list, in_ssil_buffers.half_buffer_width, in_ssil_buffers.half_buffer_height, 1);
			RenderingDevice::get_singleton()->compute_list_add_barrier(compute_list);

			RenderingDevice::get_singleton()->draw_command_end_label(); // Importance Map

			RenderingDevice::get_singleton()->compute_list_bind_compute_pipeline(compute_list, ssil.pipelines[SSIL_GATHER_ADAPTIVE].get_rid());
		} else {
			RenderingDevice::get_singleton()->compute_list_bind_compute_pipeline(compute_list, ssil.pipelines[SSIL_GATHER].get_rid());
		}

		gather_ssil(compute_list, deinterleaved_slices, edges_slices, in_settings, false, gather_uniform_set, importance_map_uniform_set, projection_uniform_set);
		RenderingDevice::get_singleton()->draw_command_end_label(); //Gather
	}

	{
		RenderingDevice::get_singleton()->draw_command_begin_label("Edge Aware Blur");
		ssil.blur_push_constant.edge_sharpness = 1.0 - in_settings.sharpness;
		ssil.blur_push_constant.half_screen_pixel_size[0] = 1.0 / in_ssil_buffers.buffer_width;
		ssil.blur_push_constant.half_screen_pixel_size[1] = 1.0 / in_ssil_buffers.buffer_height;

		int blur_passes = ssil_quality > RenderingSystemEnums::ENV_SSIL_QUALITY_VERY_LOW ? ssil_blur_passes : 1;

		shader = ssil.blur_shader.version_get_shader(ssil.blur_shader_version, 0);

		for (int pass = 0; pass < blur_passes; pass++) {
			int blur_pipeline = SSIL_BLUR_PASS;
			if (ssil_quality > RenderingSystemEnums::ENV_SSIL_QUALITY_VERY_LOW) {
				blur_pipeline = SSIL_BLUR_PASS_SMART;
				if (pass < blur_passes - 2) {
					blur_pipeline = SSIL_BLUR_PASS_WIDE;
				}
			}

			RID blur_shader = ssil.blur_shader.version_get_shader(ssil.blur_shader_version, blur_pipeline - SSIL_BLUR_PASS);

			for (int i = 0; i < 4; i++) {
				if ((ssil_quality == RenderingSystemEnums::ENV_SSIL_QUALITY_VERY_LOW) && ((i == 1) || (i == 2))) {
					continue;
				}

				RenderingDevice::get_singleton()->compute_list_bind_compute_pipeline(compute_list, ssil.pipelines[blur_pipeline].get_rid());
				if (pass % 2 == 0) {
					if (ssil_quality == RenderingSystemEnums::ENV_SSIL_QUALITY_VERY_LOW) {
						RenderingDevice::Uniform u_ssil_slice(RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 0, Vector<RID>({ default_sampler, deinterleaved_slices[i] }));
						RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(blur_shader, 0, u_ssil_slice), 0);
					} else {
						RenderingDevice::Uniform u_ssil_slice(RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 0, Vector<RID>({ ss_effects.mirror_sampler, deinterleaved_slices[i] }));
						RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(blur_shader, 0, u_ssil_slice), 0);
					}

					RenderingDevice::Uniform u_ssil_pong_slice(RenderingDevice::UNIFORM_TYPE_IMAGE, 0, Vector<RID>({ deinterleaved_pong_slices[i] }));
					RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(blur_shader, 1, u_ssil_pong_slice), 1);
				} else {
					if (ssil_quality == RenderingSystemEnums::ENV_SSIL_QUALITY_VERY_LOW) {
						RenderingDevice::Uniform u_ssil_pong_slice(RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 0, Vector<RID>({ default_sampler, deinterleaved_pong_slices[i] }));
						RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(blur_shader, 0, u_ssil_pong_slice), 0);
					} else {
						RenderingDevice::Uniform u_ssil_pong_slice(RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 0, Vector<RID>({ ss_effects.mirror_sampler, deinterleaved_pong_slices[i] }));
						RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(blur_shader, 0, u_ssil_pong_slice), 0);
					}

					RenderingDevice::Uniform u_ssil_slice(RenderingDevice::UNIFORM_TYPE_IMAGE, 0, Vector<RID>({ deinterleaved_slices[i] }));
					RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(blur_shader, 1, u_ssil_slice), 1);
				}

				RenderingDevice::Uniform u_edges_slice(RenderingDevice::UNIFORM_TYPE_IMAGE, 0, Vector<RID>({ edges_slices[i] }));
				RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(blur_shader, 2, u_edges_slice), 2);

				RenderingDevice::get_singleton()->compute_list_set_push_constant(compute_list, &ssil.blur_push_constant, sizeof(SSILBlurPushConstant));

				// Use the size of the actual buffer we're processing here or we won't cover the entire image.
				int x_groups = in_ssil_buffers.buffer_width;
				int y_groups = in_ssil_buffers.buffer_height;

				RenderingDevice::get_singleton()->compute_list_dispatch_threads(compute_list, x_groups, y_groups, 1);
			}

			RenderingDevice::get_singleton()->compute_list_add_barrier(compute_list);
		}

		RenderingDevice::get_singleton()->draw_command_end_label(); // Blur
	}

	{
		RenderingDevice::get_singleton()->draw_command_begin_label("Interleave Buffers");
		ssil.interleave_push_constant.inv_sharpness = 1.0 - in_settings.sharpness;
		ssil.interleave_push_constant.pixel_size[0] = 1.0 / in_settings.full_screen_size.x;
		ssil.interleave_push_constant.pixel_size[1] = 1.0 / in_settings.full_screen_size.y;
		ssil.interleave_push_constant.size_modifier = uint32_t(ssil_half_size ? 4 : 2);

		int interleave_pipeline = SSIL_INTERLEAVE_HALF;
		if (ssil_quality == RenderingSystemEnums::ENV_SSIL_QUALITY_LOW) {
			interleave_pipeline = SSIL_INTERLEAVE;
		} else if (ssil_quality >= RenderingSystemEnums::ENV_SSIL_QUALITY_MEDIUM) {
			interleave_pipeline = SSIL_INTERLEAVE_SMART;
		}

		shader = ssil.interleave_shader.version_get_shader(ssil.interleave_shader_version, 0);

		RenderingDevice::get_singleton()->compute_list_bind_compute_pipeline(compute_list, ssil.pipelines[interleave_pipeline].get_rid());

		RID final = in_render_buffers->get_texture_slice(RB_SCOPE_SSIL, RB_FINAL, in_view, 0);
		RenderingDevice::Uniform u_destination(RenderingDevice::UNIFORM_TYPE_IMAGE, 0, Vector<RID>({ final }));
		RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(shader, 0, u_destination), 0);

		if (ssil_quality > RenderingSystemEnums::ENV_SSIL_QUALITY_VERY_LOW && ssil_blur_passes % 2 == 0) {
			RenderingDevice::Uniform u_ssil(RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 0, Vector<RID>({ default_sampler, deinterleaved }));
			RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(shader, 1, u_ssil), 1);
		} else {
			RenderingDevice::Uniform u_ssil_pong(RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 0, Vector<RID>({ default_sampler, deinterleaved_pong }));
			RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(shader, 1, u_ssil_pong), 1);
		}

		RenderingDevice::Uniform u_edges(RenderingDevice::UNIFORM_TYPE_IMAGE, 0, Vector<RID>({ edges }));
		RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(shader, 2, u_edges), 2);

		RenderingDevice::get_singleton()->compute_list_set_push_constant(compute_list, &ssil.interleave_push_constant, sizeof(SSILInterleavePushConstant));

		RenderingDevice::get_singleton()->compute_list_dispatch_threads(compute_list, in_settings.full_screen_size.x, in_settings.full_screen_size.y, 1);
		RenderingDevice::get_singleton()->draw_command_end_label(); // Interleave
	}

	RenderingDevice::get_singleton()->draw_command_end_label(); // SSIL

	RenderingDevice::get_singleton()->compute_list_end();

	int zero[1] = { 0 };
	RenderingDevice::get_singleton()->buffer_update(ssil.importance_map_load_counter, 0, sizeof(uint32_t), &zero);
}

/* SSAO */

void SSEffects::ssao_set_quality(RenderingSystemEnums::EnvironmentSSAOQuality in_quality, bool in_half_size, float in_adaptive_target, int in_blur_passes, float in_fadeout_from, float in_fadeout_to) {
	ssao_quality = in_quality;
	ssao_half_size = in_half_size;
	ssao_adaptive_target = in_adaptive_target;
	ssao_blur_passes = in_blur_passes;
	ssao_fadeout_from = in_fadeout_from;
	ssao_fadeout_to = in_fadeout_to;
}

void SSEffects::gather_ssao(RenderingDevice::ComputeListID in_compute_list, const RID *in_ao_slices, const SSAOSettings &in_settings, bool in_adaptive_base_pass, RID in_gather_uniform_set, RID in_importance_map_uniform_set) {
	UniformSetCacheRD *uniform_set_cache = UniformSetCacheRD::get_singleton();
	RETURN_IF_NULL(uniform_set_cache);

	RenderingDevice::get_singleton()->compute_list_bind_uniform_set(in_compute_list, in_gather_uniform_set, 0);
	if ((ssao_quality == RenderingSystemEnums::ENV_SSAO_QUALITY_ULTRA) && !in_adaptive_base_pass) {
		RenderingDevice::get_singleton()->compute_list_bind_uniform_set(in_compute_list, in_importance_map_uniform_set, 1);
	}

	RID shader = ssao.gather_shader.version_get_shader(ssao.gather_shader_version, 1); //

	for (int i = 0; i < 4; i++) {
		if ((ssao_quality == RenderingSystemEnums::ENV_SSAO_QUALITY_VERY_LOW) && ((i == 1) || (i == 2))) {
			continue;
		}

		RenderingDevice::Uniform u_ao_slice(RenderingDevice::UNIFORM_TYPE_IMAGE, 0, in_ao_slices[i]);

		ssao.gather_push_constant.pass_coord_offset[0] = i % 2;
		ssao.gather_push_constant.pass_coord_offset[1] = i / 2;
		ssao.gather_push_constant.pass_uv_offset[0] = ((i % 2) - 0.0) / in_settings.full_screen_size.x;
		ssao.gather_push_constant.pass_uv_offset[1] = ((i / 2) - 0.0) / in_settings.full_screen_size.y;
		ssao.gather_push_constant.pass = i;
		RenderingDevice::get_singleton()->compute_list_bind_uniform_set(in_compute_list, uniform_set_cache->get_cache(shader, 2, u_ao_slice), 2);
		RenderingDevice::get_singleton()->compute_list_set_push_constant(in_compute_list, &ssao.gather_push_constant, sizeof(SSAOGatherPushConstant));

		Size2i size;
		// Make sure we use the same size as with which our buffer was created
		if (ssao_half_size) {
			size.x = (in_settings.full_screen_size.x + 3) / 4;
			size.y = (in_settings.full_screen_size.y + 3) / 4;
		} else {
			size.x = (in_settings.full_screen_size.x + 1) / 2;
			size.y = (in_settings.full_screen_size.y + 1) / 2;
		}

		RenderingDevice::get_singleton()->compute_list_dispatch_threads(in_compute_list, size.x, size.y, 1);
	}
	RenderingDevice::get_singleton()->compute_list_add_barrier(in_compute_list);
}

void SSEffects::ssao_allocate_buffers(Ref<RenderSceneBuffersRD> in_render_buffers, SSAORenderBuffers &in_ssao_buffers, const SSAOSettings &in_settings) {
	if (in_ssao_buffers.half_size != ssao_half_size) {
		in_render_buffers->clear_context(RB_SCOPE_SSAO);
	}

	in_ssao_buffers.half_size = ssao_half_size;
	if (ssao_half_size) {
		in_ssao_buffers.buffer_width = (in_settings.full_screen_size.x + 3) / 4;
		in_ssao_buffers.buffer_height = (in_settings.full_screen_size.y + 3) / 4;
		in_ssao_buffers.half_buffer_width = (in_settings.full_screen_size.x + 7) / 8;
		in_ssao_buffers.half_buffer_height = (in_settings.full_screen_size.y + 7) / 8;
	} else {
		in_ssao_buffers.buffer_width = (in_settings.full_screen_size.x + 1) / 2;
		in_ssao_buffers.buffer_height = (in_settings.full_screen_size.y + 1) / 2;
		in_ssao_buffers.half_buffer_width = (in_settings.full_screen_size.x + 3) / 4;
		in_ssao_buffers.half_buffer_height = (in_settings.full_screen_size.y + 3) / 4;
	}

	uint32_t view_count = in_render_buffers->get_view_count();
	Size2i full_size = Size2i(in_ssao_buffers.buffer_width, in_ssao_buffers.buffer_height);
	Size2i half_size = Size2i(in_ssao_buffers.half_buffer_width, in_ssao_buffers.half_buffer_height);

	// As we're not clearing these, and render buffers will return the cached texture if it already exists,
	// we don't first check has_texture here

	in_render_buffers->create_texture(RB_SCOPE_SSAO, RB_DEINTERLEAVED, RenderingDevice::DATA_FORMAT_R8G8_UNORM, RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_STORAGE_BIT, RenderingDevice::TEXTURE_SAMPLES_1, full_size, 4 * view_count);
	in_render_buffers->create_texture(RB_SCOPE_SSAO, RB_DEINTERLEAVED_PONG, RenderingDevice::DATA_FORMAT_R8G8_UNORM, RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_STORAGE_BIT, RenderingDevice::TEXTURE_SAMPLES_1, full_size, 4 * view_count);
	in_render_buffers->create_texture(RB_SCOPE_SSAO, RB_IMPORTANCE_MAP, RenderingDevice::DATA_FORMAT_R8_UNORM, RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_STORAGE_BIT, RenderingDevice::TEXTURE_SAMPLES_1, half_size);
	in_render_buffers->create_texture(RB_SCOPE_SSAO, RB_IMPORTANCE_PONG, RenderingDevice::DATA_FORMAT_R8_UNORM, RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_STORAGE_BIT, RenderingDevice::TEXTURE_SAMPLES_1, half_size);
	in_render_buffers->create_texture(RB_SCOPE_SSAO, RB_FINAL, RenderingDevice::DATA_FORMAT_R8_UNORM, RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_STORAGE_BIT, RenderingDevice::TEXTURE_SAMPLES_1);
}

void SSEffects::generate_ssao(Ref<RenderSceneBuffersRD> in_render_buffers, SSAORenderBuffers &in_ssao_buffers, uint32_t in_view, RID in_normal_buffer, const Projection &in_projection, const SSAOSettings &in_settings) {
	UniformSetCacheRD *uniform_set_cache = UniformSetCacheRD::get_singleton();
	RETURN_IF_NULL(uniform_set_cache);
	MaterialStorage *material_storage = MaterialStorage::get_singleton();
	RETURN_IF_NULL(material_storage);

	// Obtain our (cached) buffer slices for the view we are rendering.
	RID ao_deinterleaved = in_render_buffers->get_texture_slice(RB_SCOPE_SSAO, RB_DEINTERLEAVED, in_view * 4, 0, 4, 1);
	RID ao_pong = in_render_buffers->get_texture_slice(RB_SCOPE_SSAO, RB_DEINTERLEAVED_PONG, in_view * 4, 0, 4, 1);
	RID importance_map = in_render_buffers->get_texture_slice(RB_SCOPE_SSAO, RB_IMPORTANCE_MAP, in_view, 0);
	RID importance_pong = in_render_buffers->get_texture_slice(RB_SCOPE_SSAO, RB_IMPORTANCE_PONG, in_view, 0);
	RID ao_final = in_render_buffers->get_texture_slice(RB_SCOPE_SSAO, RB_FINAL, in_view, 0);

	RID ao_deinterleaved_slices[4];
	RID ao_pong_slices[4];
	for (uint32_t i = 0; i < 4; i++) {
		ao_deinterleaved_slices[i] = in_render_buffers->get_texture_slice(RB_SCOPE_SSAO, RB_DEINTERLEAVED, in_view * 4 + i, 0);
		ao_pong_slices[i] = in_render_buffers->get_texture_slice(RB_SCOPE_SSAO, RB_DEINTERLEAVED_PONG, in_view * 4 + i, 0);
	}

	RenderingDevice::ComputeListID compute_list = RenderingDevice::get_singleton()->compute_list_begin();
	memset(&ssao.gather_push_constant, 0, sizeof(SSAOGatherPushConstant));
	/* FIRST PASS */

	RID shader = ssao.gather_shader.version_get_shader(ssao.gather_shader_version, SSAO_GATHER);
	RID default_sampler = material_storage->sampler_rd_get_default(RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_LINEAR, RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED);

	RenderingDevice::get_singleton()->draw_command_begin_label("Process Screen-Space Ambient Occlusion");
	/* SECOND PASS */
	// Sample SSAO
	{
		RenderingDevice::get_singleton()->draw_command_begin_label("Gather Samples");
		ssao.gather_push_constant.screen_size[0] = in_settings.full_screen_size.x;
		ssao.gather_push_constant.screen_size[1] = in_settings.full_screen_size.y;

		ssao.gather_push_constant.half_screen_pixel_size[0] = 2.0 / in_settings.full_screen_size.x;
		ssao.gather_push_constant.half_screen_pixel_size[1] = 2.0 / in_settings.full_screen_size.y;
		if (ssao_half_size) {
			ssao.gather_push_constant.half_screen_pixel_size[0] *= 2.0;
			ssao.gather_push_constant.half_screen_pixel_size[1] *= 2.0;
		}
		ssao.gather_push_constant.half_screen_pixel_size_x025[0] = ssao.gather_push_constant.half_screen_pixel_size[0] * 0.75;
		ssao.gather_push_constant.half_screen_pixel_size_x025[1] = ssao.gather_push_constant.half_screen_pixel_size[1] * 0.75;
		float tan_half_fov_x = 1.0 / in_projection.columns[0][0];
		float tan_half_fov_y = 1.0 / in_projection.columns[1][1];
		ssao.gather_push_constant.NDC_to_view_mul[0] = tan_half_fov_x * 2.0;
		ssao.gather_push_constant.NDC_to_view_mul[1] = tan_half_fov_y * -2.0;
		ssao.gather_push_constant.NDC_to_view_add[0] = tan_half_fov_x * -1.0;
		ssao.gather_push_constant.NDC_to_view_add[1] = tan_half_fov_y;
		ssao.gather_push_constant.is_orthogonal = in_projection.is_orthogonal();

		ssao.gather_push_constant.radius = in_settings.radius;
		float radius_near_limit = (in_settings.radius * 1.2f);
		if (ssao_quality <= RenderingSystemEnums::ENV_SSAO_QUALITY_LOW) {
			radius_near_limit *= 1.50f;

			if (ssao_quality == RenderingSystemEnums::ENV_SSAO_QUALITY_VERY_LOW) {
				ssao.gather_push_constant.radius *= 0.8f;
			}
		}
		radius_near_limit /= tan_half_fov_y;
		ssao.gather_push_constant.intensity = in_settings.intensity;
		ssao.gather_push_constant.shadow_power = in_settings.power;
		ssao.gather_push_constant.shadow_clamp = 0.98;
		ssao.gather_push_constant.fade_out_mul = -1.0 / (ssao_fadeout_to - ssao_fadeout_from);
		ssao.gather_push_constant.fade_out_add = ssao_fadeout_from / (ssao_fadeout_to - ssao_fadeout_from) + 1.0;
		ssao.gather_push_constant.horizon_angle_threshold = in_settings.horizon;
		ssao.gather_push_constant.inv_radius_near_limit = 1.0f / radius_near_limit;
		ssao.gather_push_constant.neg_inv_radius = -1.0 / ssao.gather_push_constant.radius;

		ssao.gather_push_constant.load_counter_avg_div = 9.0 / float((in_ssao_buffers.half_buffer_width) * (in_ssao_buffers.half_buffer_height) * 255);
		ssao.gather_push_constant.adaptive_sample_limit = ssao_adaptive_target;

		ssao.gather_push_constant.detail_intensity = in_settings.detail;
		ssao.gather_push_constant.quality = MAX(0, ssao_quality - 1);
		ssao.gather_push_constant.size_multiplier = ssao_half_size ? 2 : 1;

		// We are using our uniform cache so our uniform sets are automatically freed when our textures are freed.
		// It also ensures that we're reusing the right cached entry in a multiview situation without us having to
		// remember each instance of the uniform set.
		RID gather_uniform_set;
		{
			RID depth_texture_view = in_render_buffers->get_texture_slice(RB_SCOPE_SSDS, RB_LINEAR_DEPTH, in_view * 4, ssao_half_size ? 1 : 0, 4, 4);

			RenderingDevice::Uniform u_depth_texture_view;
			u_depth_texture_view.uniform_type = RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE;
			u_depth_texture_view.binding = 0;
			u_depth_texture_view.append_id(ss_effects.mirror_sampler);
			u_depth_texture_view.append_id(depth_texture_view);

			RenderingDevice::Uniform u_normal_buffer;
			u_normal_buffer.uniform_type = RenderingDevice::UNIFORM_TYPE_IMAGE;
			u_normal_buffer.binding = 1;
			u_normal_buffer.append_id(in_normal_buffer);

			RenderingDevice::Uniform u_gather_constants_buffer;
			u_gather_constants_buffer.uniform_type = RenderingDevice::UNIFORM_TYPE_UNIFORM_BUFFER;
			u_gather_constants_buffer.binding = 2;
			u_gather_constants_buffer.append_id(ss_effects.gather_constants_buffer);

			gather_uniform_set = uniform_set_cache->get_cache(shader, 0, u_depth_texture_view, u_normal_buffer, u_gather_constants_buffer);
		}

		RID importance_map_uniform_set;
		{
			RenderingDevice::Uniform u_pong;
			u_pong.uniform_type = RenderingDevice::UNIFORM_TYPE_IMAGE;
			u_pong.binding = 0;
			u_pong.append_id(ao_pong);

			RenderingDevice::Uniform u_importance_map;
			u_importance_map.uniform_type = RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE;
			u_importance_map.binding = 1;
			u_importance_map.append_id(default_sampler);
			u_importance_map.append_id(importance_map);

			RenderingDevice::Uniform u_load_counter;
			u_load_counter.uniform_type = RenderingDevice::UNIFORM_TYPE_STORAGE_BUFFER;
			u_load_counter.binding = 2;
			u_load_counter.append_id(ssao.importance_map_load_counter);

			RID shader_adaptive = ssao.gather_shader.version_get_shader(ssao.gather_shader_version, SSAO_GATHER_ADAPTIVE);
			importance_map_uniform_set = uniform_set_cache->get_cache(shader_adaptive, 1, u_pong, u_importance_map, u_load_counter);
		}

		if (ssao_quality == RenderingSystemEnums::ENV_SSAO_QUALITY_ULTRA) {
			RenderingDevice::get_singleton()->draw_command_begin_label("Generate Importance Map");
			ssao.importance_map_push_constant.half_screen_pixel_size[0] = 1.0 / in_ssao_buffers.buffer_width;
			ssao.importance_map_push_constant.half_screen_pixel_size[1] = 1.0 / in_ssao_buffers.buffer_height;
			ssao.importance_map_push_constant.intensity = in_settings.intensity;
			ssao.importance_map_push_constant.power = in_settings.power;

			//base pass
			RenderingDevice::get_singleton()->compute_list_bind_compute_pipeline(compute_list, ssao.pipelines[SSAO_GATHER_BASE].get_rid());
			gather_ssao(compute_list, ao_pong_slices, in_settings, true, gather_uniform_set, RID());

			//generate importance map
			RID gen_imp_shader = ssao.importance_map_shader.version_get_shader(ssao.importance_map_shader_version, 0);
			RenderingDevice::get_singleton()->compute_list_bind_compute_pipeline(compute_list, ssao.pipelines[SSAO_GENERATE_IMPORTANCE_MAP].get_rid());

			RenderingDevice::Uniform u_ao_pong_with_sampler(RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 0, Vector<RID>({ default_sampler, ao_pong }));
			RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(gen_imp_shader, 0, u_ao_pong_with_sampler), 0);

			RenderingDevice::Uniform u_importance_map(RenderingDevice::UNIFORM_TYPE_IMAGE, 0, Vector<RID>({ importance_map }));
			RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(gen_imp_shader, 1, u_importance_map), 1);

			RenderingDevice::get_singleton()->compute_list_set_push_constant(compute_list, &ssao.importance_map_push_constant, sizeof(SSAOImportanceMapPushConstant));
			RenderingDevice::get_singleton()->compute_list_dispatch_threads(compute_list, in_ssao_buffers.half_buffer_width, in_ssao_buffers.half_buffer_height, 1);
			RenderingDevice::get_singleton()->compute_list_add_barrier(compute_list);

			//process importance map A
			RID proc_imp_shader_a = ssao.importance_map_shader.version_get_shader(ssao.importance_map_shader_version, 1);
			RenderingDevice::get_singleton()->compute_list_bind_compute_pipeline(compute_list, ssao.pipelines[SSAO_PROCESS_IMPORTANCE_MAPA].get_rid());

			RenderingDevice::Uniform u_importance_map_with_sampler(RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 0, Vector<RID>({ default_sampler, importance_map }));
			RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(proc_imp_shader_a, 0, u_importance_map_with_sampler), 0);

			RenderingDevice::Uniform u_importance_map_pong(RenderingDevice::UNIFORM_TYPE_IMAGE, 0, Vector<RID>({ importance_pong }));
			RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(proc_imp_shader_a, 1, u_importance_map_pong), 1);

			RenderingDevice::get_singleton()->compute_list_set_push_constant(compute_list, &ssao.importance_map_push_constant, sizeof(SSAOImportanceMapPushConstant));
			RenderingDevice::get_singleton()->compute_list_dispatch_threads(compute_list, in_ssao_buffers.half_buffer_width, in_ssao_buffers.half_buffer_height, 1);
			RenderingDevice::get_singleton()->compute_list_add_barrier(compute_list);

			//process Importance Map B
			RID proc_imp_shader_b = ssao.importance_map_shader.version_get_shader(ssao.importance_map_shader_version, 2);
			RenderingDevice::get_singleton()->compute_list_bind_compute_pipeline(compute_list, ssao.pipelines[SSAO_PROCESS_IMPORTANCE_MAPB].get_rid());

			RenderingDevice::Uniform u_importance_map_pong_with_sampler(RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 0, Vector<RID>({ default_sampler, importance_pong }));
			RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(proc_imp_shader_b, 0, u_importance_map_pong_with_sampler), 0);

			RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(proc_imp_shader_b, 1, u_importance_map), 1);
			RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, ssao.counter_uniform_set, 2);
			RenderingDevice::get_singleton()->compute_list_set_push_constant(compute_list, &ssao.importance_map_push_constant, sizeof(SSAOImportanceMapPushConstant));
			RenderingDevice::get_singleton()->compute_list_dispatch_threads(compute_list, in_ssao_buffers.half_buffer_width, in_ssao_buffers.half_buffer_height, 1);
			RenderingDevice::get_singleton()->compute_list_add_barrier(compute_list);

			RenderingDevice::get_singleton()->compute_list_bind_compute_pipeline(compute_list, ssao.pipelines[SSAO_GATHER_ADAPTIVE].get_rid());
			RenderingDevice::get_singleton()->draw_command_end_label(); // Importance Map
		} else {
			RenderingDevice::get_singleton()->compute_list_bind_compute_pipeline(compute_list, ssao.pipelines[SSAO_GATHER].get_rid());
		}

		gather_ssao(compute_list, ao_deinterleaved_slices, in_settings, false, gather_uniform_set, importance_map_uniform_set);
		RenderingDevice::get_singleton()->draw_command_end_label(); // Gather SSAO
	}

	//	/* THIRD PASS */
	//	// Blur
	//
	{
		RenderingDevice::get_singleton()->draw_command_begin_label("Edge-Aware Blur");
		ssao.blur_push_constant.edge_sharpness = 1.0 - in_settings.sharpness;
		ssao.blur_push_constant.half_screen_pixel_size[0] = 1.0 / in_ssao_buffers.buffer_width;
		ssao.blur_push_constant.half_screen_pixel_size[1] = 1.0 / in_ssao_buffers.buffer_height;

		int blur_passes = ssao_quality > RenderingSystemEnums::ENV_SSAO_QUALITY_VERY_LOW ? ssao_blur_passes : 1;

		shader = ssao.blur_shader.version_get_shader(ssao.blur_shader_version, 0);

		for (int pass = 0; pass < blur_passes; pass++) {
			int blur_pipeline = SSAO_BLUR_PASS;
			if (ssao_quality > RenderingSystemEnums::ENV_SSAO_QUALITY_VERY_LOW) {
				if (pass < blur_passes - 2) {
					blur_pipeline = SSAO_BLUR_PASS_WIDE;
				} else {
					blur_pipeline = SSAO_BLUR_PASS_SMART;
				}
			}

			for (int i = 0; i < 4; i++) {
				if ((ssao_quality == RenderingSystemEnums::ENV_SSAO_QUALITY_VERY_LOW) && ((i == 1) || (i == 2))) {
					continue;
				}

				RID blur_shader = ssao.blur_shader.version_get_shader(ssao.blur_shader_version, blur_pipeline - SSAO_BLUR_PASS);
				RenderingDevice::get_singleton()->compute_list_bind_compute_pipeline(compute_list, ssao.pipelines[blur_pipeline].get_rid());
				if (pass % 2 == 0) {
					if (ssao_quality == RenderingSystemEnums::ENV_SSAO_QUALITY_VERY_LOW) {
						RenderingDevice::Uniform u_ao_slices_with_sampler(RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 0, Vector<RID>({ default_sampler, ao_deinterleaved_slices[i] }));
						RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(blur_shader, 0, u_ao_slices_with_sampler), 0);
					} else {
						RenderingDevice::Uniform u_ao_slices_with_sampler(RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 0, Vector<RID>({ ss_effects.mirror_sampler, ao_deinterleaved_slices[i] }));
						RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(blur_shader, 0, u_ao_slices_with_sampler), 0);
					}

					RenderingDevice::Uniform u_ao_pong_slices(RenderingDevice::UNIFORM_TYPE_IMAGE, 0, Vector<RID>({ ao_pong_slices[i] }));
					RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(blur_shader, 1, u_ao_pong_slices), 1);
				} else {
					if (ssao_quality == RenderingSystemEnums::ENV_SSAO_QUALITY_VERY_LOW) {
						RenderingDevice::Uniform u_ao_pong_slices_with_sampler(RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 0, Vector<RID>({ default_sampler, ao_pong_slices[i] }));
						RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(blur_shader, 0, u_ao_pong_slices_with_sampler), 0);
					} else {
						RenderingDevice::Uniform u_ao_pong_slices_with_sampler(RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 0, Vector<RID>({ ss_effects.mirror_sampler, ao_pong_slices[i] }));
						RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(blur_shader, 0, u_ao_pong_slices_with_sampler), 0);
					}

					RenderingDevice::Uniform u_ao_slices(RenderingDevice::UNIFORM_TYPE_IMAGE, 0, Vector<RID>({ ao_deinterleaved_slices[i] }));
					RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(blur_shader, 1, u_ao_slices), 1);
				}
				RenderingDevice::get_singleton()->compute_list_set_push_constant(compute_list, &ssao.blur_push_constant, sizeof(SSAOBlurPushConstant));

				RenderingDevice::get_singleton()->compute_list_dispatch_threads(compute_list, in_ssao_buffers.buffer_width, in_ssao_buffers.buffer_height, 1);
			}

			RenderingDevice::get_singleton()->compute_list_add_barrier(compute_list);
		}
		RenderingDevice::get_singleton()->draw_command_end_label(); // Blur
	}

	/* FOURTH PASS */
	// Interleave buffers
	// back to full size
	{
		RenderingDevice::get_singleton()->draw_command_begin_label("Interleave Buffers");
		ssao.interleave_push_constant.inv_sharpness = 1.0 - in_settings.sharpness;
		ssao.interleave_push_constant.pixel_size[0] = 1.0 / in_settings.full_screen_size.x;
		ssao.interleave_push_constant.pixel_size[1] = 1.0 / in_settings.full_screen_size.y;
		ssao.interleave_push_constant.size_modifier = uint32_t(ssao_half_size ? 4 : 2);

		shader = ssao.interleave_shader.version_get_shader(ssao.interleave_shader_version, 0);

		int interleave_pipeline = SSAO_INTERLEAVE_HALF;
		if (ssao_quality == RenderingSystemEnums::ENV_SSAO_QUALITY_LOW) {
			interleave_pipeline = SSAO_INTERLEAVE;
		} else if (ssao_quality >= RenderingSystemEnums::ENV_SSAO_QUALITY_MEDIUM) {
			interleave_pipeline = SSAO_INTERLEAVE_SMART;
		}

		RID interleave_shader = ssao.interleave_shader.version_get_shader(ssao.interleave_shader_version, interleave_pipeline - SSAO_INTERLEAVE);
		RenderingDevice::get_singleton()->compute_list_bind_compute_pipeline(compute_list, ssao.pipelines[interleave_pipeline].get_rid());

		RenderingDevice::Uniform u_upscale_buffer(RenderingDevice::UNIFORM_TYPE_IMAGE, 0, Vector<RID>({ ao_final }));
		RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(interleave_shader, 0, u_upscale_buffer), 0);

		if (ssao_quality > RenderingSystemEnums::ENV_SSAO_QUALITY_VERY_LOW && ssao_blur_passes % 2 == 0) {
			RenderingDevice::Uniform u_ao(RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 0, Vector<RID>({ default_sampler, ao_deinterleaved }));
			RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(interleave_shader, 1, u_ao), 1);
		} else {
			RenderingDevice::Uniform u_ao(RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 0, Vector<RID>({ default_sampler, ao_pong }));
			RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(interleave_shader, 1, u_ao), 1);
		}

		RenderingDevice::get_singleton()->compute_list_set_push_constant(compute_list, &ssao.interleave_push_constant, sizeof(SSAOInterleavePushConstant));

		RenderingDevice::get_singleton()->compute_list_dispatch_threads(compute_list, in_settings.full_screen_size.x, in_settings.full_screen_size.y, 1);
		RenderingDevice::get_singleton()->draw_command_end_label(); // Interleave
	}
	RenderingDevice::get_singleton()->draw_command_end_label(); //SSAO
	RenderingDevice::get_singleton()->compute_list_end();

	int zero[1] = { 0 };
	RenderingDevice::get_singleton()->buffer_update(ssao.importance_map_load_counter, 0, sizeof(uint32_t), &zero);
}

/* Screen Space Reflection */

void SSEffects::ssr_set_half_size(bool in_half_size) {
	ssr_half_size = in_half_size;
}

void SSEffects::ssr_allocate_buffers(Ref<RenderSceneBuffersRD> in_render_buffers, SSRRenderBuffers &in_ssr_buffers, const RenderingDevice::DataFormat in_color_format) {
	if (in_ssr_buffers.half_size != ssr_half_size) {
		in_render_buffers->clear_context(RB_SCOPE_SSR);
	}

	Vector2i internal_size = in_render_buffers->get_internal_size();
	in_ssr_buffers.size = ssr_half_size ? (internal_size / 2) : internal_size;

	uint32_t cur_width = in_ssr_buffers.size.width;
	uint32_t cur_height = in_ssr_buffers.size.height;
	in_ssr_buffers.mipmaps = 1;

	while (cur_width > 1 && cur_height > 1) {
		if (cur_width > 1) {
			cur_width /= 2;
		}
		if (cur_height > 1) {
			cur_height /= 2;
		}
		++in_ssr_buffers.mipmaps;
	}

	in_ssr_buffers.half_size = ssr_half_size;

	uint32_t view_count = in_render_buffers->get_view_count();

	if (ssr_half_size) {
		in_render_buffers->create_texture(RB_SCOPE_SSR, RB_NORMAL_ROUGHNESS, RenderingDevice::DATA_FORMAT_R8G8B8A8_UNORM, RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_STORAGE_BIT, RenderingDevice::TEXTURE_SAMPLES_1, in_ssr_buffers.size, view_count);
	}

	in_render_buffers->create_texture(RB_SCOPE_SSR, RB_HIZ, RenderingDevice::DATA_FORMAT_R32_SFLOAT, RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_STORAGE_BIT, RenderingDevice::TEXTURE_SAMPLES_1, in_ssr_buffers.size, view_count, in_ssr_buffers.mipmaps);
	in_render_buffers->create_texture(RB_SCOPE_SSR, RB_SSR, in_color_format, RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_STORAGE_BIT, RenderingDevice::TEXTURE_SAMPLES_1, in_ssr_buffers.size, view_count, in_ssr_buffers.mipmaps);
	in_render_buffers->create_texture(RB_SCOPE_SSR, RB_MIP_LEVEL, RenderingDevice::DATA_FORMAT_R8_UNORM, RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_STORAGE_BIT, RenderingDevice::TEXTURE_SAMPLES_1, in_ssr_buffers.size, view_count);

	if (ssr_half_size) {
		in_render_buffers->create_texture(RB_SCOPE_SSR, RB_FINAL, in_color_format, RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_STORAGE_BIT, RenderingDevice::TEXTURE_SAMPLES_1, internal_size, view_count);
	}
}

void SSEffects::screen_space_reflection(Ref<RenderSceneBuffersRD> in_render_buffers, SSRRenderBuffers &in_ssr_buffers, const RID *in_normal_roughness_slices, int in_max_steps, float in_fade_in, float in_fade_out, float in_tolerance, const Projection *in_projections, const Projection *in_reprojections, const Vector3 *in_eye_offsets, RendererRD::CopyEffects &in_copy_effects) {
	UniformSetCacheRD *uniform_set_cache = UniformSetCacheRD::get_singleton();
	RETURN_IF_NULL(uniform_set_cache);
	MaterialStorage *material_storage = MaterialStorage::get_singleton();
	RETURN_IF_NULL(material_storage);

	uint32_t view_count = in_render_buffers->get_view_count();
	{
		// Store some scene data in a UBO, in the near future we will use a UBO shared with other shaders
		ScreenSpaceReflectionSceneData scene_data;

		if (ssr.ubo.is_null()) {
			ssr.ubo = RenderingDevice::get_singleton()->uniform_buffer_create(sizeof(ScreenSpaceReflectionSceneData));
		}

		Projection correction;
		correction.set_depth_correction(true);

		for (uint32_t v = 0; v < view_count; v++) {
			Projection projection = correction * in_projections[v];

			store_camera(projection, scene_data.projection[v]);
			store_camera(projection.inverse(), scene_data.inv_projection[v]);
			store_camera(in_reprojections[v], scene_data.reprojection[v]);
			scene_data.eye_offset[v][0] = in_eye_offsets[v].x;
			scene_data.eye_offset[v][1] = in_eye_offsets[v].y;
			scene_data.eye_offset[v][2] = in_eye_offsets[v].z;
			scene_data.eye_offset[v][3] = 0.0f;
		}

		RenderingDevice::get_singleton()->buffer_update(ssr.ubo, 0, sizeof(ScreenSpaceReflectionSceneData), &scene_data);
	}

	RID linear_sampler = material_storage->sampler_rd_get_default(RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_LINEAR_WITH_MIPMAPS, RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED);
	RID nearest_sampler = material_storage->sampler_rd_get_default(RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_NEAREST_WITH_MIPMAPS, RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED);

	if (ssr_half_size) {
		RenderingDevice::get_singleton()->draw_command_begin_label("SSR Downsample");

		for (uint32_t v = 0; v < view_count; v++) {
			ScreenSpaceReflectionDownsamplePushConstant push_constant;
			push_constant.screen_size[0] = in_ssr_buffers.size.width;
			push_constant.screen_size[1] = in_ssr_buffers.size.height;

			RID source_depth_texture = in_render_buffers->get_depth_texture(v);
			RID dest_depth_texture = in_render_buffers->get_texture_slice(RB_SCOPE_SSR, RB_HIZ, v, 0);
			RID dest_normal_roughness_texture = in_render_buffers->get_texture_slice(RB_SCOPE_SSR, RB_NORMAL_ROUGHNESS, v, 0);

			Size2i parent_size = RenderingDevice::get_singleton()->texture_size(source_depth_texture);
			bool is_width_odd = (parent_size.width % 2) != 0;
			bool is_height_odd = (parent_size.height % 2) != 0;

			int32_t downsample_mode;
			if (is_width_odd && is_height_odd) {
				downsample_mode = SCREEN_SPACE_REFLECTION_DOWNSAMPLE_ODD_WIDTH_AND_HEIGHT;
			} else if (is_width_odd) {
				downsample_mode = SCREEN_SPACE_REFLECTION_DOWNSAMPLE_ODD_WIDTH;
			} else if (is_height_odd) {
				downsample_mode = SCREEN_SPACE_REFLECTION_DOWNSAMPLE_ODD_HEIGHT;
			} else {
				downsample_mode = SCREEN_SPACE_REFLECTION_DOWNSAMPLE_DEFAULT;
			}

			RID downsample_shader = ssr.downsample_shader.version_get_shader(ssr.downsample_shader_version, downsample_mode);

			RenderingDevice::Uniform u_source_depth(RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 0, Vector<RID>{ nearest_sampler, source_depth_texture });
			RenderingDevice::Uniform u_source_normal_roughness(RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 1, Vector<RID>{ nearest_sampler, in_normal_roughness_slices[v] });
			RenderingDevice::Uniform u_dest_depth(RenderingDevice::UNIFORM_TYPE_IMAGE, 2, dest_depth_texture);
			RenderingDevice::Uniform u_dest_normal_roughness(RenderingDevice::UNIFORM_TYPE_IMAGE, 3, dest_normal_roughness_texture);

			RenderingDevice::ComputeListID compute_list = RenderingDevice::get_singleton()->compute_list_begin();

			RenderingDevice::get_singleton()->compute_list_bind_compute_pipeline(compute_list, ssr.downsample_pipelines[downsample_mode].get_rid());
			RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(downsample_shader, 0, u_source_depth, u_source_normal_roughness, u_dest_depth, u_dest_normal_roughness), 0);
			RenderingDevice::get_singleton()->compute_list_set_push_constant(compute_list, &push_constant, sizeof(push_constant));
			RenderingDevice::get_singleton()->compute_list_dispatch_threads(compute_list, push_constant.screen_size[0], push_constant.screen_size[1], 1);

			RenderingDevice::get_singleton()->compute_list_end();
		}

		RenderingDevice::get_singleton()->draw_command_end_label();
	} else {
		RenderingDevice::get_singleton()->draw_command_begin_label("SSR Copy Depth");

		for (uint32_t v = 0; v < view_count; v++) {
			RID src_texture = in_render_buffers->get_depth_texture(v);
			RID dest_texture = in_render_buffers->get_texture_slice(RB_SCOPE_SSR, RB_HIZ, v, 0);
			in_copy_effects.copy_depth_to_rect(src_texture, dest_texture, Rect2i(Vector2i(), in_ssr_buffers.size));
		}

		RenderingDevice::get_singleton()->draw_command_end_label();
	}

	RenderingDevice::get_singleton()->draw_command_begin_label("SSR HI-Z");

	for (uint32_t v = 0; v < view_count; v++) {
		for (uint32_t m = 1; m < in_ssr_buffers.mipmaps; m++) {
			ScreenSpaceReflectionHizPushConstant push_constant;
			push_constant.screen_size[0] = MAX(1, in_ssr_buffers.size.width >> m);
			push_constant.screen_size[1] = MAX(1, in_ssr_buffers.size.height >> m);

			RID source;

			if (!ssr_half_size && m == 1) { // Reuse the depth texture to not create a dependency on the previous depth copy pass.
				source = in_render_buffers->get_depth_texture(v);
			} else {
				source = in_render_buffers->get_texture_slice(RB_SCOPE_SSR, RB_HIZ, v, m - 1);
			}

			RID dest = in_render_buffers->get_texture_slice(RB_SCOPE_SSR, RB_HIZ, v, m);

			Size2i parent_size = RenderingDevice::get_singleton()->texture_size(source);
			bool is_width_odd = (parent_size.width % 2) != 0;
			bool is_height_odd = (parent_size.height % 2) != 0;

			int32_t hiz_mode;
			if (is_width_odd && is_height_odd) {
				hiz_mode = SCREEN_SPACE_REFLECTION_HIZ_ODD_WIDTH_AND_HEIGHT;
			} else if (is_width_odd) {
				hiz_mode = SCREEN_SPACE_REFLECTION_HIZ_ODD_WIDTH;
			} else if (is_height_odd) {
				hiz_mode = SCREEN_SPACE_REFLECTION_HIZ_ODD_HEIGHT;
			} else {
				hiz_mode = SCREEN_SPACE_REFLECTION_HIZ_DEFAULT;
			}

			RID hiz_shader = ssr.hiz_shader.version_get_shader(ssr.hiz_shader_version, hiz_mode);

			RenderingDevice::Uniform u_source(RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 0, Vector<RID>{ nearest_sampler, source });
			RenderingDevice::Uniform u_dest(RenderingDevice::UNIFORM_TYPE_IMAGE, 1, dest);

			RenderingDevice::ComputeListID compute_list = RenderingDevice::get_singleton()->compute_list_begin();

			RenderingDevice::get_singleton()->compute_list_bind_compute_pipeline(compute_list, ssr.hiz_pipelines[hiz_mode].get_rid());
			RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(hiz_shader, 0, u_source, u_dest), 0);
			RenderingDevice::get_singleton()->compute_list_set_push_constant(compute_list, &push_constant, sizeof(push_constant));
			RenderingDevice::get_singleton()->compute_list_dispatch_threads(compute_list, push_constant.screen_size[0], push_constant.screen_size[1], 1);

			RenderingDevice::get_singleton()->compute_list_end();
		}
	}

	RenderingDevice::get_singleton()->draw_command_end_label();

	RenderingDevice::get_singleton()->draw_command_begin_label("SSR Main");

	RID ssr_shader = ssr.ssr_shader.version_get_shader(ssr.ssr_shader_version, 0);

	for (uint32_t v = 0; v < view_count; v++) {
		RenderingDevice::ComputeListID compute_list = RenderingDevice::get_singleton()->compute_list_begin();

		RenderingDevice::get_singleton()->compute_list_bind_compute_pipeline(compute_list, ssr.ssr_pipeline.get_rid());

		ScreenSpaceReflectionPushConstant push_constant;
		push_constant.screen_size[0] = in_ssr_buffers.size.width;
		push_constant.screen_size[1] = in_ssr_buffers.size.height;
		push_constant.mipmaps = in_ssr_buffers.mipmaps;
		push_constant.num_steps = in_max_steps;
		push_constant.curve_fade_in = in_fade_in;
		push_constant.distance_fade = in_fade_out;
		push_constant.depth_tolerance = in_tolerance;
		push_constant.orthogonal = in_projections[v].is_orthogonal();
		push_constant.view_index = v;

		RID last_frame_texture = in_render_buffers->get_texture_slice(RB_SCOPE_SSLF, RB_LAST_FRAME, v, 0);
		if (ssr_half_size && RenderingDevice::get_singleton()->texture_size(last_frame_texture) != in_ssr_buffers.size) {
			// SSIL is likely also enabled. The texture we need is in the second mipmap in this case.
			last_frame_texture = in_render_buffers->get_texture_slice(RB_SCOPE_SSLF, RB_LAST_FRAME, v, 1);
		}

		RID hiz_texture = in_render_buffers->get_texture_slice(RB_SCOPE_SSR, RB_HIZ, v, 0, 1, in_ssr_buffers.mipmaps);
		RID normal_roughness_texture = ssr_half_size ? in_render_buffers->get_texture_slice(RB_SCOPE_SSR, RB_NORMAL_ROUGHNESS, v, 0) : in_normal_roughness_slices[v];
		RID ssr_texture = in_render_buffers->get_texture_slice(RB_SCOPE_SSR, RB_SSR, v, 0);
		RID mip_level_texture = in_render_buffers->get_texture_slice(RB_SCOPE_SSR, RB_MIP_LEVEL, v, 0);

		RenderingDevice::Uniform u_last_frame(RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 0, Vector<RID>{ linear_sampler, last_frame_texture });
		RenderingDevice::Uniform u_hiz(RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 1, Vector<RID>{ nearest_sampler, hiz_texture });
		RenderingDevice::Uniform u_normal_roughness(RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 2, Vector<RID>{ nearest_sampler, normal_roughness_texture });
		RenderingDevice::Uniform u_ssr(RenderingDevice::UNIFORM_TYPE_IMAGE, 3, ssr_texture);
		RenderingDevice::Uniform u_mip_level(RenderingDevice::UNIFORM_TYPE_IMAGE, 4, mip_level_texture);
		RenderingDevice::Uniform u_scene_data(RenderingDevice::UNIFORM_TYPE_UNIFORM_BUFFER, 5, ssr.ubo);
		RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(ssr_shader, 0, u_last_frame, u_hiz, u_normal_roughness, u_ssr, u_mip_level, u_scene_data), 0);

		RenderingDevice::get_singleton()->compute_list_set_push_constant(compute_list, &push_constant, sizeof(push_constant));
		RenderingDevice::get_singleton()->compute_list_dispatch_threads(compute_list, in_ssr_buffers.size.width, in_ssr_buffers.size.height, 1);

		RenderingDevice::get_singleton()->compute_list_end();
	}

	RenderingDevice::get_singleton()->draw_command_end_label();

	RenderingDevice::get_singleton()->draw_command_begin_label("SSR Roughness Filter");

	RID filter_shader = ssr.filter_shader.version_get_shader(ssr.filter_shader_version, 0);

	for (uint32_t v = 0; v < view_count; v++) {
		for (uint32_t m = 1; m < in_ssr_buffers.mipmaps; m++) {
			ScreenSpaceReflectionFilterPushConstant push_constant;
			push_constant.screen_size[0] = MAX(1, in_ssr_buffers.size.width >> m);
			push_constant.screen_size[1] = MAX(1, in_ssr_buffers.size.height >> m);
			push_constant.mip_level = m;

			RID source = in_render_buffers->get_texture_slice(RB_SCOPE_SSR, RB_SSR, v, m - 1);
			RID dest = in_render_buffers->get_texture_slice(RB_SCOPE_SSR, RB_SSR, v, m);

			RenderingDevice::Uniform u_source(RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 0, Vector<RID>{ linear_sampler, source });
			RenderingDevice::Uniform u_dest(RenderingDevice::UNIFORM_TYPE_IMAGE, 1, dest);

			RenderingDevice::ComputeListID compute_list = RenderingDevice::get_singleton()->compute_list_begin();

			RenderingDevice::get_singleton()->compute_list_bind_compute_pipeline(compute_list, ssr.filter_pipeline.get_rid());
			RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(filter_shader, 0, u_source, u_dest), 0);
			RenderingDevice::get_singleton()->compute_list_set_push_constant(compute_list, &push_constant, sizeof(push_constant));
			RenderingDevice::get_singleton()->compute_list_dispatch_threads(compute_list, push_constant.screen_size[0], push_constant.screen_size[1], 1);

			RenderingDevice::get_singleton()->compute_list_end();
		}
	}

	RenderingDevice::get_singleton()->draw_command_end_label();

	if (ssr_half_size) {
		RenderingDevice::get_singleton()->draw_command_begin_label("SSR Resolve");

		RID resolve_shader = ssr.resolve_shader.version_get_shader(ssr.resolve_shader_version, 0);

		for (uint32_t v = 0; v < view_count; v++) {
			RenderingDevice::ComputeListID compute_list = RenderingDevice::get_singleton()->compute_list_begin();

			RenderingDevice::get_singleton()->compute_list_bind_compute_pipeline(compute_list, ssr.resolve_pipeline.get_rid());

			Vector2i internal_size = in_render_buffers->get_internal_size();

			ScreenSpaceReflectionResolvePushConstant push_constant;
			push_constant.screen_size[0] = internal_size.x;
			push_constant.screen_size[1] = internal_size.y;

			RID depth_texture = in_render_buffers->get_depth_texture(v);
			RID depth_half_texture = in_render_buffers->get_texture_slice(RB_SCOPE_SSR, RB_HIZ, v, 0);
			RID normal_roughness_half_texture = in_render_buffers->get_texture_slice(RB_SCOPE_SSR, RB_NORMAL_ROUGHNESS, v, 0);
			RID ssr_texture = in_render_buffers->get_texture_slice(RB_SCOPE_SSR, RB_SSR, v, 0, 1, in_ssr_buffers.mipmaps);
			RID mip_level_texture = in_render_buffers->get_texture_slice(RB_SCOPE_SSR, RB_MIP_LEVEL, v, 0);
			RID output_texture = in_render_buffers->get_texture_slice(RB_SCOPE_SSR, RB_FINAL, v, 0);

			RenderingDevice::Uniform u_depth(RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 0, Vector<RID>{ nearest_sampler, depth_texture });
			RenderingDevice::Uniform u_normal_roughness(RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 1, Vector<RID>{ nearest_sampler, in_normal_roughness_slices[v] });
			RenderingDevice::Uniform u_depth_half(RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 2, Vector<RID>{ nearest_sampler, depth_half_texture });
			RenderingDevice::Uniform u_normal_roughness_half(RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 3, Vector<RID>{ nearest_sampler, normal_roughness_half_texture });
			RenderingDevice::Uniform u_ssr(RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 4, Vector<RID>{ linear_sampler, ssr_texture });
			RenderingDevice::Uniform u_mip_level(RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 5, Vector<RID>{ nearest_sampler, mip_level_texture });
			RenderingDevice::Uniform u_output(RenderingDevice::UNIFORM_TYPE_IMAGE, 6, output_texture);
			RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(resolve_shader, 0, u_depth, u_normal_roughness, u_depth_half, u_normal_roughness_half, u_ssr, u_mip_level, u_output), 0);

			RenderingDevice::get_singleton()->compute_list_set_push_constant(compute_list, &push_constant, sizeof(push_constant));
			RenderingDevice::get_singleton()->compute_list_dispatch_threads(compute_list, internal_size.width, internal_size.height, 1);

			RenderingDevice::get_singleton()->compute_list_end();
		}

		RenderingDevice::get_singleton()->draw_command_end_label();
	}
}

/* Screen Space Shadows */
void SSEffects::sscs_allocate_buffers(Ref<RenderSceneBuffersRD> in_render_buffers, SSCSRenderBuffers &in_sscs_buffers, uint32_t in_contact_shadow_count) {
	if (in_sscs_buffers.light_count != in_contact_shadow_count) {
		in_render_buffers->clear_context(RB_SCOPE_SSCS);
	}

	in_sscs_buffers.size = in_render_buffers->get_internal_size();
	in_sscs_buffers.light_count = in_contact_shadow_count;

	uint32_t view_count = in_render_buffers->get_view_count();

	if (in_contact_shadow_count > 0) {
		RenderingDevice::TextureFormat tf;
		tf.format = RenderingDevice::DATA_FORMAT_R8_UNORM;
		tf.width = in_sscs_buffers.size.width;
		tf.height = in_sscs_buffers.size.height;
		tf.array_layers = in_contact_shadow_count * view_count;
		tf.texture_type = RenderingDevice::TEXTURE_TYPE_2D_ARRAY;
		tf.usage_bits = RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_STORAGE_BIT | RenderingDevice::TEXTURE_USAGE_CAN_COPY_TO_BIT;

		in_render_buffers->create_texture_from_format(RB_SCOPE_SSCS, RB_SSCS, tf);

		{
			RID sscs_texture = in_render_buffers->get_texture(RB_SCOPE_SSCS, RB_SSCS);
			RenderingDevice::get_singleton()->texture_clear(sscs_texture, Color(1, 0, 0, 0.0), 0, 1, 0, view_count * in_sscs_buffers.light_count);
		}
	}
}

void SSEffects::screen_space_contact_shadows(Ref<RenderSceneBuffersRD> in_render_buffers, SSCSRenderBuffers &in_sscs_buffers, const SSCSSettings &in_settings, const Projection *in_projections, Vector3 in_light_direction, uint32_t in_light_index, float in_blur, float in_taa_frame_count) {
	UniformSetCacheRD *uniform_set_cache = UniformSetCacheRD::get_singleton();
	RETURN_IF_NULL(uniform_set_cache);
	MaterialStorage *material_storage = MaterialStorage::get_singleton();
	RETURN_IF_NULL(material_storage);

	RenderingDevice::get_singleton()->draw_command_begin_label("SSCS Main");

	uint32_t view_count = in_render_buffers->get_view_count();
	RID sscs_shader = sscs.sscs_shader.version_get_shader(sscs.sscs_shader_version, 0);

	Projection correction;
	correction.set_depth_correction(true);

	for (uint32_t v = 0; v < view_count; v++) {
		// Calculate light coordinate in screen space
		Projection projection = correction * in_projections[v];
		Vector4 projected_light = projection.xform(Vector4(in_light_direction.x, in_light_direction.y, in_light_direction.z, 0));

		const int wave_size = 64;
		Vector4 light;
		Vector2i bound_start;
		Vector2i bound_end;
		if (Math::abs(projected_light.w) > 1e-6) {
			// Need precise XY pixel coordinates of the light
			light = Vector4(
					(projected_light.x / projected_light.w * 0.5f + 0.5f) * in_sscs_buffers.size.width,
					(projected_light.y / projected_light.w * 0.5f + 0.5f) * in_sscs_buffers.size.height,
					projected_light.z / projected_light.w,
					projected_light.w > 0 ? 1 : -1);
			bound_start = Vector2i(
					Math::floor(-light.x / wave_size) - 1,
					Math::floor(-light.y / wave_size) - 1);
			bound_end = Vector2i(
					Math::ceil((in_sscs_buffers.size.width - light.x) / wave_size) + 2,
					Math::ceil((in_sscs_buffers.size.height - light.y) / wave_size) + 2);
		} else {
			// Light rays are (or nearly) parallel lines in screen space. This is a special case and requires special handling in the SSCS shader as well.
			light = Vector4(
					projected_light.x * in_sscs_buffers.size.width * 0.5,
					projected_light.y * in_sscs_buffers.size.height * 0.5,
					projected_light.z,
					0);
			light = light / MAX(Math::abs(light.x), Math::abs(light.y));

			bound_start = Vector2i(
					light.x > 0 && light.x < Math::abs(light.y) ? -1 : 0,
					light.y > 0 && light.y < Math::abs(light.x) ? -1 : 0);
			bound_end = Vector2i(
					Math::ceil(in_sscs_buffers.size.width / float(wave_size)) + (light.x < 0 ? 1 : 0),
					Math::ceil(in_sscs_buffers.size.height / float(wave_size)) + (light.y < 0 ? 1 : 0));
		}

		Size2i bound_size = bound_end - bound_start;

		RenderingDevice::ComputeListID compute_list = RenderingDevice::get_singleton()->compute_list_begin();
		RenderingDevice::get_singleton()->compute_list_bind_compute_pipeline(compute_list, sscs.sscs_pipelines[in_settings.quality].get_rid());

		ScreenSpaceContactShadowsPushConstant push_constant;
		push_constant.screen_size[0] = in_sscs_buffers.size.width;
		push_constant.screen_size[1] = in_sscs_buffers.size.height;
		push_constant.surface_thickness = in_settings.surface_thickness;
		push_constant.blur = in_blur;
		push_constant.taa_frame_count = in_taa_frame_count;
		push_constant.light_coordinates[0] = light.x;
		push_constant.light_coordinates[1] = light.y;
		push_constant.light_coordinates[2] = light.z;
		push_constant.light_coordinates[3] = light.w;
		push_constant.light_offset[0] = bound_start.x * wave_size;
		push_constant.light_offset[1] = bound_start.y * wave_size;

		RID depth_buffer = in_render_buffers->get_depth_texture(v);
		uint32_t layer = in_light_index * view_count + v;
		RID sscs_texture = in_render_buffers->get_texture_slice(RB_SCOPE_SSCS, RB_SSCS, layer, 0);

		RenderingDevice::Uniform u_depth_buffer(RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 0, Vector<RID>{ sscs.border_sampler, depth_buffer });
		RenderingDevice::Uniform u_sscs(RenderingDevice::UNIFORM_TYPE_IMAGE, 1, sscs_texture);

		RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(sscs_shader, 0, u_depth_buffer, u_sscs), 0);

		RenderingDevice::get_singleton()->compute_list_set_push_constant(compute_list, &push_constant, sizeof(push_constant));
		RenderingDevice::get_singleton()->compute_list_dispatch(compute_list, wave_size, bound_size.x, bound_size.y);
		RenderingDevice::get_singleton()->compute_list_end();
	}

	RenderingDevice::get_singleton()->draw_command_end_label();
}

/* Subsurface scattering */

void SSEffects::sss_set_quality(RenderingSystemEnums::SubSurfaceScatteringQuality in_quality) {
	sss_quality = in_quality;
}

RenderingSystemEnums::SubSurfaceScatteringQuality SSEffects::sss_get_quality() const {
	return sss_quality;
}

void SSEffects::sss_set_scale(float in_scale, float in_depth_scale) {
	sss_scale = in_scale;
	sss_depth_scale = in_depth_scale;
}

void SSEffects::sub_surface_scattering(Ref<RenderSceneBuffersRD> in_render_buffers, RID in_diffuse, RID in_depth, const Projection &in_camera, const Size2i &in_screen_size) {
	UniformSetCacheRD *uniform_set_cache = UniformSetCacheRD::get_singleton();
	RETURN_IF_NULL(uniform_set_cache);
	MaterialStorage *material_storage = MaterialStorage::get_singleton();
	RETURN_IF_NULL(material_storage);

	RID default_sampler = material_storage->sampler_rd_get_default(RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_LINEAR, RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED);

	// Our intermediate buffer is only created if we haven't created it already.
	RenderingDevice::DataFormat format = in_render_buffers->get_base_data_format();
	uint32_t usage_bits = RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_CAN_COPY_TO_BIT | RenderingDevice::TEXTURE_USAGE_STORAGE_BIT;
	uint32_t layers = 1; // We only need one layer, we're handling one view at a time
	uint32_t mipmaps = 1; // Image::get_image_required_mipmaps(in_screen_size.x, in_screen_size.y, Image::FORMAT_RGBAH);
	RID intermediate = in_render_buffers->create_texture(CACHED_NAME("SSR"), CACHED_NAME("intermediate"), format, usage_bits, RenderingDevice::TEXTURE_SAMPLES_1, in_screen_size, layers, mipmaps);

	Plane p = in_camera.xform4(Plane(1, 0, -1, 1));
	p.normal /= p.d;
	float unit_size = p.normal.x;

	{ //scale color and depth to half
		RenderingDevice::ComputeListID compute_list = RenderingDevice::get_singleton()->compute_list_begin();

		sss.push_constant.camera_z_far = in_camera.get_z_far();
		sss.push_constant.camera_z_near = in_camera.get_z_near();
		sss.push_constant.orthogonal = in_camera.is_orthogonal();
		sss.push_constant.unit_size = unit_size;
		sss.push_constant.screen_size[0] = in_screen_size.x;
		sss.push_constant.screen_size[1] = in_screen_size.y;
		sss.push_constant.vertical = false;
		sss.push_constant.scale = sss_scale;
		sss.push_constant.depth_scale = sss_depth_scale;

		RID shader = sss.shader.version_get_shader(sss.shader_version, sss_quality - 1);
		RenderingDevice::get_singleton()->compute_list_bind_compute_pipeline(compute_list, sss.pipelines[sss_quality - 1].get_rid());

		RenderingDevice::Uniform u_diffuse_with_sampler(RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 0, Vector<RID>({ default_sampler, in_diffuse }));
		RenderingDevice::Uniform u_diffuse(RenderingDevice::UNIFORM_TYPE_IMAGE, 0, Vector<RID>({ in_diffuse }));
		RenderingDevice::Uniform u_intermediate_with_sampler(RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 0, Vector<RID>({ default_sampler, intermediate }));
		RenderingDevice::Uniform u_intermediate(RenderingDevice::UNIFORM_TYPE_IMAGE, 0, Vector<RID>({ intermediate }));
		RenderingDevice::Uniform u_depth_with_sampler(RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 0, Vector<RID>({ default_sampler, in_depth }));

		// horizontal

		RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(shader, 0, u_diffuse_with_sampler), 0);
		RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(shader, 1, u_intermediate), 1);
		RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(shader, 2, u_depth_with_sampler), 2);

		RenderingDevice::get_singleton()->compute_list_set_push_constant(compute_list, &sss.push_constant, sizeof(SubSurfaceScatteringPushConstant));

		RenderingDevice::get_singleton()->compute_list_dispatch_threads(compute_list, in_screen_size.width, in_screen_size.height, 1);

		RenderingDevice::get_singleton()->compute_list_add_barrier(compute_list);

		// vertical

		RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(shader, 0, u_intermediate_with_sampler), 0);
		RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(shader, 1, u_diffuse), 1);
		RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(shader, 2, u_depth_with_sampler), 2);

		sss.push_constant.vertical = true;
		RenderingDevice::get_singleton()->compute_list_set_push_constant(compute_list, &sss.push_constant, sizeof(SubSurfaceScatteringPushConstant));

		RenderingDevice::get_singleton()->compute_list_dispatch_threads(compute_list, in_screen_size.width, in_screen_size.height, 1);

		RenderingDevice::get_singleton()->compute_list_end();
	}
}
