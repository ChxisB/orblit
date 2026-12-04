/**************************************************************************/
/*  fsr.cpp                                                               */

#include "fsr.h"

#include "systems/rendering/renderer_rendering_device/storage_rendering_device/material_storage.h"
#include "systems/rendering/renderer_rendering_device/uniform_set_cache_rendering_device.h"

using namespace RendererRD;

FSR::FSR() {
	Vector<String> fsr_upscale_modes;
	fsr_upscale_modes.push_back("\n#define MODE_FSR_UPSCALE_NORMAL\n");
	fsr_upscale_modes.push_back("\n#define MODE_FSR_UPSCALE_FALLBACK\n");
	fsr_shader.initialize(fsr_upscale_modes);

	FSRShaderVariant variant;
	if (RenderingDevice::get_singleton()->has_feature(RenderingDevice::SUPPORTS_HALF_FLOAT)) {
		variant = FSR_SHADER_VARIANT_NORMAL;
	} else {
		variant = FSR_SHADER_VARIANT_FALLBACK;
	}

	shader_version = fsr_shader.version_create();
	pipeline.create_compute_pipeline(fsr_shader.version_get_shader(shader_version, variant));
}

FSR::~FSR() {
	pipeline.free();
	fsr_shader.version_free(shader_version);
}

void FSR::process(Ref<RenderSceneBuffersRD> in_render_buffers, RID in_source_rd_texture, RID in_destination_texture) {
	UniformSetCacheRD *uniform_set_cache = UniformSetCacheRD::get_singleton();
	RETURN_IF_NULL(uniform_set_cache);
	MaterialStorage *material_storage = MaterialStorage::get_singleton();
	RETURN_IF_NULL(material_storage);

	Size2i internal_size = in_render_buffers->get_internal_size();
	Size2i target_size = in_render_buffers->get_target_size();
	float fsr_upscale_sharpness = in_render_buffers->get_fsr_sharpness();

	if (!in_render_buffers->has_texture(CACHED_NAME("FSR"), CACHED_NAME("upscale_texture"))) {
		RenderingDevice::DataFormat format = in_render_buffers->get_base_data_format();
		uint32_t usage_bits = RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_STORAGE_BIT | RenderingDevice::TEXTURE_USAGE_COLOR_ATTACHMENT_BIT;
		uint32_t layers = 1; // we only need one layer, in multiview we're processing one layer at a time.

		in_render_buffers->create_texture(CACHED_NAME("FSR"), CACHED_NAME("upscale_texture"), format, usage_bits, RenderingDevice::TEXTURE_SAMPLES_1, target_size, layers);
	}

	RID upscale_texture = in_render_buffers->get_texture(CACHED_NAME("FSR"), CACHED_NAME("upscale_texture"));

	FSRUpscalePushConstant push_constant;
	memset(&push_constant, 0, sizeof(FSRUpscalePushConstant));

	int dispatch_x = (target_size.x + 15) / 16;
	int dispatch_y = (target_size.y + 15) / 16;

	RenderingDevice::ComputeListID compute_list = RenderingDevice::get_singleton()->compute_list_begin();
	RenderingDevice::get_singleton()->compute_list_bind_compute_pipeline(compute_list, pipeline.get_rid());

	push_constant.resolution_width = internal_size.width;
	push_constant.resolution_height = internal_size.height;
	push_constant.upscaled_width = target_size.width;
	push_constant.upscaled_height = target_size.height;
	push_constant.sharpness = fsr_upscale_sharpness;

	RID shader = fsr_shader.version_get_shader(shader_version, 0);
	RETURN_IF(shader.is_null());

	RID default_sampler = material_storage->sampler_rd_get_default(RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_LINEAR, RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED);

	//FSR Easc
	RenderingDevice::Uniform u_source_rd_texture(RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 0, { default_sampler, in_source_rd_texture });
	RenderingDevice::Uniform u_upscale_texture(RenderingDevice::UNIFORM_TYPE_IMAGE, 0, { upscale_texture });

	push_constant.pass = FSR_UPSCALE_PASS_EASU;
	RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(shader, 0, u_source_rd_texture), 0);
	RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(shader, 1, u_upscale_texture), 1);

	RenderingDevice::get_singleton()->compute_list_set_push_constant(compute_list, &push_constant, sizeof(FSRUpscalePushConstant));

	RenderingDevice::get_singleton()->compute_list_dispatch(compute_list, dispatch_x, dispatch_y, 1);
	RenderingDevice::get_singleton()->compute_list_add_barrier(compute_list);

	//FSR Rcas
	RenderingDevice::Uniform u_upscale_texture_with_sampler(RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 0, { default_sampler, upscale_texture });
	RenderingDevice::Uniform u_destination_texture(RenderingDevice::UNIFORM_TYPE_IMAGE, 0, { in_destination_texture });

	push_constant.pass = FSR_UPSCALE_PASS_RCAS;
	RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(shader, 0, u_upscale_texture_with_sampler), 0);
	RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(shader, 1, u_destination_texture), 1);

	RenderingDevice::get_singleton()->compute_list_set_push_constant(compute_list, &push_constant, sizeof(FSRUpscalePushConstant));

	RenderingDevice::get_singleton()->compute_list_dispatch(compute_list, dispatch_x, dispatch_y, 1);

	RenderingDevice::get_singleton()->compute_list_end();
}
