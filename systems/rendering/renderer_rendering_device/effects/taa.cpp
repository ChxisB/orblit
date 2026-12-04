/**************************************************************************/
/*  taa.cpp                                                               */

#include "taa.h"

#include "systems/rendering/renderer_rendering_device/effects/copy_effects.h"
#include "systems/rendering/renderer_rendering_device/storage_rendering_device/material_storage.h"
#include "systems/rendering/renderer_rendering_device/uniform_set_cache_rendering_device.h"

using namespace RendererRD;

TAA::TAA() {
	Vector<String> taa_modes;
	taa_modes.push_back("\n#define MODE_TAA_RESOLVE");
	taa_shader.initialize(taa_modes);
	shader_version = taa_shader.version_create();
	pipeline = RenderingDevice::get_singleton()->compute_pipeline_create(taa_shader.version_get_shader(shader_version, 0));
}

TAA::~TAA() {
	taa_shader.version_free(shader_version);
}

void TAA::resolve(RID in_frame_arg, RID in_temp, RID in_depth, RID in_velocity, RID in_prev_velocity, RID in_history_arg, Size2 in_resolution, float in_z_near, float in_z_far) {
	UniformSetCacheRD *uniform_set_cache = UniformSetCacheRD::get_singleton();
	RETURN_IF_NULL(uniform_set_cache);
	MaterialStorage *material_storage = MaterialStorage::get_singleton();
	RETURN_IF_NULL(material_storage);

	RID shader = taa_shader.version_get_shader(shader_version, 0);
	RETURN_IF(shader.is_null());

	RID default_sampler = material_storage->sampler_rd_get_default(RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_LINEAR, RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED);

	float base_variance = 1.1f;
	float base_variance_min = 0.75f;
	float base_variance_max = 1.00f;
	float variance_scale = 1080.0f / in_resolution.height; // 1080p taken as baseline for calculation, as this is most commonly used resolution

	TAAResolvePushConstant push_constant;
	memset(&push_constant, 0, sizeof(TAAResolvePushConstant));
	push_constant.resolution_width = in_resolution.width;
	push_constant.resolution_height = in_resolution.height;
	push_constant.disocclusion_threshold = 2.5f; // If velocity changes by less than this amount of texels we can retain the accumulation buffer.
	push_constant.variance_dynamic = CLAMP(base_variance * variance_scale, base_variance_min, base_variance_max); // Variance dynamically scales based on resolution

	RenderingDevice::ComputeListID compute_list = RenderingDevice::get_singleton()->compute_list_begin();
	RenderingDevice::get_singleton()->compute_list_bind_compute_pipeline(compute_list, pipeline);

	RenderingDevice::Uniform u_frame_source(RenderingDevice::UNIFORM_TYPE_IMAGE, 0, { in_frame_arg });
	RenderingDevice::Uniform u_depth(RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 1, { default_sampler, in_depth });
	RenderingDevice::Uniform u_velocity(RenderingDevice::UNIFORM_TYPE_IMAGE, 2, { in_velocity });
	RenderingDevice::Uniform u_prev_velocity(RenderingDevice::UNIFORM_TYPE_IMAGE, 3, { in_prev_velocity });
	RenderingDevice::Uniform u_history(RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 4, { default_sampler, in_history_arg });
	RenderingDevice::Uniform u_frame_dest(RenderingDevice::UNIFORM_TYPE_IMAGE, 5, { in_temp });

	RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(shader, 0, u_frame_source, u_depth, u_velocity, u_prev_velocity, u_history, u_frame_dest), 0);
	RenderingDevice::get_singleton()->compute_list_set_push_constant(compute_list, &push_constant, sizeof(TAAResolvePushConstant));
	RenderingDevice::get_singleton()->compute_list_dispatch_threads(compute_list, in_resolution.width, in_resolution.height, 1);
	RenderingDevice::get_singleton()->compute_list_end();
}

void TAA::process(Ref<RenderSceneBuffersRD> in_render_buffers, RenderingDevice::DataFormat in_format_arg, float in_z_near, float in_z_far) {
	CopyEffects *copy_effects = CopyEffects::get_singleton();

	uint32_t view_count = in_render_buffers->get_view_count();
	Size2i internal_size = in_render_buffers->get_internal_size();
	Size2i target_size = in_render_buffers->get_target_size();

	bool just_allocated = false;
	if (!in_render_buffers->has_texture(CACHED_NAME("taa"), CACHED_NAME("history"))) {
		uint32_t usage_bits = RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_STORAGE_BIT;

		in_render_buffers->create_texture(CACHED_NAME("taa"), CACHED_NAME("history"), in_format_arg, usage_bits);
		in_render_buffers->create_texture(CACHED_NAME("taa"), CACHED_NAME("temp"), in_format_arg, usage_bits);

		in_render_buffers->create_texture(CACHED_NAME("taa"), CACHED_NAME("prev_velocity"), RenderingDevice::DATA_FORMAT_R16G16_SFLOAT, usage_bits);

		just_allocated = true;
	}

	RenderingDevice::get_singleton()->draw_command_begin_label("TAA");

	for (uint32_t v = 0; v < view_count; v++) {
		// Get our (cached) slices
		RID internal_texture = in_render_buffers->get_internal_texture(v);
		RID velocity_buffer = in_render_buffers->get_velocity_buffer(false, v);
		RID taa_history = in_render_buffers->get_texture_slice(CACHED_NAME("taa"), CACHED_NAME("history"), v, 0);
		RID taa_prev_velocity = in_render_buffers->get_texture_slice(CACHED_NAME("taa"), CACHED_NAME("prev_velocity"), v, 0);

		if (!just_allocated) {
			RID depth_texture = in_render_buffers->get_depth_texture(v);
			RID taa_temp = in_render_buffers->get_texture_slice(CACHED_NAME("taa"), CACHED_NAME("temp"), v, 0);
			resolve(internal_texture, taa_temp, depth_texture, velocity_buffer, taa_prev_velocity, taa_history, Size2(internal_size.x, internal_size.y), in_z_near, in_z_far);
			copy_effects->copy_to_rect(taa_temp, internal_texture, Rect2(0, 0, internal_size.x, internal_size.y));
		}

		copy_effects->copy_to_rect(internal_texture, taa_history, Rect2(0, 0, internal_size.x, internal_size.y));
		copy_effects->copy_to_rect(velocity_buffer, taa_prev_velocity, Rect2(0, 0, target_size.x, target_size.y));
	}

	RenderingDevice::get_singleton()->draw_command_end_label();
}
