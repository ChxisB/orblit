/**************************************************************************/
/*  render_forward_mobile.cpp                                             */

#include "render_forward_mobile.h"

#include "core/config/project_settings.h"
#include "systems/rendering/primitive_count.h"
#include "systems/rendering/renderer_rendering_device/framebuffer_cache_rendering_device.h"
#include "systems/rendering/renderer_rendering_device/storage_rendering_device/light_storage.h"
#include "systems/rendering/renderer_rendering_device/storage_rendering_device/mesh_storage.h"
#include "systems/rendering/renderer_rendering_device/storage_rendering_device/particles_storage.h"
#include "systems/rendering/renderer_rendering_device/storage_rendering_device/texture_storage.h"
#include "systems/rendering/renderer_rendering_device/uniform_set_cache_rendering_device.h"
#include "systems/rendering/rendering_device.h"
#include "systems/rendering/rendering_system_default.h"
#include "systems/rendering/storage/ltc_lut.gen.h"

#ifndef XR_DISABLED
#include "systems/xr/xr_interface.h"
#include "systems/xr/xr_system.h"
#endif

#include "modules/modules_enabled.gen.h"
#ifdef MODULE_TEXTURE_STREAMING_ENABLED
#include "modules/rendering/texture_streaming/texture_streaming.h"
#endif

#define PRELOAD_PIPELINES_ON_SURFACE_CACHE_CONSTRUCTION 1

using namespace RendererSceneRenderImplementation;

RendererRD::ForwardID RenderForwardMobile::ForwardIDStorageMobile::allocate_forward_id(RendererRD::ForwardIDType in_type_arg) {
	int32_t index = -1;
	for (uint32_t i = 0; i < forward_id_allocators[in_type_arg].allocations.size(); i++) {
		if (forward_id_allocators[in_type_arg].allocations[i] == false) {
			index = i;
			break;
		}
	}

	if (index == -1) {
		index = forward_id_allocators[in_type_arg].allocations.size();
		forward_id_allocators[in_type_arg].allocations.push_back(true);
		forward_id_allocators[in_type_arg].map.push_back(0xFF);
		forward_id_allocators[in_type_arg].last_pass.push_back(0);
	} else {
		forward_id_allocators[in_type_arg].allocations[index] = true;
	}

	return index;
}
void RenderForwardMobile::ForwardIDStorageMobile::free_forward_id(RendererRD::ForwardIDType in_type_arg, RendererRD::ForwardID in_id_arg) {
	RETURN_IF_BAD_INDEX(in_id_arg, (RendererRD::ForwardID)forward_id_allocators[in_type_arg].allocations.size());
	forward_id_allocators[in_type_arg].allocations[in_id_arg] = false;
}

void RenderForwardMobile::ForwardIDStorageMobile::map_forward_id(RendererRD::ForwardIDType in_type_arg, RendererRD::ForwardID in_id_arg, uint32_t in_index, uint64_t in_last_pass) {
	forward_id_allocators[in_type_arg].map[in_id_arg] = in_index;
	forward_id_allocators[in_type_arg].last_pass[in_id_arg] = in_last_pass;
}

void RenderForwardMobile::fill_push_constant_instance_indices(SceneState::InstanceData *in_instance_data, const GeometryInstanceForwardMobile *in_instance) {
	uint64_t current_frame = RSG::rasterizer->get_frame_number();

	in_instance_data->omni_lights[0] = 0xFFFFFFFF;
	in_instance_data->omni_lights[1] = 0xFFFFFFFF;

	uint32_t idx = 0;
	for (uint32_t i = 0; i < in_instance->omni_light_count; i++) {
		uint32_t ofs = idx < 4 ? 0 : 1;
		uint32_t shift = (idx & 0x3) << 3;
		uint32_t mask = ~(0xFF << shift);

		if (forward_id_storage_mobile->forward_id_allocators[RendererRD::FORWARD_ID_TYPE_OMNI_LIGHT].last_pass[in_instance->omni_lights[i]] == current_frame) {
			in_instance_data->omni_lights[ofs] &= mask;
			in_instance_data->omni_lights[ofs] |= uint32_t(forward_id_storage_mobile->forward_id_allocators[RendererRD::FORWARD_ID_TYPE_OMNI_LIGHT].map[in_instance->omni_lights[i]]) << shift;
			idx++;
		}
	}

	in_instance_data->spot_lights[0] = 0xFFFFFFFF;
	in_instance_data->spot_lights[1] = 0xFFFFFFFF;

	idx = 0;
	for (uint32_t i = 0; i < in_instance->spot_light_count; i++) {
		uint32_t ofs = idx < 4 ? 0 : 1;
		uint32_t shift = (idx & 0x3) << 3;
		uint32_t mask = ~(0xFF << shift);
		if (forward_id_storage_mobile->forward_id_allocators[RendererRD::FORWARD_ID_TYPE_SPOT_LIGHT].last_pass[in_instance->spot_lights[i]] == current_frame) {
			in_instance_data->spot_lights[ofs] &= mask;
			in_instance_data->spot_lights[ofs] |= uint32_t(forward_id_storage_mobile->forward_id_allocators[RendererRD::FORWARD_ID_TYPE_SPOT_LIGHT].map[in_instance->spot_lights[i]]) << shift;
			idx++;
		}
	}

	in_instance_data->area_lights[0] = 0xFFFFFFFF;
	in_instance_data->area_lights[1] = 0xFFFFFFFF;

	idx = 0;
	for (uint32_t i = 0; i < in_instance->area_light_count; i++) {
		uint32_t ofs = idx < 4 ? 0 : 1;
		uint32_t shift = (idx & 0x3) << 3;
		uint32_t mask = ~(0xFF << shift);
		if (forward_id_storage_mobile->forward_id_allocators[RendererRD::FORWARD_ID_TYPE_AREA_LIGHT].last_pass[in_instance->area_lights[i]] == current_frame) {
			in_instance_data->area_lights[ofs] &= mask;
			in_instance_data->area_lights[ofs] |= uint32_t(forward_id_storage_mobile->forward_id_allocators[RendererRD::FORWARD_ID_TYPE_AREA_LIGHT].map[in_instance->area_lights[i]]) << shift;
			idx++;
		}
	}

	in_instance_data->decals[0] = 0xFFFFFFFF;
	in_instance_data->decals[1] = 0xFFFFFFFF;

	idx = 0;
	for (uint32_t i = 0; i < in_instance->decals_count; i++) {
		uint32_t ofs = idx < 4 ? 0 : 1;
		uint32_t shift = (idx & 0x3) << 3;
		uint32_t mask = ~(0xFF << shift);
		if (forward_id_storage_mobile->forward_id_allocators[RendererRD::FORWARD_ID_TYPE_DECAL].last_pass[in_instance->decals[i]] == current_frame) {
			in_instance_data->decals[ofs] &= mask;
			in_instance_data->decals[ofs] |= uint32_t(forward_id_storage_mobile->forward_id_allocators[RendererRD::FORWARD_ID_TYPE_DECAL].map[in_instance->decals[i]]) << shift;
			idx++;
		}
	}

	in_instance_data->reflection_probes[0] = 0xFFFFFFFF;
	in_instance_data->reflection_probes[1] = 0xFFFFFFFF;

	ForwardIDByMapSort sorted_reflection_probes[MAX_RDL_CULL];
	for (uint32_t i = 0; i < in_instance->reflection_probe_count; i++) {
		sorted_reflection_probes[i].forward_id = in_instance->reflection_probes[i];
		sorted_reflection_probes[i].map = forward_id_storage_mobile->forward_id_allocators[RendererRD::FORWARD_ID_TYPE_REFLECTION_PROBE].map[in_instance->reflection_probes[i]];
	}

	SortArray<ForwardIDByMapSort> sort_array;
	sort_array.sort(sorted_reflection_probes, in_instance->reflection_probe_count);

	idx = 0;
	for (uint32_t i = 0; i < in_instance->reflection_probe_count; i++) {
		uint32_t ofs = idx < 4 ? 0 : 1;
		uint32_t shift = (idx & 0x3) << 3;
		uint32_t mask = ~(0xFF << shift);
		if (forward_id_storage_mobile->forward_id_allocators[RendererRD::FORWARD_ID_TYPE_REFLECTION_PROBE].last_pass[sorted_reflection_probes[i].forward_id] == current_frame) {
			in_instance_data->reflection_probes[ofs] &= mask;
			in_instance_data->reflection_probes[ofs] |= uint32_t(forward_id_storage_mobile->forward_id_allocators[RendererRD::FORWARD_ID_TYPE_REFLECTION_PROBE].map[sorted_reflection_probes[i].forward_id]) << shift;
			idx++;
		}
	}
}

/* Render buffer */

void RenderForwardMobile::RenderBufferDataForwardMobile::free_data() {
	// this should already be done but JIC..
	if (render_buffers) {
		render_buffers->clear_context(RB_SCOPE_MOBILE);
	}
}

void RenderForwardMobile::RenderBufferDataForwardMobile::configure(RenderSceneBuffersRD *in_render_buffers) {
	if (render_buffers) {
		// JIC
		free_data();
	}

	render_buffers = in_render_buffers;
	RETURN_IF_NULL(render_buffers); // Huh? really?
}

RID RendererSceneRenderImplementation::RenderForwardMobile::RenderBufferDataForwardMobile::get_motion_vectors_fb() {
	RETURN_VALUE_IF_NULL(render_buffers, RID());

	RendererRD::TextureStorage *texture_storage = RendererRD::TextureStorage::get_singleton();
	RETURN_VALUE_IF_NULL(texture_storage, RID());

	RID velocity = render_buffers->get_velocity_buffer(false);
	RID velocity_depth = render_buffers->get_velocity_depth_buffer();

	if (velocity.is_valid() && velocity_depth.is_valid()) {
		Vector<RID> textures;
		textures.push_back(velocity);
		textures.push_back(velocity_depth);

		Vector<RenderingDevice::FramebufferPass> passes;
		RenderingDevice::FramebufferPass pass;
		pass.color_attachments.push_back(0);
		pass.depth_attachment = 1;
		passes.push_back(pass);

		uint32_t view_count = render_buffers->get_view_count();

		return FramebufferCacheRD::get_singleton()->get_cache_multipass(textures, passes, view_count);
	}

	return RID();
}

RID RenderForwardMobile::RenderBufferDataForwardMobile::get_vrs_texture() {
	RETURN_VALUE_IF_NULL(render_buffers, RID());

	RID vrs_texture;
#ifndef XR_DISABLED
	RenderingSystemEnums::ViewportVRSMode vrs_mode = render_buffers->get_vrs_mode();
	if (vrs_mode == RenderingSystemEnums::VIEWPORT_VRS_XR) {
		Ref<XRInterface> xr_interface = XRSystem::get_singleton()->get_primary_interface();
		if (xr_interface.is_valid()) {
			bool use_vrs_fragment_density_map = RenderingDevice::get_singleton()->vrs_get_method() == RenderingDevice::VRS_METHOD_FRAGMENT_DENSITY_MAP && xr_interface->get_vrs_texture_format() == XRInterface::XR_VRS_TEXTURE_FORMAT_FRAGMENT_DENSITY_MAP;
			bool use_vrs_rasterization_rate_map = RenderingDevice::get_singleton()->vrs_get_method() == RenderingDevice::VRS_METHOD_RASTERIZATION_RATE_MAP && xr_interface->get_vrs_texture_format() == XRInterface::XR_VRS_TEXTURE_FORMAT_RASTERIZATION_RATE_MAP;
			if (use_vrs_fragment_density_map || use_vrs_rasterization_rate_map) {
				vrs_texture = xr_interface->get_vrs_texture();
			}
		}
	}
#endif // XR_DISABLED
	if (vrs_texture.is_null() && render_buffers->has_texture(RB_SCOPE_VRS, RB_TEXTURE)) {
		vrs_texture = render_buffers->get_texture(RB_SCOPE_VRS, RB_TEXTURE);
	}

	return vrs_texture;
}

RID RenderForwardMobile::RenderBufferDataForwardMobile::get_color_fbs(FramebufferConfigType in_config_type, bool in_resolve_depth) {
	RETURN_VALUE_IF_NULL(render_buffers, RID());

	RendererRD::TextureStorage *texture_storage = RendererRD::TextureStorage::get_singleton();
	RETURN_VALUE_IF_NULL(texture_storage, RID());

	// We use our framebuffer cache here instead of building these in RenderBufferDataForwardMobile::configure
	// This approach ensures we only build the framebuffers we actually need for this viewport.
	// In the (near) future this means that if we cycle through a texture chain for our render target, we'll also support
	// this.

	RenderingSystemEnums::ViewportMSAA msaa_3d = render_buffers->get_msaa_3d();
	bool use_msaa = msaa_3d != RenderingSystemEnums::VIEWPORT_MSAA_DISABLED;

	uint32_t view_count = render_buffers->get_view_count();

	RID vrs_texture = get_vrs_texture();

	Vector<RID> textures;
	int color_buffer_id = 0;
	int depth_buffer_id = 1;
	if (in_config_type == FB_CONFIG_RENDER_AND_POST_PASS && vrs_texture.is_valid() && texture_storage->render_target_is_subsampled_enabled(render_buffers->get_render_target())) {
		textures.push_back(use_msaa ? render_buffers->get_color_msaa_subsampled() : render_buffers->get_color_subsampled()); // 0 - color buffer.
		textures.push_back(use_msaa ? render_buffers->get_depth_msaa_subsampled() : render_buffers->get_depth_subsampled()); // 1 - depth buffer.
	} else {
		textures.push_back(use_msaa ? render_buffers->get_color_msaa() : render_buffers->get_internal_texture()); // 0 - color buffer.
		textures.push_back(use_msaa ? render_buffers->get_depth_msaa() : render_buffers->get_depth_texture()); // 1 - depth buffer.
	}
	if (vrs_texture.is_valid()) {
		textures.push_back(vrs_texture); // 2 - vrs texture.
	}
	if (use_msaa) {
		color_buffer_id = textures.size();
		textures.push_back(render_buffers->get_internal_texture()); // Color buffer for resolve.
	}
	if (use_msaa && in_resolve_depth) {
		depth_buffer_id = textures.size();
		textures.push_back(render_buffers->get_depth_texture()); // Depth buffer for resolve.
	}

	// Now define our subpasses.
	Vector<RenderingDevice::FramebufferPass> passes;

	switch (in_config_type) {
		case FB_CONFIG_RENDER_PASS: {
			RenderingDevice::FramebufferPass pass;
			pass.color_attachments.push_back(0);
			pass.depth_attachment = 1;

			if (use_msaa) {
				// Add color resolve.
				pass.resolve_attachments.push_back(color_buffer_id);

				if (in_resolve_depth) {
					// Add depth resolve.
					pass.depth_resolve_attachment = depth_buffer_id;
				}
			}
			passes.push_back(pass);

			return FramebufferCacheRD::get_singleton()->get_cache_multipass(textures, passes, view_count);
		} break;

		case FB_CONFIG_RENDER_AND_POST_PASS: {
			Size2i target_size = render_buffers->get_target_size();
			Size2i internal_size = render_buffers->get_internal_size();

			// Can't do our blit pass if resolutions don't match, this should already have been checked.
			RETURN_VALUE_IF(target_size != internal_size, RID());

			RenderingDevice::FramebufferPass pass;
			pass.color_attachments.push_back(0);
			pass.depth_attachment = 1;

			if (use_msaa) {
				// Add color resolve.
				pass.resolve_attachments.push_back(color_buffer_id);

				if (in_resolve_depth) {
					// Add depth resolve.
					pass.depth_resolve_attachment = depth_buffer_id;
				}
			}

			passes.push_back(pass);

			// Add blit to 2D pass.
			RID render_target = render_buffers->get_render_target();
			RETURN_VALUE_IF(render_target.is_null(), RID());
			RID target_buffer;
			if (view_count > 1 || texture_storage->render_target_get_msaa(render_target) == RenderingSystemEnums::VIEWPORT_MSAA_DISABLED) {
				target_buffer = texture_storage->render_target_get_rd_texture(render_target);
			} else {
				target_buffer = texture_storage->render_target_get_rd_texture_msaa(render_target);
				texture_storage->render_target_set_msaa_needs_resolve(render_target, true); // Make sure this gets resolved.
			}
			RETURN_VALUE_IF(target_buffer.is_null(), RID());

			int target_buffer_id = textures.size();
			textures.push_back(target_buffer); // Target buffer.

			RenderingDevice::FramebufferPass blit_pass;
			blit_pass.input_attachments.push_back(color_buffer_id); // Read from our (resolved) color buffer.
			blit_pass.color_attachments.push_back(target_buffer_id); // Write into our target buffer.
			// This doesn't need VRS or depth.
			passes.push_back(blit_pass);

			return FramebufferCacheRD::get_singleton()->get_cache_multipass(textures, passes, view_count);
		} break;
		default:
			break;
	};

	return RID();
}

RID RenderForwardMobile::reflection_probe_create_framebuffer(RID in_color, RID in_depth) {
	// Our attachments
	Vector<RID> attachments;
	attachments.push_back(in_color); // 0
	attachments.push_back(in_depth); // 1

	return RenderingDevice::get_singleton()->framebuffer_create(attachments);
}

void RenderForwardMobile::setup_render_buffer_data(Ref<RenderSceneBuffersRD> in_render_buffers) {
	Ref<RenderBufferDataForwardMobile> data;
	data.instantiate();

	in_render_buffers->set_custom_data(RB_SCOPE_MOBILE, data);
}

void RenderForwardMobile::mesh_generate_pipelines(RID in_mesh, bool in_background_compilation) {
	RendererRD::MaterialStorage *material_storage = RendererRD::MaterialStorage::get_singleton();
	RendererRD::MeshStorage *mesh_storage = RendererRD::MeshStorage::get_singleton();
	RID shadow_mesh = mesh_storage->mesh_get_shadow_mesh(in_mesh);
	uint32_t surface_count = 0;
	const RID *materials = mesh_storage->mesh_get_surface_count_and_materials(in_mesh, surface_count);
	Vector<ShaderPipelinePair> pipeline_pairs;
	for (uint32_t i = 0; i < surface_count; i++) {
		if (materials[i].is_null()) {
			continue;
		}

		void *mesh_surface = mesh_storage->mesh_get_surface(in_mesh, i);
		void *mesh_surface_shadow = mesh_surface;
		SceneShaderForwardMobile::MaterialData *material = static_cast<SceneShaderForwardMobile::MaterialData *>(material_storage->material_get_data(materials[i], RendererRD::MaterialStorage::SHADER_TYPE_3D));
		if (material == nullptr || !material->shader_data->is_valid()) {
			continue;
		}

		SceneShaderForwardMobile::ShaderData *shader = material->shader_data;
		SceneShaderForwardMobile::ShaderData *shader_shadow = shader;
		if (material->shader_data->uses_shared_shadow_material()) {
			SceneShaderForwardMobile::MaterialData *material_shadow = static_cast<SceneShaderForwardMobile::MaterialData *>(material_storage->material_get_data(scene_shader.default_material, RendererRD::MaterialStorage::SHADER_TYPE_3D));
			if (material_shadow != nullptr) {
				shader_shadow = material_shadow->shader_data;
				if (shadow_mesh.is_valid()) {
					mesh_surface_shadow = mesh_storage->mesh_get_surface(shadow_mesh, i);
				}
			}
		}

		if (!shader->is_valid()) {
			continue;
		}

		SurfacePipelineData surface;
		surface.mesh_surface = mesh_surface;
		surface.mesh_surface_shadow = mesh_surface_shadow;
		surface.shader = shader;
		surface.shader_shadow = shader_shadow;
		surface.instanced = mesh_storage->mesh_needs_instance(in_mesh, true);
		surface.uses_opaque = !material->shader_data->uses_alpha_pass();
		surface.uses_transparent = material->shader_data->uses_alpha_pass();
		surface.uses_depth = surface.uses_opaque || (surface.uses_transparent && material->shader_data->uses_depth_in_alpha_pass());
		surface.can_use_lightmap = mesh_storage->mesh_surface_get_format(mesh_surface) & RenderingSystemEnums::ARRAY_FORMAT_TEX_UV2;
		_mesh_compile_pipelines_for_surface(surface, global_pipeline_data_required, RenderingSystemEnums::PIPELINE_SOURCE_MESH, &pipeline_pairs);
	}

	// Try to wait for all the pipelines that were compiled. This will force the loader to wait on all ubershader pipelines to be ready.
	if (!in_background_compilation && !pipeline_pairs.is_empty()) {
		for (ShaderPipelinePair pair : pipeline_pairs) {
			pair.first->pipeline_hash_map.wait_for_pipeline(pair.second.hash());
		}
	}
}

uint32_t RenderForwardMobile::get_pipeline_compilations(RenderingSystemEnums::PipelineSource in_source) {
	return scene_shader.get_pipeline_compilations(in_source);
}

void RenderForwardMobile::enable_features(BitField<FeatureBits> in_feature_bits) {
	if (in_feature_bits.has_flag(FEATURE_FP32_BIT)) {
		scene_shader.enable_fp32_shader_group();
	}

	if (in_feature_bits.has_flag(FEATURE_FP16_BIT)) {
		scene_shader.enable_fp16_shader_group();
	}

	if (in_feature_bits.has_flag(FEATURE_MULTIVIEW_BIT)) {
		scene_shader.enable_multiview_shader_group();
	}

	if (in_feature_bits.has_flag(FEATURE_VRS_BIT)) {
		gi.enable_vrs_shader_group();
	}
}

String RenderForwardMobile::get_name() const {
	return "forward_mobile";
}

bool RenderForwardMobile::free(RID in_rid) {
	if (RendererSceneRenderRD::free(in_rid)) {
		return true;
	}
	return false;
}

void RenderForwardMobile::update() {
	RendererSceneRenderRD::update();
	_update_global_pipeline_data_requirements_from_project();
	_update_global_pipeline_data_requirements_from_light_storage();
}

/* Render functions */

RenderingDevice::DataFormat RenderForwardMobile::_render_buffers_get_preferred_color_format() {
	// Using 32bit buffers enables AFBC on mobile devices which should have a definite performance improvement (MALI G710 and newer support this on 64bit RTs)
	return RenderingDevice::DATA_FORMAT_A2B10G10R10_UNORM_PACK32;
}

bool RenderForwardMobile::_render_buffers_can_be_storage() {
	// Doesn't support storage
	return false;
}

RID RenderForwardMobile::_setup_render_pass_uniform_set(RenderListType in_render_list, const RenderDataRD *in_render_data, bool in_is_multiview, RID in_radiance_texture, const RendererRD::MaterialStorage::Samplers &in_samplers, bool in_use_directional_shadow_atlas, uint32_t in_pass_offset) {
	RendererRD::LightStorage *light_storage = RendererRD::LightStorage::get_singleton();
	RendererRD::TextureStorage *texture_storage = RendererRD::TextureStorage::get_singleton();

	bool is_multiview = in_is_multiview;

	Ref<RenderBufferDataForwardMobile> rb_data;
	Ref<RenderSceneBuffersRD> rb;
	if (in_render_data && in_render_data->render_buffers.is_valid()) {
		rb = in_render_data->render_buffers;
		if (rb->has_custom_data(RB_SCOPE_MOBILE)) {
			// Our forward mobile custom data buffer will only be available when we're rendering our normal view.
			// This will not be available when rendering reflection probes.
			rb_data = rb->get_custom_data(RB_SCOPE_MOBILE);
		}
	}

	// default render buffer and scene state uniform set
	// loaded into set 1

	thread_local LocalVector<RenderingDevice::Uniform> uniforms;
	uniforms.clear();

	{
		RenderingDevice::Uniform u;
		u.binding = 0;
		u.uniform_type = RenderingDevice::UNIFORM_TYPE_UNIFORM_BUFFER_DYNAMIC;
		// Negative on purpose. We've created multiple uniform_buffers by calling prepare_for_upload()
		// many times in a row, now we must reference those.
		// We use 0u - in_pass_offset instead of -in_pass_offset to make MSVC warnings shut up.
		// See the "Tricks" section of MultiUmaBuffer documentation.
		u.append_id(scene_state.uniform_buffers._get(uint32_t(0u - in_pass_offset)));
		uniforms.push_back(u);
	}

	{
		RenderingDevice::Uniform u;
		u.binding = 1;
		u.uniform_type = RenderingDevice::UNIFORM_TYPE_STORAGE_BUFFER_DYNAMIC;
		if (scene_state.instance_buffer[in_render_list].get_size(0u) == 0u) {
			// Any buffer will do since it's not used, so just create one.
			// We can't use scene_shader.default_vec4_xform_buffer because it's not dynamic.
			scene_state.instance_buffer[in_render_list].set_storage_size(0u, INSTANCE_DATA_BUFFER_MIN_SIZE * sizeof(SceneState::InstanceData));
			scene_state.instance_buffer[in_render_list].prepare_for_upload();
		}
		RID instance_buffer = scene_state.instance_buffer[in_render_list]._get(0u);
		u.append_id(instance_buffer);
		uniforms.push_back(u);
	}

	{
		RID radiance_texture;
		if (in_radiance_texture.is_valid()) {
			radiance_texture = in_radiance_texture;
		} else {
			radiance_texture = texture_storage->texture_rd_get_default(is_using_radiance_octmap_array() ? RendererRD::TextureStorage::DEFAULT_RD_TEXTURE_2D_ARRAY_BLACK : RendererRD::TextureStorage::DEFAULT_RD_TEXTURE_BLACK);
		}
		RenderingDevice::Uniform u;
		u.binding = 2;
		u.uniform_type = RenderingDevice::UNIFORM_TYPE_TEXTURE;
		u.append_id(radiance_texture);
		uniforms.push_back(u);
	}

	{
		RID ref_texture = (in_render_data && in_render_data->reflection_atlas.is_valid()) ? light_storage->reflection_atlas_get_texture(in_render_data->reflection_atlas) : RID();
		RenderingDevice::Uniform u;
		u.binding = 3;
		u.uniform_type = RenderingDevice::UNIFORM_TYPE_TEXTURE;
		if (ref_texture.is_valid()) {
			u.append_id(ref_texture);
		} else {
			u.append_id(texture_storage->texture_rd_get_default(RendererRD::TextureStorage::DEFAULT_RD_TEXTURE_2D_ARRAY_BLACK));
		}
		uniforms.push_back(u);
	}

	{
		RenderingDevice::Uniform u;
		u.binding = 4;
		u.uniform_type = RenderingDevice::UNIFORM_TYPE_TEXTURE;
		RID texture;
		if (in_render_data && in_render_data->shadow_atlas.is_valid()) {
			texture = light_storage->shadow_atlas_get_texture(in_render_data->shadow_atlas);
		}
		if (!texture.is_valid()) {
			texture = texture_storage->texture_rd_get_default(RendererRD::TextureStorage::DEFAULT_RD_TEXTURE_DEPTH);
		}
		u.append_id(texture);
		uniforms.push_back(u);
	}
	{
		RenderingDevice::Uniform u;
		u.binding = 5;
		u.uniform_type = RenderingDevice::UNIFORM_TYPE_TEXTURE;
		if (in_use_directional_shadow_atlas && light_storage->directional_shadow_get_texture().is_valid()) {
			u.append_id(light_storage->directional_shadow_get_texture());
		} else {
			u.append_id(texture_storage->texture_rd_get_default(RendererRD::TextureStorage::DEFAULT_RD_TEXTURE_DEPTH));
		}
		uniforms.push_back(u);
	}

	/* we have limited ability to keep textures like this so we're moving this to a set we change before drawing geometry and just pushing the needed texture in */
	{
		Vector<RID> textures;
		textures.resize(scene_state.max_lightmaps * 2);

		RID default_tex = texture_storage->texture_rd_get_default(RendererRD::TextureStorage::DEFAULT_RD_TEXTURE_2D_ARRAY_WHITE);
		for (uint32_t i = 0; i < scene_state.max_lightmaps * 2; i++) {
			uint32_t current_lightmap_index = i < scene_state.max_lightmaps ? i : i - scene_state.max_lightmaps;

			if (in_render_data && current_lightmap_index < in_render_data->lightmaps->size()) {
				RID base = light_storage->lightmap_instance_get_lightmap((*in_render_data->lightmaps)[current_lightmap_index]);
				RID texture;

				if (i < scene_state.max_lightmaps) {
					// Lightmap
					texture = light_storage->lightmap_get_texture(base);
				} else {
					// Shadowmask
					texture = light_storage->shadowmask_get_texture(base);
				}

				if (texture.is_valid()) {
					RID rd_texture = texture_storage->texture_get_rd_texture(texture);
					textures.write[i] = rd_texture;
					continue;
				}
			}

			textures.write[i] = default_tex;
		}
		RenderingDevice::Uniform u(RenderingDevice::UNIFORM_TYPE_TEXTURE, 6, textures);
		uniforms.push_back(u);
	}

	/*
	{
		RenderingDevice::Uniform u;
		u.binding = 7;
		u.uniform_type = RenderingDevice::UNIFORM_TYPE_TEXTURE;
		u.ids.resize(MAX_VOXEL_GI_INSTANCESS);
		RID default_tex = texture_storage->texture_rd_get_default(RendererRD::TextureStorage::DEFAULT_RD_TEXTURE_3D_WHITE);
		for (int i = 0; i < MAX_VOXEL_GI_INSTANCESS; i++) {
			if (i < (int)in_voxel_gi_instances.size()) {
				RID tex = gi.voxel_gi_instance_get_texture(in_voxel_gi_instances[i]);
				if (!tex.is_valid()) {
					tex = default_tex;
				}
				u.ids.write[i] = tex;
			} else {
				u.ids.write[i] = default_tex;
			}
		}

		uniforms.push_back(u);
	}
	*/

	{
		RenderingDevice::Uniform u;
		u.binding = 9;
		u.uniform_type = RenderingDevice::UNIFORM_TYPE_TEXTURE;
		RID texture;
		if (rb.is_valid() && rb->has_texture(RB_SCOPE_BUFFERS, RB_TEX_BACK_DEPTH)) {
			texture = rb->get_texture(RB_SCOPE_BUFFERS, RB_TEX_BACK_DEPTH);
		} else if (is_multiview) {
			texture = texture_storage->texture_rd_get_default(RendererRD::TextureStorage::DEFAULT_RD_TEXTURE_2D_ARRAY_DEPTH);
		} else {
			texture = texture_storage->texture_rd_get_default(RendererRD::TextureStorage::DEFAULT_RD_TEXTURE_DEPTH);
		}
		u.append_id(texture);
		uniforms.push_back(u);
	}
	{
		RenderingDevice::Uniform u;
		u.binding = 10;
		u.uniform_type = RenderingDevice::UNIFORM_TYPE_TEXTURE;
		RID texture = rb_data.is_valid() ? rb->get_back_buffer_texture() : RID();
		if (texture.is_null()) {
			if (is_multiview) {
				texture = texture_storage->texture_rd_get_default(RendererRD::TextureStorage::DEFAULT_RD_TEXTURE_2D_ARRAY_DEPTH);
			} else {
				texture = texture_storage->texture_rd_get_default(RendererRD::TextureStorage::DEFAULT_RD_TEXTURE_BLACK);
			}
		}
		u.append_id(texture);
		uniforms.push_back(u);
	}

	{
		RenderingDevice::Uniform u;
		u.binding = 11;
		u.uniform_type = RenderingDevice::UNIFORM_TYPE_SAMPLER;
		RID sampler;
		switch (decals_get_filter()) {
			case RenderingSystemEnums::DECAL_FILTER_NEAREST: {
				sampler = in_samplers.get_sampler(RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_NEAREST, RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED);
			} break;
			case RenderingSystemEnums::DECAL_FILTER_LINEAR: {
				sampler = in_samplers.get_sampler(RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_LINEAR, RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED);
			} break;
			case RenderingSystemEnums::DECAL_FILTER_NEAREST_MIPMAPS: {
				sampler = in_samplers.get_sampler(RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_NEAREST_WITH_MIPMAPS, RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED);
			} break;
			case RenderingSystemEnums::DECAL_FILTER_LINEAR_MIPMAPS: {
				sampler = in_samplers.get_sampler(RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_LINEAR_WITH_MIPMAPS, RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED);
			} break;
			case RenderingSystemEnums::DECAL_FILTER_NEAREST_MIPMAPS_ANISOTROPIC: {
				sampler = in_samplers.get_sampler(RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_NEAREST_WITH_MIPMAPS_ANISOTROPIC, RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED);
			} break;
			case RenderingSystemEnums::DECAL_FILTER_LINEAR_MIPMAPS_ANISOTROPIC: {
				sampler = in_samplers.get_sampler(RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_LINEAR_WITH_MIPMAPS_ANISOTROPIC, RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED);
			} break;
		}

		u.append_id(sampler);
		uniforms.push_back(u);
	}

	{
		RenderingDevice::Uniform u;
		u.binding = 12;
		u.uniform_type = RenderingDevice::UNIFORM_TYPE_SAMPLER;
		RID sampler;
		switch (light_projectors_get_filter()) {
			case RenderingSystemEnums::LIGHT_PROJECTOR_FILTER_NEAREST: {
				sampler = in_samplers.get_sampler(RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_NEAREST, RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED);
			} break;
			case RenderingSystemEnums::LIGHT_PROJECTOR_FILTER_LINEAR: {
				sampler = in_samplers.get_sampler(RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_LINEAR, RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED);
			} break;
			case RenderingSystemEnums::LIGHT_PROJECTOR_FILTER_NEAREST_MIPMAPS: {
				sampler = in_samplers.get_sampler(RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_NEAREST_WITH_MIPMAPS, RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED);
			} break;
			case RenderingSystemEnums::LIGHT_PROJECTOR_FILTER_LINEAR_MIPMAPS: {
				sampler = in_samplers.get_sampler(RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_LINEAR_WITH_MIPMAPS, RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED);
			} break;
			case RenderingSystemEnums::LIGHT_PROJECTOR_FILTER_NEAREST_MIPMAPS_ANISOTROPIC: {
				sampler = in_samplers.get_sampler(RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_NEAREST_WITH_MIPMAPS_ANISOTROPIC, RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED);
			} break;
			case RenderingSystemEnums::LIGHT_PROJECTOR_FILTER_LINEAR_MIPMAPS_ANISOTROPIC: {
				sampler = in_samplers.get_sampler(RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_LINEAR_WITH_MIPMAPS_ANISOTROPIC, RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED);
			} break;
		}

		u.append_id(sampler);
		uniforms.push_back(u);
	}

	in_samplers.append_uniforms(uniforms, 13);

#ifdef MODULE_TEXTURE_STREAMING_ENABLED
	{
		RenderingDevice::Uniform u;
		u.binding = 25;
		u.uniform_type = RenderingDevice::UNIFORM_TYPE_STORAGE_BUFFER;
		RID instance_buffer = TextureStreaming::get_singleton()->feedback_buffer_get_uniform_rid();
		if (instance_buffer.is_null()) {
			instance_buffer = scene_shader.default_material_feedback_buffer;
		}
		u.append_id(instance_buffer);
		uniforms.push_back(u);
	}
#endif // MODULE_TEXTURE_STREAMING_ENABLED

	return UniformSetCacheRD::get_singleton()->get_cache_vec(scene_shader.get_default_shader_rd(is_multiview), RENDER_PASS_UNIFORM_SET, uniforms);
}

void RenderForwardMobile::_setup_lightmaps(const RenderDataRD *in_render_data, const PagedArray<RID> &in_lightmaps, const Transform3D &in_cam_transform) {
	RendererRD::LightStorage *light_storage = RendererRD::LightStorage::get_singleton();

	// This probably needs to change...
	scene_state.lightmaps_used = 0;
	for (int i = 0; i < (int)in_lightmaps.size(); i++) {
		if (i >= (int)scene_state.max_lightmaps) {
			break;
		}

		RID lightmap = light_storage->lightmap_instance_get_lightmap(in_lightmaps[i]);

		// Transform (for directional lightmaps).
		Basis to_lm = light_storage->lightmap_instance_get_transform(in_lightmaps[i]).basis.inverse() * in_cam_transform.basis;
		to_lm = to_lm.inverse().transposed(); //will transform normals
		RendererRD::MaterialStorage::store_transform_3x3(to_lm, scene_state.lightmaps[i].normal_xform_and_specular_intensity);

		// Light texture size.
		Vector2i lightmap_size = light_storage->lightmap_get_light_texture_size(lightmap);
		scene_state.lightmaps[i].texture_size[0] = lightmap_size[0];
		scene_state.lightmaps[i].texture_size[1] = lightmap_size[1];

		// Exposure.
		scene_state.lightmaps[i].exposure_normalization = 1.0;
		scene_state.lightmaps[i].flags = light_storage->lightmap_get_shadowmask_mode(lightmap);
		if (in_render_data->camera_attributes.is_valid()) {
			float baked_exposure = light_storage->lightmap_get_baked_exposure_normalization(lightmap);
			float enf = RSG::camera_attributes->camera_attributes_get_exposure_normalization_factor(in_render_data->camera_attributes);
			scene_state.lightmaps[i].exposure_normalization = enf / baked_exposure;
		}

		scene_state.lightmap_ids[i] = in_lightmaps[i];
		scene_state.lightmap_has_sh[i] = light_storage->lightmap_uses_spherical_harmonics(lightmap);

		float &specular_intensity = scene_state.lightmaps[i].normal_xform_and_specular_intensity[3];
		specular_intensity = light_storage->lightmap_get_specular_intensity(lightmap);
		scene_state.lightmap_has_specular[i] = scene_state.lightmap_has_sh[i] && (specular_intensity > 0.0f);

		scene_state.lightmaps_used++;
	}
	if (scene_state.lightmaps_used > 0) {
		RenderingDevice::get_singleton()->buffer_update(scene_state.lightmap_buffer, 0, sizeof(LightmapData) * scene_state.lightmaps_used, scene_state.lightmaps);
	}
}

void RenderForwardMobile::_pre_opaque_render(RenderDataRD *in_render_data) {
	RendererRD::LightStorage *light_storage = RendererRD::LightStorage::get_singleton();

	RENDER_TIMESTAMP("Setup Shadows");

	in_render_data->cube_shadows.clear();
	in_render_data->shadows.clear();
	in_render_data->directional_shadows.clear();

	float lod_distance_multiplier = in_render_data->scene_data->cam_projection.get_lod_multiplier();
	{
		for (int i = 0; i < in_render_data->render_shadow_count; i++) {
			RID li = in_render_data->render_shadows[i].light;
			RID base = light_storage->light_instance_get_base_light(li);

			if (light_storage->light_get_type(base) == RenderingSystemEnums::LIGHT_DIRECTIONAL) {
				in_render_data->directional_shadows.push_back(i);
			} else if (light_storage->light_get_type(base) == RenderingSystemEnums::LIGHT_OMNI && light_storage->light_omni_get_shadow_mode(base) == RenderingSystemEnums::LIGHT_OMNI_SHADOW_CUBE) {
				in_render_data->cube_shadows.push_back(i);
			} else {
				in_render_data->shadows.push_back(i);
			}
		}

		//cube shadows are rendered in their own way
		for (const int &index : in_render_data->cube_shadows) {
			_render_shadow_pass(in_render_data->render_shadows[index].light, in_render_data->shadow_atlas, in_render_data->render_shadows[index].pass, in_render_data->render_shadows[index].instances, lod_distance_multiplier, in_render_data->scene_data->screen_mesh_lod_threshold, true, true, true, in_render_data->render_info, in_render_data->scene_data->cam_transform);
		}

		if (in_render_data->directional_shadows.size()) {
			//open the pass for directional shadows
			light_storage->update_directional_shadow_atlas();
			RenderingDevice::get_singleton()->draw_list_begin(light_storage->direction_shadow_get_fb(), RenderingDevice::DRAW_CLEAR_DEPTH, Vector<Color>(), 0.0f);
			RenderingDevice::get_singleton()->draw_list_end();
		}
	}

	bool render_shadows = in_render_data->directional_shadows.size() || in_render_data->shadows.size();

	//prepare shadow rendering
	if (render_shadows) {
		RENDER_TIMESTAMP("Render Shadows");

		_render_shadow_begin();

		//render directional shadows
		for (uint32_t i = 0; i < in_render_data->directional_shadows.size(); i++) {
			_render_shadow_pass(in_render_data->render_shadows[in_render_data->directional_shadows[i]].light, in_render_data->shadow_atlas, in_render_data->render_shadows[in_render_data->directional_shadows[i]].pass, in_render_data->render_shadows[in_render_data->directional_shadows[i]].instances, lod_distance_multiplier, in_render_data->scene_data->screen_mesh_lod_threshold, false, i == in_render_data->directional_shadows.size() - 1, false, in_render_data->render_info, in_render_data->scene_data->cam_transform);
		}
		//render positional shadows
		for (uint32_t i = 0; i < in_render_data->shadows.size(); i++) {
			_render_shadow_pass(in_render_data->render_shadows[in_render_data->shadows[i]].light, in_render_data->shadow_atlas, in_render_data->render_shadows[in_render_data->shadows[i]].pass, in_render_data->render_shadows[in_render_data->shadows[i]].instances, lod_distance_multiplier, in_render_data->scene_data->screen_mesh_lod_threshold, i == 0, i == in_render_data->shadows.size() - 1, true, in_render_data->render_info, in_render_data->scene_data->cam_transform);
		}

		_render_shadow_process();

		_render_shadow_end();
	}
}

void RenderForwardMobile::_render_scene(RenderDataRD *in_render_data, const Color &in_default_bg_color) {
	RendererRD::LightStorage *light_storage = RendererRD::LightStorage::get_singleton();
	RendererRD::TextureStorage *texture_storage = RendererRD::TextureStorage::get_singleton();

	RETURN_IF_NULL(in_render_data);

	Ref<RenderSceneBuffersRD> rb = in_render_data->render_buffers;
	RETURN_IF(rb.is_null());

	Ref<RenderBufferDataForwardMobile> rb_data;
	if (rb->has_custom_data(RB_SCOPE_MOBILE)) {
		// Our forward mobile custom data buffer will only be available when we're rendering our normal view.
		// This will not be available when rendering reflection probes.
		rb_data = rb->get_custom_data(RB_SCOPE_MOBILE);
	}
	bool is_reflection_probe = in_render_data->reflection_probe.is_valid();
	bool is_multiview = rb->get_view_count() > 1;

	RENDER_TIMESTAMP("Prepare 3D Scene");

	_update_vrs(rb);

	if (rb->has_texture(RB_SCOPE_VRS, RB_TEXTURE)) {
		global_pipeline_data_required.use_vrs = true;
	}

	RENDER_TIMESTAMP("Setup 3D Scene");

	bool has_depth_texture_override = false;
	bool supports_depth_resolve = RenderingDevice::get_singleton()->has_feature(RenderingDevice::SUPPORTS_FRAMEBUFFER_DEPTH_RESOLVE);

	RID render_target = rb->get_render_target();
	if (render_target.is_valid()) {
		in_render_data->scene_data->calculate_motion_vectors = texture_storage->render_target_get_override_velocity(render_target).is_valid();
		has_depth_texture_override = texture_storage->render_target_get_override_depth(render_target).is_valid();
	} else {
		in_render_data->scene_data->calculate_motion_vectors = false;
	}

	in_render_data->scene_data->directional_light_count = 0;
	in_render_data->scene_data->opaque_prepass_threshold = 0.0;

	// We can only use our full subpass approach if we're:
	// - not reading from SCREEN_TEXTURE/DEPTH_TEXTURE
	// - not using ssr/sss (currently not supported)
	// - not using glow or other post effects (can't do 4th subpass)
	// - rendering to a half sized render buffer (can't do 4th subpass)
	// We'll need to restrict how far we're going with subpasses based on this.

	Size2i screen_size;
	RID framebuffer;
	bool reverse_cull = in_render_data->scene_data->cam_transform.basis.determinant() < 0;
	bool merge_transparent_pass = true; // If true: we can do our transparent pass in the same pass as our opaque pass.
	bool using_subpass_post_process = true; // If true: we can do our post processing in a subpass
	RendererRD::MaterialStorage::Samplers samplers;
	bool hdr_render_target = false;

	RenderingSystemEnums::ViewportMSAA msaa = rb->get_msaa_3d();
	bool use_msaa = msaa != RenderingSystemEnums::VIEWPORT_MSAA_DISABLED;
	bool resolve_depth_buffer = (use_msaa && has_depth_texture_override); // We'll check more conditions later.

	bool ce_has_post_opaque = _has_compositor_effect(RenderingSystemEnums::COMPOSITOR_EFFECT_CALLBACK_TYPE_POST_OPAQUE, in_render_data);
	bool ce_has_pre_transparent = _has_compositor_effect(RenderingSystemEnums::COMPOSITOR_EFFECT_CALLBACK_TYPE_PRE_TRANSPARENT, in_render_data);
	bool ce_has_post_transparent = _has_compositor_effect(RenderingSystemEnums::COMPOSITOR_EFFECT_CALLBACK_TYPE_POST_TRANSPARENT, in_render_data);

	if (ce_has_post_opaque) {
		// As we're doing opaque and sky in subpasses we don't support this *yet*
		PRINT_WARNING_ONCE("Post opaque rendering effect callback is not supported in the mobile renderer");
	}

	// Using RenderingEffects limits our ability to do subpasses..
	if (ce_has_pre_transparent) {
		merge_transparent_pass = false;
		using_subpass_post_process = false;
	}
	if (ce_has_post_transparent) {
		using_subpass_post_process = false;
	}

	if (use_msaa && _compositor_effects_has_flag(in_render_data, RenderingSystemEnums::COMPOSITOR_EFFECT_FLAG_ACCESS_RESOLVED_DEPTH, RenderingSystemEnums::COMPOSITOR_EFFECT_CALLBACK_TYPE_ANY)) {
		// We'll be able to do this when we finish PR #78598
		PRINT_WARNING_ONCE("Depth buffer resolve for rendering effect callback is not supported in the mobile renderer");
	}

	// We don't need to check resolve color flag, it will be resolved for transparent passes regardless.

	bool using_shadows = true;

	if (in_render_data->reflection_probe.is_valid()) {
		if (!RSG::light_storage->reflection_probe_renders_shadows(light_storage->reflection_probe_instance_get_probe(in_render_data->reflection_probe))) {
			using_shadows = false;
		}
	} else {
		//do not render reflections when rendering a reflection probe
		light_storage->update_reflection_probe_buffer(in_render_data, *in_render_data->reflection_probes, in_render_data->scene_data->cam_transform.affine_inverse(), in_render_data->environment);
	}

	// Update light and decal buffer first so we know what lights and decals are safe to pair with.
	uint32_t directional_light_count = 0;
	uint32_t positional_light_count = 0;
	light_storage->update_light_buffers(in_render_data, *in_render_data->lights, in_render_data->scene_data->cam_transform, in_render_data->shadow_atlas, using_shadows, directional_light_count, positional_light_count, in_render_data->directional_light_soft_shadows);
	texture_storage->update_decal_buffer(*in_render_data->decals, in_render_data->scene_data->cam_transform);

	in_render_data->directional_light_count = directional_light_count;

	// Lightmaps need to be set up before _fill_render_list as it depends on them.
	_setup_lightmaps(in_render_data, *in_render_data->lightmaps, in_render_data->scene_data->cam_transform);

	// fill our render lists early so we can find out if we use various features
	_fill_render_list(RENDER_LIST_OPAQUE, in_render_data, PASS_MODE_COLOR);
	if (scene_state.used_opaque_stencil) {
		render_list[RENDER_LIST_OPAQUE].sort_by_key_and_stencil();
	} else {
		render_list[RENDER_LIST_OPAQUE].sort_by_key();
	}
	render_list[RENDER_LIST_ALPHA].sort_by_reverse_depth_and_priority();

	_fill_instance_data(RENDER_LIST_OPAQUE);
	_fill_instance_data(RENDER_LIST_ALPHA);

	const uint64_t camera_cull_run = _cull_camera_multimeshes(*in_render_data->scene_data);

	if (in_render_data->render_info) {
		in_render_data->render_info->info[RenderingSystemEnums::VIEWPORT_RENDER_INFO_TYPE_VISIBLE][RenderingSystemEnums::VIEWPORT_RENDER_INFO_DRAW_CALLS_IN_FRAME] = in_render_data->instances->size();
		in_render_data->render_info->info[RenderingSystemEnums::VIEWPORT_RENDER_INFO_TYPE_VISIBLE][RenderingSystemEnums::VIEWPORT_RENDER_INFO_OBJECTS_IN_FRAME] = in_render_data->instances->size();
	}

	if (is_reflection_probe) {
		uint32_t resolution = light_storage->reflection_probe_instance_get_resolution(in_render_data->reflection_probe);
		screen_size.x = resolution;
		screen_size.y = resolution;

		framebuffer = light_storage->reflection_probe_instance_get_framebuffer(in_render_data->reflection_probe, in_render_data->reflection_probe_pass);

		if (light_storage->reflection_probe_is_interior(light_storage->reflection_probe_instance_get_probe(in_render_data->reflection_probe))) {
			in_render_data->environment = RID(); //no environment on interiors
		}

		reverse_cull = true;
		merge_transparent_pass = true; // we ignore our screen/depth texture here
		using_subpass_post_process = false; // not applicable at all for reflection probes.
		samplers = RendererRD::MaterialStorage::get_singleton()->samplers_rd_get_default();

		// Indicate pipelines for reflection probes are required.
		global_pipeline_data_required.use_reflection_probes = true;
	} else if (rb_data.is_valid()) {
		// setup rendering to render buffer
		screen_size = in_render_data->render_buffers->get_internal_size();

		if (rb->get_scaling_3d_mode() != RenderingSystemEnums::VIEWPORT_SCALING_3D_MODE_OFF) {
			// can't do blit subpass because we're scaling
			using_subpass_post_process = false;
		} else if (in_render_data->environment.is_valid() && (environment_get_glow_enabled(in_render_data->environment) || RSG::camera_attributes->camera_attributes_uses_auto_exposure(in_render_data->camera_attributes) || RSG::camera_attributes->camera_attributes_uses_dof(in_render_data->camera_attributes) || environment_get_background(in_render_data->environment) == RenderingSystemEnums::ENV_BG_CANVAS)) {
			// can't do blit subpass because we're using post processes
			using_subpass_post_process = false;
		}

		if (rb->get_screen_space_aa() != RenderingSystemEnums::VIEWPORT_SCREEN_SPACE_AA_DISABLED) {
			// Can't do blit subpass because we're using screen space AA.
			using_subpass_post_process = false;
		}

		if (use_msaa && in_render_data->environment.is_valid() && RSG::camera_attributes->camera_attributes_uses_dof(in_render_data->camera_attributes)) {
			// Need to resolve depth texture for DOF when using MSAA.
			scene_state.used_depth_texture = true;
			resolve_depth_buffer = true;
		}

		if (scene_state.used_screen_texture || scene_state.used_depth_texture) {
			// can't use our last two subpasses because we're reading from screen texture or depth texture
			merge_transparent_pass = false;
			using_subpass_post_process = false;
		}

		if (use_msaa && (global_surface_data.depth_texture_used || scene_state.used_depth_texture)) {
			resolve_depth_buffer = true;
		}

		if (using_subpass_post_process) {
			// We can do all in one go.
			framebuffer = rb_data->get_color_fbs(RenderBufferDataForwardMobile::FB_CONFIG_RENDER_AND_POST_PASS, resolve_depth_buffer && supports_depth_resolve);
			global_pipeline_data_required.use_subpass_post_pass = true;
		} else {
			// We separate things out.
			framebuffer = rb_data->get_color_fbs(RenderBufferDataForwardMobile::FB_CONFIG_RENDER_PASS, resolve_depth_buffer && supports_depth_resolve);
			global_pipeline_data_required.use_separate_post_pass = true;
		}
		samplers = rb->get_samplers();

		hdr_render_target = RendererRD::TextureStorage::get_singleton()->render_target_is_using_hdr(rb->get_render_target());
		if (hdr_render_target) {
			global_pipeline_data_required.use_hdr_render_target = true;
		} else {
			global_pipeline_data_required.use_ldr_render_target = true;
		}
	} else {
		RETURN_AFTER_ERROR(); //bug?
	}

	if (render_target.is_valid()) {
		// Set subsampled images as not allowed on this render target, if we are using incompatible rendering features.
		bool has_vrs_texture = rb_data.is_valid() && rb_data->get_vrs_texture().is_valid();
		texture_storage->render_target_set_subsampled_allowed(render_target, using_subpass_post_process && has_vrs_texture);
	}

	if (in_render_data->scene_data->view_count > 1) {
		global_pipeline_data_required.use_multiview = true;
	}

	if (scene_state.used_lightmap) {
		global_pipeline_data_required.use_lightmaps = true;
	}

	if (global_surface_data.screen_texture_used || global_surface_data.depth_texture_used) {
		if (rb_data.is_valid()) {
			// Just called to create the framebuffer since we know we will need it later.
			rb_data->get_color_fbs(RenderBufferDataForwardMobile::FB_CONFIG_RENDER_PASS);
		}
		global_pipeline_data_required.use_separate_post_pass = true;
	}

	_update_dirty_geometry_pipelines();

	in_render_data->scene_data->emissive_exposure_normalization = -1.0;

	RenderingDevice::get_singleton()->draw_command_begin_label("Render Setup");

	_setup_environment(in_render_data, is_reflection_probe, screen_size, screen_size, in_default_bg_color, false);

	// May have changed due to the above (light buffer enlarged, as an example).
	_update_render_base_uniform_set();

	RenderingDevice::get_singleton()->draw_command_end_label(); // Render Setup

	// setup environment
	RID radiance_texture;
	bool draw_sky = false;
	bool draw_sky_fog_only = false;
	// We invert luminance_multiplier for sky so that we can combine it with exposure value.
	float inverse_luminance_multiplier = 1.0 / rb->get_luminance_multiplier();
	float sky_luminance_multiplier = 1.0 / 2.0; // Hardcoded since sky always uses LDR in the mobile renderer
	float sky_brightness_multiplier = 1.0;

	Color clear_color = in_default_bg_color;
	bool load_color = false;
	bool copy_canvas = false;
	bool use_ambient_cubemap = false;
	bool use_reflection_cubemap = false;
	bool use_reflection_color = false;

	if (get_debug_draw_mode() == RenderingSystemEnums::VIEWPORT_DEBUG_DRAW_OVERDRAW) {
		clear_color = Color(0, 0, 0, 1); //in overdraw mode, BG should always be black
	} else if (is_environment(in_render_data->environment)) {
		RenderingSystemEnums::EnvironmentAmbientSource ambient_source = environment_get_ambient_source(in_render_data->environment);
		RenderingSystemEnums::EnvironmentBG bg_mode = environment_get_background(in_render_data->environment);
		float bg_energy_multiplier = environment_get_bg_energy_multiplier(in_render_data->environment);
		bg_energy_multiplier *= environment_get_bg_intensity(in_render_data->environment);
		RenderingSystemEnums::EnvironmentReflectionSource reflection_source = environment_get_reflection_source(in_render_data->environment);
		use_ambient_cubemap = (ambient_source == RenderingSystemEnums::ENV_AMBIENT_SOURCE_BG && bg_mode == RenderingSystemEnums::ENV_BG_SKY) || ambient_source == RenderingSystemEnums::ENV_AMBIENT_SOURCE_SKY;
		use_reflection_cubemap = (reflection_source == RenderingSystemEnums::ENV_REFLECTION_SOURCE_BG && bg_mode == RenderingSystemEnums::ENV_BG_SKY) || reflection_source == RenderingSystemEnums::ENV_REFLECTION_SOURCE_SKY;
		use_reflection_color = (reflection_source == RenderingSystemEnums::ENV_REFLECTION_SOURCE_BG && bg_mode == RenderingSystemEnums::ENV_BG_COLOR) || (reflection_source == RenderingSystemEnums::ENV_REFLECTION_SOURCE_BG && bg_mode == RenderingSystemEnums::ENV_BG_CLEAR_COLOR);

		if (in_render_data->camera_attributes.is_valid()) {
			bg_energy_multiplier *= RSG::camera_attributes->camera_attributes_get_exposure_normalization_factor(in_render_data->camera_attributes);
		}

		switch (bg_mode) {
			case RenderingSystemEnums::ENV_BG_CLEAR_COLOR:
			case RenderingSystemEnums::ENV_BG_COLOR: {
				clear_color = bg_mode == RenderingSystemEnums::ENV_BG_CLEAR_COLOR ? in_default_bg_color : environment_get_bg_color(in_render_data->environment);

				if (!in_render_data->transparent_bg && environment_get_fog_enabled(in_render_data->environment)) {
					draw_sky_fog_only = true;
					RendererRD::MaterialStorage::get_singleton()->material_set_param(sky.sky_scene_state.fog_material, "clear_color", Variant(clear_color));
				}

				clear_color = clear_color.srgb_to_linear();
				clear_color.r *= bg_energy_multiplier;
				clear_color.g *= bg_energy_multiplier;
				clear_color.b *= bg_energy_multiplier;
			} break;
			case RenderingSystemEnums::ENV_BG_SKY: {
				draw_sky = !in_render_data->transparent_bg;
			} break;
			case RenderingSystemEnums::ENV_BG_CANVAS: {
				if (rb_data.is_valid()) {
					copy_canvas = true;
				}
			} break;
			case RenderingSystemEnums::ENV_BG_KEEP: {
				load_color = true;
			} break;
			case RenderingSystemEnums::ENV_BG_CAMERA_FEED: {
			} break;
			default: {
			}
		}

		// setup sky if used for ambient, reflections, or background
		if (draw_sky || draw_sky_fog_only || (reflection_source == RenderingSystemEnums::ENV_REFLECTION_SOURCE_BG && bg_mode == RenderingSystemEnums::ENV_BG_SKY) || reflection_source == RenderingSystemEnums::ENV_REFLECTION_SOURCE_SKY || ambient_source == RenderingSystemEnums::ENV_AMBIENT_SOURCE_SKY) {
			RENDER_TIMESTAMP("Setup Sky");
			RenderingDevice::get_singleton()->draw_command_begin_label("Setup Sky");

			sky.setup_sky(in_render_data, screen_size);

			sky_brightness_multiplier *= bg_energy_multiplier;

			RID sky_rid = environment_get_sky(in_render_data->environment);
			if (sky_rid.is_valid()) {
				sky.update_radiance_buffers(rb, in_render_data->environment, in_render_data->scene_data->cam_transform.origin, time, sky_luminance_multiplier, sky_brightness_multiplier);
				radiance_texture = sky.sky_get_radiance_texture_rd(sky_rid);
			} else {
				// do not try to draw sky if invalid
				draw_sky = false;
			}

			if (draw_sky || draw_sky_fog_only) {
				// update sky half/quarter res buffers (if required)
				sky.update_res_buffers(rb, in_render_data->environment, time, sky_luminance_multiplier, sky_brightness_multiplier);
			}
			RenderingDevice::get_singleton()->draw_command_end_label(); // Setup Sky
		}

		if (bg_mode != RenderingSystemEnums::ENV_BG_CLEAR_COLOR && bg_mode != RenderingSystemEnums::ENV_BG_COLOR) {
			clear_color = clear_color.srgb_to_linear();
		}
	} else {
		clear_color = in_default_bg_color.srgb_to_linear();
	}

	// After this point clear_color has linear encoding.

	// We don't have access to any rendered buffers but we may be able to effect mesh data...
	_process_compositor_effects(RenderingSystemEnums::COMPOSITOR_EFFECT_CALLBACK_TYPE_PRE_OPAQUE, in_render_data);

	_pre_opaque_render(in_render_data);

	SceneShaderForwardMobile::ShaderSpecialization base_specialization = scene_shader.default_specialization;

	{
		base_specialization.use_directional_soft_shadows = in_render_data->directional_light_count > 0 ? in_render_data->directional_light_soft_shadows : false;
		base_specialization.directional_lights = SceneShaderForwardMobile::shader_count_for(in_render_data->directional_light_count);
		base_specialization.directional_light_blend_splits = light_storage->get_directional_light_blend_splits(in_render_data->directional_light_count);

		if (!is_environment(in_render_data->environment) || !environment_get_fog_enabled(in_render_data->environment)) {
			base_specialization.disable_fog = true;
			base_specialization.use_fog_aerial_perspective = false;
			base_specialization.use_fog_sun_scatter = false;
			base_specialization.use_fog_height_density = false;
			base_specialization.use_depth_fog = false;
		} else {
			base_specialization.disable_fog = false;
			base_specialization.use_fog_aerial_perspective = environment_get_fog_aerial_perspective(in_render_data->environment) > 0.0;
			base_specialization.use_fog_sun_scatter = environment_get_fog_sun_scatter(in_render_data->environment) > 0.001;
			base_specialization.use_fog_height_density = std::abs(environment_get_fog_height_density(in_render_data->environment)) >= 0.0001;
			base_specialization.use_depth_fog = in_render_data->environment.is_valid() && environment_get_fog_mode(in_render_data->environment) == RenderingSystemEnums::EnvironmentFogMode::ENV_FOG_MODE_DEPTH;
		}

		base_specialization.scene_use_ambient_cubemap = use_ambient_cubemap;
		base_specialization.scene_use_reflection_color = use_reflection_color;
		base_specialization.scene_use_reflection_cubemap = use_reflection_cubemap;
		base_specialization.scene_roughness_limiter_enabled = in_render_data->render_buffers.is_valid() && screen_space_roughness_limiter_is_active();
		if (in_render_data->render_buffers.is_valid()) {
			// Encode as a boolean, as the luminance multiplier is always `2.0` (`true`) or `1.0` (`false`) in the Mobile renderer.
			base_specialization.luminance_multiplier = in_render_data->render_buffers->get_luminance_multiplier() > (1.0 + CMP_EPSILON);
		} else {
			base_specialization.luminance_multiplier = false;
		}
	}

	{
		RenderingDeviceDriver::BreadcrumbMarker breadcrumb;
		if (rb_data.is_valid()) {
			RenderingDevice::get_singleton()->draw_command_begin_label("Render 3D Pass");
			breadcrumb = RenderingDeviceDriver::BreadcrumbMarker::OPAQUE_PASS;
		} else {
			RenderingDevice::get_singleton()->draw_command_begin_label("Render Reflection Probe Pass");
			breadcrumb = RenderingDeviceDriver::BreadcrumbMarker::REFLECTION_PROBES;
		}

		if (rb_data.is_valid() && in_render_data->scene_data->calculate_motion_vectors) {
			RID mv_fb = rb_data->get_motion_vectors_fb();

			if (mv_fb.is_valid()) {
				RENDER_TIMESTAMP("Render Motion Vectors");

				Vector<Color> mv_pass_clear;
				mv_pass_clear.push_back(Color(0, 0, 0, 0));

				RenderingDevice::get_singleton()->draw_command_begin_label("Render Motion Vectors");

				RID rp_uniform_set = _setup_render_pass_uniform_set(RENDER_LIST_OPAQUE, nullptr, is_multiview, RID(), samplers);
				RenderListParameters render_list_params(render_list[RENDER_LIST_OPAQUE].elements.ptr(), render_list[RENDER_LIST_OPAQUE].element_info.ptr(), render_list[RENDER_LIST_OPAQUE].elements.size(), reverse_cull, PASS_MODE_MOTION_VECTORS, rp_uniform_set, base_specialization);
				render_list_params.cull_run = camera_cull_run;
				_render_list_with_draw_list(&render_list_params, mv_fb, RenderingDevice::DRAW_CLEAR_ALL, mv_pass_clear);

				RenderingDevice::get_singleton()->draw_command_end_label();
			}
		}

		// opaque pass
		RenderingDevice::get_singleton()->draw_command_begin_label("Render Opaque");

		in_render_data->scene_data->directional_light_count = in_render_data->directional_light_count;

		// Shadow pass can change the base uniform set samplers.
		_update_render_base_uniform_set();

		_setup_environment(in_render_data, is_reflection_probe, screen_size, screen_size, in_default_bg_color, in_render_data->render_buffers.is_valid());

		if (merge_transparent_pass && using_subpass_post_process) {
			RENDER_TIMESTAMP("Render Opaque + Transparent + Tonemap");
		} else if (merge_transparent_pass) {
			RENDER_TIMESTAMP("Render Opaque + Transparent");
		} else {
			RENDER_TIMESTAMP("Render Opaque");
		}

		RID rp_uniform_set = _setup_render_pass_uniform_set(RENDER_LIST_OPAQUE, in_render_data, is_multiview, radiance_texture, samplers, true);

		// Set clear colors.
		Vector<Color> c;
		if (!load_color) {
			Color cc = clear_color * inverse_luminance_multiplier;
			if (rb_data.is_valid()) {
				cc.a = 0; // For transparent viewport backgrounds.
			}

			c.push_back(cc); // Our render buffer.
			if (rb_data.is_valid()) {
				if (use_msaa) {
					c.push_back(clear_color * inverse_luminance_multiplier); // Our resolve buffer.
				}
				if (using_subpass_post_process) {
					c.push_back(Color()); // Our 2D buffer we're copying into.
				}
			}
		}

		RenderingDevice::DrawListID draw_list = RenderingDevice::get_singleton()->draw_list_begin(framebuffer, load_color ? RenderingDevice::DRAW_CLEAR_DEPTH : (RenderingDevice::DRAW_CLEAR_COLOR_0 | RenderingDevice::DRAW_CLEAR_DEPTH), c, 0.0f, 0, in_render_data->render_region, breadcrumb);
		RenderingDevice::FramebufferFormatID fb_format = RenderingDevice::get_singleton()->framebuffer_get_format(framebuffer);

		if (copy_canvas) {
			if (in_render_data->scene_data->view_count > 1) {
				PRINT_WARNING_ONCE("Canvas background is not supported in multiview!");
			} else {
				RID texture = RendererRD::TextureStorage::get_singleton()->render_target_get_rd_texture(rb->get_render_target());
				bool convert_to_linear = !hdr_render_target;

				copy_effects->copy_to_drawlist(draw_list, fb_format, texture, convert_to_linear, 2.0f);
			}
		}

		if (render_list[RENDER_LIST_OPAQUE].elements.size() > 0) {
			RenderListParameters render_list_params(render_list[RENDER_LIST_OPAQUE].elements.ptr(), render_list[RENDER_LIST_OPAQUE].element_info.ptr(), render_list[RENDER_LIST_OPAQUE].elements.size(), reverse_cull, PASS_MODE_COLOR, rp_uniform_set, base_specialization, get_debug_draw_mode() == RenderingSystemEnums::VIEWPORT_DEBUG_DRAW_WIREFRAME, Vector2(), in_render_data->scene_data->lod_distance_multiplier, in_render_data->scene_data->screen_mesh_lod_threshold, in_render_data->scene_data->view_count, 0, !is_reflection_probe);
			render_list_params.cull_run = camera_cull_run;
			render_list_params.framebuffer_format = fb_format;
			render_list_params.subpass = RenderingDevice::get_singleton()->draw_list_get_current_pass(); // Should now always be 0.

			_render_list(draw_list, fb_format, &render_list_params, 0, render_list_params.element_count);
		}

		RenderingDevice::get_singleton()->draw_command_end_label(); //Render Opaque

		if (draw_sky || draw_sky_fog_only) {
			RenderingDevice::get_singleton()->draw_command_begin_label("Draw Sky");

			// Note, sky.setup should have been called up above and setup stuff we need.

			sky.draw_sky(draw_list, rb, in_render_data->environment, framebuffer, time, inverse_luminance_multiplier, sky_brightness_multiplier);

			RenderingDevice::get_singleton()->draw_command_end_label(); // Draw Sky
		}

		if (merge_transparent_pass) {
			if (render_list[RENDER_LIST_ALPHA].element_info.size() > 0) {
				// transparent pass

				RenderingDevice::get_singleton()->draw_command_begin_label("Render Transparent");

				rp_uniform_set = _setup_render_pass_uniform_set(RENDER_LIST_ALPHA, in_render_data, is_multiview, radiance_texture, samplers, true);

				RenderListParameters render_list_params(render_list[RENDER_LIST_ALPHA].elements.ptr(), render_list[RENDER_LIST_ALPHA].element_info.ptr(), render_list[RENDER_LIST_ALPHA].elements.size(), reverse_cull, PASS_MODE_COLOR_TRANSPARENT, rp_uniform_set, base_specialization, get_debug_draw_mode() == RenderingSystemEnums::VIEWPORT_DEBUG_DRAW_WIREFRAME, Vector2(), in_render_data->scene_data->lod_distance_multiplier, in_render_data->scene_data->screen_mesh_lod_threshold, in_render_data->scene_data->view_count, 0, !is_reflection_probe);
				render_list_params.cull_run = camera_cull_run;
				render_list_params.framebuffer_format = fb_format;
				render_list_params.subpass = RenderingDevice::get_singleton()->draw_list_get_current_pass(); // Should now always be 0.

				_render_list(draw_list, fb_format, &render_list_params, 0, render_list_params.element_count);

				RenderingDevice::get_singleton()->draw_command_end_label(); // Render Transparent Subpass
			}

			// blit to tonemap
			if (rb_data.is_valid() && using_subpass_post_process) {
				_post_process_subpass(in_render_data->render_buffers->get_internal_texture(), framebuffer, in_render_data);
			}

			RenderingDevice::get_singleton()->draw_command_end_label(); // Render 3D Pass / Render Reflection Probe Pass

			RenderingDevice::get_singleton()->draw_list_end();

			// note, if MSAA is used we should get an automatic resolve of the color buffer here.

			if (use_msaa && has_depth_texture_override && !supports_depth_resolve) {
				// We don't have a fallback for this, See PR #111322
				PRINT_WARNING_ONCE("MSAA Depth buffer resolve is not supported on this platform.");
			}
		} else {
			// We're done with our subpasses so end our container pass
			// note, if MSAA is used we should get an automatic resolve of the color buffer here.

			RenderingDevice::get_singleton()->draw_list_end();

			RenderingDevice::get_singleton()->draw_command_end_label(); // Render 3D Pass / Render Reflection Probe Pass

			// rendering effects
			if (ce_has_pre_transparent) {
				_process_compositor_effects(RenderingSystemEnums::COMPOSITOR_EFFECT_CALLBACK_TYPE_PRE_TRANSPARENT, in_render_data);
			}

			if (scene_state.used_screen_texture || global_surface_data.screen_texture_used) {
				_render_buffers_ensure_screen_texture(in_render_data);

				if (scene_state.used_screen_texture) {
					// Copy screen texture to backbuffer so we can read from it
					_render_buffers_copy_screen_texture(in_render_data);
				}
			}

			if (use_msaa && has_depth_texture_override && !supports_depth_resolve) {
				// We don't have a fallback for this, See PR #111322
				PRINT_WARNING_ONCE("MSAA Depth buffer resolve is not supported on this platform.");
			}

			if (scene_state.used_depth_texture || global_surface_data.depth_texture_used) {
				_render_buffers_ensure_depth_texture(in_render_data);

				if (scene_state.used_depth_texture) {
					// Copy depth texture to backbuffer so we can read from it.
					_render_buffers_copy_depth_texture(in_render_data, use_msaa && !supports_depth_resolve); // Note, once fallback for has_depth_texture_override works, we also don't need to do our resolve here.
				}
			}

			if (render_list[RENDER_LIST_ALPHA].element_info.size() > 0) {
				RenderingDevice::get_singleton()->draw_command_begin_label("Render Transparent Pass");
				RENDER_TIMESTAMP("Render Transparent");

				rp_uniform_set = _setup_render_pass_uniform_set(RENDER_LIST_ALPHA, in_render_data, is_multiview, radiance_texture, samplers, true);

				// this may be needed if we re-introduced steps that change info, not sure which do so in the previous implementation
				//_setup_environment(in_render_data, is_reflection_probe, screen_size, screen_size, in_default_bg_color, false);

				RenderListParameters render_list_params(render_list[RENDER_LIST_ALPHA].elements.ptr(), render_list[RENDER_LIST_ALPHA].element_info.ptr(), render_list[RENDER_LIST_ALPHA].elements.size(), reverse_cull, PASS_MODE_COLOR, rp_uniform_set, base_specialization, get_debug_draw_mode() == RenderingSystemEnums::VIEWPORT_DEBUG_DRAW_WIREFRAME, Vector2(), in_render_data->scene_data->lod_distance_multiplier, in_render_data->scene_data->screen_mesh_lod_threshold, in_render_data->scene_data->view_count, 0, !is_reflection_probe);
				render_list_params.cull_run = camera_cull_run;
				render_list_params.framebuffer_format = fb_format;
				render_list_params.subpass = RenderingDevice::get_singleton()->draw_list_get_current_pass(); // Should now always be 0.

				draw_list = RenderingDevice::get_singleton()->draw_list_begin(framebuffer, RenderingDevice::DRAW_DEFAULT_ALL, Vector<Color>(), 1.0f, 0, in_render_data->render_region, breadcrumb);
				_render_list(draw_list, fb_format, &render_list_params, 0, render_list_params.element_count);
				RenderingDevice::get_singleton()->draw_list_end();

				RenderingDevice::get_singleton()->draw_command_end_label(); // Render Transparent Pass
			}
		}
	}

	if (rb_data.is_valid() && !using_subpass_post_process) {
		RenderingDevice::get_singleton()->draw_command_begin_label("Post Process Pass");

		if (ce_has_post_transparent) {
			_process_compositor_effects(RenderingSystemEnums::COMPOSITOR_EFFECT_CALLBACK_TYPE_POST_TRANSPARENT, in_render_data);
		}

		// If we need extra effects we do this in its own pass
		RENDER_TIMESTAMP("Tonemap");

		_render_buffers_post_process_and_tonemap(in_render_data, use_msaa);

		RenderingDevice::get_singleton()->draw_command_end_label(); // Post process pass
	}

	if (rb_data.is_valid()) {
		_disable_clear_request(in_render_data);
	}

	_render_buffers_debug_draw(in_render_data);
}

/* these are being called from RendererSceneRenderRD::_pre_opaque_render */

void RenderForwardMobile::_render_shadow_pass(RID in_light, RID in_shadow_atlas, int in_pass, const PagedArray<RenderGeometryInstance *> &in_instances, float in_lod_distance_multiplier, float in_screen_mesh_lod_threshold, bool in_open_pass, bool in_close_pass, bool in_clear_region, RenderingSystemTypes::RenderInfo *in_render_info, const Transform3D &in_main_cam_transform) {
	RendererRD::LightStorage *light_storage = RendererRD::LightStorage::get_singleton();

	RETURN_IF(!light_storage->owns_light_instance(in_light));

	RID base = light_storage->light_instance_get_base_light(in_light);

	Rect2i atlas_rect;
	uint32_t atlas_size = 1;
	RID atlas_fb;

	bool using_dual_paraboloid = false;
	bool using_dual_paraboloid_flip = false;
	Vector2i dual_paraboloid_offset;
	RID render_fb;
	RID render_texture;
	float zfar;

	bool use_pancake = false;
	bool render_cubemap = false;
	bool finalize_cubemap = false;

	bool flip_y = false;

	Projection light_projection;
	Transform3D light_transform;

	if (light_storage->light_get_type(base) == RenderingSystemEnums::LIGHT_DIRECTIONAL) {
		//set pssm stuff
		uint64_t last_scene_shadow_pass = light_storage->light_instance_get_shadow_pass(in_light);
		if (last_scene_shadow_pass != get_scene_pass()) {
			light_storage->light_instance_set_directional_rect(in_light, light_storage->get_directional_shadow_rect());
			light_storage->directional_shadow_increase_current_light();
			light_storage->light_instance_set_shadow_pass(in_light, get_scene_pass());
		}

		use_pancake = light_storage->light_get_param(base, RenderingSystemEnums::LIGHT_PARAM_SHADOW_PANCAKE_SIZE) > 0;
		light_projection = light_storage->light_instance_get_shadow_camera(in_light, in_pass);
		light_transform = light_storage->light_instance_get_shadow_transform(in_light, in_pass);

		atlas_rect = light_storage->light_instance_get_directional_rect(in_light);

		if (light_storage->light_directional_get_shadow_mode(base) == RenderingSystemEnums::LIGHT_DIRECTIONAL_SHADOW_PARALLEL_4_SPLITS) {
			atlas_rect.size.width /= 2;
			atlas_rect.size.height /= 2;

			if (in_pass == 1) {
				atlas_rect.position.x += atlas_rect.size.width;
			} else if (in_pass == 2) {
				atlas_rect.position.y += atlas_rect.size.height;
			} else if (in_pass == 3) {
				atlas_rect.position += atlas_rect.size;
			}
		} else if (light_storage->light_directional_get_shadow_mode(base) == RenderingSystemEnums::LIGHT_DIRECTIONAL_SHADOW_PARALLEL_2_SPLITS) {
			atlas_rect.size.height /= 2;

			if (in_pass == 0) {
			} else {
				atlas_rect.position.y += atlas_rect.size.height;
			}
		}

		float directional_shadow_size = light_storage->directional_shadow_get_size();
		Rect2 atlas_rect_norm = atlas_rect;
		atlas_rect_norm.position /= directional_shadow_size;
		atlas_rect_norm.size /= directional_shadow_size;
		light_storage->light_instance_set_directional_shadow_atlas_rect(in_light, in_pass, atlas_rect_norm);

		zfar = RSG::light_storage->light_get_param(base, RenderingSystemEnums::LIGHT_PARAM_RANGE);

		render_fb = light_storage->direction_shadow_get_fb();
		render_texture = RID();
		flip_y = true;

	} else {
		//set from shadow atlas

		RETURN_IF(!light_storage->owns_shadow_atlas(in_shadow_atlas));
		RETURN_IF(!light_storage->shadow_atlas_owns_light_instance(in_shadow_atlas, in_light));

		RSG::light_storage->shadow_atlas_update(in_shadow_atlas);

		uint32_t key = light_storage->shadow_atlas_get_light_instance_key(in_shadow_atlas, in_light);

		uint32_t quadrant = (key >> RendererRD::LightStorage::QUADRANT_SHIFT) & 0x3;
		uint32_t shadow = key & RendererRD::LightStorage::SHADOW_INDEX_MASK;
		uint32_t subdivision = light_storage->shadow_atlas_get_quadrant_subdivision(in_shadow_atlas, quadrant);

		RETURN_IF_BAD_INDEX((int)shadow, light_storage->shadow_atlas_get_quadrant_shadow_size(in_shadow_atlas, quadrant));

		uint32_t shadow_atlas_size = light_storage->shadow_atlas_get_size(in_shadow_atlas);
		uint32_t quadrant_size = shadow_atlas_size >> 1;

		atlas_rect.position.x = (quadrant & 1) * quadrant_size;
		atlas_rect.position.y = (quadrant >> 1) * quadrant_size;

		uint32_t shadow_size = (quadrant_size / subdivision);
		atlas_rect.position.x += (shadow % subdivision) * shadow_size;
		atlas_rect.position.y += (shadow / subdivision) * shadow_size;

		atlas_rect.size.width = shadow_size;
		atlas_rect.size.height = shadow_size;

		zfar = light_storage->light_get_param(base, RenderingSystemEnums::LIGHT_PARAM_RANGE);

		if (light_storage->light_get_type(base) == RenderingSystemEnums::LIGHT_OMNI) {
			bool wrap = (shadow + 1) % subdivision == 0;
			dual_paraboloid_offset = wrap ? Vector2i(1 - subdivision, 1) : Vector2i(1, 0);

			if (light_storage->light_omni_get_shadow_mode(base) == RenderingSystemEnums::LIGHT_OMNI_SHADOW_CUBE) {
				render_texture = light_storage->get_cubemap(shadow_size / 2);
				render_fb = light_storage->get_cubemap_fb(shadow_size / 2, in_pass);

				light_projection = light_storage->light_instance_get_shadow_camera(in_light, in_pass);
				light_transform = light_storage->light_instance_get_shadow_transform(in_light, in_pass);
				render_cubemap = true;
				finalize_cubemap = in_pass == 5;
				atlas_fb = light_storage->shadow_atlas_get_fb(in_shadow_atlas);

				atlas_size = shadow_atlas_size;

				if (in_pass == 0) {
					_render_shadow_begin();
				}

			} else {
				atlas_rect.position.x += 1;
				atlas_rect.position.y += 1;
				atlas_rect.size.x -= 2;
				atlas_rect.size.y -= 2;

				atlas_rect.position += in_pass * atlas_rect.size * dual_paraboloid_offset;

				light_projection = light_storage->light_instance_get_shadow_camera(in_light, 0);
				light_transform = light_storage->light_instance_get_shadow_transform(in_light, 0);

				using_dual_paraboloid = true;
				using_dual_paraboloid_flip = in_pass == 1;
				render_fb = light_storage->shadow_atlas_get_fb(in_shadow_atlas);
				flip_y = true;
			}

		} else if (light_storage->light_get_type(base) == RenderingSystemEnums::LIGHT_SPOT) {
			light_projection = light_storage->light_instance_get_shadow_camera(in_light, 0);
			light_transform = light_storage->light_instance_get_shadow_transform(in_light, 0);

			render_fb = light_storage->shadow_atlas_get_fb(in_shadow_atlas);

			flip_y = true;
		} else if (light_storage->light_get_type(base) == RenderingSystemEnums::LIGHT_AREA) {
			Vector2 area_size = light_storage->light_area_get_size(base);
			zfar = light_storage->light_get_param(base, RenderingSystemEnums::LIGHT_PARAM_RANGE) + area_size.length() / 2.0;

			light_transform = light_storage->light_instance_get_shadow_transform(in_light, 0);
			light_projection = light_storage->light_instance_get_shadow_camera(in_light, 0);

			render_fb = light_storage->shadow_atlas_get_fb(in_shadow_atlas);
			flip_y = true;
			using_dual_paraboloid = true;
		}
	}

	if (render_cubemap) {
		//rendering to cubemap
		_render_shadow_append(render_fb, in_instances, light_projection, light_transform, zfar, 0, 0, false, false, use_pancake, in_lod_distance_multiplier, in_screen_mesh_lod_threshold, Rect2(), false, true, true, true, in_render_info, in_main_cam_transform);
		if (finalize_cubemap) {
			_render_shadow_process();
			_render_shadow_end();

			// reblit
			Rect2 atlas_rect_norm = atlas_rect;
			atlas_rect_norm.position /= float(atlas_size);
			atlas_rect_norm.size /= float(atlas_size);
			copy_effects->copy_cubemap_to_dp(render_texture, atlas_fb, atlas_rect_norm, atlas_rect.size, light_projection.get_z_near(), zfar, false);
			atlas_rect_norm.position += Vector2(dual_paraboloid_offset) * atlas_rect_norm.size;
			copy_effects->copy_cubemap_to_dp(render_texture, atlas_fb, atlas_rect_norm, atlas_rect.size, light_projection.get_z_near(), zfar, true);

			//restore transform so it can be properly used
			light_storage->light_instance_set_shadow_transform(in_light, Projection(), light_storage->light_instance_get_base_transform(in_light), zfar, 0, 0, 0);
		}

	} else {
		//render shadow
		_render_shadow_append(render_fb, in_instances, light_projection, light_transform, zfar, 0, 0, using_dual_paraboloid, using_dual_paraboloid_flip, use_pancake, in_lod_distance_multiplier, in_screen_mesh_lod_threshold, atlas_rect, flip_y, in_clear_region, in_open_pass, in_close_pass, in_render_info, in_main_cam_transform);
	}
}

bool RenderForwardMobile::_is_gpu_culled(const GeometryInstanceForwardMobile *p_instance) {
	constexpr uint32_t excluded = INSTANCE_DATA_FLAG_MULTIMESH_FORMAT_2D | INSTANCE_DATA_FLAG_MULTIMESH_INDIRECT | INSTANCE_DATA_FLAG_PARTICLES;
	const uint32_t flags = p_instance->base_flags;
	return (flags & INSTANCE_DATA_FLAG_MULTIMESH) && !(flags & excluded) && p_instance->instance_count >= RendererRD::MultiMeshCull::MIN_INSTANCES;
}

RendererRD::MultiMeshCull::Request RenderForwardMobile::_build_cull_request(const GeometryInstanceForwardMobile *p_instance, const RendererRD::MultiMeshCull::CullView &p_view) const {
	RendererRD::MultiMeshCull::Request request = RendererRD::MultiMeshCull::request_for(p_instance->data->base);
	request.instance_count = p_instance->instance_count;
	request.transform = p_instance->transform;
	request.margin = p_instance->extra_cull_margin;
	request.planes = p_view.planes;
	request.plane_count = p_view.plane_count;
	request.draw_shader = scene_shader.default_shader_rd;
	request.draw_set_index = TRANSFORMS_UNIFORM_SET;
	return request;
}

void RenderForwardMobile::_queue_multimesh_culling(RenderListType p_render_list, uint32_t p_from, uint32_t p_count, const RendererRD::MultiMeshCull::CullView &p_view) {
	if (!multimesh_cull) {
		return;
	}
	const RendererRD::MeshStorage *mesh_storage = RendererRD::MeshStorage::get_singleton();
	const RenderList &list = render_list[p_render_list];

	for (uint32_t i = p_from; i < p_from + p_count; i++) {
		const GeometryInstanceSurfaceDataCache *surf = list.elements[i];
		GeometryInstanceForwardMobile *owner = surf->owner;
		if (!_is_gpu_culled(owner) || !RendererRD::MultiMeshCull::can_cull_with(*surf->shader, owner->extra_cull_margin, scene_shader.emulate_point_size)) {
			continue;
		}
		if (!owner->cull_views) {
			owner->cull_views = heap_new(RendererRD::MultiMeshCull::Views);
		}
		RendererRD::MultiMeshCull::View &view = owner->cull_views->views[p_view.slot];
		if (!multimesh_cull->is_queued(view)) {
			multimesh_cull->queue(view, _build_cull_request(owner, p_view));
		}
		const uint32_t lod = list.element_info[i].lod_index;
		const uint32_t command = surf->surface_index * 2;
		view.set_draw_count(command, mesh_storage->mesh_surface_get_draw_count(surf->surface, lod));
		view.set_draw_count(command + 1, mesh_storage->mesh_surface_get_draw_count(surf->surface_shadow, lod));
	}
}

uint64_t RenderForwardMobile::_cull_camera_multimeshes(const RenderSceneDataRD &p_scene_data) {
	// shortcut: stereo views draw every instance, as one list would have to hold what either eye sees.
	if (!multimesh_cull || p_scene_data.view_count > 1) {
		return 0;
	}
	const Vector<Plane> planes = p_scene_data.cam_projection.get_projection_planes(p_scene_data.cam_transform);
	const RendererRD::MultiMeshCull::CullView camera = { 0, planes.ptr(), uint32_t(planes.size()) };
	for (const RenderListType list : { RENDER_LIST_OPAQUE, RENDER_LIST_ALPHA }) {
		_queue_multimesh_culling(list, 0, render_list[list].elements.size(), camera);
	}
	return multimesh_cull->dispatch();
}

uint32_t RenderForwardMobile::_queue_shadow_culling(uint32_t p_from, uint32_t p_count, const Vector<Plane> &p_planes) {
	const uint32_t slot = scene_state.shadow_passes.size() + 1;
	if (slot >= RendererRD::MultiMeshCull::MAX_VIEWS) {
		return 0;
	}
	// A caster in front of the near plane is flattened onto it and still casts, so that side is not tested.
	const RendererRD::MultiMeshCull::CullView split = { slot, p_planes.ptr() + Projection::PLANE_FAR, uint32_t(p_planes.size()) - 1 };
	_queue_multimesh_culling(RENDER_LIST_SECONDARY, p_from, p_count, split);
	return slot;
}

const RendererRD::MultiMeshCull::View *RenderForwardMobile::_find_culled_view(const GeometryInstanceForwardMobile *p_instance, const SceneShaderForwardMobile::ShaderData *p_shader, const RenderListParameters &p_params, uint32_t p_command) const {
	if (p_params.cull_run == 0 || !p_instance->cull_views) {
		return nullptr;
	}
	const RendererRD::MultiMeshCull::View &view = p_instance->cull_views->views[p_params.cull_slot];
	if (view.run != p_params.cull_run || view.get_draw_count(p_command) == 0) {
		return nullptr;
	}
	// Passes of one surface share its draw, so each shader is checked again.
	return RendererRD::MultiMeshCull::can_cull_with(*p_shader, p_instance->extra_cull_margin, scene_shader.emulate_point_size) ? &view : nullptr;
}

void RenderForwardMobile::_render_shadow_begin() {
	scene_state.shadow_passes.clear();
	RenderingDevice::get_singleton()->draw_command_begin_label("Shadow Setup");
	_update_render_base_uniform_set();

	render_list[RENDER_LIST_SECONDARY].clear();
}

void RenderForwardMobile::_render_shadow_append(RID in_framebuffer, const PagedArray<RenderGeometryInstance *> &in_instances, const Projection &in_projection, const Transform3D &in_transform, float in_zfar, float in_bias, float in_normal_bias, bool in_use_dp, bool in_use_dp_flip, bool in_use_pancake, float in_lod_distance_multiplier, float in_screen_mesh_lod_threshold, const Rect2i &in_rect_arg, bool in_flip_y, bool in_clear_region, bool in_begin, bool in_end_arg, RenderingSystemTypes::RenderInfo *in_render_info, const Transform3D &in_main_cam_transform) {
	SceneState::ShadowPass shadow_pass;

	if (in_render_info) {
		in_render_info->info[RenderingSystemEnums::VIEWPORT_RENDER_INFO_TYPE_SHADOW][RenderingSystemEnums::VIEWPORT_RENDER_INFO_DRAW_CALLS_IN_FRAME] = in_instances.size();
		in_render_info->info[RenderingSystemEnums::VIEWPORT_RENDER_INFO_TYPE_SHADOW][RenderingSystemEnums::VIEWPORT_RENDER_INFO_OBJECTS_IN_FRAME] = in_instances.size();
	}

	RenderSceneDataRD scene_data;
	scene_data.flip_y = !in_flip_y; // Q: Why is this inverted? Do we assume flip in shadow logic?
	scene_data.cam_projection = in_projection;
	scene_data.cam_transform = in_transform;
	scene_data.view_projection[0] = in_projection;
	scene_data.z_near = 0.0;
	scene_data.z_far = in_zfar;
	scene_data.lod_distance_multiplier = in_lod_distance_multiplier;
	scene_data.dual_paraboloid_side = in_use_dp_flip ? -1 : 1;
	scene_data.opaque_prepass_threshold = 0.1;
	scene_data.time = time;
	scene_data.time_step = time_step;
	scene_data.main_cam_transform = in_main_cam_transform;

	RenderDataRD render_data;
	render_data.scene_data = &scene_data;
	render_data.instances = &in_instances;
	render_data.render_info = in_render_info;

	Size2i screen_size = RenderingDevice::get_singleton()->framebuffer_get_size(in_framebuffer);
	Size2i viewport_size = in_rect_arg.size;
	if (viewport_size == Size2()) {
		viewport_size = screen_size;
	}
	_setup_environment(&render_data, true, screen_size, viewport_size, Color(), false, in_use_pancake);

	if (get_debug_draw_mode() == RenderingSystemEnums::VIEWPORT_DEBUG_DRAW_DISABLE_LOD) {
		scene_data.screen_mesh_lod_threshold = 0.0;
	} else {
		scene_data.screen_mesh_lod_threshold = in_screen_mesh_lod_threshold;
	}

	PassMode pass_mode = in_use_dp ? PASS_MODE_SHADOW_DP : PASS_MODE_SHADOW;

	uint32_t render_list_from = render_list[RENDER_LIST_SECONDARY].elements.size();
	_fill_render_list(RENDER_LIST_SECONDARY, &render_data, pass_mode, true);
	uint32_t render_list_size = render_list[RENDER_LIST_SECONDARY].elements.size() - render_list_from;
	render_list[RENDER_LIST_SECONDARY].sort_by_key_range(render_list_from, render_list_size);
	_fill_instance_data(RENDER_LIST_SECONDARY, render_list_from, render_list_size, false);

	// shortcut: only directional splits are culled. A positional light draws
	// every instance, as each of its faces would need a view of its own.
	shadow_pass.cull_slot = 0;
	if (!in_use_dp && in_projection.is_orthogonal()) {
		shadow_pass.cull_slot = _queue_shadow_culling(render_list_from, render_list_size, in_projection.get_projection_planes(in_transform));
	}

	{
		//regular forward for now
		bool flip_cull = in_use_dp_flip;
		if (in_flip_y) {
			flip_cull = !flip_cull;
		}

		shadow_pass.element_from = render_list_from;
		shadow_pass.element_count = render_list_size;
		shadow_pass.flip_cull = flip_cull;
		shadow_pass.pass_mode = pass_mode;

		shadow_pass.rp_uniform_set = RID(); //will be filled later when instance buffer is complete
		shadow_pass.screen_mesh_lod_threshold = scene_data.screen_mesh_lod_threshold;
		shadow_pass.lod_distance_multiplier = scene_data.lod_distance_multiplier;

		shadow_pass.framebuffer = in_framebuffer;
		shadow_pass.clear_depth = in_begin || in_clear_region;
		shadow_pass.rect = in_rect_arg;

		scene_state.shadow_passes.push_back(shadow_pass);
	}
}

void RenderForwardMobile::_render_shadow_process() {
	RenderingDevice *rd = RenderingDevice::get_singleton();
	if (scene_state.instance_buffer[RENDER_LIST_SECONDARY].get_size(0u) > 0u) {
		rd->buffer_flush(scene_state.instance_buffer[RENDER_LIST_SECONDARY]._get(0u));
	}

	//render shadows one after the other, so this can be done un-barriered and the driver can optimize (as well as allow us to run compute at the same time)

	for (uint32_t i = 0; i < scene_state.shadow_passes.size(); i++) {
		//render passes need to be configured after instance buffer is done, since they need the latest version
		SceneState::ShadowPass &shadow_pass = scene_state.shadow_passes[i];
		shadow_pass.rp_uniform_set = _setup_render_pass_uniform_set(RENDER_LIST_SECONDARY, nullptr, false, RID(), RendererRD::MaterialStorage::get_singleton()->samplers_rd_get_default(), false, scene_state.shadow_passes.size() - 1u - i);
	}

	RenderingDevice::get_singleton()->draw_command_end_label();
}

void RenderForwardMobile::_render_shadow_end() {
	RenderingDevice::get_singleton()->draw_command_begin_label("Shadow Render");

	const uint64_t cull_run = multimesh_cull ? multimesh_cull->dispatch() : 0;

	for (SceneState::ShadowPass &shadow_pass : scene_state.shadow_passes) {
		RenderListParameters render_list_parameters(render_list[RENDER_LIST_SECONDARY].elements.ptr() + shadow_pass.element_from, render_list[RENDER_LIST_SECONDARY].element_info.ptr() + shadow_pass.element_from, shadow_pass.element_count, shadow_pass.flip_cull, shadow_pass.pass_mode, shadow_pass.rp_uniform_set, scene_shader.default_specialization, false, Vector2(), shadow_pass.lod_distance_multiplier, shadow_pass.screen_mesh_lod_threshold, 1, shadow_pass.element_from);
		render_list_parameters.cull_slot = shadow_pass.cull_slot;
		render_list_parameters.cull_run = cull_run;
		_render_list_with_draw_list(&render_list_parameters, shadow_pass.framebuffer, shadow_pass.clear_depth ? RenderingDevice::DRAW_CLEAR_DEPTH : RenderingDevice::DRAW_DEFAULT_ALL, Vector<Color>(), 0.0f, 0, shadow_pass.rect);
	}

	RenderingDevice::get_singleton()->draw_command_end_label();
}

/* */

void RenderForwardMobile::_render_material(const Transform3D &in_cam_transform, const Projection &in_cam_projection, bool in_cam_orthogonal, const PagedArray<RenderGeometryInstance *> &in_instances, RID in_framebuffer, const Rect2i &in_region_arg, float in_exposure_normalization) {
	RENDER_TIMESTAMP("Setup Rendering 3D Material");

	RenderingDevice::get_singleton()->draw_command_begin_label("Render 3D Material");

	_update_render_base_uniform_set();

	RenderSceneDataRD scene_data;
	scene_data.cam_projection = in_cam_projection;
	scene_data.cam_transform = in_cam_transform;
	scene_data.view_projection[0] = in_cam_projection;
	scene_data.dual_paraboloid_side = 0;
	scene_data.material_uv2_mode = false;
	scene_data.opaque_prepass_threshold = 0.0f;
	scene_data.emissive_exposure_normalization = in_exposure_normalization;
	scene_data.time = time;
	scene_data.time_step = time_step;
	scene_data.main_cam_transform = in_cam_transform;

	RenderDataRD render_data;
	render_data.scene_data = &scene_data;
	render_data.instances = &in_instances;

	Size2i screen_size = RenderingDevice::get_singleton()->framebuffer_get_size(in_framebuffer);
	Size2i viewport_size = in_region_arg.size;
	if (viewport_size == Size2()) {
		viewport_size = screen_size;
	}
	_setup_environment(&render_data, true, screen_size, viewport_size, Color());

	PassMode pass_mode = PASS_MODE_DEPTH_MATERIAL;
	_fill_render_list(RENDER_LIST_SECONDARY, &render_data, pass_mode);
	render_list[RENDER_LIST_SECONDARY].sort_by_key();
	_fill_instance_data(RENDER_LIST_SECONDARY);

	RID rp_uniform_set = _setup_render_pass_uniform_set(RENDER_LIST_SECONDARY, nullptr, false, RID(), RendererRD::MaterialStorage::get_singleton()->samplers_rd_get_default());

	RENDER_TIMESTAMP("Render 3D Material");

	{
		RenderListParameters render_list_params(render_list[RENDER_LIST_SECONDARY].elements.ptr(), render_list[RENDER_LIST_SECONDARY].element_info.ptr(), render_list[RENDER_LIST_SECONDARY].elements.size(), true, pass_mode, rp_uniform_set, scene_shader.default_specialization);
		//regular forward for now
		Vector<Color> clear = {
			Color(0, 0, 0, 0),
			Color(0, 0, 0, 0),
			Color(0, 0, 0, 0),
			Color(0, 0, 0, 0),
			Color(0, 0, 0, 0)
		};
		RenderingDevice::DrawListID draw_list = RenderingDevice::get_singleton()->draw_list_begin(in_framebuffer, RenderingDevice::DRAW_CLEAR_ALL, clear, 0.0f, 0, in_region_arg);
		_render_list(draw_list, RenderingDevice::get_singleton()->framebuffer_get_format(in_framebuffer), &render_list_params, 0, render_list_params.element_count);
		RenderingDevice::get_singleton()->draw_list_end();
	}

	RenderingDevice::get_singleton()->draw_command_end_label();
}

void RenderForwardMobile::_render_uv2(const PagedArray<RenderGeometryInstance *> &in_instances, RID in_framebuffer, const Rect2i &in_region_arg) {
	RENDER_TIMESTAMP("Setup Rendering UV2");

	RenderingDevice::get_singleton()->draw_command_begin_label("Render UV2");

	_update_render_base_uniform_set();

	RenderSceneDataRD scene_data;
	scene_data.dual_paraboloid_side = 0;
	scene_data.material_uv2_mode = true;
	scene_data.emissive_exposure_normalization = -1.0;

	RenderDataRD render_data;
	render_data.scene_data = &scene_data;
	render_data.instances = &in_instances;

	Size2i screen_size = RenderingDevice::get_singleton()->framebuffer_get_size(in_framebuffer);
	Size2i viewport_size = in_region_arg.size;
	if (viewport_size == Size2()) {
		viewport_size = screen_size;
	}
	_setup_environment(&render_data, true, screen_size, viewport_size, Color());

	PassMode pass_mode = PASS_MODE_DEPTH_MATERIAL;
	_fill_render_list(RENDER_LIST_SECONDARY, &render_data, pass_mode);
	render_list[RENDER_LIST_SECONDARY].sort_by_key();
	_fill_instance_data(RENDER_LIST_SECONDARY);

	RID rp_uniform_set = _setup_render_pass_uniform_set(RENDER_LIST_SECONDARY, nullptr, false, RID(), RendererRD::MaterialStorage::get_singleton()->samplers_rd_get_default());

	RENDER_TIMESTAMP("Render 3D Material");

	{
		RenderListParameters render_list_params(render_list[RENDER_LIST_SECONDARY].elements.ptr(), render_list[RENDER_LIST_SECONDARY].element_info.ptr(), render_list[RENDER_LIST_SECONDARY].elements.size(), true, pass_mode, rp_uniform_set, scene_shader.default_specialization, false);
		//regular forward for now
		Vector<Color> clear = {
			Color(0, 0, 0, 0),
			Color(0, 0, 0, 0),
			Color(0, 0, 0, 0),
			Color(0, 0, 0, 0),
			Color(0, 0, 0, 0)
		};

		RenderingDevice::DrawListID draw_list = RenderingDevice::get_singleton()->draw_list_begin(in_framebuffer, RenderingDevice::DRAW_CLEAR_ALL, clear, 0.0f, 0, in_region_arg);

		const int uv_offset_count = 9;
		static const Vector2 uv_offsets[uv_offset_count] = {
			Vector2(-1, 1),
			Vector2(1, 1),
			Vector2(1, -1),
			Vector2(-1, -1),
			Vector2(-1, 0),
			Vector2(1, 0),
			Vector2(0, -1),
			Vector2(0, 1),
			Vector2(0, 0),

		};

		for (int i = 0; i < uv_offset_count; i++) {
			Vector2 ofs = uv_offsets[i];
			ofs.x /= in_region_arg.size.width;
			ofs.y /= in_region_arg.size.height;
			render_list_params.uv_offset = ofs;
			_render_list(draw_list, RenderingDevice::get_singleton()->framebuffer_get_format(in_framebuffer), &render_list_params, 0, render_list_params.element_count); //first wireframe, for pseudo conservative
		}
		render_list_params.uv_offset = Vector2();
		_render_list(draw_list, RenderingDevice::get_singleton()->framebuffer_get_format(in_framebuffer), &render_list_params, 0, render_list_params.element_count); //second regular triangles

		RenderingDevice::get_singleton()->draw_list_end();
	}

	RenderingDevice::get_singleton()->draw_command_end_label();
}

void RenderForwardMobile::_render_sdfgi(Ref<RenderSceneBuffersRD> in_render_buffers, const Vector3i &in_from, const Vector3i &in_size_arg, const AABB &in_bounds_arg, const PagedArray<RenderGeometryInstance *> &in_instances, const RID &in_albedo_texture, const RID &in_emission_texture, const RID &in_emission_aniso_texture, const RID &in_geom_facing_texture, float in_exposure_normalization) {
	// we don't do SDFGI in low end..
}

void RenderForwardMobile::_render_particle_collider_heightfield(RID in_fb, const Transform3D &in_cam_transform, const Projection &in_cam_projection, const PagedArray<RenderGeometryInstance *> &in_instances) {
	RENDER_TIMESTAMP("Setup GPUParticlesCollisionHeightField3D");

	RenderingDevice::get_singleton()->draw_command_begin_label("Render Collider Heightfield");

	_update_render_base_uniform_set();

	RenderSceneDataRD scene_data;
	scene_data.flip_y = true;
	scene_data.cam_projection = in_cam_projection;
	scene_data.cam_transform = in_cam_transform;
	scene_data.view_projection[0] = in_cam_projection;
	scene_data.z_near = 0.0;
	scene_data.z_far = in_cam_projection.get_z_far();
	scene_data.dual_paraboloid_side = 0;
	scene_data.opaque_prepass_threshold = 0.0;
	scene_data.time = time;
	scene_data.time_step = time_step;
	scene_data.main_cam_transform = in_cam_transform;

	RenderDataRD render_data;
	render_data.scene_data = &scene_data;
	render_data.instances = &in_instances;

	Size2i screen_size = RenderingDevice::get_singleton()->framebuffer_get_size(in_fb);
	_setup_environment(&render_data, true, screen_size, screen_size, Color(), false, false);

	PassMode pass_mode = PASS_MODE_SHADOW;

	_fill_render_list(RENDER_LIST_SECONDARY, &render_data, pass_mode);
	render_list[RENDER_LIST_SECONDARY].sort_by_key();
	_fill_instance_data(RENDER_LIST_SECONDARY);

	RID rp_uniform_set = _setup_render_pass_uniform_set(RENDER_LIST_SECONDARY, nullptr, false, RID(), RendererRD::MaterialStorage::get_singleton()->samplers_rd_get_default());

	RENDER_TIMESTAMP("Render Collider Heightfield");

	{
		//regular forward for now
		RenderListParameters render_list_params(render_list[RENDER_LIST_SECONDARY].elements.ptr(), render_list[RENDER_LIST_SECONDARY].element_info.ptr(), render_list[RENDER_LIST_SECONDARY].elements.size(), false, pass_mode, rp_uniform_set, scene_shader.default_specialization);
		_render_list_with_draw_list(&render_list_params, in_fb, RenderingDevice::DRAW_CLEAR_ALL);
	}
	RenderingDevice::get_singleton()->draw_command_end_label();
}

void RenderForwardMobile::base_uniforms_changed() {
	if (!render_base_uniform_set.is_null() && RenderingDevice::get_singleton()->uniform_set_is_valid(render_base_uniform_set)) {
		RenderingDevice::get_singleton()->free_rid(render_base_uniform_set);
	}
	render_base_uniform_set = RID();
}

void RenderForwardMobile::_update_render_base_uniform_set() {
	RendererRD::LightStorage *light_storage = RendererRD::LightStorage::get_singleton();

	if (render_base_uniform_set.is_null() || !RenderingDevice::get_singleton()->uniform_set_is_valid(render_base_uniform_set) || (lightmap_texture_array_version != light_storage->lightmap_array_get_version())) {
		if (render_base_uniform_set.is_valid() && RenderingDevice::get_singleton()->uniform_set_is_valid(render_base_uniform_set)) {
			RenderingDevice::get_singleton()->free_rid(render_base_uniform_set);
		}

		lightmap_texture_array_version = light_storage->lightmap_array_get_version();

		thread_local LocalVector<RenderingDevice::Uniform> uniforms;
		uniforms.clear();

		{
			RenderingDevice::Uniform u;
			u.binding = 2;
			u.uniform_type = RenderingDevice::UNIFORM_TYPE_SAMPLER;
			u.append_id(scene_shader.shadow_sampler);
			u.immutable_sampler = true;
			uniforms.push_back(u);
		}

		{
			RenderingDevice::Uniform u;
			u.binding = 3;
			u.uniform_type = RenderingDevice::UNIFORM_TYPE_STORAGE_BUFFER;
			u.append_id(RendererRD::LightStorage::get_singleton()->get_omni_light_buffer());
			uniforms.push_back(u);
		}
		{
			RenderingDevice::Uniform u;
			u.binding = 4;
			u.uniform_type = RenderingDevice::UNIFORM_TYPE_STORAGE_BUFFER;
			u.append_id(RendererRD::LightStorage::get_singleton()->get_spot_light_buffer());
			uniforms.push_back(u);
		}
		{
			RenderingDevice::Uniform u;
			u.binding = 5;
			u.uniform_type = RenderingDevice::UNIFORM_TYPE_STORAGE_BUFFER;
			u.append_id(RendererRD::LightStorage::get_singleton()->get_area_light_buffer());
			uniforms.push_back(u);
		}

		{
			RenderingDevice::Uniform u;
			u.binding = 6;
			u.uniform_type = RenderingDevice::UNIFORM_TYPE_STORAGE_BUFFER;
			u.append_id(RendererRD::LightStorage::get_singleton()->get_reflection_probe_buffer());
			uniforms.push_back(u);
		}
		{
			RenderingDevice::Uniform u;
			u.binding = 7;
			u.uniform_type = RenderingDevice::UNIFORM_TYPE_UNIFORM_BUFFER;
			u.append_id(RendererRD::LightStorage::get_singleton()->get_directional_light_buffer());
			uniforms.push_back(u);
		}
		{
			RenderingDevice::Uniform u;
			u.binding = 8;
			u.uniform_type = RenderingDevice::UNIFORM_TYPE_STORAGE_BUFFER;
			u.append_id(scene_state.lightmap_buffer);
			uniforms.push_back(u);
		}
		{
			RenderingDevice::Uniform u;
			u.binding = 9;
			u.uniform_type = RenderingDevice::UNIFORM_TYPE_STORAGE_BUFFER;
			u.append_id(scene_state.lightmap_capture_buffer);
			uniforms.push_back(u);
		}
		{
			RenderingDevice::Uniform u;
			u.binding = 10;
			u.uniform_type = RenderingDevice::UNIFORM_TYPE_TEXTURE;
			RID decal_atlas = RendererRD::TextureStorage::get_singleton()->decal_atlas_get_texture();
			u.append_id(decal_atlas);
			uniforms.push_back(u);
		}
		{
			RenderingDevice::Uniform u;
			u.binding = 11;
			u.uniform_type = RenderingDevice::UNIFORM_TYPE_TEXTURE;
			RID decal_atlas = RendererRD::TextureStorage::get_singleton()->decal_atlas_get_texture_srgb();
			u.append_id(decal_atlas);
			uniforms.push_back(u);
		}
		{
			RenderingDevice::Uniform u;
			u.binding = 12;
			u.uniform_type = RenderingDevice::UNIFORM_TYPE_STORAGE_BUFFER;
			u.append_id(RendererRD::TextureStorage::get_singleton()->get_decal_buffer());
			uniforms.push_back(u);
		}

		{
			RenderingDevice::Uniform u;
			u.uniform_type = RenderingDevice::UNIFORM_TYPE_STORAGE_BUFFER;
			u.binding = 13;
			u.append_id(RendererRD::MaterialStorage::get_singleton()->global_shader_uniforms_get_storage_buffer());
			uniforms.push_back(u);
		}

		{
			RenderingDevice::Uniform u;
			u.binding = 14;
			u.uniform_type = RenderingDevice::UNIFORM_TYPE_SAMPLER;
			u.append_id(RendererRD::MaterialStorage::get_singleton()->sampler_rd_get_default(RenderingSystemEnums::CanvasItemTextureFilter::CANVAS_ITEM_TEXTURE_FILTER_LINEAR_WITH_MIPMAPS, RenderingSystemEnums::CanvasItemTextureRepeat::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED));
			uniforms.push_back(u);
		}

		{ // Lookup-table for Area Lights - Linearly transformed cosines (LTC)
			if (ltc.lut1_texture.is_null() || ltc.lut2_texture.is_null()) {
				Ref<Image> lut1_image;
				int dimensions = LTC_LUT_DIMENSIONS;
				int lut1_bytes = 4 * dimensions * dimensions;
				size_t lut1_size = lut1_bytes * 4; // float

				Vector<uint8_t> lut1_data;
				lut1_data.resize(lut1_size);

				memcpy(lut1_data.ptrw(), LTC_LUT1, lut1_size);
				lut1_image = Image::create_from_data(dimensions, dimensions, false, Image::FORMAT_RGBAF, lut1_data);

				ltc.lut1_texture = RS::get_singleton()->texture_2d_create(lut1_image);

				int lut2_bytes = 4 * dimensions * dimensions;
				size_t lut2_size = lut2_bytes * 4;

				Ref<Image> lut2_image;
				Vector<uint8_t> lut2_data;
				lut2_data.resize(lut2_size);

				memcpy(lut2_data.ptrw(), LTC_LUT2, lut2_size);
				lut2_image = Image::create_from_data(dimensions, dimensions, false, Image::FORMAT_RGBAF, lut2_data);

				ltc.lut2_texture = RS::get_singleton()->texture_2d_create(lut2_image);
			}
		}

		{
			RenderingDevice::Uniform u;
			u.binding = 15;
			u.uniform_type = RenderingDevice::UNIFORM_TYPE_TEXTURE;
			u.append_id(RendererRD::TextureStorage::get_singleton()->texture_get_rd_texture(ltc.lut1_texture));
			uniforms.push_back(u);
		}

		{
			RenderingDevice::Uniform u;
			u.binding = 16;
			u.uniform_type = RenderingDevice::UNIFORM_TYPE_TEXTURE;
			u.append_id(RendererRD::TextureStorage::get_singleton()->texture_get_rd_texture(ltc.lut2_texture));
			uniforms.push_back(u);
		}

		{
			RenderingDevice::Uniform u;
			u.binding = 17;
			u.uniform_type = RenderingDevice::UNIFORM_TYPE_TEXTURE;
			RID decal_atlas = RendererRD::TextureStorage::get_singleton()->area_light_atlas_get_texture();
			u.append_id(decal_atlas);
			uniforms.push_back(u);
		}

		render_base_uniform_set = UniformSetCacheRD::get_singleton()->get_cache_vec(scene_shader.default_shader_rd, SCENE_UNIFORM_SET, uniforms);
	}
}

RID RenderForwardMobile::_render_buffers_get_normal_texture(Ref<RenderSceneBuffersRD> in_render_buffers) {
	return RID();
}

RID RenderForwardMobile::_render_buffers_get_velocity_texture(Ref<RenderSceneBuffersRD> in_render_buffers) {
	return RID();
}

void RenderForwardMobile::SceneState::grow_instance_buffer(RenderListType in_render_list, uint32_t in_req_element_count, bool in_append) {
	if (in_req_element_count > 0) {
		if (instance_buffer[in_render_list].get_size(0u) < in_req_element_count * sizeof(SceneState::InstanceData)) {
			instance_buffer[in_render_list].uninit();
			uint32_t new_size = Math::nearest_power_of_2_templated(MAX(uint64_t(INSTANCE_DATA_BUFFER_MIN_SIZE), in_req_element_count));
			instance_buffer[in_render_list].set_storage_size(0u, new_size * sizeof(SceneState::InstanceData));
			curr_gpu_ptr[in_render_list] = nullptr;
		}

		const bool must_remap = instance_buffer[in_render_list].prepare_for_map(in_append);
		if (must_remap) {
			curr_gpu_ptr[in_render_list] = nullptr;
		}
	}
}

void RenderForwardMobile::_fill_instance_data(RenderListType in_render_list, uint32_t in_offset_arg, int32_t in_max_elements, bool in_update_buffer) {
	RenderList *rl = &render_list[in_render_list];
	uint32_t element_total = in_max_elements >= 0 ? uint32_t(in_max_elements) : rl->elements.size();

	rl->element_info.resize(in_offset_arg + element_total);

	uint64_t frame = RSG::rasterizer->get_frame_number();

	scene_state.grow_instance_buffer(in_render_list, in_offset_arg + element_total, in_offset_arg != 0u);
	if (!scene_state.curr_gpu_ptr[in_render_list] && element_total > 0u) {
		// The old buffer was replaced for another larger one. We must start copying from scratch.
		element_total += in_offset_arg;
		in_offset_arg = 0u;
		scene_state.curr_gpu_ptr[in_render_list] = reinterpret_cast<SceneState::InstanceData *>(scene_state.instance_buffer[in_render_list].map_raw_for_upload(0u));
	}
	for (uint32_t i = 0; i < element_total; i++) {
		GeometryInstanceSurfaceDataCache *surface = rl->elements[i + in_offset_arg];
		GeometryInstanceForwardMobile *inst = surface->owner;

		SceneState::InstanceData instance_data;

		if (inst->prev_transform_dirty && frame > inst->prev_transform_change_frame && inst->prev_transform_change_frame) {
			inst->prev_transform = inst->transform;
			inst->prev_transform_dirty = false;
		}

		if (inst->store_transform_cache) {
			RendererRD::MaterialStorage::store_transform_transposed_3x4(inst->transform, instance_data.transform);
			RendererRD::MaterialStorage::store_transform_transposed_3x4(inst->prev_transform, instance_data.prev_transform);

#ifdef REAL_T_IS_DOUBLE
			// Split the origin into two components, the float approximation and the missing precision.
			// In the shader we will combine these back together to restore the lost precision.
			RendererRD::MaterialStorage::split_double(inst->transform.origin.x, &instance_data.transform[3], &instance_data.model_precision[0]);
			RendererRD::MaterialStorage::split_double(inst->transform.origin.y, &instance_data.transform[7], &instance_data.model_precision[1]);
			RendererRD::MaterialStorage::split_double(inst->transform.origin.z, &instance_data.transform[11], &instance_data.model_precision[2]);
			RendererRD::MaterialStorage::split_double(inst->prev_transform.origin.x, &instance_data.prev_transform[3], &instance_data.prev_model_precision[0]);
			RendererRD::MaterialStorage::split_double(inst->prev_transform.origin.y, &instance_data.prev_transform[7], &instance_data.prev_model_precision[1]);
			RendererRD::MaterialStorage::split_double(inst->prev_transform.origin.z, &instance_data.prev_transform[11], &instance_data.prev_model_precision[2]);
#endif
		} else {
			RendererRD::MaterialStorage::store_transform_transposed_3x4(Transform3D(), instance_data.transform);
			RendererRD::MaterialStorage::store_transform_transposed_3x4(Transform3D(), instance_data.prev_transform);
#ifdef REAL_T_IS_DOUBLE
			memset(instance_data.model_precision, 0, sizeof(instance_data.model_precision));
			memset(instance_data.prev_model_precision, 0, sizeof(instance_data.prev_model_precision));
#endif
		}

		instance_data.flags = inst->flags_cache;
		instance_data.gi_offset = inst->gi_offset_cache;
		instance_data.layer_mask = inst->layer_mask;
		instance_data.instance_uniforms_ofs = uint32_t(inst->shader_uniforms_offset);
		instance_data.set_lightmap_uv_scale(inst->lightmap_uv_scale);

		AABB surface_aabb = AABB(Vector3(0.0, 0.0, 0.0), Vector3(1.0, 1.0, 1.0));
		uint64_t format = RendererRD::MeshStorage::get_singleton()->mesh_surface_get_format(surface->surface);
		Vector4 uv_scale = Vector4(0.0, 0.0, 0.0, 0.0);

		if (format & RenderingSystemEnums::ARRAY_FLAG_COMPRESS_ATTRIBUTES) {
			surface_aabb = RendererRD::MeshStorage::get_singleton()->mesh_surface_get_aabb(surface->surface);
			uv_scale = RendererRD::MeshStorage::get_singleton()->mesh_surface_get_uv_scale(surface->surface);
		}

		fill_push_constant_instance_indices(&instance_data, inst);

		uint32_t material_feedback_index = UINT32_MAX;
#ifdef MODULE_TEXTURE_STREAMING_ENABLED
		if (surface->material->material_feedback_rid.is_valid()) {
			material_feedback_index = TextureStreaming::get_singleton()->feedback_buffer_material_index(surface->material->material_feedback_rid);
		}
#endif

		instance_data.set_compressed_aabb(surface_aabb);
		instance_data.material_feedback_index = material_feedback_index;
		instance_data.set_uv_scale(uv_scale);

		scene_state.curr_gpu_ptr[in_render_list][i + in_offset_arg] = instance_data;

		RenderElementInfo &element_info = rl->element_info[in_offset_arg + i];

		// Sets lod_index, uses_lightmap, and uses_lightmap_specular at once.
		element_info.value = uint32_t(surface->sort.sort_key1 & 0x3FF);
	}

	if (in_update_buffer && element_total > 0u) {
		RenderingDevice::get_singleton()->buffer_flush(scene_state.instance_buffer[in_render_list]._get(0u));
	}
}

void RenderForwardMobile::_fill_render_list(RenderListType in_render_list, const RenderDataRD *in_render_data, PassMode in_pass_mode, bool in_append) {
	RendererRD::MeshStorage *mesh_storage = RendererRD::MeshStorage::get_singleton();

	if (in_render_list == RENDER_LIST_OPAQUE) {
		scene_state.used_screen_texture = false;
		scene_state.used_depth_texture = false;
		scene_state.used_lightmap = false;
	}
	uint32_t lightmap_captures_used = 0;

	Plane near_plane(-in_render_data->scene_data->cam_transform.basis.get_column(Vector3::AXIS_Z), in_render_data->scene_data->cam_transform.origin);
	near_plane.d += in_render_data->scene_data->cam_projection.get_z_near();
	float z_max = in_render_data->scene_data->cam_projection.get_z_far() - in_render_data->scene_data->cam_projection.get_z_near();

	RenderList *rl = &render_list[in_render_list];

	// Parse any updates on our geometry, updates surface caches and such
	_update_dirty_geometry_instances();

	if (!in_append) {
		rl->clear();
		if (in_render_list == RENDER_LIST_OPAQUE) {
			render_list[RENDER_LIST_ALPHA].clear(); //opaque fills alpha too
		}
	}

	//fill list

	for (int i = 0; i < (int)in_render_data->instances->size(); i++) {
		GeometryInstanceForwardMobile *inst = static_cast<GeometryInstanceForwardMobile *>((*in_render_data->instances)[i]);

		Vector3 center = inst->transform.origin;
		if (in_render_data->scene_data->cam_orthogonal) {
			if (inst->use_aabb_center) {
				center = inst->transformed_aabb.get_support(-near_plane.normal);
			}
			inst->depth = near_plane.distance_to(center) - inst->sorting_offset;
		} else {
			if (inst->use_aabb_center) {
				center = inst->transformed_aabb.position + (inst->transformed_aabb.size * 0.5);
			}
			inst->depth = in_render_data->scene_data->cam_transform.origin.distance_to(center) - inst->sorting_offset;
		}
		uint32_t depth_layer = CLAMP(int(inst->depth * 16 / z_max), 0, 15);

		uint32_t flags = inst->base_flags; //fill flags if appropriate

		if (inst->non_uniform_scale) {
			flags |= INSTANCE_DATA_FLAGS_NON_UNIFORM_SCALE;
		}

		bool uses_lightmap = false;
		bool uses_lightmap_specular = false;
		// bool uses_gi = false;

		if (in_render_list == RENDER_LIST_OPAQUE) {
			if (inst->lightmap_instance.is_valid()) {
				int32_t lightmap_cull_index = -1;
				for (uint32_t j = 0; j < scene_state.lightmaps_used; j++) {
					if (scene_state.lightmap_ids[j] == inst->lightmap_instance) {
						lightmap_cull_index = j;
						break;
					}
				}
				if (lightmap_cull_index >= 0) {
					inst->gi_offset_cache = inst->lightmap_slice_index << 16;
					inst->gi_offset_cache |= lightmap_cull_index;
					flags |= INSTANCE_DATA_FLAG_USE_LIGHTMAP;
					if (scene_state.lightmap_has_sh[lightmap_cull_index]) {
						flags |= INSTANCE_DATA_FLAG_USE_SH_LIGHTMAP;
						uses_lightmap_specular = scene_state.lightmap_has_specular[lightmap_cull_index];
					}
					uses_lightmap = true;
				} else {
					inst->gi_offset_cache = 0xFFFFFFFF;
				}

			} else if (inst->lightmap_sh) {
				if (lightmap_captures_used < scene_state.max_lightmap_captures) {
					const Color *src_capture = inst->lightmap_sh->sh;
					LightmapCaptureData &lcd = scene_state.lightmap_captures[lightmap_captures_used];
					for (int j = 0; j < 9; j++) {
						lcd.sh[j * 4 + 0] = src_capture[j].r;
						lcd.sh[j * 4 + 1] = src_capture[j].g;
						lcd.sh[j * 4 + 2] = src_capture[j].b;
						lcd.sh[j * 4 + 3] = src_capture[j].a;
					}
					flags |= INSTANCE_DATA_FLAG_USE_LIGHTMAP_CAPTURE;
					inst->gi_offset_cache = lightmap_captures_used;
					lightmap_captures_used++;
					uses_lightmap = true;
				}
			}
		}
		inst->flags_cache = flags;

		GeometryInstanceSurfaceDataCache *surf = inst->surface_caches;

		float lod_distance = 0.0;

		if (in_render_data->scene_data->cam_orthogonal) {
			lod_distance = 1.0;
		} else {
			Vector3 aabb_min = inst->transformed_aabb.position;
			Vector3 aabb_max = inst->transformed_aabb.position + inst->transformed_aabb.size;
			Vector3 camera_position = in_render_data->scene_data->main_cam_transform.origin;
			Vector3 surface_distance = Vector3(0.0, 0.0, 0.0).max(aabb_min - camera_position).max(camera_position - aabb_max);

			lod_distance = surface_distance.length();
		}

		while (surf) {
			surf->sort.uses_lightmap = 0;
			surf->sort.uses_lightmap_specular = 0;

			// LOD

			if (in_render_data->scene_data->screen_mesh_lod_threshold > 0.0 && mesh_storage->mesh_surface_has_lod(surf->surface)) {
				uint32_t indices = 0;
				surf->sort.lod_index = mesh_storage->mesh_surface_get_lod(surf->surface, inst->lod_model_scale * inst->lod_bias, lod_distance * in_render_data->scene_data->lod_distance_multiplier, in_render_data->scene_data->screen_mesh_lod_threshold, indices);
				if (in_render_data->render_info) {
					indices = indices_to_primitives(surf->primitive, indices);
					if (in_render_list == RENDER_LIST_OPAQUE) { //opaque
						in_render_data->render_info->info[RenderingSystemEnums::VIEWPORT_RENDER_INFO_TYPE_VISIBLE][RenderingSystemEnums::VIEWPORT_RENDER_INFO_PRIMITIVES_IN_FRAME] += indices;
					} else if (in_render_list == RENDER_LIST_SECONDARY) { //shadow
						in_render_data->render_info->info[RenderingSystemEnums::VIEWPORT_RENDER_INFO_TYPE_SHADOW][RenderingSystemEnums::VIEWPORT_RENDER_INFO_PRIMITIVES_IN_FRAME] += indices;
					}
				}
			} else {
				surf->sort.lod_index = 0;
				if (in_render_data->render_info) {
					uint32_t to_draw = mesh_storage->mesh_surface_get_vertices_drawn_count(surf->surface);
					to_draw = indices_to_primitives(surf->primitive, to_draw);
					to_draw *= inst->instance_count;
					if (in_render_list == RENDER_LIST_OPAQUE) { //opaque
						in_render_data->render_info->info[RenderingSystemEnums::VIEWPORT_RENDER_INFO_TYPE_VISIBLE][RenderingSystemEnums::VIEWPORT_RENDER_INFO_PRIMITIVES_IN_FRAME] += to_draw;
					} else if (in_render_list == RENDER_LIST_SECONDARY) { //shadow
						in_render_data->render_info->info[RenderingSystemEnums::VIEWPORT_RENDER_INFO_TYPE_SHADOW][RenderingSystemEnums::VIEWPORT_RENDER_INFO_PRIMITIVES_IN_FRAME] += to_draw;
					}
				}
			}

			// ADD Element
			if (in_pass_mode == PASS_MODE_COLOR || in_pass_mode == PASS_MODE_COLOR_TRANSPARENT || in_pass_mode == PASS_MODE_MOTION_VECTORS) {
#ifdef DEBUG_ENABLED
				bool force_alpha = unlikely(get_debug_draw_mode() == RenderingSystemEnums::VIEWPORT_DEBUG_DRAW_OVERDRAW);
#else
				bool force_alpha = false;
#endif
				if (!force_alpha && (surf->flags & GeometryInstanceSurfaceDataCache::FLAG_PASS_OPAQUE)) {
					rl->add_element(surf);
				}
				if (force_alpha || (surf->flags & GeometryInstanceSurfaceDataCache::FLAG_PASS_ALPHA)) {
					render_list[RENDER_LIST_ALPHA].add_element(surf);
				}

				if (uses_lightmap) {
					surf->sort.uses_lightmap = 1; // This needs to become our lightmap index but we'll do that in a separate PR.
					surf->sort.uses_lightmap_specular = uses_lightmap_specular ? 1 : 0;
					scene_state.used_lightmap = true;
				}

				if (surf->flags & GeometryInstanceSurfaceDataCache::FLAG_USES_SCREEN_TEXTURE) {
					scene_state.used_screen_texture = true;
				}
				if (surf->flags & GeometryInstanceSurfaceDataCache::FLAG_USES_DEPTH_TEXTURE) {
					scene_state.used_depth_texture = true;
				}
				if ((surf->flags & GeometryInstanceSurfaceDataCache::FLAG_USES_STENCIL) && !force_alpha && (surf->flags & (GeometryInstanceSurfaceDataCache::FLAG_PASS_DEPTH | GeometryInstanceSurfaceDataCache::FLAG_PASS_OPAQUE))) {
					scene_state.used_opaque_stencil = true;
				}

			} else if (in_pass_mode == PASS_MODE_SHADOW || in_pass_mode == PASS_MODE_SHADOW_DP) {
				if (surf->flags & GeometryInstanceSurfaceDataCache::FLAG_PASS_SHADOW) {
					rl->add_element(surf);
				}
			} else if (in_pass_mode == PASS_MODE_DEPTH_MATERIAL) {
				if (surf->flags & (GeometryInstanceSurfaceDataCache::FLAG_PASS_DEPTH | GeometryInstanceSurfaceDataCache::FLAG_PASS_OPAQUE | GeometryInstanceSurfaceDataCache::FLAG_PASS_ALPHA)) {
					rl->add_element(surf);
				}
			} else {
				if (surf->flags & (GeometryInstanceSurfaceDataCache::FLAG_PASS_DEPTH | GeometryInstanceSurfaceDataCache::FLAG_PASS_OPAQUE)) {
					rl->add_element(surf);
				}
			}

			surf->sort.depth_layer = depth_layer;

			surf = surf->next;
		}
	}

	if (in_render_list == RENDER_LIST_OPAQUE && lightmap_captures_used) {
		RenderingDevice::get_singleton()->buffer_update(scene_state.lightmap_capture_buffer, 0, sizeof(LightmapCaptureData) * lightmap_captures_used, scene_state.lightmap_captures);
	}
}

void RenderForwardMobile::_setup_environment(const RenderDataRD *in_render_data, bool in_no_fog, const Size2i &in_screen_size, const Size2 &in_viewport_size, const Color &in_default_bg_color, bool in_opaque_render_buffers, bool in_pancake_shadows) {
	RID env = is_environment(in_render_data->environment) ? in_render_data->environment : RID();
	RID reflection_probe_instance = in_render_data->reflection_probe.is_valid() ? RendererRD::LightStorage::get_singleton()->reflection_probe_instance_get_probe(in_render_data->reflection_probe) : RID();

	// May do this earlier in RenderSceneRenderRD::render_scene
	if (scene_state.uniform_buffers.get_size(0u) == 0u) {
		scene_state.uniform_buffers.set_uniform_size(0u, in_render_data->scene_data->get_uniform_buffer_size_bytes());
	}

	float luminance_multiplier = in_render_data->render_buffers.is_valid() ? in_render_data->render_buffers->get_luminance_multiplier() : 1.0;

	// Start a new setup.
	scene_state.uniform_buffers.prepare_for_upload();
	in_render_data->scene_data->update_ubo(scene_state.uniform_buffers.get_for_upload(0u), get_debug_draw_mode(), env, reflection_probe_instance, in_render_data->camera_attributes, in_pancake_shadows, in_screen_size, in_viewport_size, in_default_bg_color, luminance_multiplier, in_opaque_render_buffers, false);
}

/// RENDERING ///

void RenderForwardMobile::_render_list(RenderingDevice::DrawListID in_draw_list, RenderingDevice::FramebufferFormatID in_framebuffer_Format, RenderListParameters *in_params, uint32_t in_from_element, uint32_t in_to_element) {
	//use template for faster performance (pass mode comparisons are inlined)

	switch (in_params->pass_mode) {
		case PASS_MODE_COLOR: {
			_render_list_template<PASS_MODE_COLOR>(in_draw_list, in_framebuffer_Format, in_params, in_from_element, in_to_element);
		} break;
		case PASS_MODE_COLOR_TRANSPARENT: {
			_render_list_template<PASS_MODE_COLOR_TRANSPARENT>(in_draw_list, in_framebuffer_Format, in_params, in_from_element, in_to_element);
		} break;
		case PASS_MODE_SHADOW: {
			_render_list_template<PASS_MODE_SHADOW>(in_draw_list, in_framebuffer_Format, in_params, in_from_element, in_to_element);
		} break;
		case PASS_MODE_SHADOW_DP: {
			_render_list_template<PASS_MODE_SHADOW_DP>(in_draw_list, in_framebuffer_Format, in_params, in_from_element, in_to_element);
		} break;
		case PASS_MODE_DEPTH_MATERIAL: {
			_render_list_template<PASS_MODE_DEPTH_MATERIAL>(in_draw_list, in_framebuffer_Format, in_params, in_from_element, in_to_element);
		} break;
		case PASS_MODE_MOTION_VECTORS: {
			_render_list_template<PASS_MODE_MOTION_VECTORS>(in_draw_list, in_framebuffer_Format, in_params, in_from_element, in_to_element);
		}
	}
}

void RenderForwardMobile::_render_list_with_draw_list(RenderListParameters *in_params, RID in_framebuffer, BitField<RenderingDevice::DrawFlags> in_draw_flags, const Vector<Color> &in_clear_color_values, float in_clear_depth_value, uint32_t in_clear_stencil_value, const Rect2 &in_region_arg) {
	RenderingDevice::FramebufferFormatID fb_format = RenderingDevice::get_singleton()->framebuffer_get_format(in_framebuffer);
	in_params->framebuffer_format = fb_format;

	RenderingDevice::DrawListID draw_list = RenderingDevice::get_singleton()->draw_list_begin(in_framebuffer, in_draw_flags, in_clear_color_values, in_clear_depth_value, in_clear_stencil_value, in_region_arg);
	_render_list(draw_list, fb_format, in_params, 0, in_params->element_count);
	RenderingDevice::get_singleton()->draw_list_end();
}

template <RenderForwardMobile::PassMode in_pass_mode>
void RenderForwardMobile::_render_list_template(RenderingDevice::DrawListID in_draw_list, RenderingDevice::FramebufferFormatID in_framebuffer_Format, RenderListParameters *in_params, uint32_t in_from_element, uint32_t in_to_element) {
	RendererRD::MeshStorage *mesh_storage = RendererRD::MeshStorage::get_singleton();
	RendererRD::ParticlesStorage *particles_storage = RendererRD::ParticlesStorage::get_singleton();

	RenderingDevice::DrawListID draw_list = in_draw_list;
	RenderingDevice::FramebufferFormatID framebuffer_format = in_framebuffer_Format;

	//global scope bindings
	RenderingDevice::get_singleton()->draw_list_bind_uniform_set(draw_list, render_base_uniform_set, SCENE_UNIFORM_SET);
	RenderingDevice::get_singleton()->draw_list_bind_uniform_set(draw_list, in_params->render_pass_uniform_set, RENDER_PASS_UNIFORM_SET);
	RenderingDevice::get_singleton()->draw_list_bind_uniform_set(draw_list, scene_shader.default_vec4_xform_uniform_set, TRANSFORMS_UNIFORM_SET);

	RID material_uniform_set;
	RID prev_material_uniform_set;

	RID prev_vertex_array_rd;
	RID prev_index_array_rd;
	RID prev_xforms_uniform_set;
	bool should_request_redraw = false;

	void *mesh_surface;
	SceneShaderForwardMobile::ShaderData *shader = nullptr;
	SceneShaderForwardMobile::ShaderData *prev_shader = nullptr;
	SceneShaderForwardMobile::ShaderData::PipelineKey pipeline_key;
	uint32_t pipeline_hash = 0;
	uint32_t prev_pipeline_hash = 0;

	bool shadow_pass = (in_pass_mode == PASS_MODE_SHADOW) || (in_pass_mode == PASS_MODE_SHADOW_DP);

	for (uint32_t i = in_from_element; i < in_to_element; i++) {
		const GeometryInstanceSurfaceDataCache *surf = in_params->elements[i];
		const RenderElementInfo &element_info = in_params->element_info[i];
		const GeometryInstanceForwardMobile *inst = surf->owner;

		if (inst->instance_count == 0) {
			continue;
		}

		SceneShaderForwardMobile::ShaderSpecialization pipeline_specialization = in_params->base_specialization;
		pipeline_specialization.multimesh = bool(inst->flags_cache & INSTANCE_DATA_FLAG_MULTIMESH);
		pipeline_specialization.multimesh_format_2d = bool(inst->flags_cache & INSTANCE_DATA_FLAG_MULTIMESH_FORMAT_2D);
		pipeline_specialization.multimesh_has_color = bool(inst->flags_cache & INSTANCE_DATA_FLAG_MULTIMESH_HAS_COLOR);
		pipeline_specialization.multimesh_has_custom_data = bool(inst->flags_cache & INSTANCE_DATA_FLAG_MULTIMESH_HAS_CUSTOM_DATA);
		pipeline_specialization.material_feedback = in_params->use_material_feedback && surf->material->material_feedback_rid.is_valid();

		SceneState::PushConstant push_constant;
		push_constant.base_index = i + in_params->element_offset;

		if constexpr (in_pass_mode == PASS_MODE_DEPTH_MATERIAL) {
			push_constant.uv_offset = Math::make_half_float(in_params->uv_offset.y) << 16;
			push_constant.uv_offset |= Math::make_half_float(in_params->uv_offset.x);
		} else {
			push_constant.uv_offset = 0;
		}

		if (shadow_pass) {
			material_uniform_set = surf->material_uniform_set_shadow;
			shader = surf->shader_shadow;
			mesh_surface = surf->surface_shadow;

		} else {
			pipeline_specialization.use_light_projector = inst->use_projector;
			pipeline_specialization.use_light_soft_shadows = inst->use_soft_shadow;
			pipeline_specialization.omni_lights = SceneShaderForwardMobile::shader_count_for(inst->omni_light_count);
			pipeline_specialization.spot_lights = SceneShaderForwardMobile::shader_count_for(inst->spot_light_count);
			pipeline_specialization.area_lights = SceneShaderForwardMobile::shader_count_for(inst->area_light_count);
			pipeline_specialization.reflection_probes = SceneShaderForwardMobile::shader_count_for(inst->reflection_probe_count);
			pipeline_specialization.decals = inst->decals_count > 0;
			pipeline_specialization.use_lightmap_specular = element_info.uses_lightmap_specular;

#ifdef DEBUG_ENABLED
			if (unlikely(get_debug_draw_mode() == RenderingSystemEnums::VIEWPORT_DEBUG_DRAW_LIGHTING)) {
				material_uniform_set = scene_shader.default_material_uniform_set;
				shader = scene_shader.default_material_shader_ptr;
			} else if (unlikely(get_debug_draw_mode() == RenderingSystemEnums::VIEWPORT_DEBUG_DRAW_OVERDRAW)) {
				material_uniform_set = scene_shader.overdraw_material_uniform_set;
				shader = scene_shader.overdraw_material_shader_ptr;
			} else if (unlikely(get_debug_draw_mode() == RenderingSystemEnums::VIEWPORT_DEBUG_DRAW_PSSM_SPLITS)) {
				material_uniform_set = scene_shader.debug_shadow_splits_material_uniform_set;
				shader = scene_shader.debug_shadow_splits_material_shader_ptr;
			} else {
#endif
				material_uniform_set = surf->material_uniform_set;
				shader = surf->shader;
				surf->material->set_as_used();
#ifdef DEBUG_ENABLED
			}
#endif
			mesh_surface = surf->surface;
		}

		if (!mesh_surface) {
			continue;
		}

		//request a redraw if one of the shaders uses TIME
		if (shader->uses_time) {
			should_request_redraw = true;
		}

		//find cull variant
		SceneShaderForwardMobile::ShaderData::CullVariant cull_variant;

		if (in_pass_mode == PASS_MODE_DEPTH_MATERIAL || ((in_pass_mode == PASS_MODE_SHADOW || in_pass_mode == PASS_MODE_SHADOW_DP) && surf->flags & GeometryInstanceSurfaceDataCache::FLAG_USES_DOUBLE_SIDED_SHADOWS)) {
			cull_variant = SceneShaderForwardMobile::ShaderData::CULL_VARIANT_DOUBLE_SIDED;
		} else {
			bool mirror = surf->owner->mirror;
			if (in_params->reverse_cull) {
				mirror = !mirror;
			}
			cull_variant = mirror ? SceneShaderForwardMobile::ShaderData::CULL_VARIANT_REVERSED : SceneShaderForwardMobile::ShaderData::CULL_VARIANT_NORMAL;
		}

		pipeline_key.primitive_type = surf->primitive;
		RID xforms_uniform_set = surf->owner->transforms_uniform_set;

		const uint32_t cull_command = surf->surface_index * 2 + (shadow_pass ? 1 : 0);
		const RendererRD::MultiMeshCull::View *culled = _find_culled_view(surf->owner, shader, *in_params, cull_command);
		if (culled) {
			xforms_uniform_set = culled->draw_set;
			pipeline_specialization.multimesh_culled = true;
		}

		switch (in_pass_mode) {
			case PASS_MODE_COLOR:
			case PASS_MODE_COLOR_TRANSPARENT: {
				if (element_info.uses_lightmap) {
					pipeline_key.version = in_params->view_count > 1 ? SceneShaderForwardMobile::SHADER_VERSION_LIGHTMAP_COLOR_PASS_MULTIVIEW : SceneShaderForwardMobile::SHADER_VERSION_LIGHTMAP_COLOR_PASS;
				} else {
					pipeline_key.version = in_params->view_count > 1 ? SceneShaderForwardMobile::SHADER_VERSION_COLOR_PASS_MULTIVIEW : SceneShaderForwardMobile::SHADER_VERSION_COLOR_PASS;
				}
			} break;
			case PASS_MODE_SHADOW: {
				pipeline_key.version = in_params->view_count > 1 ? SceneShaderForwardMobile::SHADER_VERSION_SHADOW_PASS_MULTIVIEW : SceneShaderForwardMobile::SHADER_VERSION_SHADOW_PASS;
			} break;
			case PASS_MODE_SHADOW_DP: {
				RETURN_IF_MSG(in_params->view_count > 1, "Multiview not supported for shadow DP pass");
				pipeline_key.version = SceneShaderForwardMobile::SHADER_VERSION_SHADOW_PASS_DP;
			} break;
			case PASS_MODE_DEPTH_MATERIAL: {
				RETURN_IF_MSG(in_params->view_count > 1, "Multiview not supported for material pass");
				pipeline_key.version = SceneShaderForwardMobile::SHADER_VERSION_DEPTH_PASS_WITH_MATERIAL;
			} break;
			case PASS_MODE_MOTION_VECTORS: {
				pipeline_key.version = SceneShaderForwardMobile::SHADER_VERSION_MOTION_VECTORS_MULTIVIEW;
			}
		}

		pipeline_key.framebuffer_format_id = framebuffer_format;
		pipeline_key.wireframe = in_params->force_wireframe;
		pipeline_key.render_pass = in_params->subpass;
		pipeline_key.ubershader = 0;

		bool emulate_point_size = shader->uses_point_size && scene_shader.emulate_point_size;

		const RenderingDevice::PolygonCullMode cull_mode = shader->get_cull_mode_from_cull_variant(cull_variant);
		RenderingDevice::VertexFormatID vertex_format = -1;
		RID pipeline_rd;
		RID vertex_array_rd;
		RID index_array_rd;
		uint32_t ubershader_iterations = (disable_ubershaders ? 1 : 2);
		bool pipeline_valid = false;
		while (pipeline_key.ubershader < ubershader_iterations) {
			// Skeleton and blend shape.
			uint64_t input_mask = shader->get_vertex_input_mask(pipeline_key.version, pipeline_key.ubershader);
			if (surf->owner->mesh_instance.is_valid()) {
				mesh_storage->mesh_instance_surface_get_vertex_arrays_and_format(surf->owner->mesh_instance, surf->surface_index, input_mask, in_pass_mode == PASS_MODE_MOTION_VECTORS, emulate_point_size, vertex_array_rd, vertex_format);
			} else {
				mesh_storage->mesh_surface_get_vertex_arrays_and_format(mesh_surface, input_mask, in_pass_mode == PASS_MODE_MOTION_VECTORS, emulate_point_size, vertex_array_rd, vertex_format);
			}

			pipeline_key.vertex_format_id = vertex_format;

			if (pipeline_key.ubershader) {
				pipeline_key.shader_specialization = {};
				pipeline_key.cull_mode = RenderingDevice::POLYGON_CULL_DISABLED;
			} else {
				pipeline_key.shader_specialization = pipeline_specialization;
				pipeline_key.cull_mode = cull_mode;
			}

			pipeline_hash = pipeline_key.hash();

			if (shader != prev_shader || pipeline_hash != prev_pipeline_hash) {
				RenderingSystemEnums::PipelineSource pipeline_source = pipeline_key.ubershader ? RenderingSystemEnums::PIPELINE_SOURCE_DRAW : RenderingSystemEnums::PIPELINE_SOURCE_SPECIALIZATION;
				pipeline_rd = shader->pipeline_hash_map.get_pipeline(pipeline_key, pipeline_hash, pipeline_key.ubershader == (ubershader_iterations - 1), pipeline_source);

				if (pipeline_rd.is_valid()) {
					pipeline_valid = true;
					prev_shader = shader;
					prev_pipeline_hash = pipeline_hash;
					break;
				} else {
					if (pipeline_key.ubershader == 1) {
						// If ubershader failed to compile, retry specialized shader and wait for it to finish compilation.
						// This prevents pop-in at the cost of shader compilation stutters.
						pipeline_key.ubershader = 0;
						ubershader_iterations = 1;
					} else {
						pipeline_key.ubershader++;
					}
				}
			} else {
				// The same pipeline is bound already.
				pipeline_valid = true;
				break;
			}
		}

		if (pipeline_valid) {
			if (!emulate_point_size) {
				index_array_rd = mesh_storage->mesh_surface_get_index_array(mesh_surface, element_info.lod_index);
			} else {
				index_array_rd = RID();
			}

			if (prev_vertex_array_rd != vertex_array_rd) {
				RenderingDevice::get_singleton()->draw_list_bind_vertex_array(draw_list, vertex_array_rd);
				prev_vertex_array_rd = vertex_array_rd;
			}

			if (prev_index_array_rd != index_array_rd) {
				if (index_array_rd.is_valid()) {
					RenderingDevice::get_singleton()->draw_list_bind_index_array(draw_list, index_array_rd);
				}
				prev_index_array_rd = index_array_rd;
			}

			if (!pipeline_rd.is_null()) {
				RenderingDevice::get_singleton()->draw_list_bind_render_pipeline(draw_list, pipeline_rd);
			}

			if (xforms_uniform_set.is_valid() && prev_xforms_uniform_set != xforms_uniform_set) {
				RenderingDevice::get_singleton()->draw_list_bind_uniform_set(draw_list, xforms_uniform_set, TRANSFORMS_UNIFORM_SET);
				prev_xforms_uniform_set = xforms_uniform_set;
			}

			if (material_uniform_set != prev_material_uniform_set) {
				// Update uniform set.
				if (material_uniform_set.is_valid() && RenderingDevice::get_singleton()->uniform_set_is_valid(material_uniform_set)) { // Material may not have a uniform set.
					RenderingDevice::get_singleton()->draw_list_bind_uniform_set(draw_list, material_uniform_set, MATERIAL_UNIFORM_SET);
				}

				prev_material_uniform_set = material_uniform_set;
			}

			if (surf->owner->base_flags & INSTANCE_DATA_FLAG_PARTICLES) {
				particles_storage->particles_get_instance_buffer_motion_vectors_offsets(surf->owner->data->base, push_constant.multimesh_motion_vectors_current_offset, push_constant.multimesh_motion_vectors_previous_offset);
			} else if (surf->owner->base_flags & INSTANCE_DATA_FLAG_MULTIMESH) {
				mesh_storage->_multimesh_get_motion_vectors_offsets(surf->owner->data->base, push_constant.multimesh_motion_vectors_current_offset, push_constant.multimesh_motion_vectors_previous_offset);
			} else {
				push_constant.multimesh_motion_vectors_current_offset = 0;
				push_constant.multimesh_motion_vectors_previous_offset = 0;
			}

			size_t push_constant_size = 0;
			if (pipeline_key.ubershader) {
				push_constant_size = sizeof(SceneState::PushConstant);
				push_constant.ubershader.specialization = pipeline_specialization;
				push_constant.ubershader.constants = {};
				push_constant.ubershader.constants.cull_mode = cull_mode;
			} else {
				push_constant_size = sizeof(SceneState::PushConstant) - sizeof(SceneState::PushConstantUbershader);
			}

			RenderingDevice::get_singleton()->draw_list_set_push_constant(draw_list, &push_constant, push_constant_size);

			uint32_t instance_count = surf->owner->instance_count > 1 ? surf->owner->instance_count : 1;
			if (surf->flags & GeometryInstanceSurfaceDataCache::FLAG_USES_PARTICLE_TRAILS) {
				instance_count /= surf->owner->trail_steps;
			}

			bool indirect = bool(surf->owner->base_flags & INSTANCE_DATA_FLAG_MULTIMESH_INDIRECT);

			if (emulate_point_size) {
				if (indirect) {
					PRINT_WARNING("Indirect draws are not supported when emulating point size.");
				}
				RenderingDevice::get_singleton()->draw_list_draw(draw_list, false, mesh_storage->mesh_surface_get_vertex_count(mesh_surface), instance_count * 6);
			} else if (culled) {
				RenderingDevice::get_singleton()->draw_list_draw_indirect(draw_list, index_array_rd.is_valid(), culled->commands, cull_command * RendererRD::MultiMeshCull::COMMAND_WORDS * sizeof(uint32_t), 1, 0);
			} else if (indirect) {
				RenderingDevice::get_singleton()->draw_list_draw_indirect(draw_list, index_array_rd.is_valid(), mesh_storage->_multimesh_get_command_buffer_rd_rid(surf->owner->data->base), surf->surface_index * sizeof(uint32_t) * mesh_storage->INDIRECT_MULTIMESH_COMMAND_STRIDE, 1, 0);
			} else {
				RenderingDevice::get_singleton()->draw_list_draw(draw_list, index_array_rd.is_valid(), instance_count);
			}
		}
	}

	// Make the actual redraw request
	if (should_request_redraw) {
		RenderingSystemDefault::redraw_request();
	}
}

/* Geometry instance */

RenderGeometryInstance *RenderForwardMobile::geometry_instance_create(RID in_base) {
	RenderingSystemEnums::InstanceType type = RSG::utilities->get_base_type(in_base);
	RETURN_VALUE_IF(!((1 << type) & RenderingSystemEnums::INSTANCE_GEOMETRY_MASK), nullptr);

	GeometryInstanceForwardMobile *ginstance = geometry_instance_alloc.alloc();
	ginstance->data = heap_new(GeometryInstanceForwardMobile::Data);

	ginstance->data->base = in_base;
	ginstance->data->base_type = type;
	ginstance->data->dependency_tracker.userdata = ginstance;
	ginstance->data->dependency_tracker.changed_callback = _geometry_instance_dependency_changed;
	ginstance->data->dependency_tracker.deleted_callback = _geometry_instance_dependency_deleted;

	ginstance->_mark_dirty();

	return ginstance;
}

void RendererSceneRenderImplementation::RenderForwardMobile::GeometryInstanceForwardMobile::set_transform(const Transform3D &in_transform, const AABB &in_aabb_arg, const AABB &in_transformed_aabb) {
	uint64_t frame = RSG::rasterizer->get_frame_number();
	if (frame != prev_transform_change_frame) {
		prev_transform = transform;
		prev_transform_change_frame = frame;
		prev_transform_dirty = true;
	}

	RenderGeometryInstanceBase::set_transform(in_transform, in_aabb_arg, in_transformed_aabb);
}

void RenderForwardMobile::GeometryInstanceForwardMobile::set_use_lightmap(RID in_lightmap_instance, const Rect2 &in_lightmap_uv_scale, int in_lightmap_slice_index) {
	lightmap_instance = in_lightmap_instance;
	lightmap_uv_scale = in_lightmap_uv_scale;
	lightmap_slice_index = in_lightmap_slice_index;

	_mark_dirty();
}

void RenderForwardMobile::GeometryInstanceForwardMobile::set_lightmap_capture(const Color *in_sh9) {
	if (in_sh9) {
		if (lightmap_sh == nullptr) {
			lightmap_sh = RenderForwardMobile::get_singleton()->geometry_instance_lightmap_sh.alloc();
		}

		memcpy(lightmap_sh->sh, in_sh9, sizeof(Color) * 9);
	} else {
		if (lightmap_sh != nullptr) {
			RenderForwardMobile::get_singleton()->geometry_instance_lightmap_sh.free(lightmap_sh);
			lightmap_sh = nullptr;
		}
	}
	_mark_dirty();
}

void RenderForwardMobile::geometry_instance_free(RenderGeometryInstance *in_geometry_instance) {
	GeometryInstanceForwardMobile *ginstance = static_cast<GeometryInstanceForwardMobile *>(in_geometry_instance);
	RETURN_IF_NULL(ginstance);
	if (ginstance->lightmap_sh != nullptr) {
		geometry_instance_lightmap_sh.free(ginstance->lightmap_sh);
	}
	GeometryInstanceSurfaceDataCache *surf = ginstance->surface_caches;
	while (surf) {
		GeometryInstanceSurfaceDataCache *next = surf->next;
		geometry_instance_surface_alloc.free(surf);
		surf = next;
	}
	RendererRD::MultiMeshCull::free_views(ginstance->cull_views);
	heap_delete(ginstance->data);
	geometry_instance_alloc.free(ginstance);
}

uint32_t RenderForwardMobile::geometry_instance_get_pair_mask() {
	return ((1 << RenderingSystemEnums::INSTANCE_LIGHT) + (1 << RenderingSystemEnums::INSTANCE_REFLECTION_PROBE) + (1 << RenderingSystemEnums::INSTANCE_DECAL));
}

uint32_t RenderForwardMobile::get_max_lights_total() {
	return (uint32_t)get_singleton()->get_max_elements();
}

uint32_t RenderForwardMobile::get_max_lights_per_mesh() {
	return (uint32_t)MAX_RDL_CULL;
}

void RenderForwardMobile::GeometryInstanceForwardMobile::clear_light_instances() {
	omni_light_count = 0;
	spot_light_count = 0;
	area_light_count = 0;
}

void RenderForwardMobile::GeometryInstanceForwardMobile::pair_light_instance(
		const RID in_light_instance, RenderingSystemEnums::LightType light_type, uint32_t placement_idx) {
	if (placement_idx < (uint32_t)MAX_RDL_CULL) {
		RendererRD::ForwardID light_id = RendererRD::LightStorage::get_singleton()->light_instance_get_forward_id(in_light_instance);
		switch (light_type) {
			case RenderingSystemEnums::LIGHT_OMNI: {
				omni_lights[placement_idx] = light_id;
				if (placement_idx >= omni_light_count) {
					omni_light_count = placement_idx + 1;
				}
			} break;
			case RenderingSystemEnums::LIGHT_SPOT: {
				spot_lights[placement_idx] = light_id;
				if (placement_idx >= spot_light_count) {
					spot_light_count = placement_idx + 1;
				}
			} break;
			case RenderingSystemEnums::LIGHT_AREA: {
				area_lights[placement_idx] = light_id;
				if (placement_idx >= area_light_count) {
					area_light_count = placement_idx + 1;
				}
			} break;
			default:
				break;
		}
	}
}

void RenderForwardMobile::GeometryInstanceForwardMobile::pair_reflection_probe_instances(const RID *in_reflection_probe_instances, uint32_t in_reflection_probe_instance_count) {
	reflection_probe_count = in_reflection_probe_instance_count < (uint32_t)MAX_RDL_CULL ? in_reflection_probe_instance_count : (uint32_t)MAX_RDL_CULL;
	for (uint32_t i = 0; i < reflection_probe_count; i++) {
		reflection_probes[i] = RendererRD::LightStorage::get_singleton()->reflection_probe_instance_get_forward_id(in_reflection_probe_instances[i]);
	}
}

void RenderForwardMobile::GeometryInstanceForwardMobile::pair_decal_instances(const RID *in_decal_instances, uint32_t in_decal_instance_count) {
	decals_count = in_decal_instance_count < (uint32_t)MAX_RDL_CULL ? in_decal_instance_count : (uint32_t)MAX_RDL_CULL;
	for (uint32_t i = 0; i < decals_count; i++) {
		decals[i] = RendererRD::TextureStorage::get_singleton()->decal_instance_get_forward_id(in_decal_instances[i]);
	}
}

void RenderForwardMobile::GeometryInstanceForwardMobile::set_softshadow_projector_pairing(bool in_softshadow, bool in_projector) {
	use_projector = in_projector;
	use_soft_shadow = in_softshadow;
}

void RenderForwardMobile::GeometryInstanceForwardMobile::_mark_dirty() {
	if (dirty_list_element.in_list()) {
		return;
	}

	//clear surface caches
	GeometryInstanceSurfaceDataCache *surf = surface_caches;

	while (surf) {
		GeometryInstanceSurfaceDataCache *next = surf->next;
		RenderForwardMobile::get_singleton()->geometry_instance_surface_alloc.free(surf);
		surf = next;
	}

	surface_caches = nullptr;

	RenderForwardMobile::get_singleton()->geometry_instance_dirty_list.add(&dirty_list_element);
}

void RenderForwardMobile::_update_global_pipeline_data_requirements_from_project() {
	const int msaa_2d_mode = GET_PROJECT_SETTING("rendering/anti_aliasing/quality/msaa_planar");
	const int msaa_3d_mode = GET_PROJECT_SETTING("rendering/anti_aliasing/quality/msaa_spatial");
	const bool directional_shadow_16_bits = GET_PROJECT_SETTING("rendering/lights_and_shadows/directional_shadow/16_bits");
	const bool positional_shadow_16_bits = GET_PROJECT_SETTING("rendering/lights_and_shadows/positional_shadow/atlas_16_bits");
	global_pipeline_data_required.use_16_bit_shadows = directional_shadow_16_bits || positional_shadow_16_bits;
	global_pipeline_data_required.use_32_bit_shadows = !directional_shadow_16_bits || !positional_shadow_16_bits;
	global_pipeline_data_required.target_samples = RenderSceneBuffersRD::msaa_to_samples(RenderingSystemEnums::ViewportMSAA(msaa_2d_mode));
	global_pipeline_data_required.texture_samples = RenderSceneBuffersRD::msaa_to_samples(RenderingSystemEnums::ViewportMSAA(msaa_3d_mode));
}

void RenderForwardMobile::_update_global_pipeline_data_requirements_from_light_storage() {
	RendererRD::LightStorage *light_storage = RendererRD::LightStorage::get_singleton();
	global_pipeline_data_required.use_shadow_cubemaps = light_storage->get_shadow_cubemaps_used();
	global_pipeline_data_required.use_shadow_dual_paraboloid = light_storage->get_shadow_dual_paraboloid_used();
}

void RenderForwardMobile::_geometry_instance_add_surface_with_material(GeometryInstanceForwardMobile *ginstance, uint32_t in_surface, SceneShaderForwardMobile::MaterialData *in_material, uint32_t in_material_id, uint32_t in_shader_id, RID in_mesh) {
	RendererRD::MeshStorage *mesh_storage = RendererRD::MeshStorage::get_singleton();
	uint32_t flags = 0;

	if (in_material->shader_data->uses_sss) {
		flags |= GeometryInstanceSurfaceDataCache::FLAG_USES_SUBSURFACE_SCATTERING;
	}

	if (in_material->shader_data->uses_screen_texture) {
		flags |= GeometryInstanceSurfaceDataCache::FLAG_USES_SCREEN_TEXTURE;
		global_surface_data.screen_texture_used = true;
	}

	if (in_material->shader_data->uses_depth_texture) {
		flags |= GeometryInstanceSurfaceDataCache::FLAG_USES_DEPTH_TEXTURE;
		global_surface_data.depth_texture_used = true;
	}

	if (in_material->shader_data->uses_normal_texture) {
		flags |= GeometryInstanceSurfaceDataCache::FLAG_USES_NORMAL_TEXTURE;
	}

	if (ginstance->data->cast_double_sided_shadows) {
		flags |= GeometryInstanceSurfaceDataCache::FLAG_USES_DOUBLE_SIDED_SHADOWS;
	}

	if (in_material->shader_data->stencil_enabled) {
		flags |= GeometryInstanceSurfaceDataCache::FLAG_USES_STENCIL;
	}

	if (in_material->shader_data->uses_alpha_pass()) {
		flags |= GeometryInstanceSurfaceDataCache::FLAG_PASS_ALPHA;
		if (in_material->shader_data->uses_depth_in_alpha_pass()) {
			flags |= GeometryInstanceSurfaceDataCache::FLAG_PASS_DEPTH;
			flags |= GeometryInstanceSurfaceDataCache::FLAG_PASS_SHADOW;
		}
	} else {
		flags |= GeometryInstanceSurfaceDataCache::FLAG_PASS_OPAQUE;
		flags |= GeometryInstanceSurfaceDataCache::FLAG_PASS_DEPTH;
		flags |= GeometryInstanceSurfaceDataCache::FLAG_PASS_SHADOW;
	}

	if (in_material->shader_data->uses_particle_trails) {
		flags |= GeometryInstanceSurfaceDataCache::FLAG_USES_PARTICLE_TRAILS;
	}

	if (in_material->shader_data->stencil_enabled) {
		if (in_material->shader_data->stencil_flags & SceneShaderForwardMobile::ShaderData::STENCIL_FLAG_READ) {
			// Stencil materials which read from the stencil buffer must be in the alpha pass.
			// This is critical to preserve compatibility once we'll have the compositor.
			if (!(flags & GeometryInstanceSurfaceDataCache::FLAG_PASS_ALPHA)) {
				String shader_path = in_material->shader_data->path.is_empty() ? "" : "(" + in_material->shader_data->path + ")";
				PRINT_EDITOR_ERROR(vformat("Attempting to use a shader %s that reads stencil but is not in the alpha queue. Ensure the material uses alpha blending or has depth_draw disabled or depth_test disabled.", shader_path));
			}
		}
	}

	SceneShaderForwardMobile::MaterialData *material_shadow = nullptr;
	void *surface_shadow = nullptr;
	if (in_material->shader_data->uses_shared_shadow_material()) {
		flags |= GeometryInstanceSurfaceDataCache::FLAG_USES_SHARED_SHADOW_MATERIAL;
		material_shadow = static_cast<SceneShaderForwardMobile::MaterialData *>(RendererRD::MaterialStorage::get_singleton()->material_get_data(scene_shader.default_material, RendererRD::MaterialStorage::SHADER_TYPE_3D));

		RID shadow_mesh = mesh_storage->mesh_get_shadow_mesh(in_mesh);

		if (shadow_mesh.is_valid()) {
			surface_shadow = mesh_storage->mesh_get_surface(shadow_mesh, in_surface);
		}

	} else {
		material_shadow = in_material;
	}

	GeometryInstanceSurfaceDataCache *sdcache = geometry_instance_surface_alloc.alloc();

	sdcache->flags = flags;

	sdcache->shader = in_material->shader_data;
	sdcache->material = in_material;
	sdcache->material_uniform_set = in_material->uniform_set;
	sdcache->surface = mesh_storage->mesh_get_surface(in_mesh, in_surface);
	sdcache->primitive = mesh_storage->mesh_surface_get_primitive(sdcache->surface);
	sdcache->surface_index = in_surface;

	if (ginstance->data->dirty_dependencies) {
		RSG::utilities->base_update_dependency(in_mesh, &ginstance->data->dependency_tracker);
	}

	//shadow
	sdcache->shader_shadow = material_shadow->shader_data;
	sdcache->material_uniform_set_shadow = material_shadow->uniform_set;

	sdcache->surface_shadow = surface_shadow ? surface_shadow : sdcache->surface;

	sdcache->owner = ginstance;

	sdcache->next = ginstance->surface_caches;
	ginstance->surface_caches = sdcache;

	//sortkey

	sdcache->sort.sort_key1 = 0;
	sdcache->sort.sort_key2 = 0;

	sdcache->sort.surface_index = in_surface;
	sdcache->sort.material_id_hi = (in_material_id & 0xFF000000) >> 24;
	sdcache->sort.material_id_lo = (in_material_id & 0x00FFFFFF);
	sdcache->sort.shader_id = in_shader_id;
	sdcache->sort.geometry_id = in_mesh.get_local_index();
	sdcache->sort.priority = in_material->priority;

	uint64_t format = RendererRD::MeshStorage::get_singleton()->mesh_surface_get_format(sdcache->surface);
	if (in_material->shader_data->uses_tangent && !in_material->shader_data->writes_tangent && !(format & RenderingSystemEnums::ARRAY_FORMAT_TANGENT)) {
		String shader_path = in_material->shader_data->path.is_empty() ? "" : "(" + in_material->shader_data->path + ")";
		String mesh_path = mesh_storage->mesh_get_path(in_mesh).is_empty() ? "" : "(" + mesh_storage->mesh_get_path(in_mesh) + ")";
		PRINT_EDITOR_WARNING(vformat("Attempting to use a shader %s that requires tangents with a mesh %s that doesn't contain tangents. Ensure that meshes are imported with the 'ensure_tangents' option. If creating your own meshes, add an `ARRAY_TANGENT` array (when using ArrayMesh) or call `generate_tangents()` (when using SurfaceTool).", shader_path, mesh_path));
	}

#if PRELOAD_PIPELINES_ON_SURFACE_CACHE_CONSTRUCTION
	if (!sdcache->compilation_dirty_element.in_list()) {
		geometry_surface_compilation_dirty_list.add(&sdcache->compilation_dirty_element);
	}

	if (!sdcache->compilation_all_element.in_list()) {
		geometry_surface_compilation_all_list.add(&sdcache->compilation_all_element);
	}
#endif
}

void RenderForwardMobile::_geometry_instance_add_surface_with_material_chain(GeometryInstanceForwardMobile *ginstance, uint32_t in_surface, SceneShaderForwardMobile::MaterialData *in_material, RID in_mat_src, RID in_mesh) {
	SceneShaderForwardMobile::MaterialData *material = in_material;
	RendererRD::MaterialStorage *material_storage = RendererRD::MaterialStorage::get_singleton();

	_geometry_instance_add_surface_with_material(ginstance, in_surface, material, in_mat_src.get_local_index(), material_storage->material_get_shader_id(in_mat_src), in_mesh);

	while (material->next_pass.is_valid()) {
		RID next_pass = material->next_pass;
		material = static_cast<SceneShaderForwardMobile::MaterialData *>(material_storage->material_get_data(next_pass, RendererRD::MaterialStorage::SHADER_TYPE_3D));
		if (!material || !material->shader_data->is_valid()) {
			break;
		}
		if (ginstance->data->dirty_dependencies) {
			material_storage->material_update_dependency(next_pass, &ginstance->data->dependency_tracker);
		}
		_geometry_instance_add_surface_with_material(ginstance, in_surface, material, next_pass.get_local_index(), material_storage->material_get_shader_id(next_pass), in_mesh);
	}
}

void RenderForwardMobile::_geometry_instance_add_surface(GeometryInstanceForwardMobile *ginstance, uint32_t in_surface, RID in_material, RID in_mesh) {
	RendererRD::MaterialStorage *material_storage = RendererRD::MaterialStorage::get_singleton();
	RID m_src;

	m_src = ginstance->data->material_override.is_valid() ? ginstance->data->material_override : in_material;

	SceneShaderForwardMobile::MaterialData *material = nullptr;

	if (m_src.is_valid()) {
		material = static_cast<SceneShaderForwardMobile::MaterialData *>(material_storage->material_get_data(m_src, RendererRD::MaterialStorage::SHADER_TYPE_3D));
		if (!material || !material->shader_data->is_valid()) {
			material = nullptr;
		}
	}

	if (material) {
		if (ginstance->data->dirty_dependencies) {
			material_storage->material_update_dependency(m_src, &ginstance->data->dependency_tracker);
		}
	} else {
		material = static_cast<SceneShaderForwardMobile::MaterialData *>(material_storage->material_get_data(scene_shader.default_material, RendererRD::MaterialStorage::SHADER_TYPE_3D));
		m_src = scene_shader.default_material;
	}

	RETURN_IF_NULL(material);

	_geometry_instance_add_surface_with_material_chain(ginstance, in_surface, material, m_src, in_mesh);

	if (ginstance->data->material_overlay.is_valid()) {
		m_src = ginstance->data->material_overlay;

		material = static_cast<SceneShaderForwardMobile::MaterialData *>(material_storage->material_get_data(m_src, RendererRD::MaterialStorage::SHADER_TYPE_3D));
		if (material && material->shader_data->is_valid()) {
			if (ginstance->data->dirty_dependencies) {
				material_storage->material_update_dependency(m_src, &ginstance->data->dependency_tracker);
			}

			_geometry_instance_add_surface_with_material_chain(ginstance, in_surface, material, m_src, in_mesh);
		}
	}
}

void RenderForwardMobile::_geometry_instance_update(RenderGeometryInstance *in_geometry_instance) {
	RendererRD::MeshStorage *mesh_storage = RendererRD::MeshStorage::get_singleton();
	RendererRD::ParticlesStorage *particles_storage = RendererRD::ParticlesStorage::get_singleton();
	GeometryInstanceForwardMobile *ginstance = static_cast<GeometryInstanceForwardMobile *>(in_geometry_instance);

	if (ginstance->data->dirty_dependencies) {
		ginstance->data->dependency_tracker.update_begin();
	}

	//add geometry for drawing
	switch (ginstance->data->base_type) {
		case RenderingSystemEnums::INSTANCE_MESH: {
			const RID *materials = nullptr;
			uint32_t surface_count;
			RID mesh = ginstance->data->base;

			materials = mesh_storage->mesh_get_surface_count_and_materials(mesh, surface_count);
			if (materials) {
				//if no materials, no surfaces.
				const RID *inst_materials = ginstance->data->surface_materials.ptr();
				uint32_t surf_mat_count = ginstance->data->surface_materials.size();

				for (uint32_t j = 0; j < surface_count; j++) {
					RID material = (j < surf_mat_count && inst_materials[j].is_valid()) ? inst_materials[j] : materials[j];
					_geometry_instance_add_surface(ginstance, j, material, mesh);
				}
			}

			ginstance->instance_count = 1;

		} break;

		case RenderingSystemEnums::INSTANCE_MULTIMESH: {
			RID mesh = mesh_storage->multimesh_get_mesh(ginstance->data->base);
			if (mesh.is_valid()) {
				const RID *materials = nullptr;
				uint32_t surface_count;

				materials = mesh_storage->mesh_get_surface_count_and_materials(mesh, surface_count);
				if (materials) {
					for (uint32_t j = 0; j < surface_count; j++) {
						_geometry_instance_add_surface(ginstance, j, materials[j], mesh);
					}
				}

				ginstance->instance_count = mesh_storage->multimesh_get_instances_to_draw(ginstance->data->base);
			}

		} break;
#if 0
		case RenderingSystemEnums::INSTANCE_IMMEDIATE: {
			RasterizerStorageGLES3::Immediate *immediate = storage->immediate_owner.get_or_null(inst->base);
			CONTINUE_IF(!immediate);

			_add_geometry(immediate, inst, nullptr, -1, in_depth_pass, in_shadow_pass_arg);

		} break;
#endif
		case RenderingSystemEnums::INSTANCE_PARTICLES: {
			int draw_passes = particles_storage->particles_get_draw_passes(ginstance->data->base);

			for (int j = 0; j < draw_passes; j++) {
				RID mesh = particles_storage->particles_get_draw_pass_mesh(ginstance->data->base, j);
				if (!mesh.is_valid()) {
					continue;
				}

				const RID *materials = nullptr;
				uint32_t surface_count;

				materials = mesh_storage->mesh_get_surface_count_and_materials(mesh, surface_count);
				if (materials) {
					for (uint32_t k = 0; k < surface_count; k++) {
						_geometry_instance_add_surface(ginstance, k, materials[k], mesh);
					}
				}
			}

			ginstance->instance_count = particles_storage->particles_get_amount(ginstance->data->base, ginstance->trail_steps);

		} break;

		default: {
		}
	}

	//Fill push constant

	bool store_transform = true;
	ginstance->base_flags = 0;

	if (ginstance->data->base_type == RenderingSystemEnums::INSTANCE_MULTIMESH) {
		ginstance->base_flags |= INSTANCE_DATA_FLAG_MULTIMESH;

		if (mesh_storage->multimesh_get_transform_format(ginstance->data->base) == RenderingSystemEnums::MULTIMESH_TRANSFORM_2D) {
			ginstance->base_flags |= INSTANCE_DATA_FLAG_MULTIMESH_FORMAT_2D;
		}
		if (mesh_storage->multimesh_uses_colors(ginstance->data->base)) {
			ginstance->base_flags |= INSTANCE_DATA_FLAG_MULTIMESH_HAS_COLOR;
		}
		if (mesh_storage->multimesh_uses_custom_data(ginstance->data->base)) {
			ginstance->base_flags |= INSTANCE_DATA_FLAG_MULTIMESH_HAS_CUSTOM_DATA;
		}
		if (mesh_storage->multimesh_uses_indirect(ginstance->data->base)) {
			ginstance->base_flags |= INSTANCE_DATA_FLAG_MULTIMESH_INDIRECT;
		}

		ginstance->transforms_uniform_set = mesh_storage->multimesh_get_3d_uniform_set(ginstance->data->base, scene_shader.default_shader_rd, TRANSFORMS_UNIFORM_SET);

	} else if (ginstance->data->base_type == RenderingSystemEnums::INSTANCE_PARTICLES) {
		ginstance->base_flags |= INSTANCE_DATA_FLAG_PARTICLES;
		ginstance->base_flags |= INSTANCE_DATA_FLAG_MULTIMESH;
		if (false) { // 2D particles
			ginstance->base_flags |= INSTANCE_DATA_FLAG_MULTIMESH_FORMAT_2D;
		}

		ginstance->base_flags |= INSTANCE_DATA_FLAG_MULTIMESH_HAS_COLOR;
		ginstance->base_flags |= INSTANCE_DATA_FLAG_MULTIMESH_HAS_CUSTOM_DATA;

		//for particles, stride is the trail size
		ginstance->base_flags |= (ginstance->trail_steps << INSTANCE_DATA_FLAGS_PARTICLE_TRAIL_SHIFT);

		if (!particles_storage->particles_is_using_local_coords(ginstance->data->base)) {
			store_transform = false;
		}
		if (particles_storage->particles_get_frame_counter(ginstance->data->base) == 0) {
			// Particles haven't been cleared or updated, update once now to ensure they are ready to render.
			particles_storage->update_particles();
		}

		ginstance->transforms_uniform_set = particles_storage->particles_get_instance_buffer_uniform_set(ginstance->data->base, scene_shader.default_shader_rd, TRANSFORMS_UNIFORM_SET);

		if (ginstance->data->dirty_dependencies) {
			particles_storage->particles_update_dependency(ginstance->data->base, &ginstance->data->dependency_tracker);
		}
	} else if (ginstance->data->base_type == RenderingSystemEnums::INSTANCE_MESH) {
		if (mesh_storage->skeleton_is_valid(ginstance->data->skeleton)) {
			ginstance->transforms_uniform_set = mesh_storage->skeleton_get_3d_uniform_set(ginstance->data->skeleton, scene_shader.default_shader_rd, TRANSFORMS_UNIFORM_SET);
			if (ginstance->data->dirty_dependencies) {
				mesh_storage->skeleton_update_dependency(ginstance->data->skeleton, &ginstance->data->dependency_tracker);
			}
		} else {
			ginstance->transforms_uniform_set = RID();
		}
	}

	ginstance->store_transform_cache = store_transform;

	if (ginstance->data->dirty_dependencies) {
		ginstance->data->dependency_tracker.update_end();
		ginstance->data->dirty_dependencies = false;
	}

	ginstance->dirty_list_element.remove_from_list();
}

static RenderingDevice::FramebufferFormatID _get_color_framebuffer_format_for_pipeline(RenderingDevice::DataFormat in_color_format, bool in_can_be_storage, RenderingDevice::TextureSamples in_samples_arg, RenderingDevice::TextureSamples in_target_samples, bool in_vrs, bool in_post_pass, bool in_hdr_arg, uint32_t in_view_count) {
	const bool multisampling = in_samples_arg > RenderingDevice::TEXTURE_SAMPLES_1;
	RenderingDevice::AttachmentFormat attachment;

	RenderingDevice::AttachmentFormat unused_attachment;
	unused_attachment.usage_flags = RenderingDevice::AttachmentFormat::UNUSED_ATTACHMENT;

	thread_local Vector<RenderingDevice::AttachmentFormat> attachments;
	attachments.clear();

	// Color attachment.
	attachment.samples = in_samples_arg;
	attachment.format = in_color_format;
	attachment.usage_flags = RenderSceneBuffersRD::get_color_usage_bits(false, multisampling, in_can_be_storage);
	attachments.push_back(attachment);

	// Depth attachment.
	attachment.samples = in_samples_arg;
	attachment.format = RenderSceneBuffersRD::get_depth_format(false, multisampling, in_can_be_storage);
	attachment.usage_flags = RenderSceneBuffersRD::get_depth_usage_bits(false, multisampling, in_can_be_storage);
	attachments.push_back(attachment);

	if (in_vrs) {
		// VRS attachment.
		attachment.samples = RenderingDevice::TEXTURE_SAMPLES_1;
		attachment.format = RenderSceneBuffersRD::get_vrs_format();
		attachment.usage_flags = RenderSceneBuffersRD::get_vrs_usage_bits();
		attachments.push_back(attachment);
	}

	if (multisampling) {
		// Resolve attachment.
		attachment.samples = RenderingDevice::TEXTURE_SAMPLES_1;
		attachment.format = in_color_format;
		attachment.usage_flags = RenderSceneBuffersRD::get_color_usage_bits(true, false, in_can_be_storage);
		attachments.push_back(attachment);
	}

	RenderingDevice::FramebufferPass pass;
	thread_local Vector<RenderingDevice::FramebufferPass> passes;
	passes.clear();
	pass.color_attachments.clear();
	pass.color_attachments.push_back(0);
	pass.depth_attachment = 1;

	if (multisampling) {
		pass.resolve_attachments.push_back(attachments.size() - 1);
	}

	passes.push_back(pass);

	if (in_post_pass) {
		attachment.format = RendererRD::TextureStorage::render_target_get_color_format(in_hdr_arg, false);

		if (in_view_count > 1 || in_target_samples == RenderingDevice::TEXTURE_SAMPLES_1) {
			attachment.samples = RenderingDevice::TEXTURE_SAMPLES_1;
			attachment.usage_flags = RendererRD::TextureStorage::render_target_get_color_usage_bits(false);
		} else {
			attachment.samples = in_target_samples;
			attachment.usage_flags = RendererRD::TextureStorage::render_target_get_color_usage_bits(true);
		}

		attachments.push_back(attachment);

		RenderingDevice::FramebufferPass blit_pass;
		blit_pass.input_attachments.push_back(multisampling ? (attachments.size() - 2) : 0);
		blit_pass.color_attachments.push_back(attachments.size() - 1);
		passes.push_back(blit_pass);
	}

	int32_t vrs_attachment = in_vrs ? 2 : -1;
	return RenderingDevice::get_singleton()->framebuffer_format_create_multipass(attachments, passes, in_view_count, vrs_attachment);
}

static RenderingDevice::FramebufferFormatID _get_reflection_probe_color_framebuffer_format_for_pipeline(bool in_storage_arg) {
	RenderingDevice::AttachmentFormat attachment;
	thread_local Vector<RenderingDevice::AttachmentFormat> attachments;
	attachments.clear();

	attachment.format = RendererRD::LightStorage::get_reflection_probe_color_format();
	attachment.usage_flags = RendererRD::LightStorage::get_reflection_probe_color_usage_bits(in_storage_arg);
	attachments.push_back(attachment);

	attachment.format = RendererRD::LightStorage::get_reflection_probe_depth_format();
	attachment.usage_flags = RendererRD::LightStorage::get_reflection_probe_depth_usage_bits();
	attachments.push_back(attachment);

	return RenderingDevice::get_singleton()->framebuffer_format_create(attachments);
}

static RenderingDevice::FramebufferFormatID _get_shadow_cubemap_framebuffer_format_for_pipeline() {
	thread_local LocalVector<RenderingDevice::AttachmentFormat> attachments;
	attachments.clear();

	RenderingDevice::AttachmentFormat attachment;
	attachment.format = RendererRD::LightStorage::get_cubemap_depth_format();
	attachment.usage_flags = RendererRD::LightStorage::get_cubemap_depth_usage_bits();
	attachments.push_back(attachment);

	return RenderingDevice::get_singleton()->framebuffer_format_create(Vector<RenderingDevice::AttachmentFormat>(attachments));
}

static RenderingDevice::FramebufferFormatID _get_shadow_atlas_framebuffer_format_for_pipeline(bool in_use_16_bits) {
	thread_local LocalVector<RenderingDevice::AttachmentFormat> attachments;
	attachments.clear();

	RenderingDevice::AttachmentFormat attachment;
	attachment.format = RendererRD::LightStorage::get_shadow_atlas_depth_format(in_use_16_bits);
	attachment.usage_flags = RendererRD::LightStorage::get_shadow_atlas_depth_usage_bits();
	attachments.push_back(attachment);

	return RenderingDevice::get_singleton()->framebuffer_format_create(Vector<RenderingDevice::AttachmentFormat>(attachments));
}

void RenderForwardMobile::_mesh_compile_pipeline_for_surface(SceneShaderForwardMobile::ShaderData *in_shader, void *in_mesh_surface, bool in_instanced_surface, RenderingSystemEnums::PipelineSource in_source, SceneShaderForwardMobile::ShaderData::PipelineKey &out_pipeline_key, Vector<ShaderPipelinePair> *out_pipeline_pairs) {
	if (disable_ubershaders) {
		return;
	}

	RendererRD::MeshStorage *mesh_storage = RendererRD::MeshStorage::get_singleton();
	uint64_t input_mask = in_shader->get_vertex_input_mask(out_pipeline_key.version, true);
	bool emulate_point_size = in_shader->uses_point_size && scene_shader.emulate_point_size;
	out_pipeline_key.vertex_format_id = mesh_storage->mesh_surface_get_vertex_format(in_mesh_surface, input_mask, in_instanced_surface, false, emulate_point_size);
	out_pipeline_key.ubershader = true;
	in_shader->pipeline_hash_map.compile_pipeline(out_pipeline_key, out_pipeline_key.hash(), in_source, out_pipeline_key.ubershader);

	if (out_pipeline_pairs != nullptr) {
		out_pipeline_pairs->push_back({ in_shader, out_pipeline_key });
	}
}

void RenderForwardMobile::_mesh_compile_pipelines_for_surface(const SurfacePipelineData &in_surface, const GlobalPipelineData &in_global, RenderingSystemEnums::PipelineSource in_source, Vector<ShaderPipelinePair> *out_pipeline_pairs) {
	RendererRD::MeshStorage *mesh_storage = RendererRD::MeshStorage::get_singleton();
	bool octmap_use_storage = !copy_effects->get_raster_effects().has_flag(RendererRD::CopyEffects::RASTER_EFFECT_OCTMAP);

	// Set the attributes common to all pipelines.
	SceneShaderForwardMobile::ShaderData::PipelineKey pipeline_key;
	pipeline_key.cull_mode = RenderingDevice::POLYGON_CULL_DISABLED;
	pipeline_key.primitive_type = mesh_storage->mesh_surface_get_primitive(in_surface.mesh_surface);
	pipeline_key.wireframe = false;

	const bool multiview_enabled = in_global.use_multiview && scene_shader.is_multiview_shader_group_enabled();
	const bool buffers_can_be_storage = _render_buffers_can_be_storage();
	const uint32_t vrs_iterations = in_global.use_vrs ? 2 : 1;

	const uint32_t post_pass_start = in_global.use_separate_post_pass ? 0 : 1;
	const uint32_t post_pass_iterations = in_global.use_subpass_post_pass ? 2 : (post_pass_start + 1);

	const uint32_t hdr_start = in_global.use_ldr_render_target ? 0 : 1;
	const uint32_t hdr_target_iterations = in_global.use_hdr_render_target ? 2 : 1;

	for (uint32_t use_vrs = 0; use_vrs < vrs_iterations; use_vrs++) {
		for (uint32_t use_post_pass = post_pass_start; use_post_pass < post_pass_iterations; use_post_pass++) {
			const uint32_t hdr_iterations = use_post_pass ? hdr_target_iterations : (hdr_start + 1);
			for (uint32_t use_hdr = hdr_start; use_hdr < hdr_iterations; use_hdr++) {
				const RenderingDevice::DataFormat buffers_color_format = use_hdr ? RenderingDevice::DATA_FORMAT_R16G16B16A16_SFLOAT : _render_buffers_get_preferred_color_format();
				pipeline_key.version = SceneShaderForwardMobile::SHADER_VERSION_COLOR_PASS;
				pipeline_key.framebuffer_format_id = _get_color_framebuffer_format_for_pipeline(buffers_color_format, buffers_can_be_storage, RenderingDevice::TextureSamples(in_global.texture_samples), RenderingDevice::TextureSamples(in_global.target_samples), use_vrs, use_post_pass, use_hdr, 1);
				_mesh_compile_pipeline_for_surface(in_surface.shader, in_surface.mesh_surface, in_surface.instanced, in_source, pipeline_key, out_pipeline_pairs);

				if (in_global.use_lightmaps && in_surface.can_use_lightmap) {
					pipeline_key.version = SceneShaderForwardMobile::SHADER_VERSION_LIGHTMAP_COLOR_PASS;
					_mesh_compile_pipeline_for_surface(in_surface.shader, in_surface.mesh_surface, in_surface.instanced, in_source, pipeline_key, out_pipeline_pairs);
				}

				if (multiview_enabled) {
					// View count is assumed to be 2 as the configuration is dependent on the viewport. It's likely a safe assumption for stereo rendering.
					const uint32_t view_count = 2;
					pipeline_key.version = SceneShaderForwardMobile::SHADER_VERSION_COLOR_PASS_MULTIVIEW;
					pipeline_key.framebuffer_format_id = _get_color_framebuffer_format_for_pipeline(buffers_color_format, buffers_can_be_storage, RenderingDevice::TextureSamples(in_global.texture_samples), RenderingDevice::TextureSamples(in_global.target_samples), use_vrs, use_post_pass, use_hdr, view_count);
					_mesh_compile_pipeline_for_surface(in_surface.shader, in_surface.mesh_surface, in_surface.instanced, in_source, pipeline_key, out_pipeline_pairs);

					if (in_global.use_lightmaps && in_surface.can_use_lightmap) {
						pipeline_key.version = SceneShaderForwardMobile::SHADER_VERSION_LIGHTMAP_COLOR_PASS_MULTIVIEW;
						_mesh_compile_pipeline_for_surface(in_surface.shader, in_surface.mesh_surface, in_surface.instanced, in_source, pipeline_key, out_pipeline_pairs);
					}
				}
			}
		}
	}

	if (in_global.use_reflection_probes) {
		pipeline_key.version = SceneShaderForwardMobile::SHADER_VERSION_COLOR_PASS;
		pipeline_key.framebuffer_format_id = _get_reflection_probe_color_framebuffer_format_for_pipeline(octmap_use_storage);
		_mesh_compile_pipeline_for_surface(in_surface.shader, in_surface.mesh_surface, in_surface.instanced, in_source, pipeline_key, out_pipeline_pairs);
	}

	if (!in_surface.uses_depth) {
		return;
	}

	if (in_global.use_shadow_cubemaps) {
		pipeline_key.version = SceneShaderForwardMobile::SHADER_VERSION_SHADOW_PASS;
		pipeline_key.framebuffer_format_id = _get_shadow_cubemap_framebuffer_format_for_pipeline();
		_mesh_compile_pipeline_for_surface(in_surface.shader_shadow, in_surface.mesh_surface_shadow, in_surface.instanced, in_source, pipeline_key, out_pipeline_pairs);
	}

	const uint32_t use_16_bits_start = in_global.use_32_bit_shadows ? 0 : 1;
	const uint32_t use_16_bits_iterations = in_global.use_16_bit_shadows ? 2 : 1;
	for (uint32_t use_16_bits = use_16_bits_start; use_16_bits < use_16_bits_iterations; use_16_bits++) {
		pipeline_key.version = SceneShaderForwardMobile::SHADER_VERSION_SHADOW_PASS;
		pipeline_key.framebuffer_format_id = _get_shadow_atlas_framebuffer_format_for_pipeline(use_16_bits);
		_mesh_compile_pipeline_for_surface(in_surface.shader_shadow, in_surface.mesh_surface_shadow, in_surface.instanced, in_source, pipeline_key, out_pipeline_pairs);

		if (in_global.use_shadow_dual_paraboloid) {
			pipeline_key.version = SceneShaderForwardMobile::SHADER_VERSION_SHADOW_PASS_DP;
			_mesh_compile_pipeline_for_surface(in_surface.shader_shadow, in_surface.mesh_surface_shadow, in_surface.instanced, in_source, pipeline_key, out_pipeline_pairs);
		}

		if (multiview_enabled) {
			pipeline_key.version = SceneShaderForwardMobile::SHADER_VERSION_SHADOW_PASS_MULTIVIEW;
			_mesh_compile_pipeline_for_surface(in_surface.shader_shadow, in_surface.mesh_surface_shadow, in_surface.instanced, in_source, pipeline_key, out_pipeline_pairs);
		}
	}
}

void RenderForwardMobile::_mesh_generate_all_pipelines_for_surface_cache(GeometryInstanceSurfaceDataCache *in_surface_cache, const GlobalPipelineData &in_global) {
	bool uses_alpha_pass = (in_surface_cache->flags & GeometryInstanceSurfaceDataCache::FLAG_PASS_ALPHA) != 0;
	SurfacePipelineData surface;
	surface.mesh_surface = in_surface_cache->surface;
	surface.mesh_surface_shadow = in_surface_cache->surface_shadow;
	surface.shader = in_surface_cache->shader;
	surface.shader_shadow = in_surface_cache->shader_shadow;
	surface.instanced = in_surface_cache->owner->mesh_instance.is_valid();
	surface.uses_opaque = !uses_alpha_pass;
	surface.uses_transparent = uses_alpha_pass;
	surface.uses_depth = (in_surface_cache->flags & (GeometryInstanceSurfaceDataCache::FLAG_PASS_DEPTH | GeometryInstanceSurfaceDataCache::FLAG_PASS_OPAQUE | GeometryInstanceSurfaceDataCache::FLAG_PASS_SHADOW)) != 0;
	surface.can_use_lightmap = in_surface_cache->owner->lightmap_instance.is_valid() || in_surface_cache->owner->lightmap_sh;
	_mesh_compile_pipelines_for_surface(surface, in_global, RenderingSystemEnums::PIPELINE_SOURCE_SURFACE);
}

void RenderForwardMobile::_update_dirty_geometry_instances() {
	while (geometry_instance_dirty_list.first()) {
		_geometry_instance_update(geometry_instance_dirty_list.first()->self());
	}

	_update_dirty_geometry_pipelines();
}

void RenderForwardMobile::_update_dirty_geometry_pipelines() {
	if (global_pipeline_data_required.key != global_pipeline_data_compiled.key) {
		// Go through the entire list of surfaces and compile pipelines for everything again.
		for (GeometryInstanceSurfaceDataCache &surface_cache : geometry_surface_compilation_all_list) {
			_mesh_generate_all_pipelines_for_surface_cache(&surface_cache, global_pipeline_data_required);

			if (surface_cache.compilation_dirty_element.in_list()) {
				// Remove any elements from the dirty list as they don't need to be processed again.
				geometry_surface_compilation_dirty_list.remove(&surface_cache.compilation_dirty_element);
			}
		}

		global_pipeline_data_compiled.key = global_pipeline_data_required.key;
	} else {
		// Compile pipelines only for the dirty list.
		if (!geometry_surface_compilation_dirty_list.first()) {
			return;
		}

		while (geometry_surface_compilation_dirty_list.first() != nullptr) {
			GeometryInstanceSurfaceDataCache *surface_cache = geometry_surface_compilation_dirty_list.first()->self();
			_mesh_generate_all_pipelines_for_surface_cache(surface_cache, global_pipeline_data_compiled);
			surface_cache->compilation_dirty_element.remove_from_list();
		}
	}
}

void RenderForwardMobile::_geometry_instance_dependency_changed(Dependency::DependencyChangedNotification in_notification, DependencyTracker *in_tracker) {
	switch (in_notification) {
		case Dependency::DEPENDENCY_CHANGED_MATERIAL:
		case Dependency::DEPENDENCY_CHANGED_MESH:
		case Dependency::DEPENDENCY_CHANGED_PARTICLES:
		case Dependency::DEPENDENCY_CHANGED_MULTIMESH:
		case Dependency::DEPENDENCY_CHANGED_SKELETON_DATA: {
			static_cast<RenderGeometryInstance *>(in_tracker->userdata)->_mark_dirty();
			static_cast<GeometryInstanceForwardMobile *>(in_tracker->userdata)->data->dirty_dependencies = true;
		} break;
		case Dependency::DEPENDENCY_CHANGED_MULTIMESH_VISIBLE_INSTANCES: {
			GeometryInstanceForwardMobile *ginstance = static_cast<GeometryInstanceForwardMobile *>(in_tracker->userdata);
			if (ginstance->data->base_type == RenderingSystemEnums::INSTANCE_MULTIMESH) {
				ginstance->instance_count = RendererRD::MeshStorage::get_singleton()->multimesh_get_instances_to_draw(ginstance->data->base);
			}
		} break;
		default: {
			//rest of notifications of no interest
		} break;
	}
}
void RenderForwardMobile::_geometry_instance_dependency_deleted(const RID &in_dependency, DependencyTracker *in_tracker) {
	static_cast<RenderGeometryInstance *>(in_tracker->userdata)->_mark_dirty();
	static_cast<GeometryInstanceForwardMobile *>(in_tracker->userdata)->data->dirty_dependencies = true;
}

/* misc */

bool RenderForwardMobile::is_dynamic_gi_supported() const {
	return false;
}

bool RenderForwardMobile::is_volumetric_supported() const {
	return false;
}

uint32_t RenderForwardMobile::get_max_elements() const {
	return 256;
}

RenderForwardMobile *RenderForwardMobile::singleton = nullptr;

void RenderForwardMobile::_update_shader_quality_settings() {
	SceneShaderForwardMobile::ShaderSpecialization specialization = {};
	specialization.soft_shadow_samples = soft_shadow_samples_get();
	specialization.penumbra_shadow_samples = penumbra_shadow_samples_get();
	specialization.directional_soft_shadow_samples = directional_soft_shadow_samples_get();
	specialization.directional_penumbra_shadow_samples = directional_penumbra_shadow_samples_get();
	specialization.decal_use_mipmaps =
			decals_get_filter() == RenderingSystemEnums::DECAL_FILTER_NEAREST_MIPMAPS ||
			decals_get_filter() == RenderingSystemEnums::DECAL_FILTER_LINEAR_MIPMAPS ||
			decals_get_filter() == RenderingSystemEnums::DECAL_FILTER_NEAREST_MIPMAPS_ANISOTROPIC ||
			decals_get_filter() == RenderingSystemEnums::DECAL_FILTER_LINEAR_MIPMAPS_ANISOTROPIC;

	specialization.projector_use_mipmaps =
			light_projectors_get_filter() == RenderingSystemEnums::LIGHT_PROJECTOR_FILTER_NEAREST_MIPMAPS ||
			light_projectors_get_filter() == RenderingSystemEnums::LIGHT_PROJECTOR_FILTER_LINEAR_MIPMAPS ||
			light_projectors_get_filter() == RenderingSystemEnums::LIGHT_PROJECTOR_FILTER_NEAREST_MIPMAPS_ANISOTROPIC ||
			light_projectors_get_filter() == RenderingSystemEnums::LIGHT_PROJECTOR_FILTER_LINEAR_MIPMAPS_ANISOTROPIC;

	specialization.use_lightmap_bicubic_filter = lightmap_filter_bicubic_get();
	specialization.use_material_debanding = material_use_debanding_get();
	specialization.luminance_multiplier = true; // `true` is treated as a 2.0 multiplier.
	scene_shader.set_default_specialization(specialization);

	base_uniforms_changed(); //also need this
}

RenderForwardMobile::RenderForwardMobile() {
	singleton = this;

	disable_ubershaders = RenderingDevice::get_singleton()->get_driver_workarounds().disable_ubershaders;
	if (disable_ubershaders) {
		print_verbose("Ubershaders: Disabled");
	} else {
		print_verbose("Ubershaders: Enabled");
	}

	sky.set_texture_format(_render_buffers_get_preferred_color_format());

	String defines;

	defines += "\n#define MAX_ROUGHNESS_LOD " + itos(get_roughness_layers() - 1) + ".0\n";
	if (is_using_radiance_octmap_array()) {
		defines += "\n#define USE_RADIANCE_OCTMAP_ARRAY \n";
	}
	// defines += "\n#define SDFGI_OCT_SIZE " + itos(gi.sdfgi_get_lightprobe_octahedron_size()) + "\n";
	defines += "\n#define MAX_DIRECTIONAL_LIGHT_DATA_STRUCTS " + itos(MAX_DIRECTIONAL_LIGHTS) + "\n";

	bool force_vertex_shading = GET_PROJECT_SETTING("rendering/shading/overrides/force_vertex_shading");
	if (force_vertex_shading) {
		defines += "\n#define USE_VERTEX_LIGHTING\n";
	}

	bool specular_occlusion = GET_PROJECT_SETTING("rendering/reflections/specular_occlusion/enabled");
	if (!specular_occlusion) {
		defines += "\n#define SPECULAR_OCCLUSION_DISABLED\n";
	}

	{
		//lightmaps
		scene_state.max_lightmaps = MAX_LIGHTMAPS;
		defines += "\n#define MAX_LIGHTMAP_TEXTURES " + itos(scene_state.max_lightmaps) + "\n";
		defines += "\n#define MAX_LIGHTMAPS " + itos(scene_state.max_lightmaps) + "\n";

		scene_state.lightmap_buffer = RenderingDevice::get_singleton()->storage_buffer_create(sizeof(LightmapData) * scene_state.max_lightmaps);
	}
	{
		//captures
		scene_state.max_lightmap_captures = 2048;
		scene_state.lightmap_captures = heap_new_array(LightmapCaptureData, scene_state.max_lightmap_captures);
		scene_state.lightmap_capture_buffer = RenderingDevice::get_singleton()->storage_buffer_create(sizeof(LightmapCaptureData) * scene_state.max_lightmap_captures);
	}
	{
		defines += "\n#define MATERIAL_UNIFORM_SET " + itos(MATERIAL_UNIFORM_SET) + "\n";
	}
#ifdef REAL_T_IS_DOUBLE
	{
		defines += "\n#define USE_DOUBLE_PRECISION \n";
	}
#endif
	{
#ifdef MODULE_TEXTURE_STREAMING_ENABLED
		bool texture_streaming = GET_PROJECT_SETTING("rendering/textures/streaming/enabled");
		if (texture_streaming) {
			defines += "\n#define TEXTURE_STREAMING\n";
		}
#endif
	}

	scene_shader.init(defines);
	multimesh_cull = RendererRD::MultiMeshCull::create_if_enabled();

	_update_shader_quality_settings();
	_update_global_pipeline_data_requirements_from_project();

	// Only update these from the project setting at init time.
	const bool root_hdr_render_target = GET_PROJECT_SETTING("rendering/viewport/hdr_planar");
	global_pipeline_data_required.use_hdr_render_target = root_hdr_render_target;
	global_pipeline_data_required.use_ldr_render_target = !root_hdr_render_target;
}

RenderForwardMobile::~RenderForwardMobile() {
	RSG::light_storage->directional_shadow_atlas_set_size(0);

	if (multimesh_cull != nullptr) {
		heap_delete(multimesh_cull);
		multimesh_cull = nullptr;
	}

	if (ltc.lut1_texture.is_valid()) {
		RS::get_singleton()->free_rid(ltc.lut1_texture);
	}
	if (ltc.lut2_texture.is_valid()) {
		RS::get_singleton()->free_rid(ltc.lut2_texture);
	}

	{
		scene_state.uniform_buffers.uninit();
		for (uint32_t i = 0; i < RENDER_LIST_MAX; i++) {
			scene_state.instance_buffer[i].uninit();
		}
		RenderingDevice::get_singleton()->free_rid(scene_state.lightmap_buffer);
		RenderingDevice::get_singleton()->free_rid(scene_state.lightmap_capture_buffer);
		heap_delete_array(scene_state.lightmap_captures);
	}
}
