/**************************************************************************/
/*  resolve.cpp                                                           */

#include "resolve.h"

#include "systems/rendering/renderer_rendering_device/storage_rendering_device/material_storage.h"
#include "systems/rendering/renderer_rendering_device/uniform_set_cache_rendering_device.h"

using namespace RendererRD;

Resolve::Resolve(bool in_prefer_raster_effects) {
	prefer_raster_effects = in_prefer_raster_effects;

	if (prefer_raster_effects) {
		Vector<String> resolve_modes;
		resolve_modes.push_back("");

		resolve_raster.shader.initialize(resolve_modes);
		resolve_raster.shader_version = resolve_raster.shader.version_create();
		resolve_raster.pipeline.setup(resolve_raster.shader.version_get_shader(resolve_raster.shader_version, 0), RenderingDevice::RENDER_PRIMITIVE_TRIANGLES, RenderingDevice::PipelineRasterizationState(), RenderingDevice::PipelineMultisampleState(), RenderingDevice::PipelineDepthStencilState(), RenderingDevice::PipelineColorBlendState::create_disabled(), 0);
	} else {
		Vector<String> resolve_modes;
		resolve_modes.push_back("\n#define MODE_RESOLVE_GI\n");
		resolve_modes.push_back("\n#define MODE_RESOLVE_GI\n#define VOXEL_GI_RESOLVE\n");
		resolve_modes.push_back("\n#define MODE_RESOLVE_DEPTH\n");

		resolve.shader.initialize(resolve_modes);

		resolve.shader_version = resolve.shader.version_create();

		for (int i = 0; i < RESOLVE_MODE_MAX; i++) {
			resolve.pipelines[i] = RenderingDevice::get_singleton()->compute_pipeline_create(resolve.shader.version_get_shader(resolve.shader_version, i));
		}
	}
}

Resolve::~Resolve() {
	if (prefer_raster_effects) {
		resolve_raster.shader.version_free(resolve_raster.shader_version);
	} else {
		resolve.shader.version_free(resolve.shader_version);
	}
}

void Resolve::resolve_gi(RID in_source_depth, RID in_source_normal_roughness, RID in_source_voxel_gi, RID in_dest_depth, RID in_dest_normal_roughness, RID in_dest_voxel_gi, Vector2i in_screen_size, int in_samples_arg) {
	RETURN_IF_MSG(prefer_raster_effects, "Can't use the compute shader resolve with the mobile renderer.");

	UniformSetCacheRD *uniform_set_cache = UniformSetCacheRD::get_singleton();
	RETURN_IF_NULL(uniform_set_cache);
	MaterialStorage *material_storage = MaterialStorage::get_singleton();
	RETURN_IF_NULL(material_storage);

	ResolvePushConstant push_constant;
	push_constant.screen_size[0] = in_screen_size.x;
	push_constant.screen_size[1] = in_screen_size.y;
	push_constant.samples = in_samples_arg;

	// setup our uniforms
	RID default_sampler = material_storage->sampler_rd_get_default(RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_LINEAR, RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED);

	RenderingDevice::Uniform u_source_depth(RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 0, Vector<RID>({ default_sampler, in_source_depth }));
	RenderingDevice::Uniform u_source_normal_roughness(RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 1, Vector<RID>({ default_sampler, in_source_normal_roughness }));
	RenderingDevice::Uniform u_dest_depth(RenderingDevice::UNIFORM_TYPE_IMAGE, 0, Vector<RID>({ in_dest_depth }));
	RenderingDevice::Uniform u_dest_normal_roughness(RenderingDevice::UNIFORM_TYPE_IMAGE, 1, Vector<RID>({ in_dest_normal_roughness }));

	ResolveMode mode = in_source_voxel_gi.is_valid() ? RESOLVE_MODE_GI_VOXEL_GI : RESOLVE_MODE_GI;
	RID shader = resolve.shader.version_get_shader(resolve.shader_version, mode);
	RETURN_IF(shader.is_null());

	RenderingDevice::ComputeListID compute_list = RenderingDevice::get_singleton()->compute_list_begin();
	RenderingDevice::get_singleton()->compute_list_bind_compute_pipeline(compute_list, resolve.pipelines[mode]);
	RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(shader, 0, u_source_depth, u_source_normal_roughness), 0);
	RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(shader, 1, u_dest_depth, u_dest_normal_roughness), 1);
	if (in_source_voxel_gi.is_valid()) {
		RenderingDevice::Uniform u_source_voxel_gi(RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 0, Vector<RID>({ default_sampler, in_source_voxel_gi }));
		RenderingDevice::Uniform u_dest_voxel_gi(RenderingDevice::UNIFORM_TYPE_IMAGE, 0, in_dest_voxel_gi);

		RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(shader, 2, u_source_voxel_gi), 2);
		RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(shader, 3, u_dest_voxel_gi), 3);
	}

	RenderingDevice::get_singleton()->compute_list_set_push_constant(compute_list, &push_constant, sizeof(ResolvePushConstant));

	RenderingDevice::get_singleton()->compute_list_dispatch_threads(compute_list, in_screen_size.x, in_screen_size.y, 1);

	RenderingDevice::get_singleton()->compute_list_end();
}

void Resolve::resolve_depth(RID in_source_depth, RID in_dest_depth, Vector2i in_screen_size, int in_samples_arg) {
	RETURN_IF_MSG(prefer_raster_effects, "Can't use the compute shader resolve with the mobile renderer.");

	UniformSetCacheRD *uniform_set_cache = UniformSetCacheRD::get_singleton();
	RETURN_IF_NULL(uniform_set_cache);
	MaterialStorage *material_storage = MaterialStorage::get_singleton();
	RETURN_IF_NULL(material_storage);

	ResolvePushConstant push_constant;
	push_constant.screen_size[0] = in_screen_size.x;
	push_constant.screen_size[1] = in_screen_size.y;
	push_constant.samples = in_samples_arg;

	// setup our uniforms
	RID default_sampler = material_storage->sampler_rd_get_default(RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_LINEAR, RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED);

	RenderingDevice::Uniform u_source_depth(RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 0, Vector<RID>({ default_sampler, in_source_depth }));
	RenderingDevice::Uniform u_dest_depth(RenderingDevice::UNIFORM_TYPE_IMAGE, 0, in_dest_depth);

	ResolveMode mode = RESOLVE_MODE_DEPTH;
	RID shader = resolve.shader.version_get_shader(resolve.shader_version, mode);
	RETURN_IF(shader.is_null());

	RenderingDevice::ComputeListID compute_list = RenderingDevice::get_singleton()->compute_list_begin();
	RenderingDevice::get_singleton()->compute_list_bind_compute_pipeline(compute_list, resolve.pipelines[mode]);
	RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(shader, 0, u_source_depth), 0);
	RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(shader, 1, u_dest_depth), 1);

	RenderingDevice::get_singleton()->compute_list_set_push_constant(compute_list, &push_constant, sizeof(ResolvePushConstant));

	RenderingDevice::get_singleton()->compute_list_dispatch_threads(compute_list, in_screen_size.x, in_screen_size.y, 1);

	RenderingDevice::get_singleton()->compute_list_end();
}

void Resolve::resolve_depth_raster(RID in_source_rd_texture, RID in_dest_framebuffer, int in_samples_arg) {
	RendererRD::MaterialStorage *material_storage = RendererRD::MaterialStorage::get_singleton();
	UniformSetCacheRD *uniform_set_cache = UniformSetCacheRD::get_singleton();

	memset(&resolve_raster.push_constant, 0, sizeof(ResolvePushConstant));
	resolve_raster.push_constant.samples = in_samples_arg;

	RID default_sampler = material_storage->sampler_rd_get_default(RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_NEAREST, RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED);

	RenderingDevice::Uniform u_source_rd_texture(RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 0, Vector<RID>({ default_sampler, in_source_rd_texture }));

	RID shader = resolve_raster.shader.version_get_shader(resolve_raster.shader_version, 0);
	RETURN_IF(shader.is_null());

	RenderingDevice::DrawListID draw_list = RenderingDevice::get_singleton()->draw_list_begin(in_dest_framebuffer);
	RenderingDevice::get_singleton()->draw_list_bind_render_pipeline(draw_list, resolve_raster.pipeline.get_render_pipeline(RenderingDevice::INVALID_ID, RenderingDevice::get_singleton()->framebuffer_get_format(in_dest_framebuffer)));
	RenderingDevice::get_singleton()->draw_list_bind_uniform_set(draw_list, uniform_set_cache->get_cache(shader, 0, u_source_rd_texture), 0);

	RenderingDevice::get_singleton()->draw_list_set_push_constant(draw_list, &resolve_raster.push_constant, sizeof(ResolvePushConstant));

	RenderingDevice::get_singleton()->draw_list_draw(draw_list, false, 1u, 3u);
	RenderingDevice::get_singleton()->draw_list_end();
}
