/**************************************************************************/
/*  sky_occlusion.cpp                                                     */
/**************************************************************************/

#include "sky_occlusion.h"

#include "systems/rendering/renderer_rendering_device/storage_rendering_device/material_storage.h"
#include "systems/rendering/renderer_rendering_device/uniform_set_cache_rendering_device.h"

using namespace RendererRD;

SkyOcclusion::SkyOcclusion() {
	Vector<String> modes;
	modes.push_back("");
	modes.push_back("\n#define MULTISAMPLED\n");
	shader.initialize(modes);
	shader_version = shader.version_create();

	// Every pixel writes its depth. The color in the framebuffer is the sky's.
	RenderingDevice::PipelineDepthStencilState depth_state;
	depth_state.enable_depth_test = true;
	depth_state.enable_depth_write = true;
	depth_state.depth_compare_operator = RenderingDevice::COMPARE_OP_ALWAYS;
	RenderingDevice::PipelineColorBlendState blend_state = RenderingDevice::PipelineColorBlendState::create_disabled();
	RenderingDevice::PipelineColorBlendState::Attachment &color = blend_state.attachments.write[0];
	color.write_r = false;
	color.write_g = false;
	color.write_b = false;
	color.write_a = false;

	for (int i = 0; i < MODE_MAX; i++) {
		pipelines[i].setup(shader.version_get_shader(shader_version, i), RenderingDevice::RENDER_PRIMITIVE_TRIANGLES, RenderingDevice::PipelineRasterizationState(), RenderingDevice::PipelineMultisampleState(), depth_state, blend_state, 0);
	}
}

SkyOcclusion::~SkyOcclusion() {
	shader.version_free(shader_version);
}

void SkyOcclusion::draw(RenderingDevice::DrawListID in_list, RID in_framebuffer, RID in_scene_depth, const Size2i &in_half_size) {
	RenderingDevice *device = RenderingDevice::get_singleton();
	const RenderingDevice::TextureFormat format = device->texture_get_format(in_scene_depth);
	const Mode mode = format.samples == RenderingDevice::TEXTURE_SAMPLES_1 ? MODE_PLAIN : MODE_MULTISAMPLED;
	const RID code = shader.version_get_shader(shader_version, mode);
	RETURN_IF(code.is_null());

	PushConstant push_constant;
	push_constant.scale[0] = float(format.width) / float(in_half_size.x);
	push_constant.scale[1] = float(format.height) / float(in_half_size.y);
	push_constant.size[0] = int32_t(format.width);
	push_constant.size[1] = int32_t(format.height);

	const RID sampler = MaterialStorage::get_singleton()->sampler_rd_get_default(RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_NEAREST, RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED);
	const RenderingDevice::Uniform depth(RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 0, Vector<RID>({ sampler, in_scene_depth }));

	device->draw_list_bind_render_pipeline(in_list, pipelines[mode].get_render_pipeline(RenderingDevice::INVALID_ID, device->framebuffer_get_format(in_framebuffer)));
	device->draw_list_bind_uniform_set(in_list, UniformSetCacheRD::get_singleton()->get_cache(code, 0, depth), 0);
	device->draw_list_set_push_constant(in_list, &push_constant, sizeof(PushConstant));
	device->draw_list_draw(in_list, false, 1u, 3u);
}
