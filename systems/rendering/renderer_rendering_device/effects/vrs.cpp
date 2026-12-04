/**************************************************************************/
/*  vrs.cpp                                                               */

#include "vrs.h"

#include "systems/rendering/renderer_rendering_device/renderer_compositor_rendering_device.h"
#include "systems/rendering/renderer_rendering_device/storage_rendering_device/texture_storage.h"
#include "systems/rendering/renderer_rendering_device/uniform_set_cache_rendering_device.h"

#ifndef XR_DISABLED
#include "systems/xr/xr_interface.h"
#include "systems/xr/xr_system.h"
#endif // XR_DISABLED

using namespace RendererRD;

VRS::VRS() {
	{
		Vector<String> vrs_modes;
		vrs_modes.push_back("\n"); // VRS_DEFAULT
		vrs_modes.push_back("\n#define USE_MULTIVIEW\n"); // VRS_MULTIVIEW
		vrs_modes.push_back("\n#define SPLIT_RG\n"); // VRS_RG
		vrs_modes.push_back("\n#define SPLIT_RG\n#define USE_MULTIVIEW\n"); // VRS_RG_MULTIVIEW

		vrs_shader.shader.initialize(vrs_modes);

		if (!RendererCompositorRD::get_singleton()->is_xr_enabled()) {
			vrs_shader.shader.set_variant_enabled(VRS_MULTIVIEW, false);
		}

		vrs_shader.shader_version = vrs_shader.shader.version_create();

		//use additive

		for (int i = 0; i < VRS_MAX; i++) {
			if (vrs_shader.shader.is_variant_enabled(i)) {
				vrs_shader.pipelines[i].setup(vrs_shader.shader.version_get_shader(vrs_shader.shader_version, i), RenderingDevice::RENDER_PRIMITIVE_TRIANGLES, RenderingDevice::PipelineRasterizationState(), RenderingDevice::PipelineMultisampleState(), RenderingDevice::PipelineDepthStencilState(), RenderingDevice::PipelineColorBlendState::create_disabled(), 0);
			} else {
				vrs_shader.pipelines[i].clear();
			}
		}
	}
}

VRS::~VRS() {
	vrs_shader.shader.version_free(vrs_shader.shader_version);
}

void VRS::copy_vrs(RID in_source_rd_texture, RID in_dest_framebuffer, bool in_multiview) {
	UniformSetCacheRD *uniform_set_cache = UniformSetCacheRD::get_singleton();
	RETURN_IF_NULL(uniform_set_cache);
	MaterialStorage *material_storage = MaterialStorage::get_singleton();
	RETURN_IF_NULL(material_storage);

	// setup our uniforms
	RID default_sampler = material_storage->sampler_rd_get_default(RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_NEAREST, RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED);

	RenderingDevice::Uniform u_source_rd_texture(RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 0, Vector<RID>({ default_sampler, in_source_rd_texture }));

	int mode = 0;
	VRSPushConstant push_constant = {};
	bool uses_rg_format = RenderingDevice::get_singleton()->vrs_get_format() == RenderingDevice::DATA_FORMAT_R8G8_UNORM;
	if (uses_rg_format) {
		mode = in_multiview ? VRS_RG_MULTIVIEW : VRS_RG;
	} else {
		mode = in_multiview ? VRS_MULTIVIEW : VRS_DEFAULT;

		// Default to 4x4 as it's not possible to query the max fragment size from RenderingDevice. This can be improved to use the largest size
		// available if this code is moved over to RenderingDevice at some point.
		push_constant.max_texel_factor = 2.0;
	}

	RID shader = vrs_shader.shader.version_get_shader(vrs_shader.shader_version, mode);
	RETURN_IF(shader.is_null());

	RenderingDevice::DrawListID draw_list = RenderingDevice::get_singleton()->draw_list_begin(in_dest_framebuffer, RenderingDevice::DRAW_IGNORE_ALL);
	RenderingDevice::get_singleton()->draw_list_bind_render_pipeline(draw_list, vrs_shader.pipelines[mode].get_render_pipeline(RenderingDevice::INVALID_ID, RenderingDevice::get_singleton()->framebuffer_get_format(in_dest_framebuffer)));
	RenderingDevice::get_singleton()->draw_list_bind_uniform_set(draw_list, uniform_set_cache->get_cache(shader, 0, u_source_rd_texture), 0);
	RenderingDevice::get_singleton()->draw_list_set_push_constant(draw_list, &push_constant, sizeof(VRSPushConstant));
	RenderingDevice::get_singleton()->draw_list_draw(draw_list, false, 1u, 3u);
	RenderingDevice::get_singleton()->draw_list_end();
}

Size2i VRS::get_vrs_texture_size(const Size2i in_base_size) const {
	Size2i vrs_texel_size = RenderingDevice::get_singleton()->vrs_get_texel_size();
	return Size2i((in_base_size.x + vrs_texel_size.x - 1) / vrs_texel_size.x, (in_base_size.y + vrs_texel_size.y - 1) / vrs_texel_size.y);
}

void VRS::update_vrs_texture(RID in_vrs_fb, RID in_render_target) {
	TextureStorage *texture_storage = TextureStorage::get_singleton();
	RenderingSystemEnums::ViewportVRSMode vrs_mode = texture_storage->render_target_get_vrs_mode(in_render_target);
	RenderingSystemEnums::ViewportVRSUpdateMode vrs_update_mode = texture_storage->render_target_get_vrs_update_mode(in_render_target);

	if (vrs_mode != RenderingSystemEnums::VIEWPORT_VRS_DISABLED && vrs_update_mode != RenderingSystemEnums::VIEWPORT_VRS_UPDATE_DISABLED) {
		RenderingDevice::get_singleton()->draw_command_begin_label("VRS Setup");

		if (vrs_mode == RenderingSystemEnums::VIEWPORT_VRS_TEXTURE) {
			RID vrs_texture = texture_storage->render_target_get_vrs_texture(in_render_target);
			if (vrs_texture.is_valid()) {
				RID rd_texture = texture_storage->texture_get_rd_texture(vrs_texture);
				int layers = texture_storage->texture_get_layers(vrs_texture);
				if (rd_texture.is_valid()) {
					// Copy into our density buffer
					copy_vrs(rd_texture, in_vrs_fb, layers > 1);
				}
			}

			if (vrs_update_mode == RenderingSystemEnums::VIEWPORT_VRS_UPDATE_ONCE) {
				texture_storage->render_target_set_vrs_update_mode(in_render_target, RenderingSystemEnums::VIEWPORT_VRS_UPDATE_DISABLED);
			}
#ifndef XR_DISABLED
		} else if (vrs_mode == RenderingSystemEnums::VIEWPORT_VRS_XR) {
			Ref<XRInterface> interface = XRSystem::get_singleton()->get_primary_interface();
			if (interface.is_valid() && interface->get_vrs_texture_format() == XRInterface::XR_VRS_TEXTURE_FORMAT_UNIFIED) {
				RID vrs_texture = interface->get_vrs_texture();
				if (vrs_texture.is_valid()) {
					RID rd_texture = texture_storage->texture_get_rd_texture(vrs_texture);
					int layers = texture_storage->texture_get_layers(vrs_texture);

					if (rd_texture.is_valid()) {
						// Copy into our density buffer
						copy_vrs(rd_texture, in_vrs_fb, layers > 1);
					}
				}
			}
#endif // XR_DISABLED
		}

		RenderingDevice::get_singleton()->draw_command_end_label();
	}
}
