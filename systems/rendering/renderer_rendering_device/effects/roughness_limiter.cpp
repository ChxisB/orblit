/**************************************************************************/
/*  roughness_limiter.cpp                                                 */

#include "roughness_limiter.h"

#include "systems/rendering/renderer_rendering_device/storage_rendering_device/material_storage.h"
#include "systems/rendering/renderer_rendering_device/uniform_set_cache_rendering_device.h"

using namespace RendererRD;

RoughnessLimiter::RoughnessLimiter() {
	// Initialize roughness limiter
	Vector<String> shader_modes;
	shader_modes.push_back("");

	shader.initialize(shader_modes);

	shader_version = shader.version_create();

	pipeline = RenderingDevice::get_singleton()->compute_pipeline_create(shader.version_get_shader(shader_version, 0));
}

RoughnessLimiter::~RoughnessLimiter() {
	shader.version_free(shader_version);
}

void RoughnessLimiter::roughness_limit(RID in_source_normal, RID in_roughness, const Size2i &in_size_arg, float in_curve) {
	UniformSetCacheRD *uniform_set_cache = UniformSetCacheRD::get_singleton();
	RETURN_IF_NULL(uniform_set_cache);
	MaterialStorage *material_storage = MaterialStorage::get_singleton();
	RETURN_IF_NULL(material_storage);

	push_constant.screen_size[0] = in_size_arg.x;
	push_constant.screen_size[1] = in_size_arg.y;
	push_constant.curve = in_curve;

	RID default_sampler = material_storage->sampler_rd_get_default(RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_LINEAR, RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED);
	RID rl_shader = shader.version_get_shader(shader_version, 0);

	RenderingDevice::Uniform u_source_normal(RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 0, Vector<RID>({ default_sampler, in_source_normal }));
	RenderingDevice::Uniform u_roughness(RenderingDevice::UNIFORM_TYPE_IMAGE, 0, Vector<RID>({ in_roughness }));

	RenderingDevice::ComputeListID compute_list = RenderingDevice::get_singleton()->compute_list_begin();
	RenderingDevice::get_singleton()->compute_list_bind_compute_pipeline(compute_list, pipeline);
	RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(rl_shader, 0, u_source_normal), 0);
	RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(rl_shader, 1, u_roughness), 1);

	RenderingDevice::get_singleton()->compute_list_set_push_constant(compute_list, &push_constant, sizeof(RoughnessLimiterPushConstant)); //not used but set anyway

	RenderingDevice::get_singleton()->compute_list_dispatch_threads(compute_list, in_size_arg.x, in_size_arg.y, 1);

	RenderingDevice::get_singleton()->compute_list_end();
}
