/**************************************************************************/
/*  smaa.cpp                                                              */

#include "smaa.h"

#include "core/config/project_settings.h"
#include "systems/rendering/renderer_rendering_device/effects/smaa_area_tex.gen.h"
#include "systems/rendering/renderer_rendering_device/effects/smaa_search_tex.gen.h"
#include "systems/rendering/renderer_rendering_device/framebuffer_cache_rendering_device.h"
#include "systems/rendering/renderer_rendering_device/storage_rendering_device/material_storage.h"
#include "systems/rendering/renderer_rendering_device/storage_rendering_device/render_scene_buffers_rendering_device.h"
#include "systems/rendering/renderer_rendering_device/uniform_set_cache_rendering_device.h"

using namespace RendererRD;

SMAA::SMAA() {
	{
		// Initialize edge detection.
		Vector<String> smaa_modes;
		smaa_modes.push_back("\n");
		smaa.edge_shader.initialize(smaa_modes);

		smaa.edge_shader_version = smaa.edge_shader.version_create();

		RenderingDevice::PipelineDepthStencilState stencil_state = RenderingDevice::PipelineDepthStencilState();
		stencil_state.enable_stencil = true;
		stencil_state.back_op.reference = 0xff;
		stencil_state.back_op.write_mask = 0xff;
		stencil_state.back_op.compare_mask = 0xff;
		stencil_state.back_op.pass = RenderingDevice::STENCIL_OP_REPLACE;
		stencil_state.front_op.reference = 0xff;
		stencil_state.front_op.write_mask = 0xff;
		stencil_state.front_op.compare_mask = 0xff;
		stencil_state.front_op.pass = RenderingDevice::STENCIL_OP_REPLACE;

		for (int i = SMAA_EDGE_DETECTION_COLOR; i <= SMAA_EDGE_DETECTION_COLOR; i++) {
			smaa.pipelines[i].setup(smaa.edge_shader.version_get_shader(smaa.edge_shader_version, i), RenderingDevice::RENDER_PRIMITIVE_TRIANGLES, RenderingDevice::PipelineRasterizationState(), RenderingDevice::PipelineMultisampleState(), stencil_state, RenderingDevice::PipelineColorBlendState::create_disabled(), 0);
		}

		edge_detection_threshold = GET_PROJECT_SETTING("rendering/anti_aliasing/quality/smaa_edge_detection_threshold");
	}

	{
		// Initialize weight calculation.
		Vector<String> smaa_modes;
		smaa_modes.push_back("\n");
		smaa.weight_shader.initialize(smaa_modes);

		smaa.weight_shader_version = smaa.weight_shader.version_create();

		RenderingDevice::PipelineDepthStencilState stencil_state;
		stencil_state.enable_stencil = true;
		stencil_state.back_op.reference = 0xff;
		stencil_state.back_op.compare_mask = 0xff;
		stencil_state.back_op.compare = RenderingDevice::COMPARE_OP_EQUAL;
		stencil_state.front_op.reference = 0xff;
		stencil_state.front_op.compare_mask = 0xff;
		stencil_state.front_op.compare = RenderingDevice::COMPARE_OP_EQUAL;

		for (int i = SMAA_WEIGHT_FULL; i <= SMAA_WEIGHT_FULL; i++) {
			smaa.pipelines[i].setup(smaa.weight_shader.version_get_shader(smaa.weight_shader_version, i - SMAA_WEIGHT_FULL), RenderingDevice::RENDER_PRIMITIVE_TRIANGLES, RenderingDevice::PipelineRasterizationState(), RenderingDevice::PipelineMultisampleState(), stencil_state, RenderingDevice::PipelineColorBlendState::create_disabled(), 0);
		}
	}

	{
		// Initialize color blending.
		Vector<String> smaa_modes;
		smaa_modes.push_back("\n");
		smaa.blend_shader.initialize(smaa_modes);

		smaa.blend_shader_version = smaa.blend_shader.version_create();

		for (int i = SMAA_BLENDING; i <= SMAA_BLENDING; i++) {
			smaa.pipelines[i].setup(smaa.blend_shader.version_get_shader(smaa.blend_shader_version, i - SMAA_BLENDING), RenderingDevice::RENDER_PRIMITIVE_TRIANGLES, RenderingDevice::PipelineRasterizationState(), RenderingDevice::PipelineMultisampleState(), RenderingDevice::PipelineDepthStencilState(), RenderingDevice::PipelineColorBlendState::create_disabled(), 0);
		}
	}

	{
		// Initialize SearchTex.
		RenderingDevice::TextureFormat tf;
		tf.format = RenderingDevice::DATA_FORMAT_R8_UNORM;
		tf.width = SEARCHTEX_WIDTH;
		tf.height = SEARCHTEX_HEIGHT;
		tf.usage_bits = RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT;

		smaa.search_tex = RenderingDevice::get_singleton()->texture_create(tf, RenderingDevice::TextureView(), Vector<Vector<unsigned char>>{ Image(search_tex_png).get_data() });
	}

	{
		// Initialize AreaTex.
		RenderingDevice::TextureFormat tf;
		tf.format = RenderingDevice::DATA_FORMAT_R8G8_UNORM;
		tf.width = AREATEX_WIDTH;
		tf.height = AREATEX_HEIGHT;
		tf.usage_bits = RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT;

		smaa.area_tex = RenderingDevice::get_singleton()->texture_create(tf, RenderingDevice::TextureView(), Vector<Vector<unsigned char>>{ Image(area_tex_png).get_data() });
	}

	{
		// Find smallest stencil texture format.
		if (RenderingDevice::get_singleton()->texture_is_format_supported_for_usage(RenderingDevice::DATA_FORMAT_D16_UNORM_S8_UINT, RenderingDevice::TEXTURE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT)) {
			smaa.stencil_format = RenderingDevice::DATA_FORMAT_D16_UNORM_S8_UINT;
		} else if (RenderingDevice::get_singleton()->texture_is_format_supported_for_usage(RenderingDevice::DATA_FORMAT_D24_UNORM_S8_UINT, RenderingDevice::TEXTURE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT)) {
			smaa.stencil_format = RenderingDevice::DATA_FORMAT_D24_UNORM_S8_UINT;
		} else {
			smaa.stencil_format = RenderingDevice::DATA_FORMAT_D32_SFLOAT_S8_UINT;
		}
	}
}

SMAA::~SMAA() {
	RenderingDevice::get_singleton()->free_rid(smaa.search_tex);
	RenderingDevice::get_singleton()->free_rid(smaa.area_tex);

	smaa.edge_shader.version_free(smaa.edge_shader_version);
	smaa.weight_shader.version_free(smaa.weight_shader_version);
	smaa.blend_shader.version_free(smaa.blend_shader_version);
}

void SMAA::allocate_render_targets(Ref<RenderSceneBuffersRD> in_render_buffers) {
	RenderingSystemEnums::ViewportScaling3DType scaling_type = RenderingSystemEnums::scaling_3d_mode_type(in_render_buffers->get_scaling_3d_mode());
	bool use_upscaled_texture = in_render_buffers->has_upscaled_texture() && scaling_type == RenderingSystemEnums::VIEWPORT_SCALING_3D_TYPE_TEMPORAL;
	Size2i full_size = use_upscaled_texture ? in_render_buffers->get_target_size() : in_render_buffers->get_internal_size();

	// As we're not clearing these, and render buffers will return the cached texture if it already exists,
	// we don't first check has_texture here.

	in_render_buffers->create_texture(RB_SCOPE_SMAA, RB_EDGES, RenderingDevice::DATA_FORMAT_R8G8_UNORM, RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_COLOR_ATTACHMENT_BIT, RenderingDevice::TEXTURE_SAMPLES_1, full_size, 1, 1, true, true);
	in_render_buffers->create_texture(RB_SCOPE_SMAA, RB_BLEND, RenderingDevice::DATA_FORMAT_R8G8B8A8_UNORM, RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_COLOR_ATTACHMENT_BIT, RenderingDevice::TEXTURE_SAMPLES_1, full_size, 1, 1, true, true);
	in_render_buffers->create_texture(RB_SCOPE_SMAA, RB_STENCIL, smaa.stencil_format, RenderingDevice::TEXTURE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, RenderingDevice::TEXTURE_SAMPLES_1, full_size, 1, 1, true, true);
}

void SMAA::process(Ref<RenderSceneBuffersRD> in_render_buffers, RID in_source_color, RID in_dst_framebuffer, bool in_use_debanding) {
	UniformSetCacheRD *uniform_set_cache = UniformSetCacheRD::get_singleton();
	RETURN_IF_NULL(uniform_set_cache);
	MaterialStorage *material_storage = MaterialStorage::get_singleton();
	RETURN_IF_NULL(material_storage);

	memset(&smaa.edge_push_constant, 0, sizeof(SMAAEdgePushConstant));
	memset(&smaa.weight_push_constant, 0, sizeof(SMAAWeightPushConstant));
	memset(&smaa.blend_push_constant, 0, sizeof(SMAABlendPushConstant));

	RenderingSystemEnums::ViewportScaling3DType scaling_type = RenderingSystemEnums::scaling_3d_mode_type(in_render_buffers->get_scaling_3d_mode());
	bool use_upscaled_texture = in_render_buffers->has_upscaled_texture() && scaling_type == RenderingSystemEnums::VIEWPORT_SCALING_3D_TYPE_TEMPORAL;
	Size2i size = use_upscaled_texture ? in_render_buffers->get_target_size() : in_render_buffers->get_internal_size();
	Size2 inv_size = Size2(1.0f / (float)size.x, 1.0f / (float)size.y);

	smaa.edge_push_constant.inv_size[0] = inv_size.x;
	smaa.edge_push_constant.inv_size[1] = inv_size.y;
	smaa.edge_push_constant.threshold = edge_detection_threshold;

	smaa.weight_push_constant.inv_size[0] = inv_size.x;
	smaa.weight_push_constant.inv_size[1] = inv_size.y;
	smaa.weight_push_constant.size[0] = size.x;
	smaa.weight_push_constant.size[1] = size.y;

	smaa.blend_push_constant.inv_size[0] = inv_size.x;
	smaa.blend_push_constant.inv_size[1] = inv_size.y;
	smaa.blend_push_constant.use_debanding = in_use_debanding;

	RID linear_sampler = material_storage->sampler_rd_get_default(RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_LINEAR, RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED);

	allocate_render_targets(in_render_buffers);
	RID edges_tex = in_render_buffers->get_texture(RB_SCOPE_SMAA, RB_EDGES);
	RID blend_tex = in_render_buffers->get_texture(RB_SCOPE_SMAA, RB_BLEND);
	RID stencil_buffer = in_render_buffers->get_texture(RB_SCOPE_SMAA, RB_STENCIL);

	RID edges_framebuffer = FramebufferCacheRD::get_singleton()->get_cache(edges_tex, stencil_buffer);
	RID blend_framebuffer = FramebufferCacheRD::get_singleton()->get_cache(blend_tex, stencil_buffer);

	RenderingDevice::Uniform u_source_color;
	u_source_color.uniform_type = RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE;
	u_source_color.binding = 0;
	u_source_color.append_id(linear_sampler);
	u_source_color.append_id(in_source_color);

	RenderingDevice::Uniform u_edges_texture;
	u_edges_texture.uniform_type = RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE;
	u_edges_texture.binding = 0;
	u_edges_texture.append_id(linear_sampler);
	u_edges_texture.append_id(edges_tex);

	RenderingDevice::Uniform u_area_texture;
	u_area_texture.uniform_type = RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE;
	u_area_texture.binding = 0;
	u_area_texture.append_id(linear_sampler);
	u_area_texture.append_id(smaa.area_tex);

	RenderingDevice::Uniform u_search_texture;
	u_search_texture.uniform_type = RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE;
	u_search_texture.binding = 1;
	u_search_texture.append_id(linear_sampler);
	u_search_texture.append_id(smaa.search_tex);

	RenderingDevice::Uniform u_blend_texture;
	u_blend_texture.uniform_type = RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE;
	u_blend_texture.binding = 0;
	u_blend_texture.append_id(linear_sampler);
	u_blend_texture.append_id(blend_tex);

	{
		int mode = SMAA_EDGE_DETECTION_COLOR;
		RID shader = smaa.edge_shader.version_get_shader(smaa.edge_shader_version, mode);
		RETURN_IF(shader.is_null());

		RenderingDevice::DrawListID draw_list = RenderingDevice::get_singleton()->draw_list_begin(edges_framebuffer, RenderingDevice::DRAW_CLEAR_COLOR_0 | RenderingDevice::DRAW_CLEAR_STENCIL, Vector<Color>({ Color(0, 0, 0, 0) }), 1.0f, 0);
		RenderingDevice::get_singleton()->draw_list_bind_render_pipeline(draw_list, smaa.pipelines[mode].get_render_pipeline(RenderingDevice::INVALID_ID, RenderingDevice::get_singleton()->framebuffer_get_format(edges_framebuffer), false, RenderingDevice::get_singleton()->draw_list_get_current_pass()));
		RenderingDevice::get_singleton()->draw_list_bind_uniform_set(draw_list, uniform_set_cache->get_cache(shader, 0, u_source_color), 0);

		RenderingDevice::get_singleton()->draw_list_set_push_constant(draw_list, &smaa.edge_push_constant, sizeof(SMAAEdgePushConstant));
		RenderingDevice::get_singleton()->draw_list_draw(draw_list, false, 1u, 3u);
		RenderingDevice::get_singleton()->draw_list_end();
	}

	{
		int mode = SMAA_WEIGHT_FULL;
		RID shader = smaa.weight_shader.version_get_shader(smaa.weight_shader_version, mode - SMAA_WEIGHT_FULL);
		RETURN_IF(shader.is_null());

		RenderingDevice::DrawListID draw_list = RenderingDevice::get_singleton()->draw_list_begin(blend_framebuffer, RenderingDevice::DRAW_CLEAR_COLOR_0, Vector<Color>({ Color(0, 0, 0, 0) }));
		RenderingDevice::get_singleton()->draw_list_bind_render_pipeline(draw_list, smaa.pipelines[mode].get_render_pipeline(RenderingDevice::INVALID_ID, RenderingDevice::get_singleton()->framebuffer_get_format(blend_framebuffer), false, RenderingDevice::get_singleton()->draw_list_get_current_pass()));
		RenderingDevice::get_singleton()->draw_list_bind_uniform_set(draw_list, uniform_set_cache->get_cache(shader, 0, u_edges_texture), 0);
		RenderingDevice::get_singleton()->draw_list_bind_uniform_set(draw_list, uniform_set_cache->get_cache(shader, 1, u_area_texture, u_search_texture), 1);

		RenderingDevice::get_singleton()->draw_list_set_push_constant(draw_list, &smaa.weight_push_constant, sizeof(SMAAWeightPushConstant));
		RenderingDevice::get_singleton()->draw_list_draw(draw_list, false, 1u, 3u);
		RenderingDevice::get_singleton()->draw_list_end();
	}

	{
		int mode = SMAA_BLENDING;
		RID shader = smaa.blend_shader.version_get_shader(smaa.blend_shader_version, mode - SMAA_BLENDING);
		RETURN_IF(shader.is_null());

		RenderingDevice::DrawListID draw_list = RenderingDevice::get_singleton()->draw_list_begin(in_dst_framebuffer, RenderingDevice::DRAW_IGNORE_COLOR_0);
		RenderingDevice::get_singleton()->draw_list_bind_render_pipeline(draw_list, smaa.pipelines[mode].get_render_pipeline(RenderingDevice::INVALID_ID, RenderingDevice::get_singleton()->framebuffer_get_format(in_dst_framebuffer), false, RenderingDevice::get_singleton()->draw_list_get_current_pass()));
		RenderingDevice::get_singleton()->draw_list_bind_uniform_set(draw_list, uniform_set_cache->get_cache(shader, 0, u_source_color), 0);
		RenderingDevice::get_singleton()->draw_list_bind_uniform_set(draw_list, uniform_set_cache->get_cache(shader, 1, u_blend_texture), 1);

		RenderingDevice::get_singleton()->draw_list_set_push_constant(draw_list, &smaa.blend_push_constant, sizeof(SMAABlendPushConstant));
		RenderingDevice::get_singleton()->draw_list_draw(draw_list, false, 1u, 3u);
		RenderingDevice::get_singleton()->draw_list_end();
	}
}
