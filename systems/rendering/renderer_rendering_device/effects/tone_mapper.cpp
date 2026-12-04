/**************************************************************************/
/*  tone_mapper.cpp                                                       */

#include "tone_mapper.h"

#include "systems/rendering/renderer_rendering_device/renderer_compositor_rendering_device.h"
#include "systems/rendering/renderer_rendering_device/storage_rendering_device/material_storage.h"
#include "systems/rendering/renderer_rendering_device/uniform_set_cache_rendering_device.h"

using namespace RendererRD;

ToneMapper::ToneMapper(bool in_use_mobile_version) {
	using_mobile_version = in_use_mobile_version;
	if (using_mobile_version) {
		// Initialize tonemapper
		Vector<String> tonemap_modes;
		tonemap_modes.push_back("\n");
		tonemap_modes.push_back("\n#define USE_1D_LUT\n");
		tonemap_modes.push_back("\n#define SUBPASS\n");
		tonemap_modes.push_back("\n#define SUBPASS\n#define USE_1D_LUT\n");

		// multiview versions of our shaders
		tonemap_modes.push_back("\n#define USE_MULTIVIEW\n");
		tonemap_modes.push_back("\n#define USE_MULTIVIEW\n#define USE_1D_LUT\n");
		tonemap_modes.push_back("\n#define USE_MULTIVIEW\n#define SUBPASS\n");
		tonemap_modes.push_back("\n#define USE_MULTIVIEW\n#define SUBPASS\n#define USE_1D_LUT\n");

		tonemap_mobile.shader.initialize(tonemap_modes);

		if (!RendererCompositorRD::get_singleton()->is_xr_enabled()) {
			tonemap_mobile.shader.set_variant_enabled(TONEMAP_MOBILE_MODE_NORMAL_MULTIVIEW, false);
			tonemap_mobile.shader.set_variant_enabled(TONEMAP_MOBILE_MODE_1D_LUT_MULTIVIEW, false);
			tonemap_mobile.shader.set_variant_enabled(TONEMAP_MOBILE_MODE_SUBPASS_MULTIVIEW, false);
			tonemap_mobile.shader.set_variant_enabled(TONEMAP_MOBILE_MODE_SUBPASS_1D_LUT_MULTIVIEW, false);
		}

		tonemap_mobile.shader_version = tonemap_mobile.shader.version_create();

		for (int i = 0; i < TONEMAP_MODE_MAX; i++) {
			if (tonemap_mobile.shader.is_variant_enabled(i)) {
				tonemap_mobile.pipelines[i].setup(tonemap_mobile.shader.version_get_shader(tonemap_mobile.shader_version, i), RenderingDevice::RENDER_PRIMITIVE_TRIANGLES, RenderingDevice::PipelineRasterizationState(), RenderingDevice::PipelineMultisampleState(), RenderingDevice::PipelineDepthStencilState(), RenderingDevice::PipelineColorBlendState::create_disabled(), 0);
			} else {
				tonemap_mobile.pipelines[i].clear();
			}
		}

	} else {
		// Initialize tonemapper
		Vector<String> tonemap_modes;
		tonemap_modes.push_back("\n");
		tonemap_modes.push_back("\n#define USE_GLOW_FILTER_BICUBIC\n");
		tonemap_modes.push_back("\n#define USE_1D_LUT\n");
		tonemap_modes.push_back("\n#define USE_GLOW_FILTER_BICUBIC\n#define USE_1D_LUT\n");

		// multiview versions of our shaders
		tonemap_modes.push_back("\n#define USE_MULTIVIEW\n");
		tonemap_modes.push_back("\n#define USE_MULTIVIEW\n#define USE_GLOW_FILTER_BICUBIC\n");
		tonemap_modes.push_back("\n#define USE_MULTIVIEW\n#define USE_1D_LUT\n");
		tonemap_modes.push_back("\n#define USE_MULTIVIEW\n#define USE_GLOW_FILTER_BICUBIC\n#define USE_1D_LUT\n");

		tonemap.shader.initialize(tonemap_modes);

		if (!RendererCompositorRD::get_singleton()->is_xr_enabled()) {
			tonemap.shader.set_variant_enabled(TONEMAP_MODE_NORMAL_MULTIVIEW, false);
			tonemap.shader.set_variant_enabled(TONEMAP_MODE_BICUBIC_GLOW_FILTER_MULTIVIEW, false);
			tonemap.shader.set_variant_enabled(TONEMAP_MODE_1D_LUT_MULTIVIEW, false);
			tonemap.shader.set_variant_enabled(TONEMAP_MODE_BICUBIC_GLOW_FILTER_1D_LUT_MULTIVIEW, false);
		}

		tonemap.shader_version = tonemap.shader.version_create();

		for (int i = 0; i < TONEMAP_MODE_MAX; i++) {
			if (tonemap.shader.is_variant_enabled(i)) {
				tonemap.pipelines[i].setup(tonemap.shader.version_get_shader(tonemap.shader_version, i), RenderingDevice::RENDER_PRIMITIVE_TRIANGLES, RenderingDevice::PipelineRasterizationState(), RenderingDevice::PipelineMultisampleState(), RenderingDevice::PipelineDepthStencilState(), RenderingDevice::PipelineColorBlendState::create_disabled(), 0);
			} else {
				tonemap.pipelines[i].clear();
			}
		}
	}
}

ToneMapper::~ToneMapper() {
	if (using_mobile_version) {
		tonemap_mobile.shader.version_free(tonemap_mobile.shader_version);
	} else {
		tonemap.shader.version_free(tonemap.shader_version);
	}
}

void ToneMapper::tonemapper(RID in_source_color, RID in_dst_framebuffer, const TonemapSettings &in_settings) {
	RETURN_IF_MSG(using_mobile_version, "Can't use the non mobile version of the tonemapper with the Mobile renderer.");
	UniformSetCacheRD *uniform_set_cache = UniformSetCacheRD::get_singleton();
	RETURN_IF_NULL(uniform_set_cache);
	MaterialStorage *material_storage = MaterialStorage::get_singleton();
	RETURN_IF_NULL(material_storage);

	memset(&tonemap.push_constant, 0, sizeof(TonemapPushConstant));

	tonemap.push_constant.flags |= in_settings.use_bcs ? TONEMAP_FLAG_USE_BCS : 0;
	tonemap.push_constant.bcs[0] = in_settings.brightness;
	tonemap.push_constant.bcs[1] = in_settings.contrast;
	tonemap.push_constant.bcs[2] = in_settings.saturation;

	tonemap.push_constant.flags |= in_settings.use_glow ? TONEMAP_FLAG_USE_GLOW : 0;
	tonemap.push_constant.glow_intensity = in_settings.glow_intensity;
	tonemap.push_constant.glow_map_strength = in_settings.glow_map_strength;
	tonemap.push_constant.glow_levels[0] = in_settings.glow_levels[0]; // clean this up to just pass by pointer or something
	tonemap.push_constant.glow_levels[1] = in_settings.glow_levels[1];
	tonemap.push_constant.glow_levels[2] = in_settings.glow_levels[2];
	tonemap.push_constant.glow_levels[3] = in_settings.glow_levels[3];
	tonemap.push_constant.glow_levels[4] = in_settings.glow_levels[4];
	tonemap.push_constant.glow_levels[5] = in_settings.glow_levels[5];
	tonemap.push_constant.glow_levels[6] = in_settings.glow_levels[6];
	tonemap.push_constant.glow_texture_size[0] = in_settings.glow_texture_size.x;
	tonemap.push_constant.glow_texture_size[1] = in_settings.glow_texture_size.y;
	tonemap.push_constant.glow_mode = in_settings.glow_mode;

	int mode = in_settings.glow_use_bicubic_upscale ? TONEMAP_MODE_BICUBIC_GLOW_FILTER : TONEMAP_MODE_NORMAL;
	if (in_settings.use_1d_color_correction) {
		mode += 2;
	}

	tonemap.push_constant.tonemapper = in_settings.tonemap_mode;
	tonemap.push_constant.tonemapper_params[0] = in_settings.tonemapper_params[0];
	tonemap.push_constant.tonemapper_params[1] = in_settings.tonemapper_params[1];
	tonemap.push_constant.tonemapper_params[2] = in_settings.tonemapper_params[2];
	tonemap.push_constant.tonemapper_params[3] = in_settings.tonemapper_params[3];
	tonemap.push_constant.flags |= in_settings.use_auto_exposure ? TONEMAP_FLAG_USE_AUTO_EXPOSURE : 0;
	tonemap.push_constant.exposure = in_settings.exposure;
	tonemap.push_constant.white = in_settings.white;
	tonemap.push_constant.auto_exposure_scale = in_settings.auto_exposure_scale;
	tonemap.push_constant.luminance_multiplier = in_settings.luminance_multiplier;
	tonemap.push_constant.output_max_value = MAX(in_settings.max_value, 1.0f);

	tonemap.push_constant.flags |= in_settings.use_color_correction ? TONEMAP_FLAG_USE_COLOR_CORRECTION : 0;

	tonemap.push_constant.flags |= in_settings.use_fxaa ? TONEMAP_FLAG_USE_FXAA : 0;
	if (in_settings.debanding_mode == TonemapSettings::DEBANDING_MODE_8_BIT) {
		tonemap.push_constant.flags |= TONEMAP_FLAG_USE_8_BIT_DEBANDING;
	}
	tonemap.push_constant.pixel_size[0] = 1.0 / in_settings.texture_size.x;
	tonemap.push_constant.pixel_size[1] = 1.0 / in_settings.texture_size.y;

	tonemap.push_constant.flags |= in_settings.convert_to_srgb ? TONEMAP_FLAG_CONVERT_TO_SRGB : 0;

	if (in_settings.view_count > 1) {
		// Use USE_MULTIVIEW versions
		mode += 4;
	}

	RID default_sampler = material_storage->sampler_rd_get_default(RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_LINEAR, RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED);
	RID default_mipmap_sampler = material_storage->sampler_rd_get_default(RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_LINEAR_WITH_MIPMAPS, RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED);
	RID nearest_sampler = material_storage->sampler_rd_get_default(RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_NEAREST, RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED);

	RenderingDevice::Uniform u_source_color(RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 0, Vector<RID>({ in_settings.bilinear_filtering ? default_sampler : nearest_sampler, in_source_color }));

	RenderingDevice::Uniform u_exposure_texture;
	u_exposure_texture.uniform_type = RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE;
	u_exposure_texture.binding = 0;
	u_exposure_texture.append_id(default_sampler);
	u_exposure_texture.append_id(in_settings.exposure_texture);

	RenderingDevice::Uniform u_glow_texture;
	u_glow_texture.uniform_type = RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE;
	u_glow_texture.binding = 0;
	u_glow_texture.append_id(default_mipmap_sampler);
	u_glow_texture.append_id(in_settings.glow_texture);

	RenderingDevice::Uniform u_glow_map;
	u_glow_map.uniform_type = RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE;
	u_glow_map.binding = 1;
	u_glow_map.append_id(default_mipmap_sampler);
	u_glow_map.append_id(in_settings.glow_map);

	RenderingDevice::Uniform u_color_correction_texture;
	u_color_correction_texture.uniform_type = RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE;
	u_color_correction_texture.binding = 0;
	u_color_correction_texture.append_id(default_sampler);
	u_color_correction_texture.append_id(in_settings.color_correction_texture);

	RID shader = tonemap.shader.version_get_shader(tonemap.shader_version, mode);
	RETURN_IF(shader.is_null());

	RenderingDevice::DrawListID draw_list = RenderingDevice::get_singleton()->draw_list_begin(in_dst_framebuffer);
	RenderingDevice::get_singleton()->draw_list_bind_render_pipeline(draw_list, tonemap.pipelines[mode].get_render_pipeline(RenderingDevice::INVALID_ID, RenderingDevice::get_singleton()->framebuffer_get_format(in_dst_framebuffer), false, RenderingDevice::get_singleton()->draw_list_get_current_pass()));
	RenderingDevice::get_singleton()->draw_list_bind_uniform_set(draw_list, uniform_set_cache->get_cache(shader, 0, u_source_color), 0);
	RenderingDevice::get_singleton()->draw_list_bind_uniform_set(draw_list, uniform_set_cache->get_cache(shader, 1, u_exposure_texture), 1);
	RenderingDevice::get_singleton()->draw_list_bind_uniform_set(draw_list, uniform_set_cache->get_cache(shader, 2, u_glow_texture, u_glow_map), 2);
	RenderingDevice::get_singleton()->draw_list_bind_uniform_set(draw_list, uniform_set_cache->get_cache(shader, 3, u_color_correction_texture), 3);

	RenderingDevice::get_singleton()->draw_list_set_push_constant(draw_list, &tonemap.push_constant, sizeof(TonemapPushConstant));
	RenderingDevice::get_singleton()->draw_list_draw(draw_list, false, 1u, 3u);
	RenderingDevice::get_singleton()->draw_list_end();
}

void ToneMapper::tonemapper_mobile(RID in_source_color, RID in_dst_framebuffer, const TonemapSettings &in_settings) {
	RETURN_IF_MSG(!using_mobile_version, "Can't use the mobile version of the tonemapper with the clustered renderer.");
	UniformSetCacheRD *uniform_set_cache = UniformSetCacheRD::get_singleton();
	RETURN_IF_NULL(uniform_set_cache);
	MaterialStorage *material_storage = MaterialStorage::get_singleton();
	RETURN_IF_NULL(material_storage);

	memset(&tonemap_mobile.push_constant, 0, sizeof(TonemapPushConstantMobile));

	tonemap_mobile.push_constant.bcs[0] = in_settings.brightness;
	tonemap_mobile.push_constant.bcs[1] = in_settings.contrast;
	tonemap_mobile.push_constant.bcs[2] = in_settings.saturation;

	tonemap_mobile.push_constant.src_pixel_size[0] = 1.0 / in_settings.texture_size.x;
	tonemap_mobile.push_constant.src_pixel_size[1] = 1.0 / in_settings.texture_size.y;
	tonemap_mobile.push_constant.dest_pixel_size[0] = 1.0 / in_settings.dest_texture_size.x;
	tonemap_mobile.push_constant.dest_pixel_size[1] = 1.0 / in_settings.dest_texture_size.y;
	tonemap_mobile.push_constant.glow_intensity = in_settings.glow_intensity;
	tonemap_mobile.push_constant.glow_map_strength = in_settings.glow_map_strength;

	tonemap_mobile.push_constant.exposure = in_settings.exposure;
	tonemap_mobile.push_constant.white = in_settings.white;
	tonemap_mobile.push_constant.luminance_multiplier = in_settings.luminance_multiplier;
	tonemap_mobile.push_constant.output_max_value = MAX(in_settings.max_value, 1.0f);

	tonemap_mobile.push_constant.tonemapper_params[0] = in_settings.tonemapper_params[0];
	tonemap_mobile.push_constant.tonemapper_params[1] = in_settings.tonemapper_params[1];
	tonemap_mobile.push_constant.tonemapper_params[2] = in_settings.tonemapper_params[2];
	tonemap_mobile.push_constant.tonemapper_params[3] = in_settings.tonemapper_params[3];

	uint32_t spec_constant = 0;
	spec_constant |= in_settings.use_bcs ? TONEMAP_MOBILE_FLAG_USE_BCS : 0;
	spec_constant |= in_settings.use_glow ? TONEMAP_MOBILE_FLAG_USE_GLOW : 0;
	spec_constant |= in_settings.glow_map_strength > 0.01 ? TONEMAP_MOBILE_FLAG_USE_GLOW_MAP : 0;
	spec_constant |= in_settings.use_color_correction ? TONEMAP_MOBILE_FLAG_USE_COLOR_CORRECTION : 0;
	spec_constant |= in_settings.use_fxaa ? TONEMAP_MOBILE_FLAG_USE_FXAA : 0;
	spec_constant |= in_settings.debanding_mode == TonemapSettings::DEBANDING_MODE_8_BIT ? TONEMAP_MOBILE_FLAG_USE_8_BIT_DEBANDING : 0;
	spec_constant |= in_settings.debanding_mode == TonemapSettings::DEBANDING_MODE_10_BIT ? TONEMAP_MOBILE_FLAG_USE_10_BIT_DEBANDING : 0;
	spec_constant |= in_settings.convert_to_srgb ? TONEMAP_MOBILE_FLAG_CONVERT_TO_SRGB : 0;
	spec_constant |= in_settings.tonemap_mode == RenderingSystemEnums::ENV_TONE_MAPPER_LINEAR ? TONEMAP_MOBILE_FLAG_TONEMAPPER_LINEAR : 0;
	spec_constant |= in_settings.tonemap_mode == RenderingSystemEnums::ENV_TONE_MAPPER_REINHARD ? TONEMAP_MOBILE_FLAG_TONEMAPPER_REINHARD : 0;
	spec_constant |= in_settings.tonemap_mode == RenderingSystemEnums::ENV_TONE_MAPPER_FILMIC ? TONEMAP_MOBILE_FLAG_TONEMAPPER_FILMIC : 0;
	spec_constant |= in_settings.tonemap_mode == RenderingSystemEnums::ENV_TONE_MAPPER_ACES ? TONEMAP_MOBILE_FLAG_TONEMAPPER_ACES : 0;
	spec_constant |= in_settings.tonemap_mode == RenderingSystemEnums::ENV_TONE_MAPPER_AGX ? TONEMAP_MOBILE_FLAG_TONEMAPPER_AGX : 0;
	spec_constant |= in_settings.glow_mode == RenderingSystemEnums::ENV_GLOW_BLEND_MODE_ADDITIVE ? TONEMAP_MOBILE_FLAG_GLOW_MODE_ADD : 0;
	spec_constant |= in_settings.glow_mode == RenderingSystemEnums::ENV_GLOW_BLEND_MODE_SCREEN ? TONEMAP_MOBILE_FLAG_GLOW_MODE_SCREEN : 0;
	spec_constant |= in_settings.glow_mode == RenderingSystemEnums::ENV_GLOW_BLEND_MODE_SOFTLIGHT ? TONEMAP_MOBILE_FLAG_GLOW_MODE_SOFTLIGHT : 0;
	spec_constant |= in_settings.glow_mode == RenderingSystemEnums::ENV_GLOW_BLEND_MODE_REPLACE ? TONEMAP_MOBILE_FLAG_GLOW_MODE_REPLACE : 0;
	spec_constant |= in_settings.glow_mode == RenderingSystemEnums::ENV_GLOW_BLEND_MODE_MIX ? TONEMAP_MOBILE_FLAG_GLOW_MODE_MIX : 0;

	int mode = in_settings.use_1d_color_correction ? TONEMAP_MOBILE_MODE_1D_LUT : TONEMAP_MOBILE_MODE_NORMAL;

	if (in_settings.view_count > 1) {
		// Use USE_MULTIVIEW versions
		mode += 4;
	}

	RID default_sampler = material_storage->sampler_rd_get_default(RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_LINEAR, RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED);
	RID default_mipmap_sampler = material_storage->sampler_rd_get_default(RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_LINEAR_WITH_MIPMAPS, RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED);
	RID nearest_sampler = material_storage->sampler_rd_get_default(RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_NEAREST, RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED);

	RenderingDevice::Uniform u_source_color(RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 0, Vector<RID>({ in_settings.bilinear_filtering ? default_sampler : nearest_sampler, in_source_color }));

	RenderingDevice::Uniform u_glow_texture;
	u_glow_texture.uniform_type = RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE;
	u_glow_texture.binding = 1;
	u_glow_texture.append_id(default_mipmap_sampler);
	u_glow_texture.append_id(in_settings.glow_texture);

	RenderingDevice::Uniform u_glow_map;
	u_glow_map.uniform_type = RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE;
	u_glow_map.binding = 2;
	u_glow_map.append_id(default_mipmap_sampler);
	u_glow_map.append_id(in_settings.glow_map);

	RenderingDevice::Uniform u_color_correction_texture;
	u_color_correction_texture.uniform_type = RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE;
	u_color_correction_texture.binding = 3;
	u_color_correction_texture.append_id(default_sampler);
	u_color_correction_texture.append_id(in_settings.color_correction_texture);

	RID shader = tonemap_mobile.shader.version_get_shader(tonemap_mobile.shader_version, mode);
	RETURN_IF(shader.is_null());

	RenderingDevice::DrawListID draw_list = RenderingDevice::get_singleton()->draw_list_begin(in_dst_framebuffer);
	RenderingDevice::get_singleton()->draw_list_bind_render_pipeline(draw_list, tonemap_mobile.pipelines[mode].get_render_pipeline(RenderingDevice::INVALID_ID, RenderingDevice::get_singleton()->framebuffer_get_format(in_dst_framebuffer), false, RenderingDevice::get_singleton()->draw_list_get_current_pass(), spec_constant));
	RenderingDevice::get_singleton()->draw_list_bind_uniform_set(draw_list, uniform_set_cache->get_cache(shader, 0, u_source_color, u_glow_texture, u_glow_map, u_color_correction_texture), 0);
	RenderingDevice::get_singleton()->draw_list_set_push_constant(draw_list, &tonemap_mobile.push_constant, sizeof(TonemapPushConstantMobile));
	RenderingDevice::get_singleton()->draw_list_draw(draw_list, false, 1u, 3u);
	RenderingDevice::get_singleton()->draw_list_end();
}

void ToneMapper::tonemapper_subpass(RenderingDevice::DrawListID in_subpass_draw_list, RID in_source_color, RenderingDevice::FramebufferFormatID in_dst_format_id, const TonemapSettings &in_settings) {
	UniformSetCacheRD *uniform_set_cache = UniformSetCacheRD::get_singleton();
	RETURN_IF_NULL(uniform_set_cache);
	MaterialStorage *material_storage = MaterialStorage::get_singleton();
	RETURN_IF_NULL(material_storage);

	RETURN_IF_MSG(in_settings.use_glow, "Glow is not supported when using subpasses.");

	memset(&tonemap_mobile.push_constant, 0, sizeof(TonemapPushConstantMobile));

	tonemap_mobile.push_constant.bcs[0] = in_settings.brightness;
	tonemap_mobile.push_constant.bcs[1] = in_settings.contrast;
	tonemap_mobile.push_constant.bcs[2] = in_settings.saturation;

	tonemap_mobile.push_constant.src_pixel_size[0] = 1.0 / in_settings.texture_size.x;
	tonemap_mobile.push_constant.src_pixel_size[1] = 1.0 / in_settings.texture_size.y;
	tonemap_mobile.push_constant.glow_intensity = in_settings.glow_intensity;
	tonemap_mobile.push_constant.glow_map_strength = in_settings.glow_map_strength;

	tonemap_mobile.push_constant.exposure = in_settings.exposure;
	tonemap_mobile.push_constant.white = in_settings.white;
	tonemap_mobile.push_constant.luminance_multiplier = in_settings.luminance_multiplier;
	tonemap_mobile.push_constant.output_max_value = MAX(in_settings.max_value, 1.0f);

	tonemap_mobile.push_constant.tonemapper_params[0] = in_settings.tonemapper_params[0];
	tonemap_mobile.push_constant.tonemapper_params[1] = in_settings.tonemapper_params[1];
	tonemap_mobile.push_constant.tonemapper_params[2] = in_settings.tonemapper_params[2];
	tonemap_mobile.push_constant.tonemapper_params[3] = in_settings.tonemapper_params[3];

	uint32_t spec_constant = TONEMAP_MOBILE_ADRENO_BUG;
	spec_constant |= in_settings.use_bcs ? TONEMAP_MOBILE_FLAG_USE_BCS : 0;
	//spec_constant |= in_settings.use_glow ? TONEMAP_MOBILE_FLAG_USE_GLOW : 0;
	//spec_constant |= in_settings.glow_map_strength > 0.01 ? TONEMAP_MOBILE_FLAG_USE_GLOW_MAP : 0;
	spec_constant |= in_settings.use_color_correction ? TONEMAP_MOBILE_FLAG_USE_COLOR_CORRECTION : 0;
	//spec_constant |= in_settings.use_fxaa ? TONEMAP_MOBILE_FLAG_USE_FXAA : 0;
	spec_constant |= in_settings.debanding_mode == TonemapSettings::DEBANDING_MODE_8_BIT ? TONEMAP_MOBILE_FLAG_USE_8_BIT_DEBANDING : 0;
	spec_constant |= in_settings.convert_to_srgb ? TONEMAP_MOBILE_FLAG_CONVERT_TO_SRGB : 0;
	spec_constant |= in_settings.tonemap_mode == RenderingSystemEnums::ENV_TONE_MAPPER_LINEAR ? TONEMAP_MOBILE_FLAG_TONEMAPPER_LINEAR : 0;
	spec_constant |= in_settings.tonemap_mode == RenderingSystemEnums::ENV_TONE_MAPPER_REINHARD ? TONEMAP_MOBILE_FLAG_TONEMAPPER_REINHARD : 0;
	spec_constant |= in_settings.tonemap_mode == RenderingSystemEnums::ENV_TONE_MAPPER_FILMIC ? TONEMAP_MOBILE_FLAG_TONEMAPPER_FILMIC : 0;
	spec_constant |= in_settings.tonemap_mode == RenderingSystemEnums::ENV_TONE_MAPPER_ACES ? TONEMAP_MOBILE_FLAG_TONEMAPPER_ACES : 0;
	spec_constant |= in_settings.tonemap_mode == RenderingSystemEnums::ENV_TONE_MAPPER_AGX ? TONEMAP_MOBILE_FLAG_TONEMAPPER_AGX : 0;
	//spec_constant |= in_settings.glow_mode == RenderingSystemEnums::ENV_GLOW_BLEND_MODE_ADDITIVE ? TONEMAP_MOBILE_FLAG_GLOW_MODE_ADD : 0;
	//spec_constant |= in_settings.glow_mode == RenderingSystemEnums::ENV_GLOW_BLEND_MODE_SCREEN ? TONEMAP_MOBILE_FLAG_GLOW_MODE_SCREEN : 0;
	//spec_constant |= in_settings.glow_mode == RenderingSystemEnums::ENV_GLOW_BLEND_MODE_SOFTLIGHT ? TONEMAP_MOBILE_FLAG_GLOW_MODE_SOFTLIGHT : 0;
	//spec_constant |= in_settings.glow_mode == RenderingSystemEnums::ENV_GLOW_BLEND_MODE_REPLACE ? TONEMAP_MOBILE_FLAG_GLOW_MODE_REPLACE : 0;
	//spec_constant |= in_settings.glow_mode == RenderingSystemEnums::ENV_GLOW_BLEND_MODE_MIX ? TONEMAP_MOBILE_FLAG_GLOW_MODE_MIX : 0;

	int mode = in_settings.use_1d_color_correction ? TONEMAP_MOBILE_MODE_SUBPASS_1D_LUT : TONEMAP_MOBILE_MODE_SUBPASS;
	if (in_settings.view_count > 1) {
		// Use USE_MULTIVIEW versions
		mode += 4;
	}

	RID default_sampler = material_storage->sampler_rd_get_default(RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_LINEAR, RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED);
	RID default_mipmap_sampler = material_storage->sampler_rd_get_default(RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_LINEAR_WITH_MIPMAPS, RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED);

	RenderingDevice::Uniform u_source_color;
	u_source_color.uniform_type = RenderingDevice::UNIFORM_TYPE_INPUT_ATTACHMENT;
	u_source_color.binding = 0;
	u_source_color.append_id(in_source_color);

	RenderingDevice::Uniform u_glow_texture;
	u_glow_texture.uniform_type = RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE;
	u_glow_texture.binding = 1;
	u_glow_texture.append_id(default_mipmap_sampler);
	u_glow_texture.append_id(in_settings.glow_texture);

	RenderingDevice::Uniform u_glow_map;
	u_glow_map.uniform_type = RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE;
	u_glow_map.binding = 2;
	u_glow_map.append_id(default_mipmap_sampler);
	u_glow_map.append_id(in_settings.glow_map);

	RenderingDevice::Uniform u_color_correction_texture;
	u_color_correction_texture.uniform_type = RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE;
	u_color_correction_texture.binding = 3;
	u_color_correction_texture.append_id(default_sampler);
	u_color_correction_texture.append_id(in_settings.color_correction_texture);

	RID shader = tonemap_mobile.shader.version_get_shader(tonemap_mobile.shader_version, mode);
	RETURN_IF(shader.is_null());

	RenderingDevice::get_singleton()->draw_list_bind_render_pipeline(in_subpass_draw_list, tonemap_mobile.pipelines[mode].get_render_pipeline(RenderingDevice::INVALID_ID, in_dst_format_id, false, RenderingDevice::get_singleton()->draw_list_get_current_pass(), spec_constant));
	RenderingDevice::get_singleton()->draw_list_bind_uniform_set(in_subpass_draw_list, uniform_set_cache->get_cache(shader, 0, u_source_color, u_glow_texture, u_glow_map, u_color_correction_texture), 0);
	RenderingDevice::get_singleton()->draw_list_set_push_constant(in_subpass_draw_list, &tonemap_mobile.push_constant, sizeof(TonemapPushConstantMobile));
	RenderingDevice::get_singleton()->draw_list_draw(in_subpass_draw_list, false, 1u, 3u);
}
