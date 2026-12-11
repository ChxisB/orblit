/**************************************************************************/
/*  copy_effects.cpp                                                      */

#include "copy_effects.h"

#include "core/config/project_settings.h"
#include "systems/rendering/renderer_rendering_device/renderer_compositor_rendering_device.h"
#include "systems/rendering/renderer_rendering_device/storage_rendering_device/material_storage.h"
#include "systems/rendering/renderer_rendering_device/uniform_set_cache_rendering_device.h"

#include <plugins/misc/cubemap_coeffs.h>

using namespace RendererRD;

CopyEffects *CopyEffects::singleton = nullptr;

Vector<String> CopyEffects::get_octmap_filter_raster_modes() {
	Vector<String> modes;
	for (int i = 0; i < FILTER_MODE_RASTER_MAX; i++) {
		modes.push_back((i & FILTER_MODE_FLAG_HIGH_QUALITY) ? "\n#define USE_HIGH_QUALITY\n" : "\n#define USE_LOW_QUALITY\n");
	}
	return modes;
}

CopyEffects *CopyEffects::get_singleton() {
	return singleton;
}

CopyEffects::CopyEffects(BitField<RasterEffects> in_raster_effects) {
	singleton = this;
	raster_effects = in_raster_effects;

	if (raster_effects.has_flag(RASTER_EFFECT_GAUSSIAN_BLUR)) {
		// init blur shader (on compute use copy shader)

		Vector<String> blur_modes;
		blur_modes.push_back("\n#define MODE_MIPMAP\n"); // BLUR_MIPMAP
		blur_modes.push_back("\n#define MODE_GAUSSIAN_BLUR\n"); // BLUR_MODE_GAUSSIAN_BLUR
		blur_modes.push_back("\n#define MODE_GLOW_GATHER\n"); // BLUR_MODE_GAUSSIAN_GLOW_GATHER
		blur_modes.push_back("\n#define MODE_GLOW_DOWNSAMPLE\n"); // BLUR_MODE_GAUSSIAN_GLOW_DOWNSAMPLE
		blur_modes.push_back("\n#define MODE_GLOW_UPSAMPLE\n"); // BLUR_MODE_GAUSSIAN_GLOW_UPSAMPLE
		blur_modes.push_back("\n#define MODE_COPY\n"); // BLUR_MODE_COPY
		blur_modes.push_back("\n#define MODE_SET_COLOR\n"); // BLUR_MODE_SET_COLOR

		blur_raster.shader.initialize(blur_modes);
		memset(&blur_raster.push_constant, 0, sizeof(BlurRasterPushConstant));
		blur_raster.shader_version = blur_raster.shader.version_create();

		for (int i = 0; i < BLUR_MODE_MAX; i++) {
			blur_raster.pipelines[i].setup(blur_raster.shader.version_get_shader(blur_raster.shader_version, i), RenderingDevice::RENDER_PRIMITIVE_TRIANGLES, RenderingDevice::PipelineRasterizationState(), RenderingDevice::PipelineMultisampleState(), RenderingDevice::PipelineDepthStencilState(), RenderingDevice::PipelineColorBlendState::create_disabled(), 0);
		}

		RenderingDevice::SamplerState sampler_state;
		sampler_state.mag_filter = RenderingDevice::SAMPLER_FILTER_LINEAR;
		sampler_state.min_filter = RenderingDevice::SAMPLER_FILTER_LINEAR;
		sampler_state.repeat_u = RenderingDevice::SAMPLER_REPEAT_MODE_CLAMP_TO_BORDER;
		sampler_state.repeat_v = RenderingDevice::SAMPLER_REPEAT_MODE_CLAMP_TO_BORDER;
		sampler_state.border_color = RenderingDevice::SAMPLER_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK;

		blur_raster.glow_sampler = RenderingDevice::get_singleton()->sampler_create(sampler_state);

	} else {
		// not used in clustered
		for (int i = 0; i < BLUR_MODE_MAX; i++) {
			blur_raster.pipelines[i].clear();
		}
	}

	{
		Vector<String> copy_modes;
		copy_modes.push_back("\n#define MODE_GAUSSIAN_BLUR\n");
		copy_modes.push_back("\n#define MODE_GAUSSIAN_BLUR\n#define DST_IMAGE_8BIT\n");
		copy_modes.push_back("\n#define MODE_GAUSSIAN_BLUR\n#define MODE_GLOW\n");
		copy_modes.push_back("\n#define MODE_GAUSSIAN_BLUR\n#define MODE_GLOW\n#define GLOW_USE_AUTO_EXPOSURE\n");
		copy_modes.push_back("\n#define MODE_SIMPLE_COPY\n");
		copy_modes.push_back("\n#define MODE_SIMPLE_COPY\n#define DST_IMAGE_8BIT\n");
		copy_modes.push_back("\n#define MODE_SIMPLE_COPY_DEPTH\n");
		copy_modes.push_back("\n#define MODE_SET_COLOR\n");
		copy_modes.push_back("\n#define MODE_SET_COLOR\n#define DST_IMAGE_8BIT\n");
		copy_modes.push_back("\n#define MODE_MIPMAP\n");
		copy_modes.push_back("\n#define MODE_LINEARIZE_DEPTH_COPY\n");
		copy_modes.push_back("\n#define MODE_OCTMAP_TO_PANORAMA\n");
		copy_modes.push_back("\n#define MODE_OCTMAP_ARRAY_TO_PANORAMA\n");

		copy.shader.initialize(copy_modes);
		memset(&copy.push_constant, 0, sizeof(CopyPushConstant));

		copy.shader_version = copy.shader.version_create();

		for (int i = 0; i < COPY_MODE_MAX; i++) {
			if (copy.shader.is_variant_enabled(i)) {
				copy.pipelines[i].create_compute_pipeline(copy.shader.version_get_shader(copy.shader_version, i));
			}
		}
	}

	{
		Vector<String> copy_modes;
		copy_modes.push_back("\n"); // COPY_TO_FB_COPY
		copy_modes.push_back("\n#define MODE_PANORAMA_TO_DP\n"); // COPY_TO_FB_COPY_PANORAMA_TO_DP
		copy_modes.push_back("\n#define MODE_TWO_SOURCES\n"); // COPY_TO_FB_COPY2
		copy_modes.push_back("\n#define MODE_SET_COLOR\n"); // COPY_TO_FB_SET_COLOR
		copy_modes.push_back("\n#define USE_MULTIVIEW\n"); // COPY_TO_FB_MULTIVIEW
		copy_modes.push_back("\n#define USE_MULTIVIEW\n#define MODE_TWO_SOURCES\n"); // COPY_TO_FB_MULTIVIEW_WITH_DEPTH

		copy_to_fb.shader.initialize(copy_modes);

		if (!RendererCompositorRD::get_singleton()->is_xr_enabled()) {
			copy_to_fb.shader.set_variant_enabled(COPY_TO_FB_MULTIVIEW, false);
			copy_to_fb.shader.set_variant_enabled(COPY_TO_FB_MULTIVIEW_WITH_DEPTH, false);
		}

		copy_to_fb.shader_version = copy_to_fb.shader.version_create();

		//use additive

		for (int i = 0; i < COPY_TO_FB_MAX; i++) {
			if (copy_to_fb.shader.is_variant_enabled(i)) {
				copy_to_fb.pipelines[i].setup(copy_to_fb.shader.version_get_shader(copy_to_fb.shader_version, i), RenderingDevice::RENDER_PRIMITIVE_TRIANGLES, RenderingDevice::PipelineRasterizationState(), RenderingDevice::PipelineMultisampleState(), RenderingDevice::PipelineDepthStencilState(), RenderingDevice::PipelineColorBlendState::create_disabled(), 0);
			} else {
				copy_to_fb.pipelines[i].clear();
			}
		}
	}

	{
		// Initialize copier
		Vector<String> copy_modes;
		copy_modes.push_back("\n");

		cube_to_dp.shader.initialize(copy_modes);

		cube_to_dp.shader_version = cube_to_dp.shader.version_create();
		RID shader = cube_to_dp.shader.version_get_shader(cube_to_dp.shader_version, 0);
		RenderingDevice::PipelineDepthStencilState dss;
		dss.enable_depth_test = true;
		dss.depth_compare_operator = RenderingDevice::COMPARE_OP_ALWAYS;
		dss.enable_depth_write = true;
		cube_to_dp.pipeline.setup(shader, RenderingDevice::RENDER_PRIMITIVE_TRIANGLES, RenderingDevice::PipelineRasterizationState(), RenderingDevice::PipelineMultisampleState(), dss, RenderingDevice::PipelineColorBlendState(), 0);
	}

	{
		// Initialize cubemap to octmap copier.
		cube_to_octmap.shader.initialize({ "" });
		cube_to_octmap.shader_version = cube_to_octmap.shader.version_create();
		RID shader = cube_to_octmap.shader.version_get_shader(cube_to_octmap.shader_version, 0);
		cube_to_octmap.pipeline.setup(shader, RenderingDevice::RENDER_PRIMITIVE_TRIANGLES, RenderingDevice::PipelineRasterizationState(), RenderingDevice::PipelineMultisampleState(), RenderingDevice::PipelineDepthStencilState(), RenderingDevice::PipelineColorBlendState::create_disabled());
	}

	{
		// Initialize octmap downsampler.

		if (raster_effects.has_flag(RASTER_EFFECT_OCTMAP)) {
			octmap_downsampler.raster_shader.initialize({ "" });
			octmap_downsampler.shader_version = octmap_downsampler.raster_shader.version_create();
			octmap_downsampler.raster_pipeline.setup(octmap_downsampler.raster_shader.version_get_shader(octmap_downsampler.shader_version, 0), RenderingDevice::RENDER_PRIMITIVE_TRIANGLES, RenderingDevice::PipelineRasterizationState(), RenderingDevice::PipelineMultisampleState(), RenderingDevice::PipelineDepthStencilState(), RenderingDevice::PipelineColorBlendState::create_disabled(), 0);
		} else {
			Vector<String> downsampler_modes;
			for (int i = 0; i < DOWNSAMPLER_MODE_COMPUTE_MAX; i++) {
				String mode;
				if (i & DOWNSAMPLER_MODE_FLAG_RGB10_A2) {
					mode += "\n#define OCTMAP_FORMAT rgb10_a2\n";
				} else {
					mode += "\n#define OCTMAP_FORMAT rgba16f\n";
				}
				downsampler_modes.push_back(mode);
			}

			octmap_downsampler.compute_shader.initialize(downsampler_modes);
			octmap_downsampler.shader_version = octmap_downsampler.compute_shader.version_create();
			for (int i = 0; i < DOWNSAMPLER_MODE_COMPUTE_MAX; i++) {
				octmap_downsampler.compute_pipelines[i].create_compute_pipeline(octmap_downsampler.compute_shader.version_get_shader(octmap_downsampler.shader_version, i));
			}
		}
	}

	{
		// Initialize cubemap filter
		filter.use_high_quality = GET_PROJECT_SETTING("rendering/reflections/sky_reflections/fast_filter_high_quality");

		if (filter.use_high_quality) {
			filter.coefficient_buffer = RenderingDevice::get_singleton()->storage_buffer_create(sizeof(high_quality_coeffs));
			RenderingDevice::get_singleton()->buffer_update(filter.coefficient_buffer, 0, sizeof(high_quality_coeffs), &high_quality_coeffs[0]);
		} else {
			filter.coefficient_buffer = RenderingDevice::get_singleton()->storage_buffer_create(sizeof(low_quality_coeffs));
			RenderingDevice::get_singleton()->buffer_update(filter.coefficient_buffer, 0, sizeof(low_quality_coeffs), &low_quality_coeffs[0]);
		}

		Vector<String> cubemap_filter_modes;
		if (raster_effects.has_flag(RASTER_EFFECT_OCTMAP)) {
			filter.raster_shader.initialize(get_octmap_filter_raster_modes());
			filter.shader_version = filter.raster_shader.version_create();

			for (int i = 0; i < FILTER_MODE_RASTER_MAX; i++) {
				filter.raster_pipelines[i].setup(filter.raster_shader.version_get_shader(filter.shader_version, i), RenderingDevice::RENDER_PRIMITIVE_TRIANGLES, RenderingDevice::PipelineRasterizationState(), RenderingDevice::PipelineMultisampleState(), RenderingDevice::PipelineDepthStencilState(), RenderingDevice::PipelineColorBlendState::create_disabled(), 0);
			}

			Vector<RenderingDevice::Uniform> uniforms;
			{
				RenderingDevice::Uniform u;
				u.uniform_type = RenderingDevice::UNIFORM_TYPE_STORAGE_BUFFER;
				u.binding = 0;
				u.append_id(filter.coefficient_buffer);
				uniforms.push_back(u);
			}
			filter.uniform_set = RenderingDevice::get_singleton()->uniform_set_create(uniforms, filter.raster_shader.version_get_shader(filter.shader_version, filter.use_high_quality ? 0 : 1), 1);
		} else {
			for (int i = 0; i < FILTER_MODE_COMPUTE_MAX; i++) {
				String mode;
				if (i & FILTER_MODE_FLAG_HIGH_QUALITY) {
					mode += "\n#define USE_HIGH_QUALITY\n";
				} else {
					mode += "\n#define USE_LOW_QUALITY\n";
				}
				if (i & FILTER_MODE_FLAG_ARRAY) {
					mode += "\n#define USE_TEXTURE_ARRAY\n";
				}
				if (i & FILTER_MODE_FLAG_RGB10_A2) {
					mode += "\n#define OCTMAP_FORMAT rgb10_a2\n";
				} else {
					mode += "\n#define OCTMAP_FORMAT rgba16f\n";
				}
				cubemap_filter_modes.push_back(mode);
			}

			filter.compute_shader.initialize(cubemap_filter_modes);
			filter.shader_version = filter.compute_shader.version_create();

			for (int i = 0; i < FILTER_MODE_COMPUTE_MAX; i++) {
				filter.compute_pipelines[i].create_compute_pipeline(filter.compute_shader.version_get_shader(filter.shader_version, i));
			}

			Vector<RenderingDevice::Uniform> uniforms;
			{
				RenderingDevice::Uniform u;
				u.uniform_type = RenderingDevice::UNIFORM_TYPE_STORAGE_BUFFER;
				u.binding = 0;
				u.append_id(filter.coefficient_buffer);
				uniforms.push_back(u);
			}
			filter.uniform_set = RenderingDevice::get_singleton()->uniform_set_create(uniforms, filter.compute_shader.version_get_shader(filter.shader_version, filter.use_high_quality ? 0 : 1), 1);
		}
	}

	{
		// Initialize roughness
		Vector<String> cubemap_roughness_modes;
		if (raster_effects.has_flag(RASTER_EFFECT_OCTMAP)) {
			cubemap_roughness_modes.push_back("");

			roughness.raster_shader.initialize(cubemap_roughness_modes);

			roughness.shader_version = roughness.raster_shader.version_create();

			roughness.raster_pipeline.setup(roughness.raster_shader.version_get_shader(roughness.shader_version, 0), RenderingDevice::RENDER_PRIMITIVE_TRIANGLES, RenderingDevice::PipelineRasterizationState(), RenderingDevice::PipelineMultisampleState(), RenderingDevice::PipelineDepthStencilState(), RenderingDevice::PipelineColorBlendState::create_disabled(), 0);

		} else {
			cubemap_roughness_modes.push_back("\n#define OCTMAP_FORMAT rgba16f\n");
			cubemap_roughness_modes.push_back("\n#define OCTMAP_FORMAT rgb10_a2\n");

			roughness.compute_shader.initialize(cubemap_roughness_modes);

			roughness.shader_version = roughness.compute_shader.version_create();

			for (int i = 0; i < ROUGHNESS_MODE_MAX; i++) {
				roughness.compute_pipelines[i].create_compute_pipeline(roughness.compute_shader.version_get_shader(roughness.shader_version, i));
			}
		}
	}

	{
		Vector<String> specular_modes;
		specular_modes.push_back("\n#define MODE_MERGE\n"); // SPECULAR_MERGE_ADD
		specular_modes.push_back("\n#define MODE_MERGE\n#define MODE_SSR\n"); // SPECULAR_MERGE_SSR
		specular_modes.push_back("\n"); // SPECULAR_MERGE_ADDITIVE_ADD
		specular_modes.push_back("\n#define MODE_SSR\n"); // SPECULAR_MERGE_ADDITIVE_SSR

		specular_modes.push_back("\n#define USE_MULTIVIEW\n#define MODE_MERGE\n"); // SPECULAR_MERGE_ADD_MULTIVIEW
		specular_modes.push_back("\n#define USE_MULTIVIEW\n#define MODE_MERGE\n#define MODE_SSR\n"); // SPECULAR_MERGE_SSR_MULTIVIEW
		specular_modes.push_back("\n#define USE_MULTIVIEW\n"); // SPECULAR_MERGE_ADDITIVE_ADD_MULTIVIEW
		specular_modes.push_back("\n#define USE_MULTIVIEW\n#define MODE_SSR\n"); // SPECULAR_MERGE_ADDITIVE_SSR_MULTIVIEW

		specular_merge.shader.initialize(specular_modes);

		if (!RendererCompositorRD::get_singleton()->is_xr_enabled()) {
			specular_merge.shader.set_variant_enabled(SPECULAR_MERGE_ADD_MULTIVIEW, false);
			specular_merge.shader.set_variant_enabled(SPECULAR_MERGE_SSR_MULTIVIEW, false);
			specular_merge.shader.set_variant_enabled(SPECULAR_MERGE_ADDITIVE_ADD_MULTIVIEW, false);
			specular_merge.shader.set_variant_enabled(SPECULAR_MERGE_ADDITIVE_SSR_MULTIVIEW, false);
		}

		specular_merge.shader_version = specular_merge.shader.version_create();

		//use additive

		RenderingDevice::PipelineColorBlendState::Attachment ba;
		ba.enable_blend = true;
		ba.src_color_blend_factor = RenderingDevice::BLEND_FACTOR_ONE;
		ba.dst_color_blend_factor = RenderingDevice::BLEND_FACTOR_ONE;
		ba.src_alpha_blend_factor = RenderingDevice::BLEND_FACTOR_ZERO;
		ba.dst_alpha_blend_factor = RenderingDevice::BLEND_FACTOR_ZERO;
		ba.color_blend_op = RenderingDevice::BLEND_OP_ADD;
		ba.alpha_blend_op = RenderingDevice::BLEND_OP_ADD;

		RenderingDevice::PipelineColorBlendState blend_additive;
		blend_additive.attachments.push_back(ba);

		for (int i = 0; i < SPECULAR_MERGE_MAX; i++) {
			if (specular_merge.shader.is_variant_enabled(i)) {
				RenderingDevice::PipelineColorBlendState blend_state;
				if (i == SPECULAR_MERGE_ADDITIVE_ADD || i == SPECULAR_MERGE_ADDITIVE_SSR || i == SPECULAR_MERGE_ADDITIVE_ADD_MULTIVIEW || i == SPECULAR_MERGE_ADDITIVE_SSR_MULTIVIEW) {
					blend_state = blend_additive;
				} else {
					blend_state = RenderingDevice::PipelineColorBlendState::create_disabled();
				}
				specular_merge.pipelines[i].setup(specular_merge.shader.version_get_shader(specular_merge.shader_version, i), RenderingDevice::RENDER_PRIMITIVE_TRIANGLES, RenderingDevice::PipelineRasterizationState(), RenderingDevice::PipelineMultisampleState(), RenderingDevice::PipelineDepthStencilState(), blend_state, 0);
			}
		}
	}
}

CopyEffects::~CopyEffects() {
	for (int i = 0; i < COPY_MODE_MAX; i++) {
		copy.pipelines[i].free();
	}

	if (raster_effects.has_flag(RASTER_EFFECT_GAUSSIAN_BLUR)) {
		blur_raster.shader.version_free(blur_raster.shader_version);
		RenderingDevice::get_singleton()->free_rid(blur_raster.glow_sampler);
	}

	if (raster_effects.has_flag(RASTER_EFFECT_OCTMAP)) {
		octmap_downsampler.raster_shader.version_free(octmap_downsampler.shader_version);
		filter.raster_shader.version_free(filter.shader_version);
		roughness.raster_shader.version_free(roughness.shader_version);
	} else {
		// PipelineDeferredRD always needs to be freed before its corresponding shader since the pipeline may not have finished compiling before the shader is freed. This
		// ensures that we wait on the pipeline compilation before we free it.
		for (int i = 0; i < DOWNSAMPLER_MODE_COMPUTE_MAX; i++) {
			octmap_downsampler.compute_pipelines[i].free();
		}
		octmap_downsampler.compute_shader.version_free(octmap_downsampler.shader_version);

		for (int i = 0; i < FILTER_MODE_COMPUTE_MAX; i++) {
			filter.compute_pipelines[i].free();
		}
		filter.compute_shader.version_free(filter.shader_version);

		for (int i = 0; i < ROUGHNESS_MODE_MAX; i++) {
			roughness.compute_pipelines[i].free();
		}
		roughness.compute_shader.version_free(roughness.shader_version);
	}

	copy.shader.version_free(copy.shader_version);
	specular_merge.shader.version_free(specular_merge.shader_version);

	RenderingDevice::get_singleton()->free_rid(filter.coefficient_buffer);

	if (RenderingDevice::get_singleton()->uniform_set_is_valid(filter.uniform_set)) {
		RenderingDevice::get_singleton()->free_rid(filter.uniform_set);
	}

	copy_to_fb.shader.version_free(copy_to_fb.shader_version);
	cube_to_dp.shader.version_free(cube_to_dp.shader_version);
	cube_to_octmap.shader.version_free(cube_to_octmap.shader_version);

	singleton = nullptr;
}

void CopyEffects::copy_to_rect(RID in_source_rd_texture, RID in_dest_texture, const Rect2i &in_rect_arg, bool in_flip_y, bool in_force_luminance, bool in_all_source, bool in_8_bit_dst, bool in_alpha_to_one, bool in_sanitize_inf_nan) {
	UniformSetCacheRD *uniform_set_cache = UniformSetCacheRD::get_singleton();
	RETURN_IF_NULL(uniform_set_cache);
	MaterialStorage *material_storage = MaterialStorage::get_singleton();
	RETURN_IF_NULL(material_storage);

	memset(&copy.push_constant, 0, sizeof(CopyPushConstant));
	if (in_flip_y) {
		copy.push_constant.flags |= COPY_FLAG_FLIP_Y;
	}

	if (in_force_luminance) {
		copy.push_constant.flags |= COPY_FLAG_FORCE_LUMINANCE;
	}

	if (in_all_source) {
		copy.push_constant.flags |= COPY_FLAG_ALL_SOURCE;
	}

	if (in_alpha_to_one) {
		copy.push_constant.flags |= COPY_FLAG_ALPHA_TO_ONE;
	}

	if (in_sanitize_inf_nan) {
		copy.push_constant.flags |= COPY_FLAG_SANITIZE_INF_NAN;
	}

	copy.push_constant.section[0] = in_rect_arg.position.x;
	copy.push_constant.section[1] = in_rect_arg.position.y;
	copy.push_constant.section[2] = in_rect_arg.size.width;
	copy.push_constant.section[3] = in_rect_arg.size.height;
	copy.push_constant.target[0] = in_rect_arg.position.x;
	copy.push_constant.target[1] = in_rect_arg.position.y;

	// setup our uniforms
	RID default_sampler = material_storage->sampler_rd_get_default(RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_LINEAR, RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED);

	RenderingDevice::Uniform u_source_rd_texture(RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 0, Vector<RID>({ default_sampler, in_source_rd_texture }));
	RenderingDevice::Uniform u_dest_texture(RenderingDevice::UNIFORM_TYPE_IMAGE, 0, in_dest_texture);

	CopyMode mode = in_8_bit_dst ? COPY_MODE_SIMPLY_COPY_8BIT : COPY_MODE_SIMPLY_COPY;
	RID shader = copy.shader.version_get_shader(copy.shader_version, mode);
	RETURN_IF(shader.is_null());

	RenderingDevice::ComputeListID compute_list = RenderingDevice::get_singleton()->compute_list_begin();
	RenderingDevice::get_singleton()->compute_list_bind_compute_pipeline(compute_list, copy.pipelines[mode].get_rid());
	RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(shader, 0, u_source_rd_texture), 0);
	RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(shader, 3, u_dest_texture), 3);
	RenderingDevice::get_singleton()->compute_list_set_push_constant(compute_list, &copy.push_constant, sizeof(CopyPushConstant));
	RenderingDevice::get_singleton()->compute_list_dispatch_threads(compute_list, in_rect_arg.size.width, in_rect_arg.size.height, 1);
	RenderingDevice::get_singleton()->compute_list_end();
}

void CopyEffects::copy_octmap_to_panorama(RID in_source_octmap, RID in_dest_panorama, const Size2i &in_panorama_size, float in_lod, bool in_is_array, const Size2 &in_source_octmap_border_size) {
	UniformSetCacheRD *uniform_set_cache = UniformSetCacheRD::get_singleton();
	RETURN_IF_NULL(uniform_set_cache);
	MaterialStorage *material_storage = MaterialStorage::get_singleton();
	RETURN_IF_NULL(material_storage);

	memset(&copy.push_constant, 0, sizeof(CopyPushConstant));

	copy.push_constant.section[0] = 0;
	copy.push_constant.section[1] = 0;
	copy.push_constant.section[2] = in_panorama_size.width;
	copy.push_constant.section[3] = in_panorama_size.height;
	copy.push_constant.target[0] = 0;
	copy.push_constant.target[1] = 0;
	copy.push_constant.camera_z_far = in_lod;
	copy.push_constant.octmap_border_size[0] = in_source_octmap_border_size.x;
	copy.push_constant.octmap_border_size[1] = in_source_octmap_border_size.y;

	// TODO, if this is needed at the copy stage, then we need to pass in the multiplier.
	copy.push_constant.luminance_multiplier = raster_effects.has_flag(RASTER_EFFECT_COPY) ? 2.0 : 1.0;

	// setup our uniforms
	RID default_sampler = material_storage->sampler_rd_get_default(RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_LINEAR, RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED);

	RenderingDevice::Uniform u_source_octmap(RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 0, Vector<RID>({ default_sampler, in_source_octmap }));
	RenderingDevice::Uniform u_dest_panorama(RenderingDevice::UNIFORM_TYPE_IMAGE, 0, in_dest_panorama);

	CopyMode mode = in_is_array ? COPY_MODE_OCTMAP_ARRAY_TO_PANORAMA : COPY_MODE_OCTMAP_TO_PANORAMA;
	RID shader = copy.shader.version_get_shader(copy.shader_version, mode);
	RETURN_IF(shader.is_null());

	RenderingDevice::ComputeListID compute_list = RenderingDevice::get_singleton()->compute_list_begin();
	RenderingDevice::get_singleton()->compute_list_bind_compute_pipeline(compute_list, copy.pipelines[mode].get_rid());
	RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(shader, 0, u_source_octmap), 0);
	RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(shader, 3, u_dest_panorama), 3);
	RenderingDevice::get_singleton()->compute_list_set_push_constant(compute_list, &copy.push_constant, sizeof(CopyPushConstant));
	RenderingDevice::get_singleton()->compute_list_dispatch_threads(compute_list, in_panorama_size.width, in_panorama_size.height, 1);
	RenderingDevice::get_singleton()->compute_list_end();
}

void CopyEffects::copy_depth_to_rect(RID in_source_rd_texture, RID in_dest_texture, const Rect2i &in_rect_arg, bool in_flip_y) {
	UniformSetCacheRD *uniform_set_cache = UniformSetCacheRD::get_singleton();
	RETURN_IF_NULL(uniform_set_cache);
	MaterialStorage *material_storage = MaterialStorage::get_singleton();
	RETURN_IF_NULL(material_storage);

	memset(&copy.push_constant, 0, sizeof(CopyPushConstant));
	if (in_flip_y) {
		copy.push_constant.flags |= COPY_FLAG_FLIP_Y;
	}

	copy.push_constant.section[0] = 0;
	copy.push_constant.section[1] = 0;
	copy.push_constant.section[2] = in_rect_arg.size.width;
	copy.push_constant.section[3] = in_rect_arg.size.height;
	copy.push_constant.target[0] = in_rect_arg.position.x;
	copy.push_constant.target[1] = in_rect_arg.position.y;

	// setup our uniforms
	RID default_sampler = material_storage->sampler_rd_get_default(RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_LINEAR, RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED);

	RenderingDevice::Uniform u_source_rd_texture(RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 0, Vector<RID>({ default_sampler, in_source_rd_texture }));
	RenderingDevice::Uniform u_dest_texture(RenderingDevice::UNIFORM_TYPE_IMAGE, 0, in_dest_texture);

	CopyMode mode = COPY_MODE_SIMPLY_COPY_DEPTH;
	RID shader = copy.shader.version_get_shader(copy.shader_version, mode);
	RETURN_IF(shader.is_null());

	RenderingDevice::ComputeListID compute_list = RenderingDevice::get_singleton()->compute_list_begin();
	RenderingDevice::get_singleton()->compute_list_bind_compute_pipeline(compute_list, copy.pipelines[mode].get_rid());
	RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(shader, 0, u_source_rd_texture), 0);
	RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(shader, 3, u_dest_texture), 3);
	RenderingDevice::get_singleton()->compute_list_set_push_constant(compute_list, &copy.push_constant, sizeof(CopyPushConstant));
	RenderingDevice::get_singleton()->compute_list_dispatch_threads(compute_list, in_rect_arg.size.width, in_rect_arg.size.height, 1);
	RenderingDevice::get_singleton()->compute_list_end();
}

void CopyEffects::copy_depth_to_rect_and_linearize(RID in_source_rd_texture, RID in_dest_texture, const Rect2i &in_rect_arg, bool in_flip_y, float in_z_near, float in_z_far) {
	UniformSetCacheRD *uniform_set_cache = UniformSetCacheRD::get_singleton();
	RETURN_IF_NULL(uniform_set_cache);
	MaterialStorage *material_storage = MaterialStorage::get_singleton();
	RETURN_IF_NULL(material_storage);

	memset(&copy.push_constant, 0, sizeof(CopyPushConstant));
	if (in_flip_y) {
		copy.push_constant.flags |= COPY_FLAG_FLIP_Y;
	}

	copy.push_constant.section[0] = 0;
	copy.push_constant.section[1] = 0;
	copy.push_constant.section[2] = in_rect_arg.size.width;
	copy.push_constant.section[3] = in_rect_arg.size.height;
	copy.push_constant.target[0] = in_rect_arg.position.x;
	copy.push_constant.target[1] = in_rect_arg.position.y;
	copy.push_constant.camera_z_far = in_z_far;
	copy.push_constant.camera_z_near = in_z_near;

	// setup our uniforms
	RID default_sampler = material_storage->sampler_rd_get_default(RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_LINEAR, RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED);

	RenderingDevice::Uniform u_source_rd_texture(RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 0, Vector<RID>({ default_sampler, in_source_rd_texture }));
	RenderingDevice::Uniform u_dest_texture(RenderingDevice::UNIFORM_TYPE_IMAGE, 0, in_dest_texture);

	CopyMode mode = COPY_MODE_LINEARIZE_DEPTH;
	RID shader = copy.shader.version_get_shader(copy.shader_version, mode);
	RETURN_IF(shader.is_null());

	RenderingDevice::ComputeListID compute_list = RenderingDevice::get_singleton()->compute_list_begin();
	RenderingDevice::get_singleton()->compute_list_bind_compute_pipeline(compute_list, copy.pipelines[mode].get_rid());
	RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(shader, 0, u_source_rd_texture), 0);
	RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(shader, 3, u_dest_texture), 3);
	RenderingDevice::get_singleton()->compute_list_set_push_constant(compute_list, &copy.push_constant, sizeof(CopyPushConstant));
	RenderingDevice::get_singleton()->compute_list_dispatch_threads(compute_list, in_rect_arg.size.width, in_rect_arg.size.height, 1);
	RenderingDevice::get_singleton()->compute_list_end();
}

void CopyEffects::copy_to_atlas_fb(RID in_source_rd_texture, RID in_dest_framebuffer, const Rect2 &in_uv_rect, RenderingDevice::DrawListID in_draw_list, bool in_flip_y, bool in_panorama) {
	UniformSetCacheRD *uniform_set_cache = UniformSetCacheRD::get_singleton();
	RETURN_IF_NULL(uniform_set_cache);
	MaterialStorage *material_storage = MaterialStorage::get_singleton();
	RETURN_IF_NULL(material_storage);

	memset(&copy_to_fb.push_constant, 0, sizeof(CopyToFbPushConstant));

	copy_to_fb.push_constant.flags |= COPY_TO_FB_FLAG_USE_SECTION;
	copy_to_fb.push_constant.section[0] = in_uv_rect.position.x;
	copy_to_fb.push_constant.section[1] = in_uv_rect.position.y;
	copy_to_fb.push_constant.section[2] = in_uv_rect.size.x;
	copy_to_fb.push_constant.section[3] = in_uv_rect.size.y;

	if (in_flip_y) {
		copy_to_fb.push_constant.flags |= COPY_TO_FB_FLAG_FLIP_Y;
	}

	copy_to_fb.push_constant.luminance_multiplier = 1.0;

	// setup our uniforms
	RID default_sampler = material_storage->sampler_rd_get_default(RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_LINEAR, RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED);

	RenderingDevice::Uniform u_source_rd_texture(RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 0, Vector<RID>({ default_sampler, in_source_rd_texture }));

	CopyToFBMode mode = in_panorama ? COPY_TO_FB_COPY_PANORAMA_TO_DP : COPY_TO_FB_COPY;
	RID shader = copy_to_fb.shader.version_get_shader(copy_to_fb.shader_version, mode);
	RETURN_IF(shader.is_null());

	RenderingDevice::DrawListID draw_list = in_draw_list;
	RenderingDevice::get_singleton()->draw_list_bind_render_pipeline(draw_list, copy_to_fb.pipelines[mode].get_render_pipeline(RenderingDevice::INVALID_ID, RenderingDevice::get_singleton()->framebuffer_get_format(in_dest_framebuffer)));
	RenderingDevice::get_singleton()->draw_list_bind_uniform_set(draw_list, uniform_set_cache->get_cache(shader, 0, u_source_rd_texture), 0);
	RenderingDevice::get_singleton()->draw_list_bind_index_array(draw_list, material_storage->get_quad_index_array());
	RenderingDevice::get_singleton()->draw_list_set_push_constant(draw_list, &copy_to_fb.push_constant, sizeof(CopyToFbPushConstant));
	RenderingDevice::get_singleton()->draw_list_draw(draw_list, true);
}

void CopyEffects::copy_to_fb_rect(RID in_source_rd_texture, RID in_dest_framebuffer, const Rect2i &in_rect_arg, bool in_flip_y, bool in_force_luminance, bool in_alpha_to_zero, bool in_srgb, RID in_secondary, bool in_multiview, bool in_alpha_to_one, bool in_linear, bool in_normal, const Rect2 &in_src_rect, float in_linear_luminance_multiplier, bool in_bilinear_filtering) {
	UniformSetCacheRD *uniform_set_cache = UniformSetCacheRD::get_singleton();
	RETURN_IF_NULL(uniform_set_cache);
	MaterialStorage *material_storage = MaterialStorage::get_singleton();
	RETURN_IF_NULL(material_storage);

	memset(&copy_to_fb.push_constant, 0, sizeof(CopyToFbPushConstant));
	copy_to_fb.push_constant.luminance_multiplier = 1.0;

	if (in_flip_y) {
		copy_to_fb.push_constant.flags |= COPY_TO_FB_FLAG_FLIP_Y;
	}
	if (in_force_luminance) {
		copy_to_fb.push_constant.flags |= COPY_TO_FB_FLAG_FORCE_LUMINANCE;
	}
	if (in_alpha_to_zero) {
		copy_to_fb.push_constant.flags |= COPY_TO_FB_FLAG_ALPHA_TO_ZERO;
	}
	if (in_srgb) {
		copy_to_fb.push_constant.flags |= COPY_TO_FB_FLAG_SRGB;
	}
	if (in_alpha_to_one) {
		copy_to_fb.push_constant.flags |= COPY_TO_FB_FLAG_ALPHA_TO_ONE;
	}
	if (in_linear) {
		copy_to_fb.push_constant.flags |= COPY_TO_FB_FLAG_LINEAR;
		copy_to_fb.push_constant.luminance_multiplier = in_linear_luminance_multiplier;
	}

	if (in_normal) {
		copy_to_fb.push_constant.flags |= COPY_TO_FB_FLAG_NORMAL;
	}

	if (in_src_rect != Rect2()) {
		copy_to_fb.push_constant.section[0] = in_src_rect.position.x;
		copy_to_fb.push_constant.section[1] = in_src_rect.position.y;
		copy_to_fb.push_constant.section[2] = in_src_rect.size.x;
		copy_to_fb.push_constant.section[3] = in_src_rect.size.y;
		copy_to_fb.push_constant.flags |= COPY_TO_FB_FLAG_USE_SRC_SECTION;
	}

	// setup our uniforms
	RID default_sampler = material_storage->sampler_rd_get_default(in_bilinear_filtering ? RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_LINEAR : RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_NEAREST, RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED);

	RenderingDevice::Uniform u_source_rd_texture(RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 0, Vector<RID>({ default_sampler, in_source_rd_texture }));

	CopyToFBMode mode;
	if (in_multiview) {
		mode = in_secondary.is_valid() ? COPY_TO_FB_MULTIVIEW_WITH_DEPTH : COPY_TO_FB_MULTIVIEW;
	} else {
		mode = in_secondary.is_valid() ? COPY_TO_FB_COPY2 : COPY_TO_FB_COPY;
	}

	RID shader = copy_to_fb.shader.version_get_shader(copy_to_fb.shader_version, mode);
	RETURN_IF(shader.is_null());

	RenderingDevice::DrawListID draw_list = RenderingDevice::get_singleton()->draw_list_begin(in_dest_framebuffer, RenderingDevice::DRAW_DEFAULT_ALL, Vector<Color>(), 1.0f, 0, in_rect_arg);
	RenderingDevice::get_singleton()->draw_list_bind_render_pipeline(draw_list, copy_to_fb.pipelines[mode].get_render_pipeline(RenderingDevice::INVALID_ID, RenderingDevice::get_singleton()->framebuffer_get_format(in_dest_framebuffer)));
	RenderingDevice::get_singleton()->draw_list_bind_uniform_set(draw_list, uniform_set_cache->get_cache(shader, 0, u_source_rd_texture), 0);
	if (in_secondary.is_valid()) {
		// TODO may need to do this differently when reading from depth buffer for multiview
		RenderingDevice::Uniform u_secondary(RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 0, Vector<RID>({ default_sampler, in_secondary }));
		RenderingDevice::get_singleton()->draw_list_bind_uniform_set(draw_list, uniform_set_cache->get_cache(shader, 1, u_secondary), 1);
	}
	RenderingDevice::get_singleton()->draw_list_bind_index_array(draw_list, material_storage->get_quad_index_array());
	RenderingDevice::get_singleton()->draw_list_set_push_constant(draw_list, &copy_to_fb.push_constant, sizeof(CopyToFbPushConstant));
	RenderingDevice::get_singleton()->draw_list_draw(draw_list, true);
	RenderingDevice::get_singleton()->draw_list_end();
}

void CopyEffects::copy_to_drawlist(RenderingDevice::DrawListID in_draw_list, RenderingDevice::FramebufferFormatID in_fb_format, RID in_source_rd_texture, bool in_linear, float in_linear_luminance_multiplier) {
	UniformSetCacheRD *uniform_set_cache = UniformSetCacheRD::get_singleton();
	RETURN_IF_NULL(uniform_set_cache);
	MaterialStorage *material_storage = MaterialStorage::get_singleton();
	RETURN_IF_NULL(material_storage);

	memset(&copy_to_fb.push_constant, 0, sizeof(CopyToFbPushConstant));
	copy_to_fb.push_constant.luminance_multiplier = 1.0;

	if (in_linear) {
		copy_to_fb.push_constant.flags |= COPY_TO_FB_FLAG_LINEAR;
		copy_to_fb.push_constant.luminance_multiplier = in_linear_luminance_multiplier;
	}

	// setup our uniforms
	RID default_sampler = material_storage->sampler_rd_get_default(RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_LINEAR, RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED);

	RenderingDevice::Uniform u_source_rd_texture(RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 0, Vector<RID>({ default_sampler, in_source_rd_texture }));

	// Multiview not supported here!
	CopyToFBMode mode = COPY_TO_FB_COPY;

	RID shader = copy_to_fb.shader.version_get_shader(copy_to_fb.shader_version, mode);
	RETURN_IF(shader.is_null());

	RenderingDevice::get_singleton()->draw_list_bind_render_pipeline(in_draw_list, copy_to_fb.pipelines[mode].get_render_pipeline(RenderingDevice::INVALID_ID, in_fb_format));
	RenderingDevice::get_singleton()->draw_list_bind_uniform_set(in_draw_list, uniform_set_cache->get_cache(shader, 0, u_source_rd_texture), 0);
	RenderingDevice::get_singleton()->draw_list_bind_index_array(in_draw_list, material_storage->get_quad_index_array());
	RenderingDevice::get_singleton()->draw_list_set_push_constant(in_draw_list, &copy_to_fb.push_constant, sizeof(CopyToFbPushConstant));
	RenderingDevice::get_singleton()->draw_list_draw(in_draw_list, true);
}

void CopyEffects::copy_raster(RID in_source_texture, RID in_dest_framebuffer) {
	RETURN_IF_MSG(!raster_effects.has_flag(RASTER_EFFECT_COPY), "Can't use the raster version of the copy.");

	UniformSetCacheRD *uniform_set_cache = UniformSetCacheRD::get_singleton();
	RETURN_IF_NULL(uniform_set_cache);
	MaterialStorage *material_storage = MaterialStorage::get_singleton();
	RETURN_IF_NULL(material_storage);

	memset(&blur_raster.push_constant, 0, sizeof(BlurRasterPushConstant));

	// setup our uniforms
	RID default_sampler = material_storage->sampler_rd_get_default(RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_LINEAR, RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED);

	RenderingDevice::Uniform u_source_texture(RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 0, Vector<RID>({ default_sampler, in_source_texture }));

	RID shader = blur_raster.shader.version_get_shader(blur_raster.shader_version, BLUR_MODE_COPY);
	RETURN_IF(shader.is_null());

	// Just copy it back (we use our blur raster shader here)..
	RenderingDevice::DrawListID draw_list = RenderingDevice::get_singleton()->draw_list_begin(in_dest_framebuffer);
	RenderingDevice::get_singleton()->draw_list_bind_render_pipeline(draw_list, blur_raster.pipelines[BLUR_MODE_COPY].get_render_pipeline(RenderingDevice::INVALID_ID, RenderingDevice::get_singleton()->framebuffer_get_format(in_dest_framebuffer)));
	RenderingDevice::get_singleton()->draw_list_bind_uniform_set(draw_list, uniform_set_cache->get_cache(shader, 0, u_source_texture), 0);
	RenderingDevice::get_singleton()->draw_list_set_push_constant(draw_list, &blur_raster.push_constant, sizeof(BlurRasterPushConstant));

	RenderingDevice::get_singleton()->draw_list_draw(draw_list, false, 1u, 3u);
	RenderingDevice::get_singleton()->draw_list_end();
}

void CopyEffects::gaussian_blur(RID in_source_rd_texture, RID in_texture, const Rect2i &in_region_arg, const Size2i &in_size_arg, bool in_8bit_dst) {
	RETURN_IF_MSG(raster_effects.has_flag(RASTER_EFFECT_GAUSSIAN_BLUR), "Can't use the compute version of the gaussian blur.");

	UniformSetCacheRD *uniform_set_cache = UniformSetCacheRD::get_singleton();
	RETURN_IF_NULL(uniform_set_cache);
	MaterialStorage *material_storage = MaterialStorage::get_singleton();
	RETURN_IF_NULL(material_storage);

	memset(&copy.push_constant, 0, sizeof(CopyPushConstant));

	copy.push_constant.section[0] = in_region_arg.position.x;
	copy.push_constant.section[1] = in_region_arg.position.y;
	copy.push_constant.target[0] = in_region_arg.position.x;
	copy.push_constant.target[1] = in_region_arg.position.y;
	copy.push_constant.section[2] = in_size_arg.width;
	copy.push_constant.section[3] = in_size_arg.height;

	// setup our uniforms
	RID default_sampler = material_storage->sampler_rd_get_default(RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_LINEAR, RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED);

	RenderingDevice::Uniform u_source_rd_texture(RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 0, Vector<RID>({ default_sampler, in_source_rd_texture }));
	RenderingDevice::Uniform u_texture(RenderingDevice::UNIFORM_TYPE_IMAGE, 0, in_texture);

	CopyMode mode = in_8bit_dst ? COPY_MODE_GAUSSIAN_COPY_8BIT : COPY_MODE_GAUSSIAN_COPY;
	RID shader = copy.shader.version_get_shader(copy.shader_version, mode);
	RETURN_IF(shader.is_null());

	RenderingDevice::DrawListID compute_list = RenderingDevice::get_singleton()->compute_list_begin();
	RenderingDevice::get_singleton()->compute_list_bind_compute_pipeline(compute_list, copy.pipelines[mode].get_rid());
	RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(shader, 0, u_source_rd_texture), 0);
	RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(shader, 3, u_texture), 3);

	RenderingDevice::get_singleton()->compute_list_set_push_constant(compute_list, &copy.push_constant, sizeof(CopyPushConstant));

	RenderingDevice::get_singleton()->compute_list_dispatch_threads(compute_list, in_region_arg.size.width, in_region_arg.size.height, 1);

	RenderingDevice::get_singleton()->compute_list_end();
}

void CopyEffects::gaussian_blur_raster(RID in_source_rd_texture, RID in_dest_texture, const Rect2i &in_region_arg, const Size2i &in_size_arg) {
	RETURN_IF_MSG(!raster_effects.has_flag(RASTER_EFFECT_GAUSSIAN_BLUR), "Can't use the raster version of the gaussian blur.");

	UniformSetCacheRD *uniform_set_cache = UniformSetCacheRD::get_singleton();
	RETURN_IF_NULL(uniform_set_cache);
	MaterialStorage *material_storage = MaterialStorage::get_singleton();
	RETURN_IF_NULL(material_storage);

	RID dest_framebuffer = FramebufferCacheRD::get_singleton()->get_cache(in_dest_texture);

	memset(&blur_raster.push_constant, 0, sizeof(BlurRasterPushConstant));

	BlurRasterMode blur_mode = BLUR_MODE_GAUSSIAN_BLUR;

	blur_raster.push_constant.dest_pixel_size[0] = 1.0 / float(in_size_arg.x);
	blur_raster.push_constant.dest_pixel_size[1] = 1.0 / float(in_size_arg.y);

	// setup our uniforms
	RID default_sampler = material_storage->sampler_rd_get_default(RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_LINEAR, RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED);

	RenderingDevice::Uniform u_source_rd_texture(RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 0, Vector<RID>({ default_sampler, in_source_rd_texture }));

	RID shader = blur_raster.shader.version_get_shader(blur_raster.shader_version, blur_mode);
	RETURN_IF(shader.is_null());

	RenderingDevice::DrawListID draw_list = RenderingDevice::get_singleton()->draw_list_begin(dest_framebuffer);
	RenderingDevice::get_singleton()->draw_list_bind_render_pipeline(draw_list, blur_raster.pipelines[blur_mode].get_render_pipeline(RenderingDevice::INVALID_ID, RenderingDevice::get_singleton()->framebuffer_get_format(dest_framebuffer)));
	RenderingDevice::get_singleton()->draw_list_bind_uniform_set(draw_list, uniform_set_cache->get_cache(shader, 0, u_source_rd_texture), 0);

	RenderingDevice::get_singleton()->draw_list_set_push_constant(draw_list, &blur_raster.push_constant, sizeof(BlurRasterPushConstant));

	RenderingDevice::get_singleton()->draw_list_draw(draw_list, false, 1u, 3u);
	RenderingDevice::get_singleton()->draw_list_end();
}

void CopyEffects::gaussian_glow(RID in_source_rd_texture, RID in_back_texture, const Size2i &in_size_arg, float in_strength, bool in_first_pass, float in_luminance_cap, float in_exposure, float in_bloom, float in_hdr_bleed_threshold, float in_hdr_bleed_scale, RID in_auto_exposure, float in_auto_exposure_scale) {
	RETURN_IF_MSG(raster_effects.has_flag(RASTER_EFFECT_GAUSSIAN_BLUR), "Can't use the compute version of the gaussian glow.");

	UniformSetCacheRD *uniform_set_cache = UniformSetCacheRD::get_singleton();
	RETURN_IF_NULL(uniform_set_cache);
	MaterialStorage *material_storage = MaterialStorage::get_singleton();
	RETURN_IF_NULL(material_storage);

	memset(&copy.push_constant, 0, sizeof(CopyPushConstant));

	CopyMode copy_mode = in_first_pass && in_auto_exposure.is_valid() ? COPY_MODE_GAUSSIAN_GLOW_AUTO_EXPOSURE : COPY_MODE_GAUSSIAN_GLOW;
	uint32_t base_flags = 0;

	copy.push_constant.section[2] = in_size_arg.x;
	copy.push_constant.section[3] = in_size_arg.y;

	copy.push_constant.glow_strength = in_strength;
	copy.push_constant.glow_bloom = in_bloom;
	copy.push_constant.glow_hdr_threshold = in_hdr_bleed_threshold;
	copy.push_constant.glow_hdr_scale = in_hdr_bleed_scale;
	copy.push_constant.glow_exposure = in_exposure;
	copy.push_constant.glow_white = 0; //actually unused
	copy.push_constant.glow_luminance_cap = in_luminance_cap;

	copy.push_constant.glow_auto_exposure_scale = in_auto_exposure_scale; //unused also

	// setup our uniforms
	RID default_sampler = material_storage->sampler_rd_get_default(RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_LINEAR, RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED);

	RenderingDevice::Uniform u_source_rd_texture(RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 0, Vector<RID>({ default_sampler, in_source_rd_texture }));
	RenderingDevice::Uniform u_back_texture(RenderingDevice::UNIFORM_TYPE_IMAGE, 0, in_back_texture);

	RID shader = copy.shader.version_get_shader(copy.shader_version, copy_mode);
	RETURN_IF(shader.is_null());

	RenderingDevice::ComputeListID compute_list = RenderingDevice::get_singleton()->compute_list_begin();
	RenderingDevice::get_singleton()->compute_list_bind_compute_pipeline(compute_list, copy.pipelines[copy_mode].get_rid());
	RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(shader, 0, u_source_rd_texture), 0);
	RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(shader, 3, u_back_texture), 3);
	if (in_auto_exposure.is_valid() && in_first_pass) {
		RenderingDevice::Uniform u_auto_exposure(RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 0, Vector<RID>({ default_sampler, in_auto_exposure }));
		RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(shader, 1, u_auto_exposure), 1);
	}

	copy.push_constant.flags = base_flags | (in_first_pass ? COPY_FLAG_GLOW_FIRST_PASS : 0);
	RenderingDevice::get_singleton()->compute_list_set_push_constant(compute_list, &copy.push_constant, sizeof(CopyPushConstant));

	RenderingDevice::get_singleton()->compute_list_dispatch_threads(compute_list, in_size_arg.width, in_size_arg.height, 1);
	RenderingDevice::get_singleton()->compute_list_end();
}

void CopyEffects::gaussian_glow_downsample_raster(RID in_source_rd_texture, RID in_dest_texture, float in_luminance_multiplier, const Size2i &in_size_arg, float in_strength, bool in_first_pass, float in_luminance_cap, float in_exposure, float in_bloom, float in_hdr_bleed_threshold, float in_hdr_bleed_scale) {
	RETURN_IF_MSG(!raster_effects.has_flag(RASTER_EFFECT_GAUSSIAN_BLUR), "Can't use the raster version of the gaussian glow.");

	UniformSetCacheRD *uniform_set_cache = UniformSetCacheRD::get_singleton();
	RETURN_IF_NULL(uniform_set_cache);
	MaterialStorage *material_storage = MaterialStorage::get_singleton();
	RETURN_IF_NULL(material_storage);

	RID dest_framebuffer = FramebufferCacheRD::get_singleton()->get_cache(in_dest_texture);

	memset(&blur_raster.push_constant, 0, sizeof(BlurRasterPushConstant));

	BlurRasterMode blur_mode = in_first_pass ? BLUR_MODE_GAUSSIAN_GLOW_GATHER : BLUR_MODE_GAUSSIAN_GLOW_DOWNSAMPLE;

	blur_raster.push_constant.source_pixel_size[0] = 1.0 / float(in_size_arg.x);
	blur_raster.push_constant.source_pixel_size[1] = 1.0 / float(in_size_arg.y);

	blur_raster.push_constant.glow_strength = in_strength;
	blur_raster.push_constant.glow_bloom = in_bloom;
	blur_raster.push_constant.glow_hdr_threshold = in_hdr_bleed_threshold;
	blur_raster.push_constant.glow_hdr_scale = in_hdr_bleed_scale;
	blur_raster.push_constant.glow_exposure = in_exposure;
	blur_raster.push_constant.glow_white = 0; //actually unused
	blur_raster.push_constant.glow_luminance_cap = in_luminance_cap;

	blur_raster.push_constant.luminance_multiplier = in_luminance_multiplier;

	// setup our uniforms
	RenderingDevice::Uniform u_source_rd_texture(RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 0, Vector<RID>({ blur_raster.glow_sampler, in_source_rd_texture }));

	RID shader = blur_raster.shader.version_get_shader(blur_raster.shader_version, blur_mode);
	RETURN_IF(shader.is_null());

	RenderingDevice::DrawListID draw_list = RenderingDevice::get_singleton()->draw_list_begin(dest_framebuffer);
	RenderingDevice::get_singleton()->draw_list_bind_render_pipeline(draw_list, blur_raster.pipelines[blur_mode].get_render_pipeline(RenderingDevice::INVALID_ID, RenderingDevice::get_singleton()->framebuffer_get_format(dest_framebuffer)));
	RenderingDevice::get_singleton()->draw_list_bind_uniform_set(draw_list, uniform_set_cache->get_cache(shader, 0, u_source_rd_texture), 0);

	RenderingDevice::get_singleton()->draw_list_set_push_constant(draw_list, &blur_raster.push_constant, sizeof(BlurRasterPushConstant));

	RenderingDevice::get_singleton()->draw_list_draw(draw_list, false, 1u, 3u);
	RenderingDevice::get_singleton()->draw_list_end();
}

void CopyEffects::gaussian_glow_upsample_raster(RID in_source_rd_texture, RID in_dest_texture, RID in_blend_texture, float in_luminance_multiplier, const Size2i &in_source_size, const Size2i &in_dest_size, float in_level, float in_base_strength, bool in_use_debanding) {
	RETURN_IF_MSG(!raster_effects.has_flag(RASTER_EFFECT_GAUSSIAN_BLUR), "Can't use the raster version of the gaussian glow.");

	UniformSetCacheRD *uniform_set_cache = UniformSetCacheRD::get_singleton();
	RETURN_IF_NULL(uniform_set_cache);
	MaterialStorage *material_storage = MaterialStorage::get_singleton();
	RETURN_IF_NULL(material_storage);

	RID dest_framebuffer = FramebufferCacheRD::get_singleton()->get_cache(in_dest_texture);

	memset(&blur_raster.push_constant, 0, sizeof(BlurRasterPushConstant));

	BlurRasterMode blur_mode = BLUR_MODE_GAUSSIAN_GLOW_UPSAMPLE;

	blur_raster.push_constant.source_pixel_size[0] = 1.0 / float(in_source_size.x);
	blur_raster.push_constant.source_pixel_size[1] = 1.0 / float(in_source_size.y);
	blur_raster.push_constant.dest_pixel_size[0] = 1.0 / float(in_dest_size.x);
	blur_raster.push_constant.dest_pixel_size[1] = 1.0 / float(in_dest_size.y);
	blur_raster.push_constant.luminance_multiplier = in_luminance_multiplier;
	blur_raster.push_constant.level = in_level * 0.5;
	blur_raster.push_constant.glow_strength = in_base_strength;

	uint32_t spec_constant = in_use_debanding ? 1 : 0;
	spec_constant |= in_level > 0.01 ? 2 : 0;

	// setup our uniforms
	RID default_sampler = material_storage->sampler_rd_get_default(RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_LINEAR, RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED);
	RenderingDevice::Uniform u_source_rd_texture(RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 0, Vector<RID>({ default_sampler, in_source_rd_texture }));
	RenderingDevice::Uniform u_blend_rd_texture(RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 0, Vector<RID>({ default_sampler, in_blend_texture }));

	RID shader = blur_raster.shader.version_get_shader(blur_raster.shader_version, blur_mode);
	RETURN_IF(shader.is_null());

	RenderingDevice::DrawListID draw_list = RenderingDevice::get_singleton()->draw_list_begin(dest_framebuffer);
	RenderingDevice::get_singleton()->draw_list_bind_render_pipeline(draw_list, blur_raster.pipelines[blur_mode].get_render_pipeline(RenderingDevice::INVALID_ID, RenderingDevice::get_singleton()->framebuffer_get_format(dest_framebuffer), false, 0, spec_constant));
	RenderingDevice::get_singleton()->draw_list_bind_uniform_set(draw_list, uniform_set_cache->get_cache(shader, 0, u_source_rd_texture), 0);
	RenderingDevice::get_singleton()->draw_list_bind_uniform_set(draw_list, uniform_set_cache->get_cache(shader, 1, u_blend_rd_texture), 1);

	RenderingDevice::get_singleton()->draw_list_set_push_constant(draw_list, &blur_raster.push_constant, sizeof(BlurRasterPushConstant));

	RenderingDevice::get_singleton()->draw_list_draw(draw_list, false, 1u, 3u);
	RenderingDevice::get_singleton()->draw_list_end();
}

void CopyEffects::make_mipmap(RID in_source_rd_texture, RID in_dest_texture, const Size2i &in_size_arg) {
	RETURN_IF_MSG(raster_effects.has_flag(RASTER_EFFECT_COPY), "Can't use the compute version of the make_mipmap shader.");

	UniformSetCacheRD *uniform_set_cache = UniformSetCacheRD::get_singleton();
	RETURN_IF_NULL(uniform_set_cache);
	MaterialStorage *material_storage = MaterialStorage::get_singleton();
	RETURN_IF_NULL(material_storage);

	memset(&copy.push_constant, 0, sizeof(CopyPushConstant));

	copy.push_constant.section[0] = 0;
	copy.push_constant.section[1] = 0;
	copy.push_constant.section[2] = in_size_arg.width;
	copy.push_constant.section[3] = in_size_arg.height;

	// setup our uniforms
	RID default_sampler = material_storage->sampler_rd_get_default(RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_LINEAR, RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED);

	RenderingDevice::Uniform u_source_rd_texture(RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 0, Vector<RID>({ default_sampler, in_source_rd_texture }));
	RenderingDevice::Uniform u_dest_texture(RenderingDevice::UNIFORM_TYPE_IMAGE, 0, in_dest_texture);

	CopyMode mode = COPY_MODE_MIPMAP;
	RID shader = copy.shader.version_get_shader(copy.shader_version, mode);
	RETURN_IF(shader.is_null());

	RenderingDevice::ComputeListID compute_list = RenderingDevice::get_singleton()->compute_list_begin();
	RenderingDevice::get_singleton()->compute_list_bind_compute_pipeline(compute_list, copy.pipelines[mode].get_rid());
	RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(shader, 0, u_source_rd_texture), 0);
	RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(shader, 3, u_dest_texture), 3);
	RenderingDevice::get_singleton()->compute_list_set_push_constant(compute_list, &copy.push_constant, sizeof(CopyPushConstant));
	RenderingDevice::get_singleton()->compute_list_dispatch_threads(compute_list, in_size_arg.width, in_size_arg.height, 1);
	RenderingDevice::get_singleton()->compute_list_end();
}

void CopyEffects::make_mipmap_raster(RID in_source_rd_texture, RID in_dest_texture, const Size2i &in_size_arg) {
	RETURN_IF_MSG(!raster_effects.has_flag(RASTER_EFFECT_COPY), "Can't use the raster version of mipmap.");

	RID dest_framebuffer = FramebufferCacheRD::get_singleton()->get_cache(in_dest_texture);

	UniformSetCacheRD *uniform_set_cache = UniformSetCacheRD::get_singleton();
	RETURN_IF_NULL(uniform_set_cache);
	MaterialStorage *material_storage = MaterialStorage::get_singleton();
	RETURN_IF_NULL(material_storage);

	memset(&blur_raster.push_constant, 0, sizeof(BlurRasterPushConstant));

	BlurRasterMode mode = BLUR_MIPMAP;

	blur_raster.push_constant.dest_pixel_size[0] = 1.0 / float(in_size_arg.x);
	blur_raster.push_constant.dest_pixel_size[1] = 1.0 / float(in_size_arg.y);

	// setup our uniforms
	RID default_sampler = material_storage->sampler_rd_get_default(RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_LINEAR, RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED);

	RenderingDevice::Uniform u_source_rd_texture(RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 0, Vector<RID>({ default_sampler, in_source_rd_texture }));

	RID shader = blur_raster.shader.version_get_shader(blur_raster.shader_version, mode);
	RETURN_IF(shader.is_null());

	RenderingDevice::DrawListID draw_list = RenderingDevice::get_singleton()->draw_list_begin(dest_framebuffer);
	RenderingDevice::get_singleton()->draw_list_bind_render_pipeline(draw_list, blur_raster.pipelines[mode].get_render_pipeline(RenderingDevice::INVALID_ID, RenderingDevice::get_singleton()->framebuffer_get_format(dest_framebuffer)));
	RenderingDevice::get_singleton()->draw_list_bind_uniform_set(draw_list, uniform_set_cache->get_cache(shader, 0, u_source_rd_texture), 0);
	RenderingDevice::get_singleton()->draw_list_set_push_constant(draw_list, &blur_raster.push_constant, sizeof(BlurRasterPushConstant));

	RenderingDevice::get_singleton()->draw_list_draw(draw_list, false, 1u, 3u);
	RenderingDevice::get_singleton()->draw_list_end();
}

void CopyEffects::set_color(RID in_dest_texture, const Color &in_color, const Rect2i &in_region_arg, bool in_8bit_dst) {
	RETURN_IF_MSG(raster_effects.has_flag(RASTER_EFFECT_COPY), "Can't use the compute version of the set_color shader.");

	UniformSetCacheRD *uniform_set_cache = UniformSetCacheRD::get_singleton();
	RETURN_IF_NULL(uniform_set_cache);

	memset(&copy.push_constant, 0, sizeof(CopyPushConstant));

	copy.push_constant.section[0] = 0;
	copy.push_constant.section[1] = 0;
	copy.push_constant.section[2] = in_region_arg.size.width;
	copy.push_constant.section[3] = in_region_arg.size.height;
	copy.push_constant.target[0] = in_region_arg.position.x;
	copy.push_constant.target[1] = in_region_arg.position.y;
	copy.push_constant.set_color[0] = in_color.r;
	copy.push_constant.set_color[1] = in_color.g;
	copy.push_constant.set_color[2] = in_color.b;
	copy.push_constant.set_color[3] = in_color.a;

	// setup our uniforms
	RenderingDevice::Uniform u_dest_texture(RenderingDevice::UNIFORM_TYPE_IMAGE, 0, in_dest_texture);

	CopyMode mode = in_8bit_dst ? COPY_MODE_SET_COLOR_8BIT : COPY_MODE_SET_COLOR;
	RID shader = copy.shader.version_get_shader(copy.shader_version, mode);
	RETURN_IF(shader.is_null());

	RenderingDevice::ComputeListID compute_list = RenderingDevice::get_singleton()->compute_list_begin();
	RenderingDevice::get_singleton()->compute_list_bind_compute_pipeline(compute_list, copy.pipelines[mode].get_rid());
	RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(shader, 3, u_dest_texture), 3);
	RenderingDevice::get_singleton()->compute_list_set_push_constant(compute_list, &copy.push_constant, sizeof(CopyPushConstant));
	RenderingDevice::get_singleton()->compute_list_dispatch_threads(compute_list, in_region_arg.size.width, in_region_arg.size.height, 1);
	RenderingDevice::get_singleton()->compute_list_end();
}

void CopyEffects::set_color_raster(RID in_dest_texture, const Color &in_color, const Rect2i &in_region_arg) {
	RETURN_IF_MSG(!raster_effects.has_flag(RASTER_EFFECT_COPY), "Can't use the raster version of the set_color shader.");

	UniformSetCacheRD *uniform_set_cache = UniformSetCacheRD::get_singleton();
	RETURN_IF_NULL(uniform_set_cache);
	MaterialStorage *material_storage = MaterialStorage::get_singleton();
	RETURN_IF_NULL(material_storage);

	memset(&copy_to_fb.push_constant, 0, sizeof(CopyToFbPushConstant));

	copy_to_fb.push_constant.set_color[0] = in_color.r;
	copy_to_fb.push_constant.set_color[1] = in_color.g;
	copy_to_fb.push_constant.set_color[2] = in_color.b;
	copy_to_fb.push_constant.set_color[3] = in_color.a;

	RID dest_framebuffer = FramebufferCacheRD::get_singleton()->get_cache(in_dest_texture);

	CopyToFBMode mode = COPY_TO_FB_SET_COLOR;

	RID shader = copy_to_fb.shader.version_get_shader(copy_to_fb.shader_version, mode);
	RETURN_IF(shader.is_null());

	RenderingDevice::DrawListID draw_list = RenderingDevice::get_singleton()->draw_list_begin(dest_framebuffer, RenderingDevice::DRAW_DEFAULT_ALL, Vector<Color>(), 1.0f, 0, in_region_arg);
	RenderingDevice::get_singleton()->draw_list_bind_render_pipeline(draw_list, copy_to_fb.pipelines[mode].get_render_pipeline(RenderingDevice::INVALID_ID, RenderingDevice::get_singleton()->framebuffer_get_format(dest_framebuffer)));
	RenderingDevice::get_singleton()->draw_list_bind_index_array(draw_list, material_storage->get_quad_index_array());
	RenderingDevice::get_singleton()->draw_list_set_push_constant(draw_list, &copy_to_fb.push_constant, sizeof(CopyToFbPushConstant));
	RenderingDevice::get_singleton()->draw_list_draw(draw_list, true);
	RenderingDevice::get_singleton()->draw_list_end();
}

void CopyEffects::copy_cubemap_to_dp(RID in_source_rd_texture, RID in_dst_framebuffer, const Rect2 &in_rect_arg, const Vector2 &in_dst_size, float in_z_near, float in_z_far, bool in_dp_flip) {
	UniformSetCacheRD *uniform_set_cache = UniformSetCacheRD::get_singleton();
	RETURN_IF_NULL(uniform_set_cache);
	MaterialStorage *material_storage = MaterialStorage::get_singleton();
	RETURN_IF_NULL(material_storage);

	Rect2i screen_rect;
	float atlas_width = in_dst_size.width / in_rect_arg.size.width;
	float atlas_height = in_dst_size.height / in_rect_arg.size.height;
	screen_rect.position.x = (int32_t)(Math::round(in_rect_arg.position.x * atlas_width));
	screen_rect.position.y = (int32_t)(Math::round(in_rect_arg.position.y * atlas_height));
	screen_rect.size.width = (int32_t)(Math::round(in_dst_size.width));
	screen_rect.size.height = (int32_t)(Math::round(in_dst_size.height));

	CopyToDPPushConstant push_constant;
	push_constant.z_far = in_z_far;
	push_constant.z_near = in_z_near;
	push_constant.texel_size[0] = 1.0f / in_dst_size.width;
	push_constant.texel_size[1] = 1.0f / in_dst_size.height;
	push_constant.texel_size[0] *= in_dp_flip ? -1.0f : 1.0f; // Encode dp flip as x size sign

	// setup our uniforms
	RID default_sampler = material_storage->sampler_rd_get_default(RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_LINEAR, RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED);

	RenderingDevice::Uniform u_source_rd_texture(RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 0, Vector<RID>({ default_sampler, in_source_rd_texture }));

	RID shader = cube_to_dp.shader.version_get_shader(cube_to_dp.shader_version, 0);
	RETURN_IF(shader.is_null());

	RenderingDevice::DrawListID draw_list = RenderingDevice::get_singleton()->draw_list_begin(in_dst_framebuffer, RenderingDevice::DRAW_DEFAULT_ALL, Vector<Color>(), 1.0f, 0, screen_rect);
	RenderingDevice::get_singleton()->draw_list_bind_render_pipeline(draw_list, cube_to_dp.pipeline.get_render_pipeline(RenderingDevice::INVALID_ID, RenderingDevice::get_singleton()->framebuffer_get_format(in_dst_framebuffer)));
	RenderingDevice::get_singleton()->draw_list_bind_uniform_set(draw_list, uniform_set_cache->get_cache(shader, 0, u_source_rd_texture), 0);
	RenderingDevice::get_singleton()->draw_list_bind_index_array(draw_list, material_storage->get_quad_index_array());

	RenderingDevice::get_singleton()->draw_list_set_push_constant(draw_list, &push_constant, sizeof(CopyToDPPushConstant));
	RenderingDevice::get_singleton()->draw_list_draw(draw_list, true);
	RenderingDevice::get_singleton()->draw_list_end();
}

void CopyEffects::copy_cubemap_to_octmap(RID in_source_rd_texture, RID in_dst_framebuffer, float in_border_size) {
	UniformSetCacheRD *uniform_set_cache = UniformSetCacheRD::get_singleton();
	RETURN_IF_NULL(uniform_set_cache);
	MaterialStorage *material_storage = MaterialStorage::get_singleton();
	RETURN_IF_NULL(material_storage);
	RID shader = cube_to_octmap.shader.version_get_shader(cube_to_octmap.shader_version, 0);
	RETURN_IF(shader.is_null());

	cube_to_octmap.push_constant.border_size = 1.0f - in_border_size * 2.0f;

	RID default_sampler = material_storage->sampler_rd_get_default(RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_LINEAR, RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED);
	RenderingDevice::Uniform u_source_rd_texture(RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 0, Vector<RID>({ default_sampler, in_source_rd_texture }));

	RenderingDevice::DrawListID draw_list = RenderingDevice::get_singleton()->draw_list_begin(in_dst_framebuffer);
	RenderingDevice::get_singleton()->draw_list_bind_render_pipeline(draw_list, cube_to_octmap.pipeline.get_render_pipeline(RenderingDevice::INVALID_ID, RenderingDevice::get_singleton()->framebuffer_get_format(in_dst_framebuffer)));
	RenderingDevice::get_singleton()->draw_list_bind_uniform_set(draw_list, uniform_set_cache->get_cache(shader, 0, u_source_rd_texture), 0);
	RenderingDevice::get_singleton()->draw_list_bind_index_array(draw_list, material_storage->get_quad_index_array());
	RenderingDevice::get_singleton()->draw_list_set_push_constant(draw_list, &cube_to_octmap.push_constant, sizeof(CopyToOctmapPushConstant));
	RenderingDevice::get_singleton()->draw_list_draw(draw_list, true);
	RenderingDevice::get_singleton()->draw_list_end();
}

void CopyEffects::octmap_downsample(RID in_source_octmap, RID in_dest_octmap, const Size2i &in_size_arg, float in_border_size) {
	RETURN_IF_MSG(raster_effects.has_flag(RASTER_EFFECT_OCTMAP), "Can't use compute based octmap downsample.");

	UniformSetCacheRD *uniform_set_cache = UniformSetCacheRD::get_singleton();
	RETURN_IF_NULL(uniform_set_cache);
	MaterialStorage *material_storage = MaterialStorage::get_singleton();
	RETURN_IF_NULL(material_storage);

	octmap_downsampler.push_constant.size = in_size_arg.x;
	octmap_downsampler.push_constant.border_size = 1.0f - in_border_size * 2.0f;

	// setup our uniforms
	RID default_sampler = material_storage->sampler_rd_get_default(RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_LINEAR, RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED);

	RenderingDevice::Uniform u_source_octmap(RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 0, Vector<RID>({ default_sampler, in_source_octmap }));
	RenderingDevice::Uniform u_dest_octmap(RenderingDevice::UNIFORM_TYPE_IMAGE, 0, Vector<RID>({ in_dest_octmap }));

	int mode = 0;

	RenderingDevice::TextureFormat texture_format = RenderingDevice::get_singleton()->texture_get_format(in_dest_octmap);
	switch (texture_format.format) {
		case RenderingDevice::DATA_FORMAT_A2B10G10R10_UNORM_PACK32: {
			mode |= DOWNSAMPLER_MODE_FLAG_RGB10_A2;
		} break;
		case RenderingDevice::DATA_FORMAT_R16G16B16A16_SFLOAT: {
			// Absence of the flag indicates RGBA16F.
		} break;
		default: {
			RETURN_AFTER_ERROR_MSG("Unrecognized octmap format.");
		}
	}

	RID shader = octmap_downsampler.compute_shader.version_get_shader(octmap_downsampler.shader_version, mode);
	RETURN_IF(shader.is_null());

	RenderingDevice::ComputeListID compute_list = RenderingDevice::get_singleton()->compute_list_begin();
	RenderingDevice::get_singleton()->compute_list_bind_compute_pipeline(compute_list, octmap_downsampler.compute_pipelines[mode].get_rid());
	RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(shader, 0, u_source_octmap), 0);
	RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(shader, 1, u_dest_octmap), 1);

	int x_groups = Math::division_round_up(in_size_arg.x, 8);
	int y_groups = Math::division_round_up(in_size_arg.y, 8);

	RenderingDevice::get_singleton()->compute_list_set_push_constant(compute_list, &octmap_downsampler.push_constant, sizeof(OctmapDownsamplerPushConstant));

	RenderingDevice::get_singleton()->compute_list_dispatch(compute_list, x_groups, y_groups, 1);

	RenderingDevice::get_singleton()->compute_list_end();
}

void CopyEffects::octmap_downsample_raster(RID in_source_octmap, RID in_dest_framebuffer, const Size2i &in_size_arg, float in_border_size) {
	RETURN_IF_MSG(!raster_effects.has_flag(RASTER_EFFECT_OCTMAP), "Can't use raster based octmap downsample.");

	UniformSetCacheRD *uniform_set_cache = UniformSetCacheRD::get_singleton();
	RETURN_IF_NULL(uniform_set_cache);
	MaterialStorage *material_storage = MaterialStorage::get_singleton();
	RETURN_IF_NULL(material_storage);

	octmap_downsampler.push_constant.size = in_size_arg.x;
	octmap_downsampler.push_constant.border_size = 1.0f - in_border_size * 2.0f;

	// setup our uniforms
	RID default_sampler = material_storage->sampler_rd_get_default(RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_LINEAR, RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED);

	RenderingDevice::Uniform u_source_cubemap(RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 0, Vector<RID>({ default_sampler, in_source_octmap }));

	RID shader = octmap_downsampler.raster_shader.version_get_shader(octmap_downsampler.shader_version, 0);
	RETURN_IF(shader.is_null());

	RenderingDevice::DrawListID draw_list = RenderingDevice::get_singleton()->draw_list_begin(in_dest_framebuffer, RenderingDevice::DRAW_IGNORE_COLOR_ALL);
	RenderingDevice::get_singleton()->draw_list_bind_render_pipeline(draw_list, octmap_downsampler.raster_pipeline.get_render_pipeline(RenderingDevice::INVALID_ID, RenderingDevice::get_singleton()->framebuffer_get_format(in_dest_framebuffer)));
	RenderingDevice::get_singleton()->draw_list_bind_uniform_set(draw_list, uniform_set_cache->get_cache(shader, 0, u_source_cubemap), 0);

	RenderingDevice::get_singleton()->draw_list_set_push_constant(draw_list, &octmap_downsampler.push_constant, sizeof(OctmapDownsamplerPushConstant));

	RenderingDevice::get_singleton()->draw_list_draw(draw_list, false, 1u, 3u);
	RenderingDevice::get_singleton()->draw_list_end();
}

static constexpr int _compute_dispatch_size(bool in_use_array) {
	constexpr int SIZE = 320;
	constexpr int GROUP = 64;
	constexpr int LEVELS = 6; // One less than Sky::REAL_TIME_ROUGHNESS_LAYERS.
	int size = 0;
	if (in_use_array) {
		size = SIZE * SIZE * LEVELS;
	} else {
		int dim = SIZE;
		for (int i = 0; i < LEVELS && dim >= 2; i++) {
			size += dim * dim;
			dim >>= 1;
		}
	}

	return (size + GROUP - 1) / GROUP;
}

void CopyEffects::octmap_filter(RID in_source_octmap, const Vector<RID> &in_dest_octmap, bool in_use_array, float in_border_size) {
	RETURN_IF_MSG(raster_effects.has_flag(RASTER_EFFECT_OCTMAP), "Can't use compute based octmap filter.");
	RETURN_IF(in_dest_octmap.is_empty());

	UniformSetCacheRD *uniform_set_cache = UniformSetCacheRD::get_singleton();
	RETURN_IF_NULL(uniform_set_cache);
	MaterialStorage *material_storage = MaterialStorage::get_singleton();
	RETURN_IF_NULL(material_storage);

	OctmapFilterPushConstant push_constant;
	push_constant.border_size[0] = in_border_size;
	push_constant.border_size[1] = 1.0f - in_border_size * 2.0f;

	thread_local LocalVector<RenderingDevice::Uniform> uniforms;
	uniforms.clear();

	for (int i = 0; i < in_dest_octmap.size(); i++) {
		RenderingDevice::Uniform u;
		u.uniform_type = RenderingDevice::UNIFORM_TYPE_IMAGE;
		u.binding = i;
		u.append_id(in_dest_octmap[i]);
		uniforms.push_back(u);
	}

	// setup our uniforms
	RID default_mipmap_sampler = material_storage->sampler_rd_get_default(RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_LINEAR_WITH_MIPMAPS, RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED);

	RenderingDevice::Uniform u_source_octmap(RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 0, Vector<RID>({ default_mipmap_sampler, in_source_octmap }));

	int mode = 0;
	if (in_use_array) {
		mode |= FILTER_MODE_FLAG_ARRAY;
	}
	if (filter.use_high_quality) {
		mode |= FILTER_MODE_FLAG_HIGH_QUALITY;
	}

	RenderingDevice::TextureFormat texture_format = RenderingDevice::get_singleton()->texture_get_format(in_dest_octmap[0]);
	switch (texture_format.format) {
		case RenderingDevice::DATA_FORMAT_A2B10G10R10_UNORM_PACK32: {
			mode |= FILTER_MODE_FLAG_RGB10_A2;
		} break;
		case RenderingDevice::DATA_FORMAT_R16G16B16A16_SFLOAT: {
			// Absence of the flag indicates RGBA16F.
		} break;
		default: {
			RETURN_AFTER_ERROR_MSG("Unrecognized octmap format.");
		}
	}

	RID shader = filter.compute_shader.version_get_shader(filter.shader_version, mode);
	RETURN_IF(shader.is_null());

	RenderingDevice::ComputeListID compute_list = RenderingDevice::get_singleton()->compute_list_begin();
	RenderingDevice::get_singleton()->compute_list_bind_compute_pipeline(compute_list, filter.compute_pipelines[mode].get_rid());
	RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(shader, 0, u_source_octmap), 0);
	RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, filter.uniform_set, 1);
	RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache_vec(shader, 2, uniforms), 2);

	RenderingDevice::get_singleton()->compute_list_set_push_constant(compute_list, &push_constant, sizeof(OctmapFilterPushConstant));

	RenderingDevice::get_singleton()->compute_list_dispatch(compute_list, _compute_dispatch_size(in_use_array), 1, 1);

	RenderingDevice::get_singleton()->compute_list_end();
}

void CopyEffects::octmap_filter_raster(RID in_source_octmap, RID in_dest_framebuffer, uint32_t in_mip_level, float in_border_size) {
	RETURN_IF_MSG(!raster_effects.has_flag(RASTER_EFFECT_OCTMAP), "Can't use raster based octmap filter.");

	UniformSetCacheRD *uniform_set_cache = UniformSetCacheRD::get_singleton();
	RETURN_IF_NULL(uniform_set_cache);
	MaterialStorage *material_storage = MaterialStorage::get_singleton();
	RETURN_IF_NULL(material_storage);

	OctmapFilterRasterPushConstant push_constant;
	push_constant.border_size[0] = in_border_size;
	push_constant.border_size[1] = 1.0f - in_border_size * 2.0f;
	push_constant.mip_level = in_mip_level;

	// setup our uniforms
	RID default_mipmap_sampler = material_storage->sampler_rd_get_default(RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_LINEAR_WITH_MIPMAPS, RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED);

	RenderingDevice::Uniform u_source_octmap(RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 0, Vector<RID>({ default_mipmap_sampler, in_source_octmap }));

	int mode = 0;
	if (filter.use_high_quality) {
		mode |= FILTER_MODE_FLAG_HIGH_QUALITY;
	}

	RID shader = filter.raster_shader.version_get_shader(filter.shader_version, mode);
	RETURN_IF(shader.is_null());

	RenderingDevice::DrawListID draw_list = RenderingDevice::get_singleton()->draw_list_begin(in_dest_framebuffer, RenderingDevice::DRAW_IGNORE_COLOR_ALL);
	RenderingDevice::get_singleton()->draw_list_bind_render_pipeline(draw_list, filter.raster_pipelines[mode].get_render_pipeline(RenderingDevice::INVALID_ID, RenderingDevice::get_singleton()->framebuffer_get_format(in_dest_framebuffer)));
	RenderingDevice::get_singleton()->draw_list_bind_uniform_set(draw_list, uniform_set_cache->get_cache(shader, 0, u_source_octmap), 0);
	RenderingDevice::get_singleton()->draw_list_bind_uniform_set(draw_list, filter.uniform_set, 1);

	RenderingDevice::get_singleton()->draw_list_set_push_constant(draw_list, &push_constant, sizeof(OctmapFilterRasterPushConstant));

	RenderingDevice::get_singleton()->draw_list_draw(draw_list, false, 1u, 3u);
	RenderingDevice::get_singleton()->draw_list_end();
}

void CopyEffects::octmap_roughness(RID in_source_rd_texture, RID in_dest_texture, uint32_t in_sample_count, float in_roughness, uint32_t in_source_size, uint32_t in_dest_size, float in_border_size) {
	RETURN_IF_MSG(raster_effects.has_flag(RASTER_EFFECT_OCTMAP), "Can't use compute based octmap roughness.");

	UniformSetCacheRD *uniform_set_cache = UniformSetCacheRD::get_singleton();
	RETURN_IF_NULL(uniform_set_cache);
	MaterialStorage *material_storage = MaterialStorage::get_singleton();
	RETURN_IF_NULL(material_storage);

	memset(&roughness.push_constant, 0, sizeof(OctmapRoughnessPushConstant));

	// Remap to perceptual-roughness^2 to create more detail in lower mips and match the mapping of octmap_filter.
	roughness.push_constant.roughness = in_roughness * in_roughness;
	roughness.push_constant.sample_count = MIN(in_sample_count, 64u);
	roughness.push_constant.source_size = in_source_size;
	roughness.push_constant.dest_size = in_dest_size;
	roughness.push_constant.use_direct_write = in_roughness == 0.0;
	roughness.push_constant.border_size[0] = in_border_size;
	roughness.push_constant.border_size[1] = 1.0f - in_border_size * 2.0;

	// setup our uniforms
	RID default_mipmap_sampler = material_storage->sampler_rd_get_default(RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_LINEAR_WITH_MIPMAPS, RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED);

	RenderingDevice::Uniform u_source_rd_texture(RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 0, Vector<RID>({ default_mipmap_sampler, in_source_rd_texture }));
	RenderingDevice::Uniform u_dest_texture(RenderingDevice::UNIFORM_TYPE_IMAGE, 0, Vector<RID>({ in_dest_texture }));

	OctmapRoughnessMode mode;
	RenderingDevice::TextureFormat texture_format = RenderingDevice::get_singleton()->texture_get_format(in_dest_texture);
	switch (texture_format.format) {
		case RenderingDevice::DATA_FORMAT_A2B10G10R10_UNORM_PACK32: {
			mode = ROUGHNESS_MODE_RGB10_A2;
		} break;
		case RenderingDevice::DATA_FORMAT_R16G16B16A16_SFLOAT: {
			mode = ROUGHNESS_MODE_RGBA16F;
		} break;
		default: {
			RETURN_AFTER_ERROR_MSG("Unrecognized octmap format.");
		}
	}

	RID shader = roughness.compute_shader.version_get_shader(roughness.shader_version, mode);
	RETURN_IF(shader.is_null());

	RenderingDevice::ComputeListID compute_list = RenderingDevice::get_singleton()->compute_list_begin();
	RenderingDevice::get_singleton()->compute_list_bind_compute_pipeline(compute_list, roughness.compute_pipelines[mode].get_rid());

	RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(shader, 0, u_source_rd_texture), 0);
	RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(shader, 1, u_dest_texture), 1);

	RenderingDevice::get_singleton()->compute_list_set_push_constant(compute_list, &roughness.push_constant, sizeof(OctmapRoughnessPushConstant));

	int x_groups = (in_dest_size + 7) / 8;
	int y_groups = x_groups;

	RenderingDevice::get_singleton()->compute_list_dispatch(compute_list, x_groups, y_groups, 1);

	RenderingDevice::get_singleton()->compute_list_end();
}

void CopyEffects::octmap_roughness_raster(RID in_source_rd_texture, RID in_dest_framebuffer, uint32_t in_sample_count, float in_roughness, uint32_t in_source_size, uint32_t in_dest_size, float in_border_size) {
	RETURN_IF_MSG(!raster_effects.has_flag(RASTER_EFFECT_OCTMAP), "Can't use raster based octmap roughness.");

	UniformSetCacheRD *uniform_set_cache = UniformSetCacheRD::get_singleton();
	RETURN_IF_NULL(uniform_set_cache);
	MaterialStorage *material_storage = MaterialStorage::get_singleton();
	RETURN_IF_NULL(material_storage);

	memset(&roughness.push_constant, 0, sizeof(OctmapRoughnessPushConstant));

	roughness.push_constant.roughness = in_roughness * in_roughness; // Shader expects roughness, not perceptual roughness, so multiply before passing in.
	roughness.push_constant.sample_count = MAX(uint32_t(float(in_sample_count * 4u) * roughness.push_constant.roughness), 4u);
	roughness.push_constant.source_size = in_source_size;
	roughness.push_constant.dest_size = in_dest_size;
	roughness.push_constant.use_direct_write = in_roughness == 0.0;
	roughness.push_constant.border_size[0] = in_border_size;
	roughness.push_constant.border_size[1] = 1.0f - in_border_size * 2.0;

	// Setup our uniforms.
	RID default_sampler = material_storage->sampler_rd_get_default(RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_LINEAR_WITH_MIPMAPS, RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED);

	RenderingDevice::Uniform u_source_rd_texture(RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 0, Vector<RID>({ default_sampler, in_source_rd_texture }));

	RID shader = roughness.raster_shader.version_get_shader(roughness.shader_version, 0);
	RETURN_IF(shader.is_null());

	RenderingDevice::DrawListID draw_list = RenderingDevice::get_singleton()->draw_list_begin(in_dest_framebuffer, RenderingDevice::DRAW_IGNORE_COLOR_ALL);
	RenderingDevice::get_singleton()->draw_list_bind_render_pipeline(draw_list, roughness.raster_pipeline.get_render_pipeline(RenderingDevice::INVALID_ID, RenderingDevice::get_singleton()->framebuffer_get_format(in_dest_framebuffer)));
	RenderingDevice::get_singleton()->draw_list_bind_uniform_set(draw_list, uniform_set_cache->get_cache(shader, 0, u_source_rd_texture), 0);

	RenderingDevice::get_singleton()->draw_list_set_push_constant(draw_list, &roughness.push_constant, sizeof(OctmapRoughnessPushConstant));

	RenderingDevice::get_singleton()->draw_list_draw(draw_list, false, 1u, 3u);
	RenderingDevice::get_singleton()->draw_list_end();
}

void CopyEffects::merge_specular(RID in_dest_framebuffer, RID in_specular, RID in_base, RID in_reflection, uint32_t in_view_count) {
	UniformSetCacheRD *uniform_set_cache = UniformSetCacheRD::get_singleton();
	RETURN_IF_NULL(uniform_set_cache);
	MaterialStorage *material_storage = MaterialStorage::get_singleton();
	RETURN_IF_NULL(material_storage);

	RID default_sampler = material_storage->sampler_rd_get_default(RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_LINEAR, RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED);

	RenderingDevice::get_singleton()->draw_command_begin_label("Merge Specular");

	RenderingDevice::DrawListID draw_list = RenderingDevice::get_singleton()->draw_list_begin(in_dest_framebuffer);

	int mode;
	if (in_reflection.is_valid()) {
		if (in_base.is_valid()) {
			mode = SPECULAR_MERGE_SSR;
		} else {
			mode = SPECULAR_MERGE_ADDITIVE_SSR;
		}
	} else {
		if (in_base.is_valid()) {
			mode = SPECULAR_MERGE_ADD;
		} else {
			mode = SPECULAR_MERGE_ADDITIVE_ADD;
		}
	}

	if (in_view_count > 1) {
		mode += SPECULAR_MERGE_ADD_MULTIVIEW;
	}

	RID shader = specular_merge.shader.version_get_shader(specular_merge.shader_version, mode);
	RenderingDevice::get_singleton()->draw_list_bind_render_pipeline(draw_list, specular_merge.pipelines[mode].get_render_pipeline(RenderingDevice::INVALID_ID, RenderingDevice::get_singleton()->framebuffer_get_format(in_dest_framebuffer)));

	if (in_base.is_valid()) {
		RenderingDevice::Uniform u_base(RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 0, Vector<RID>({ default_sampler, in_base }));
		RenderingDevice::get_singleton()->draw_list_bind_uniform_set(draw_list, uniform_set_cache->get_cache(shader, 2, u_base), 2);
	}

	RenderingDevice::Uniform u_specular(RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 0, Vector<RID>({ default_sampler, in_specular }));
	RenderingDevice::get_singleton()->draw_list_bind_uniform_set(draw_list, uniform_set_cache->get_cache(shader, 0, u_specular), 0);

	if (in_reflection.is_valid()) {
		RenderingDevice::Uniform u_reflection(RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 0, Vector<RID>({ default_sampler, in_reflection }));
		RenderingDevice::get_singleton()->draw_list_bind_uniform_set(draw_list, uniform_set_cache->get_cache(shader, 1, u_reflection), 1);
	}

	RenderingDevice::get_singleton()->draw_list_draw(draw_list, false, 1u, 3u);
	RenderingDevice::get_singleton()->draw_list_end();

	RenderingDevice::get_singleton()->draw_command_end_label();
}
