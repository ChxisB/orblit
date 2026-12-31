/**************************************************************************/
/*  sky.cpp                                                               */

#include "sky.h"

#include "core/config/project_settings.h"
#include "core/math/math_defs.h"
#include "systems/rendering/renderer_rendering_device/effects/copy_effects.h"
#include "systems/rendering/renderer_rendering_device/framebuffer_cache_rendering_device.h"
#include "systems/rendering/renderer_rendering_device/renderer_compositor_rendering_device.h"
#include "systems/rendering/renderer_rendering_device/renderer_scene_render_rendering_device.h"
#include "systems/rendering/renderer_rendering_device/storage_rendering_device/material_storage.h"
#include "systems/rendering/renderer_rendering_device/storage_rendering_device/render_data_rendering_device.h"
#include "systems/rendering/renderer_rendering_device/storage_rendering_device/render_scene_buffers_rendering_device.h"
#include "systems/rendering/renderer_rendering_device/storage_rendering_device/texture_storage.h"
#include "systems/rendering/renderer_rendering_device/uniform_set_cache_rendering_device.h"
#include "systems/rendering/rendering_system_default.h"
#include "systems/rendering/rendering_system_globals.h"

using namespace RendererRD;

#define RB_SCOPE_SKY CACHED_NAME("sky_buffers")
#define RB_HALF_TEXTURE CACHED_NAME("half_texture")
#define RB_QUARTER_TEXTURE CACHED_NAME("quarter_texture")
#define RB_HALF_DEPTH_TEXTURE CACHED_NAME("half_depth_texture")

////////////////////////////////////////////////////////////////////////////////
// SKY SHADER

void SkyRD::SkyShaderData::set_code(const String &in_code_arg) {
	//compile

	code = in_code_arg;
	valid = false;
	ubo_size = 0;
	uniforms.clear();

	if (code.is_empty()) {
		return; //just invalid, but no error
	}

	ShaderCompiler::GeneratedCode gen_code;
	ShaderCompiler::IdentifierActions actions;
	actions.entry_point_stages["sky"] = ShaderCompiler::STAGE_FRAGMENT;

	uses_time = false;
	uses_half_res = false;
	uses_quarter_res = false;
	uses_position = false;
	uses_light = false;

	actions.render_mode_flags["use_half_res_pass"] = &uses_half_res;
	actions.render_mode_flags["use_quarter_res_pass"] = &uses_quarter_res;

	actions.usage_flag_pointers["TIME"] = &uses_time;
	actions.usage_flag_pointers["POSITION"] = &uses_position;
	actions.usage_flag_pointers["LIGHT0_ENABLED"] = &uses_light;
	actions.usage_flag_pointers["LIGHT0_ENERGY"] = &uses_light;
	actions.usage_flag_pointers["LIGHT0_DIRECTION"] = &uses_light;
	actions.usage_flag_pointers["LIGHT0_COLOR"] = &uses_light;
	actions.usage_flag_pointers["LIGHT0_SIZE"] = &uses_light;
	actions.usage_flag_pointers["LIGHT1_ENABLED"] = &uses_light;
	actions.usage_flag_pointers["LIGHT1_ENERGY"] = &uses_light;
	actions.usage_flag_pointers["LIGHT1_DIRECTION"] = &uses_light;
	actions.usage_flag_pointers["LIGHT1_COLOR"] = &uses_light;
	actions.usage_flag_pointers["LIGHT1_SIZE"] = &uses_light;
	actions.usage_flag_pointers["LIGHT2_ENABLED"] = &uses_light;
	actions.usage_flag_pointers["LIGHT2_ENERGY"] = &uses_light;
	actions.usage_flag_pointers["LIGHT2_DIRECTION"] = &uses_light;
	actions.usage_flag_pointers["LIGHT2_COLOR"] = &uses_light;
	actions.usage_flag_pointers["LIGHT2_SIZE"] = &uses_light;
	actions.usage_flag_pointers["LIGHT3_ENABLED"] = &uses_light;
	actions.usage_flag_pointers["LIGHT3_ENERGY"] = &uses_light;
	actions.usage_flag_pointers["LIGHT3_DIRECTION"] = &uses_light;
	actions.usage_flag_pointers["LIGHT3_COLOR"] = &uses_light;
	actions.usage_flag_pointers["LIGHT3_SIZE"] = &uses_light;

	actions.uniforms = &uniforms;

	// !BAS! Contemplate making `SkyShader sky` accessible from this struct or even part of this struct.
	RendererSceneRenderRD *scene_singleton = static_cast<RendererSceneRenderRD *>(RendererSceneRenderRD::singleton);

	Error err = scene_singleton->sky.sky_shader.compiler.compile(RenderingSystemEnums::SHADER_SKY, code, &actions, path, gen_code);
	RETURN_IF_MSG(err != OK, "Shader compilation failed.");

	if (version.is_null()) {
		version = scene_singleton->sky.sky_shader.shader.version_create();
	}

#if 0
	print_line("**compiling shader:");
	print_line("**defines:\n");
	for (int i = 0; i < gen_code.defines.size(); i++) {
		print_line(gen_code.defines[i]);
	}

	HashMap<String, String>::Iterator el = gen_code.code.begin();
	while (el) {
		print_line("\n**code " + el->key + ":\n" + el->value);
		++el;
	}

	print_line("\n**uniforms:\n" + gen_code.uniforms);
	print_line("\n**vertex_globals:\n" + gen_code.stage_globals[ShaderCompiler::STAGE_VERTEX]);
	print_line("\n**fragment_globals:\n" + gen_code.stage_globals[ShaderCompiler::STAGE_FRAGMENT]);
#endif

	scene_singleton->sky.sky_shader.shader.version_set_code(version, gen_code.code, gen_code.uniforms, gen_code.stage_globals[ShaderCompiler::STAGE_VERTEX], gen_code.stage_globals[ShaderCompiler::STAGE_FRAGMENT], gen_code.defines);
	RETURN_IF(!scene_singleton->sky.sky_shader.shader.version_is_valid(version));

	ubo_size = gen_code.uniform_total_size;
	ubo_offsets = gen_code.uniform_offsets;
	texture_uniforms = gen_code.texture_uniforms;

	//update pipelines

	for (int i = 0; i < SKY_VERSION_MAX; i++) {
		RenderingDevice::PipelineDepthStencilState depth_stencil_state;
		depth_stencil_state.enable_depth_test = true;
		depth_stencil_state.depth_compare_operator = RenderingDevice::COMPARE_OP_GREATER_OR_EQUAL;

		if (scene_singleton->sky.sky_shader.shader.is_variant_enabled(i)) {
			RID shader_variant = scene_singleton->sky.sky_shader.shader.version_get_shader(version, i);
			pipelines[i].setup(shader_variant, RenderingDevice::RENDER_PRIMITIVE_TRIANGLES, RenderingDevice::PipelineRasterizationState(), RenderingDevice::PipelineMultisampleState(), depth_stencil_state, RenderingDevice::PipelineColorBlendState::create_disabled(), 0);
		} else {
			pipelines[i].clear();
		}
	}

	valid = true;
}

bool SkyRD::SkyShaderData::is_animated() const {
	return false;
}

bool SkyRD::SkyShaderData::casts_shadows() const {
	return false;
}

RenderingSystemTypes::ShaderNativeSourceCode SkyRD::SkyShaderData::get_native_source_code() const {
	RendererSceneRenderRD *scene_singleton = static_cast<RendererSceneRenderRD *>(RendererSceneRenderRD::singleton);

	return scene_singleton->sky.sky_shader.shader.version_get_native_source_code(version);
}

Pair<ShaderRD *, RID> SkyRD::SkyShaderData::get_native_shader_and_version() const {
	RendererSceneRenderRD *scene_singleton = static_cast<RendererSceneRenderRD *>(RendererSceneRenderRD::singleton);
	return { &scene_singleton->sky.sky_shader.shader, version };
}

SkyRD::SkyShaderData::~SkyShaderData() {
	RendererSceneRenderRD *scene_singleton = static_cast<RendererSceneRenderRD *>(RendererSceneRenderRD::singleton);
	RETURN_IF_NULL(scene_singleton);
	//pipeline variants will clear themselves if shader is gone
	if (version.is_valid()) {
		scene_singleton->sky.sky_shader.shader.version_free(version);
	}
}

////////////////////////////////////////////////////////////////////////////////
// Sky material

bool SkyRD::SkyMaterialData::update_parameters(const HashMap<StringName, Variant> &in_parameters, bool in_uniform_dirty, bool in_textures_dirty) {
	RendererSceneRenderRD *scene_singleton = static_cast<RendererSceneRenderRD *>(RendererSceneRenderRD::singleton);

	uniform_set_updated = true;

	return update_parameters_uniform_set(in_parameters, in_uniform_dirty, in_textures_dirty, shader_data->uniforms, shader_data->ubo_offsets.ptr(), shader_data->texture_uniforms, shader_data->default_texture_params, shader_data->ubo_size, uniform_set, scene_singleton->sky.sky_shader.shader.version_get_shader(shader_data->version, 0), SKY_SET_MATERIAL, true, true);
}

SkyRD::SkyMaterialData::~SkyMaterialData() {
	free_parameters_uniform_set(uniform_set);
}

////////////////////////////////////////////////////////////////////////////////
// Render sky

static _FORCE_INLINE_ void store_transform_3x3(const Basis &in_basis, float *in_array) {
	in_array[0] = in_basis.rows[0][0];
	in_array[1] = in_basis.rows[1][0];
	in_array[2] = in_basis.rows[2][0];
	in_array[3] = 0;
	in_array[4] = in_basis.rows[0][1];
	in_array[5] = in_basis.rows[1][1];
	in_array[6] = in_basis.rows[2][1];
	in_array[7] = 0;
	in_array[8] = in_basis.rows[0][2];
	in_array[9] = in_basis.rows[1][2];
	in_array[10] = in_basis.rows[2][2];
	in_array[11] = 0;
}

void SkyRD::_render_sky(RenderingDevice::DrawListID in_list_arg, float in_time, RID in_fb, PipelineCacheRD *in_pipeline, RID in_uniform_set, RID in_texture_set, const Projection &in_projection, const Basis &in_orientation, const Vector3 &in_position, float in_luminance_multiplier, float in_brightness_multiplier, float in_border_size) {
	SkyPushConstant sky_push_constant;

	memset(&sky_push_constant, 0, sizeof(SkyPushConstant));

	// We only need key components of our projection matrix
	sky_push_constant.projection[0] = in_projection.columns[2][0];
	sky_push_constant.projection[1] = in_projection.columns[0][0];
	sky_push_constant.projection[2] = in_projection.columns[2][1];
	sky_push_constant.projection[3] = in_projection.columns[1][1];

	sky_push_constant.position[0] = in_position.x;
	sky_push_constant.position[1] = in_position.y;
	sky_push_constant.position[2] = in_position.z;
	sky_push_constant.time = in_time;
	sky_push_constant.border_size[0] = in_border_size;
	sky_push_constant.border_size[1] = 1.0f - in_border_size * 2.0;
	sky_push_constant.luminance_multiplier = in_luminance_multiplier;
	sky_push_constant.brightness_multiplier = in_brightness_multiplier;
	store_transform_3x3(in_orientation, sky_push_constant.orientation);

	RenderingDevice::FramebufferFormatID fb_format = RenderingDevice::get_singleton()->framebuffer_get_format(in_fb);

	RenderingDevice::DrawListID draw_list = in_list_arg;

	RenderingDevice::get_singleton()->draw_list_bind_render_pipeline(draw_list, in_pipeline->get_render_pipeline(RenderingDevice::INVALID_ID, fb_format, false, RenderingDevice::get_singleton()->draw_list_get_current_pass()));

	// Update uniform sets.
	{
		RenderingDevice::get_singleton()->draw_list_bind_uniform_set(draw_list, sky_scene_state.uniform_set, SKY_SET_UNIFORMS);
		if (in_uniform_set.is_valid() && RenderingDevice::get_singleton()->uniform_set_is_valid(in_uniform_set)) { // Material may not have a uniform set.
			RenderingDevice::get_singleton()->draw_list_bind_uniform_set(draw_list, in_uniform_set, SKY_SET_MATERIAL);
		}
		RenderingDevice::get_singleton()->draw_list_bind_uniform_set(draw_list, in_texture_set, SKY_SET_TEXTURES);
		// Fog uniform set can be invalidated before drawing, so validate at draw time
		if (sky_scene_state.fog_uniform_set.is_valid() && RenderingDevice::get_singleton()->uniform_set_is_valid(sky_scene_state.fog_uniform_set)) {
			RenderingDevice::get_singleton()->draw_list_bind_uniform_set(draw_list, sky_scene_state.fog_uniform_set, SKY_SET_FOG);
		} else {
			RenderingDevice::get_singleton()->draw_list_bind_uniform_set(draw_list, sky_scene_state.default_fog_uniform_set, SKY_SET_FOG);
		}
	}

	RenderingDevice::get_singleton()->draw_list_set_push_constant(draw_list, &sky_push_constant, sizeof(SkyPushConstant));

	RenderingDevice::get_singleton()->draw_list_draw(draw_list, false, 1u, 3u);
}

////////////////////////////////////////////////////////////////////////////////
// ReflectionData

void SkyRD::ReflectionData::clear_reflection_data() {
	layers.clear();
	radiance_base_octmap = RID();
	if (downsampled_radiance_octmap.is_valid()) {
		RenderingDevice::get_singleton()->free_rid(downsampled_radiance_octmap);
	}
	downsampled_radiance_octmap = RID();
	downsampled_layer.mipmaps.clear();
	coefficient_buffer = RID();
}

void SkyRD::ReflectionData::update_reflection_data(int in_size_arg, int in_mipmaps, bool in_use_array, RID in_base_cube, int in_base_layer, bool in_low_quality, int in_roughness_layers, RenderingDevice::DataFormat in_texture_format, float in_border_size) {
	//recreate radiance and all data

	int mipmaps = in_mipmaps;
	uint32_t w = in_size_arg, h = in_size_arg;

	bool use_raster_effect = RendererRD::CopyEffects::get_singleton()->get_raster_effects().has_flag(RendererRD::CopyEffects::RASTER_EFFECT_OCTMAP);
	uv_border_size = in_border_size;

	if (in_use_array) {
		int num_layers = in_low_quality ? Sky::REAL_TIME_ROUGHNESS_LAYERS : in_roughness_layers;
		for (int i = 0; i < num_layers; i++) {
			ReflectionData::Layer layer;
			uint32_t mmw = w;
			uint32_t mmh = h;
			layer.mipmaps.resize(mipmaps);
			for (int j = 0; j < mipmaps; j++) {
				ReflectionData::Layer::Mipmap &mm = layer.mipmaps[j];
				mm.size.width = mmw;
				mm.size.height = mmh;

				mm.view = RenderingDevice::get_singleton()->texture_create_shared_from_slice(RenderingDevice::TextureView(), in_base_cube, in_base_layer + i, j);

				Vector<RID> fbtex;
				fbtex.append(mm.view);
				mm.framebuffer = RenderingDevice::get_singleton()->framebuffer_create(fbtex);

				mmw = MAX(1u, mmw >> 1);
				mmh = MAX(1u, mmh >> 1);
			}

			layers.push_back(layer);
		}
	} else {
		mipmaps = in_low_quality ? Sky::REAL_TIME_ROUGHNESS_LAYERS : mipmaps;

		ReflectionData::Layer layer;
		uint32_t mmw = w;
		uint32_t mmh = h;
		layer.mipmaps.resize(mipmaps);
		for (int j = 0; j < mipmaps; j++) {
			ReflectionData::Layer::Mipmap &mm = layer.mipmaps[j];
			mm.size.width = mmw;
			mm.size.height = mmh;
			mm.view = RenderingDevice::get_singleton()->texture_create_shared_from_slice(RenderingDevice::TextureView(), in_base_cube, in_base_layer, j);

			Vector<RID> fbtex;
			fbtex.push_back(mm.view);
			mm.framebuffer = RenderingDevice::get_singleton()->framebuffer_create(fbtex);

			mmw = MAX(1u, mmw >> 1);
			mmh = MAX(1u, mmh >> 1);
		}

		layers.push_back(layer);
	}

	radiance_base_octmap = RenderingDevice::get_singleton()->texture_create_shared_from_slice(RenderingDevice::TextureView(), in_base_cube, in_base_layer, 0);
	RenderingDevice::get_singleton()->set_resource_name(radiance_base_octmap, "Radiance Base Octmap");

	RenderingDevice::TextureFormat tf;
	tf.format = in_texture_format;
	tf.width = in_low_quality ? 160 : in_size_arg >> 1; // Always 160x160 when using REALTIME.
	tf.height = in_low_quality ? 160 : in_size_arg >> 1;
	// A single roughness layer leaves no mipmaps to drop, but a texture needs at least one.
	tf.mipmaps = in_low_quality ? 5 : MAX(mipmaps - 1, 1);
	tf.usage_bits = RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_COLOR_ATTACHMENT_BIT;
	if (!use_raster_effect) {
		tf.usage_bits |= RenderingDevice::TEXTURE_USAGE_STORAGE_BIT;
	}

	downsampled_radiance_octmap = RenderingDevice::get_singleton()->texture_create(tf, RenderingDevice::TextureView());
	RenderingDevice::get_singleton()->set_resource_name(downsampled_radiance_octmap, "Downsampled Radiance Octmap");
	{
		uint32_t mmw = tf.width;
		uint32_t mmh = tf.height;
		downsampled_layer.mipmaps.resize(tf.mipmaps);
		for (uint32_t j = 0; j < downsampled_layer.mipmaps.size(); j++) {
			ReflectionData::DownsampleLayer::Mipmap &mm = downsampled_layer.mipmaps[j];
			mm.size.width = mmw;
			mm.size.height = mmh;
			mm.view = RenderingDevice::get_singleton()->texture_create_shared_from_slice(RenderingDevice::TextureView(), downsampled_radiance_octmap, 0, j);
			RenderingDevice::get_singleton()->set_resource_name(mm.view, "Downsampled Radiance Octmap Mip " + itos(j) + " ");
			if (use_raster_effect) {
				// We need a framebuffer for the octmap.
				Vector<RID> fbtex;
				fbtex.push_back(mm.view);
				mm.framebuffer = RenderingDevice::get_singleton()->framebuffer_create(fbtex);
			}

			mmw = MAX(1u, mmw >> 1);
			mmh = MAX(1u, mmh >> 1);
		}
	}
}

void SkyRD::ReflectionData::create_reflection_fast_filter(bool in_use_arrays) {
	RendererRD::CopyEffects *copy_effects = RendererRD::CopyEffects::get_singleton();
	RETURN_IF_NULL_MSG(copy_effects, "Effects haven't been initialized");
	bool use_raster_effect = copy_effects->get_raster_effects().has_flag(RendererRD::CopyEffects::RASTER_EFFECT_OCTMAP);

	if (use_raster_effect) {
		RenderingDevice::get_singleton()->draw_command_begin_label("Downsample Radiance Map");
		copy_effects->octmap_downsample_raster(radiance_base_octmap, downsampled_layer.mipmaps[0].framebuffer, downsampled_layer.mipmaps[0].size, uv_border_size);

		for (uint32_t i = 1; i < downsampled_layer.mipmaps.size(); i++) {
			copy_effects->octmap_downsample_raster(downsampled_layer.mipmaps[i - 1].view, downsampled_layer.mipmaps[i].framebuffer, downsampled_layer.mipmaps[i].size, uv_border_size);
		}
		RenderingDevice::get_singleton()->draw_command_end_label(); // Downsample Radiance

		if (in_use_arrays) {
			RenderingDevice::get_singleton()->draw_command_begin_label("Filter Radiance Map into Array Heads");
			for (uint32_t i = 0; i < layers.size(); i++) {
				copy_effects->octmap_filter_raster(downsampled_radiance_octmap, layers[i].mipmaps[0].framebuffer, i, uv_border_size);
			}
		} else {
			RenderingDevice::get_singleton()->draw_command_begin_label("Filter Radiance Map into Mipmaps Directly");
			for (uint32_t j = 0; j < layers[0].mipmaps.size(); j++) {
				copy_effects->octmap_filter_raster(downsampled_radiance_octmap, layers[0].mipmaps[j].framebuffer, j, uv_border_size);
			}
		}
		RenderingDevice::get_singleton()->draw_command_end_label(); // Filter radiance
	} else {
		RenderingDevice::get_singleton()->draw_command_begin_label("Downsample Radiance Map");
		copy_effects->octmap_downsample(radiance_base_octmap, downsampled_layer.mipmaps[0].view, downsampled_layer.mipmaps[0].size, uv_border_size);

		for (uint32_t i = 1; i < downsampled_layer.mipmaps.size(); i++) {
			copy_effects->octmap_downsample(downsampled_layer.mipmaps[i - 1].view, downsampled_layer.mipmaps[i].view, downsampled_layer.mipmaps[i].size, uv_border_size);
		}
		RenderingDevice::get_singleton()->draw_command_end_label(); // Downsample Radiance
		Vector<RID> views;
		if (in_use_arrays) {
			for (uint32_t i = 1; i < layers.size(); i++) {
				views.push_back(layers[i].mipmaps[0].view);
			}
		} else {
			for (uint32_t i = 1; i < layers[0].mipmaps.size(); i++) {
				views.push_back(layers[0].mipmaps[i].view);
			}
		}
		RenderingDevice::get_singleton()->draw_command_begin_label("Fast Filter Radiance");
		copy_effects->octmap_filter(downsampled_radiance_octmap, views, in_use_arrays, uv_border_size);
		RenderingDevice::get_singleton()->draw_command_end_label(); // Filter radiance
	}
}

void SkyRD::ReflectionData::create_reflection_importance_sample(bool in_use_arrays, int in_base_layer, uint32_t in_sky_ggx_samples_quality) {
	RendererRD::CopyEffects *copy_effects = RendererRD::CopyEffects::get_singleton();
	RETURN_IF_NULL_MSG(copy_effects, "Effects haven't been initialized");
	bool use_raster_effect = copy_effects->get_raster_effects().has_flag(RendererRD::CopyEffects::RASTER_EFFECT_OCTMAP);

	if (use_raster_effect) {
		if (in_base_layer == 1) {
			RenderingDevice::get_singleton()->draw_command_begin_label("Downsample Radiance Map");
			copy_effects->octmap_downsample_raster(radiance_base_octmap, downsampled_layer.mipmaps[0].framebuffer, downsampled_layer.mipmaps[0].size, uv_border_size);

			for (uint32_t i = 1; i < downsampled_layer.mipmaps.size(); i++) {
				copy_effects->octmap_downsample_raster(downsampled_layer.mipmaps[i - 1].view, downsampled_layer.mipmaps[i].framebuffer, downsampled_layer.mipmaps[i].size, uv_border_size);
			}
			RenderingDevice::get_singleton()->draw_command_end_label(); // Downsample Radiance
		}

		RenderingDevice::get_singleton()->draw_command_begin_label("High Quality Filter Radiance");
		if (in_use_arrays) {
			copy_effects->octmap_roughness_raster(
					downsampled_radiance_octmap,
					layers[in_base_layer].mipmaps[0].framebuffer,
					in_sky_ggx_samples_quality,
					float(in_base_layer) / (layers.size() - 1.0),
					downsampled_layer.mipmaps[0].size.x,
					layers[in_base_layer].mipmaps[0].size.x,
					uv_border_size);
		} else {
			copy_effects->octmap_roughness_raster(
					downsampled_radiance_octmap,
					layers[0].mipmaps[in_base_layer].framebuffer,
					in_sky_ggx_samples_quality,
					float(in_base_layer) / (layers[0].mipmaps.size() - 1.0),
					downsampled_layer.mipmaps[0].size.x,
					layers[0].mipmaps[in_base_layer].size.x,
					uv_border_size);
		}
	} else {
		if (in_base_layer == 1) {
			RenderingDevice::get_singleton()->draw_command_begin_label("Downsample Radiance Map");
			copy_effects->octmap_downsample(radiance_base_octmap, downsampled_layer.mipmaps[0].view, downsampled_layer.mipmaps[0].size, uv_border_size);

			for (uint32_t i = 1; i < downsampled_layer.mipmaps.size(); i++) {
				copy_effects->octmap_downsample(downsampled_layer.mipmaps[i - 1].view, downsampled_layer.mipmaps[i].view, downsampled_layer.mipmaps[i].size, uv_border_size);
			}
			RenderingDevice::get_singleton()->draw_command_end_label(); // Downsample Radiance
		}

		RenderingDevice::get_singleton()->draw_command_begin_label("High Quality Filter Radiance");
		if (in_use_arrays) {
			copy_effects->octmap_roughness(downsampled_radiance_octmap, layers[in_base_layer].mipmaps[0].view, in_sky_ggx_samples_quality, float(in_base_layer) / (layers.size() - 1.0), downsampled_layer.mipmaps[0].size.x, layers[in_base_layer].mipmaps[0].size.x, uv_border_size);
		} else {
			copy_effects->octmap_roughness(downsampled_radiance_octmap, layers[0].mipmaps[in_base_layer].view, in_sky_ggx_samples_quality, float(in_base_layer) / (layers[0].mipmaps.size() - 1.0), downsampled_layer.mipmaps[0].size.x, layers[0].mipmaps[in_base_layer].size.x, uv_border_size);
		}
	}
	RenderingDevice::get_singleton()->draw_command_end_label(); // Filter radiance
}

void SkyRD::ReflectionData::update_reflection_mipmaps(int in_start, int in_end_arg) {
	RendererRD::CopyEffects *copy_effects = RendererRD::CopyEffects::get_singleton();
	RETURN_IF_NULL_MSG(copy_effects, "Effects haven't been initialized");
	bool use_raster_effect = copy_effects->get_raster_effects().has_flag(RendererRD::CopyEffects::RASTER_EFFECT_OCTMAP);

	RenderingDevice::get_singleton()->draw_command_begin_label("Update Radiance Octmap Array Mipmaps");
	for (int i = in_start; i < in_end_arg; i++) {
		for (uint32_t j = 0; j < layers[i].mipmaps.size() - 1; j++) {
			RID view = layers[i].mipmaps[j].view;
			Size2i size = layers[i].mipmaps[j + 1].size;
			if (use_raster_effect) {
				RID framebuffer = layers[i].mipmaps[j + 1].framebuffer;
				copy_effects->octmap_downsample_raster(view, framebuffer, size, uv_border_size);
			} else {
				RID texture = layers[i].mipmaps[j + 1].view;
				copy_effects->octmap_downsample(view, texture, size, uv_border_size);
			}
		}
	}
	RenderingDevice::get_singleton()->draw_command_end_label();
}

////////////////////////////////////////////////////////////////////////////////
// SkyRD::Sky

void SkyRD::Sky::free_radiance() {
	if (radiance.is_valid()) {
		RenderingDevice::get_singleton()->free_rid(radiance);
		radiance = RID();
	}
	if (radiance_first_layer_slice.is_valid()) {
		if (RenderingDevice::get_singleton()->texture_is_valid(radiance_first_layer_slice)) {
			RenderingDevice::get_singleton()->free_rid(radiance_first_layer_slice);
		}
		radiance_first_layer_slice = RID();
	}
}

void SkyRD::Sky::free() {
	free_radiance();
	reflection.clear_reflection_data();

	if (uniform_buffer.is_valid()) {
		RenderingDevice::get_singleton()->free_rid(uniform_buffer);
		uniform_buffer = RID();
	}

	if (material.is_valid()) {
		material = RID();
	}
}

RID SkyRD::SkyShader::get_default_shader_rd(bool in_is_multiview) {
	RID &shader_rd = in_is_multiview ? default_multiview_shader_rd : default_shader_rd;

	if (shader_rd.is_null()) {
		RendererRD::MaterialStorage *material_storage = RendererRD::MaterialStorage::get_singleton();
		RETURN_VALUE_IF_NULL(material_storage, RID());
		RETURN_VALUE_IF(!default_material.is_valid(), RID());

		SkyMaterialData *md = static_cast<SkyMaterialData *>(material_storage->material_get_data(default_material, RendererRD::MaterialStorage::SHADER_TYPE_SKY));
		shader_rd = shader.version_get_shader(md->shader_data->version, in_is_multiview ? SKY_VERSION_BACKGROUND_MULTIVIEW : SKY_VERSION_BACKGROUND);
	}

	return shader_rd;
}

RID SkyRD::Sky::get_textures(SkyTextureSetVersion in_version_arg, RID in_default_shader_rd, bool in_is_multiview, Ref<RenderSceneBuffersRD> in_render_buffers) {
	RendererRD::TextureStorage *texture_storage = RendererRD::TextureStorage::get_singleton();

	thread_local LocalVector<RenderingDevice::Uniform> uniforms;
	uniforms.clear();

	{
		RenderingDevice::Uniform u;
		u.uniform_type = RenderingDevice::UNIFORM_TYPE_TEXTURE;
		u.binding = 0;
		if (radiance.is_valid() && in_version_arg <= SKY_TEXTURE_SET_QUARTER_RES) {
			u.append_id(radiance_first_layer_slice.is_valid() ? radiance_first_layer_slice : radiance);
		} else {
			u.append_id(texture_storage->texture_rd_get_default(RendererRD::TextureStorage::DEFAULT_RD_TEXTURE_BLACK));
		}
		uniforms.push_back(u);
	}
	{
		RenderingDevice::Uniform u;
		u.uniform_type = RenderingDevice::UNIFORM_TYPE_TEXTURE;
		u.binding = 1; // half res
		if (in_version_arg >= SKY_TEXTURE_SET_OCTMAP) {
			if (reflection.layers.size() && reflection.layers[0].mipmaps.size() >= 2 && reflection.layers[0].mipmaps[1].view.is_valid() && in_version_arg != SKY_TEXTURE_SET_OCTMAP_HALF_RES) {
				u.append_id(reflection.layers[0].mipmaps[1].view);
			} else {
				u.append_id(texture_storage->texture_rd_get_default(RendererRD::TextureStorage::DEFAULT_RD_TEXTURE_BLACK));
			}
		} else {
			RID half_texture = in_render_buffers->has_texture(RB_SCOPE_SKY, RB_HALF_TEXTURE) ? in_render_buffers->get_texture(RB_SCOPE_SKY, RB_HALF_TEXTURE) : RID();
			if (half_texture.is_valid() && in_version_arg != SKY_TEXTURE_SET_HALF_RES) {
				u.append_id(half_texture);
			} else {
				u.append_id(texture_storage->texture_rd_get_default(in_is_multiview ? RendererRD::TextureStorage::DEFAULT_RD_TEXTURE_2D_ARRAY_WHITE : RendererRD::TextureStorage::DEFAULT_RD_TEXTURE_WHITE));
			}
		}
		uniforms.push_back(u);
	}
	{
		RenderingDevice::Uniform u;
		u.uniform_type = RenderingDevice::UNIFORM_TYPE_TEXTURE;
		u.binding = 2; // quarter res
		if (in_version_arg >= SKY_TEXTURE_SET_OCTMAP) {
			if (reflection.layers.size() && reflection.layers[0].mipmaps.size() >= 3 && reflection.layers[0].mipmaps[2].view.is_valid() && in_version_arg != SKY_TEXTURE_SET_OCTMAP_QUARTER_RES) {
				u.append_id(reflection.layers[0].mipmaps[2].view);
			} else {
				u.append_id(texture_storage->texture_rd_get_default(RendererRD::TextureStorage::DEFAULT_RD_TEXTURE_BLACK));
			}
		} else {
			RID quarter_texture = in_render_buffers->has_texture(RB_SCOPE_SKY, RB_QUARTER_TEXTURE) ? in_render_buffers->get_texture(RB_SCOPE_SKY, RB_QUARTER_TEXTURE) : RID();
			if (quarter_texture.is_valid() && in_version_arg != SKY_TEXTURE_SET_QUARTER_RES) {
				u.append_id(quarter_texture);
			} else {
				u.append_id(texture_storage->texture_rd_get_default(in_is_multiview ? RendererRD::TextureStorage::DEFAULT_RD_TEXTURE_2D_ARRAY_WHITE : RendererRD::TextureStorage::DEFAULT_RD_TEXTURE_WHITE));
			}
		}
		uniforms.push_back(u);
	}

	return UniformSetCacheRD::get_singleton()->get_cache_vec(in_default_shader_rd, SKY_SET_TEXTURES, uniforms);
}

bool SkyRD::Sky::set_radiance_size(int in_radiance_size) {
	RETURN_VALUE_IF(in_radiance_size < 32 || in_radiance_size > 2048, false);
	if (radiance_size == in_radiance_size) {
		return false;
	}
	radiance_size = in_radiance_size;

	if (mode == RenderingSystemEnums::SKY_MODE_REALTIME && radiance_size != REAL_TIME_SIZE) {
		PRINT_WARNING(vformat("Realtime Skies can only use a radiance size of %d. Radiance size will be set to %d internally.", REAL_TIME_SIZE, REAL_TIME_SIZE));
		radiance_size = REAL_TIME_SIZE;
	}

	free_radiance();
	reflection.clear_reflection_data();

	return true;
}

int SkyRD::Sky::get_radiance_size() const {
	return radiance_size;
}

bool SkyRD::Sky::set_mode(RenderingSystemEnums::SkyMode in_mode) {
	if (mode == in_mode) {
		return false;
	}

	mode = in_mode;

	if (mode == RenderingSystemEnums::SKY_MODE_REALTIME && radiance_size != REAL_TIME_SIZE) {
		PRINT_WARNING(vformat("Realtime Skies can only use a radiance size of %d. Radiance size will be set to %d internally.", REAL_TIME_SIZE, REAL_TIME_SIZE));
		set_radiance_size(REAL_TIME_SIZE);
	}

	free_radiance();
	reflection.clear_reflection_data();

	return true;
}

bool SkyRD::Sky::set_material(RID in_material) {
	if (material == in_material) {
		return false;
	}

	material = in_material;
	return true;
}

Ref<Image> SkyRD::Sky::bake_panorama(float in_energy, int in_roughness_layers, bool in_use_array, const Size2i &in_size_arg) {
	if (radiance.is_valid()) {
		RendererRD::CopyEffects *copy_effects = RendererRD::CopyEffects::get_singleton();

		RenderingDevice::TextureFormat tf;
		tf.format = RenderingDevice::DATA_FORMAT_R32G32B32A32_SFLOAT; // Could be RGBA16
		tf.width = in_size_arg.width;
		tf.height = in_size_arg.height;
		tf.usage_bits = RenderingDevice::TEXTURE_USAGE_STORAGE_BIT | RenderingDevice::TEXTURE_USAGE_CAN_COPY_FROM_BIT;

		RID rad_tex = RenderingDevice::get_singleton()->texture_create(tf, RenderingDevice::TextureView());
		copy_effects->copy_octmap_to_panorama(radiance, rad_tex, in_size_arg, in_roughness_layers, in_use_array, Size2(uv_border_size, 1.0f - uv_border_size * 2.0));
		Vector<uint8_t> data = RenderingDevice::get_singleton()->texture_get_data(rad_tex, 0);
		RenderingDevice::get_singleton()->free_rid(rad_tex);

		Ref<Image> img = Image::create_from_data(in_size_arg.width, in_size_arg.height, false, Image::FORMAT_RGBAF, data);
		for (int i = 0; i < in_size_arg.width; i++) {
			for (int j = 0; j < in_size_arg.height; j++) {
				Color c = img->get_pixel(i, j);
				c.r *= in_energy;
				c.g *= in_energy;
				c.b *= in_energy;
				img->set_pixel(i, j, c);
			}
		}
		return img;
	}

	return Ref<Image>();
}

////////////////////////////////////////////////////////////////////////////////
// SkyRD

RendererRD::MaterialStorage::ShaderData *SkyRD::_create_sky_shader_func() {
	SkyShaderData *shader_data = heap_new(SkyShaderData);
	return shader_data;
}

RendererRD::MaterialStorage::ShaderData *SkyRD::_create_sky_shader_funcs() {
	// !BAS! Why isn't _create_sky_shader_func not just static too?
	return static_cast<RendererSceneRenderRD *>(RendererSceneRenderRD::singleton)->sky._create_sky_shader_func();
}

RendererRD::MaterialStorage::MaterialData *SkyRD::_create_sky_material_func(SkyShaderData *in_shader) {
	SkyMaterialData *material_data = heap_new(SkyMaterialData);
	material_data->shader_data = in_shader;
	//update will happen later anyway so do nothing.
	return material_data;
}

RendererRD::MaterialStorage::MaterialData *SkyRD::_create_sky_material_funcs(RendererRD::MaterialStorage::ShaderData *in_shader) {
	// !BAS! same here, we could just make _create_sky_material_func static?
	return static_cast<RendererSceneRenderRD *>(RendererSceneRenderRD::singleton)->sky._create_sky_material_func(static_cast<SkyShaderData *>(in_shader));
}

SkyRD::SkyRD() {
	roughness_layers = GET_PROJECT_SETTING("rendering/reflections/sky_reflections/roughness_layers");
	sky_ggx_samples_quality = GET_PROJECT_SETTING("rendering/reflections/sky_reflections/ggx_samples");
	sky_use_octmap_array = GET_PROJECT_SETTING("rendering/reflections/sky_reflections/texture_array_reflections");
}

void SkyRD::init() {
	RendererRD::TextureStorage *texture_storage = RendererRD::TextureStorage::get_singleton();
	RendererRD::MaterialStorage *material_storage = RendererRD::MaterialStorage::get_singleton();

	occlusion = heap_new(RendererRD::SkyOcclusion);

	{
		// Start with the directional lights for the sky
		sky_scene_state.max_directional_lights = 4;
		uint32_t directional_light_buffer_size = sky_scene_state.max_directional_lights * sizeof(SkyDirectionalLightData);
		sky_scene_state.directional_lights = heap_new_array(SkyDirectionalLightData, sky_scene_state.max_directional_lights);
		sky_scene_state.last_frame_directional_lights = heap_new_array(SkyDirectionalLightData, sky_scene_state.max_directional_lights);
		sky_scene_state.last_frame_directional_light_count = sky_scene_state.max_directional_lights + 1;
		sky_scene_state.directional_light_buffer = RenderingDevice::get_singleton()->uniform_buffer_create(directional_light_buffer_size);

		String defines = "\n#define MAX_DIRECTIONAL_LIGHT_DATA_STRUCTS " + itos(sky_scene_state.max_directional_lights) + "\n";
		defines += "\n#define SAMPLERS_BINDING_FIRST_INDEX " + itos(SAMPLERS_BINDING_FIRST_INDEX) + "\n";

		// Initialize sky
		Vector<String> sky_modes;
		sky_modes.push_back(""); // Full size
		sky_modes.push_back("\n#define USE_HALF_RES_PASS\n"); // Half Res
		sky_modes.push_back("\n#define USE_QUARTER_RES_PASS\n"); // Quarter res
		sky_modes.push_back("\n#define USE_CUBEMAP_PASS\n"); // Cubemap
		sky_modes.push_back("\n#define USE_CUBEMAP_PASS\n#define USE_HALF_RES_PASS\n"); // Half Res Cubemap
		sky_modes.push_back("\n#define USE_CUBEMAP_PASS\n#define USE_QUARTER_RES_PASS\n"); // Quarter res Cubemap

		sky_modes.push_back("\n#define USE_MULTIVIEW\n"); // Full size multiview
		sky_modes.push_back("\n#define USE_HALF_RES_PASS\n#define USE_MULTIVIEW\n"); // Half Res multiview
		sky_modes.push_back("\n#define USE_QUARTER_RES_PASS\n#define USE_MULTIVIEW\n"); // Quarter res multiview

		sky_shader.shader.initialize(sky_modes, defines);

		if (!RendererCompositorRD::get_singleton()->is_xr_enabled()) {
			sky_shader.shader.set_variant_enabled(SKY_VERSION_BACKGROUND_MULTIVIEW, false);
			sky_shader.shader.set_variant_enabled(SKY_VERSION_HALF_RES_MULTIVIEW, false);
			sky_shader.shader.set_variant_enabled(SKY_VERSION_QUARTER_RES_MULTIVIEW, false);
		}
	}

	// register our shader funds
	material_storage->shader_set_data_request_function(RendererRD::MaterialStorage::SHADER_TYPE_SKY, _create_sky_shader_funcs);
	material_storage->material_set_data_request_function(RendererRD::MaterialStorage::SHADER_TYPE_SKY, _create_sky_material_funcs);

	{
		ShaderCompiler::DefaultIdentifierActions actions;

		actions.renames["COLOR"] = "color";
		actions.renames["ALPHA"] = "alpha";
		actions.renames["EYEDIR"] = "cube_normal";
		actions.renames["POSITION"] = "params.position";
		actions.renames["SKY_COORDS"] = "panorama_coords";
		actions.renames["SCREEN_UV"] = "uv";
		actions.renames["FRAGCOORD"] = "gl_FragCoord";
		actions.renames["TIME"] = "params.time";
		actions.renames["PI"] = String::num(Math::PI);
		actions.renames["TAU"] = String::num(Math::TAU);
		actions.renames["E"] = String::num(Math::E);
		actions.renames["HALF_RES_COLOR"] = "half_res_color";
		actions.renames["QUARTER_RES_COLOR"] = "quarter_res_color";
		actions.renames["RADIANCE"] = "radiance";
		actions.renames["FOG"] = "custom_fog";
		actions.renames["LIGHT0_ENABLED"] = "directional_lights.data[0].enabled";
		actions.renames["LIGHT0_DIRECTION"] = "directional_lights.data[0].direction_energy.xyz";
		actions.renames["LIGHT0_ENERGY"] = "directional_lights.data[0].direction_energy.w";
		actions.renames["LIGHT0_COLOR"] = "directional_lights.data[0].color_size.xyz";
		actions.renames["LIGHT0_SIZE"] = "directional_lights.data[0].color_size.w";
		actions.renames["LIGHT1_ENABLED"] = "directional_lights.data[1].enabled";
		actions.renames["LIGHT1_DIRECTION"] = "directional_lights.data[1].direction_energy.xyz";
		actions.renames["LIGHT1_ENERGY"] = "directional_lights.data[1].direction_energy.w";
		actions.renames["LIGHT1_COLOR"] = "directional_lights.data[1].color_size.xyz";
		actions.renames["LIGHT1_SIZE"] = "directional_lights.data[1].color_size.w";
		actions.renames["LIGHT2_ENABLED"] = "directional_lights.data[2].enabled";
		actions.renames["LIGHT2_DIRECTION"] = "directional_lights.data[2].direction_energy.xyz";
		actions.renames["LIGHT2_ENERGY"] = "directional_lights.data[2].direction_energy.w";
		actions.renames["LIGHT2_COLOR"] = "directional_lights.data[2].color_size.xyz";
		actions.renames["LIGHT2_SIZE"] = "directional_lights.data[2].color_size.w";
		actions.renames["LIGHT3_ENABLED"] = "directional_lights.data[3].enabled";
		actions.renames["LIGHT3_DIRECTION"] = "directional_lights.data[3].direction_energy.xyz";
		actions.renames["LIGHT3_ENERGY"] = "directional_lights.data[3].direction_energy.w";
		actions.renames["LIGHT3_COLOR"] = "directional_lights.data[3].color_size.xyz";
		actions.renames["LIGHT3_SIZE"] = "directional_lights.data[3].color_size.w";
		actions.renames["AT_CUBEMAP_PASS"] = "AT_CUBEMAP_PASS";
		actions.renames["AT_HALF_RES_PASS"] = "AT_HALF_RES_PASS";
		actions.renames["AT_QUARTER_RES_PASS"] = "AT_QUARTER_RES_PASS";
		actions.custom_samplers["RADIANCE"] = "SAMPLER_LINEAR_WITH_MIPMAPS_CLAMP";
		actions.usage_defines["HALF_RES_COLOR"] = "\n#define USES_HALF_RES_COLOR\n";
		actions.usage_defines["QUARTER_RES_COLOR"] = "\n#define USES_QUARTER_RES_COLOR\n";
		actions.render_mode_defines["disable_fog"] = "#define DISABLE_FOG\n";
		actions.render_mode_defines["use_debanding"] = "#define USE_DEBANDING\n";

		actions.base_texture_binding_index = 1;
		actions.texture_layout_set = 1;
		actions.base_uniform_string = "material.";
		actions.base_varying_index = 10;

		actions.default_filter = ShaderLanguage::FILTER_LINEAR_MIPMAP;
		actions.default_repeat = ShaderLanguage::REPEAT_ENABLE;
		actions.global_buffer_array_variable = "global_shader_uniforms.data";

		sky_shader.compiler.initialize(actions);
	}

	{
		// default material and shader for sky shader
		sky_shader.default_shader = material_storage->shader_allocate();
		material_storage->shader_initialize(sky_shader.default_shader);

		material_storage->shader_set_code(sky_shader.default_shader, R"(
// Default sky shader.

shader_type sky;

void sky() {
	COLOR = vec3(0.0);
}
)");

		sky_shader.default_material = material_storage->material_allocate();
		material_storage->material_initialize(sky_shader.default_material);

		material_storage->material_set_shader(sky_shader.default_material, sky_shader.default_shader);

		SkyMaterialData *md = static_cast<SkyMaterialData *>(material_storage->material_get_data(sky_shader.default_material, RendererRD::MaterialStorage::SHADER_TYPE_SKY));
		sky_shader.default_shader_rd = sky_shader.shader.version_get_shader(md->shader_data->version, SKY_VERSION_BACKGROUND);

		sky_scene_state.uniform_buffer = RenderingDevice::get_singleton()->uniform_buffer_create(sizeof(SkySceneState::UBO));

		Vector<RenderingDevice::Uniform> uniforms;

		{
			RenderingDevice::Uniform u;
			u.uniform_type = RenderingDevice::UNIFORM_TYPE_STORAGE_BUFFER;
			u.binding = 1;
			u.append_id(RendererRD::MaterialStorage::get_singleton()->global_shader_uniforms_get_storage_buffer());
			uniforms.push_back(u);
		}

		{
			RenderingDevice::Uniform u;
			u.binding = 2;
			u.uniform_type = RenderingDevice::UNIFORM_TYPE_UNIFORM_BUFFER;
			u.append_id(sky_scene_state.uniform_buffer);
			uniforms.push_back(u);
		}

		{
			RenderingDevice::Uniform u;
			u.binding = 3;
			u.uniform_type = RenderingDevice::UNIFORM_TYPE_UNIFORM_BUFFER;
			u.append_id(sky_scene_state.directional_light_buffer);
			uniforms.push_back(u);
		}

		material_storage->samplers_rd_get_default().append_uniforms(uniforms, SAMPLERS_BINDING_FIRST_INDEX);

		sky_scene_state.uniform_set = RenderingDevice::get_singleton()->uniform_set_create(uniforms, sky_shader.default_shader_rd, SKY_SET_UNIFORMS);
	}

	{
		Vector<RenderingDevice::Uniform> uniforms;
		{
			RenderingDevice::Uniform u;
			u.binding = 0;
			u.uniform_type = RenderingDevice::UNIFORM_TYPE_TEXTURE;
			RID vfog = texture_storage->texture_rd_get_default(RendererRD::TextureStorage::DEFAULT_RD_TEXTURE_3D_WHITE);
			u.append_id(vfog);
			uniforms.push_back(u);
		}

		sky_scene_state.default_fog_uniform_set = RenderingDevice::get_singleton()->uniform_set_create(uniforms, sky_shader.default_shader_rd, SKY_SET_FOG);
	}

	{
		// Need defaults for using fog with clear color
		sky_scene_state.fog_shader = material_storage->shader_allocate();
		material_storage->shader_initialize(sky_scene_state.fog_shader);

		material_storage->shader_set_code(sky_scene_state.fog_shader, R"(
// Default clear color sky shader.

shader_type sky;

uniform vec4 clear_color;

void sky() {
	COLOR = clear_color.rgb;
}
)");
		sky_scene_state.fog_material = material_storage->material_allocate();
		material_storage->material_initialize(sky_scene_state.fog_material);

		material_storage->material_set_shader(sky_scene_state.fog_material, sky_scene_state.fog_shader);
	}
}

RID SkyRD::SkySceneState::get_fog_only_texture_uniform_set(RID in_default_shader_rd, bool in_is_multiview) {
	RID &uniform_set_rid = in_is_multiview ? fog_only_texture_multiview_uniform_set : fog_only_texture_uniform_set;

	if (uniform_set_rid.is_null()) {
		RendererRD::TextureStorage *texture_storage = RendererRD::TextureStorage::get_singleton();

		Vector<RenderingDevice::Uniform> uniforms;
		{
			RenderingDevice::Uniform u;
			u.uniform_type = RenderingDevice::UNIFORM_TYPE_TEXTURE;
			u.binding = 0;
			u.append_id(texture_storage->texture_rd_get_default(RendererRD::TextureStorage::DEFAULT_RD_TEXTURE_BLACK));
			uniforms.push_back(u);
		}
		{
			RenderingDevice::Uniform u;
			u.uniform_type = RenderingDevice::UNIFORM_TYPE_TEXTURE;
			u.binding = 1;
			u.append_id(texture_storage->texture_rd_get_default(in_is_multiview ? RendererRD::TextureStorage::DEFAULT_RD_TEXTURE_2D_ARRAY_WHITE : RendererRD::TextureStorage::DEFAULT_RD_TEXTURE_WHITE));
			uniforms.push_back(u);
		}
		{
			RenderingDevice::Uniform u;
			u.uniform_type = RenderingDevice::UNIFORM_TYPE_TEXTURE;
			u.binding = 2;
			u.append_id(texture_storage->texture_rd_get_default(in_is_multiview ? RendererRD::TextureStorage::DEFAULT_RD_TEXTURE_2D_ARRAY_WHITE : RendererRD::TextureStorage::DEFAULT_RD_TEXTURE_WHITE));
			uniforms.push_back(u);
		}

		uniform_set_rid = RenderingDevice::get_singleton()->uniform_set_create(uniforms, in_default_shader_rd, SKY_SET_TEXTURES);
	}

	return uniform_set_rid;
}

void SkyRD::set_texture_format(RenderingDevice::DataFormat in_texture_format) {
	texture_format = in_texture_format;
}

SkyRD::~SkyRD() {
	// cleanup anything created in init...
	RendererRD::MaterialStorage *material_storage = RendererRD::MaterialStorage::get_singleton();

	SkyMaterialData *md = static_cast<SkyMaterialData *>(material_storage->material_get_data(sky_shader.default_material, RendererRD::MaterialStorage::SHADER_TYPE_SKY));
	sky_shader.shader.version_free(md->shader_data->version);
	RenderingDevice::get_singleton()->free_rid(sky_scene_state.directional_light_buffer);
	RenderingDevice::get_singleton()->free_rid(sky_scene_state.uniform_buffer);
	heap_delete_array(sky_scene_state.directional_lights);
	heap_delete_array(sky_scene_state.last_frame_directional_lights);
	if (occlusion) {
		heap_delete(occlusion);
	}
	material_storage->shader_free(sky_shader.default_shader);
	material_storage->material_free(sky_shader.default_material);
	material_storage->shader_free(sky_scene_state.fog_shader);
	material_storage->material_free(sky_scene_state.fog_material);

	if (RenderingDevice::get_singleton()->uniform_set_is_valid(sky_scene_state.uniform_set)) {
		RenderingDevice::get_singleton()->free_rid(sky_scene_state.uniform_set);
	}

	if (RenderingDevice::get_singleton()->uniform_set_is_valid(sky_scene_state.default_fog_uniform_set)) {
		RenderingDevice::get_singleton()->free_rid(sky_scene_state.default_fog_uniform_set);
	}

	if (sky_scene_state.fog_only_texture_uniform_set.is_valid() && RenderingDevice::get_singleton()->uniform_set_is_valid(sky_scene_state.fog_only_texture_uniform_set)) {
		RenderingDevice::get_singleton()->free_rid(sky_scene_state.fog_only_texture_uniform_set);
	}

	if (sky_scene_state.fog_only_texture_multiview_uniform_set.is_valid() && RenderingDevice::get_singleton()->uniform_set_is_valid(sky_scene_state.fog_only_texture_multiview_uniform_set)) {
		RenderingDevice::get_singleton()->free_rid(sky_scene_state.fog_only_texture_multiview_uniform_set);
	}
}

void SkyRD::setup_sky(const RenderDataRD *in_render_data, const Size2i in_screen_size) {
	RendererRD::LightStorage *light_storage = RendererRD::LightStorage::get_singleton();
	RETURN_IF(in_render_data->environment.is_null());

	RETURN_IF(in_render_data->render_buffers.is_null());

	// make sure we support our view count
	RETURN_IF(in_render_data->scene_data->view_count == 0);
	RETURN_IF(in_render_data->scene_data->view_count > RendererSceneRender::MAX_RENDER_VIEWS);

	SkyMaterialData *material_data = _get_sky_material_data(in_render_data->environment);
	RETURN_IF_NULL(material_data);

	SkyShaderData *shader_data = material_data->shader_data;
	RETURN_IF_NULL(shader_data);

	material_data->set_as_used();

	Sky *sky = get_sky(RendererSceneRenderRD::get_singleton()->environment_get_sky(in_render_data->environment));
	if (sky) {
		// Save our screen size; our buffers will already have been cleared.
		sky->screen_size.x = in_screen_size.x < 4 ? 4 : in_screen_size.x;
		sky->screen_size.y = in_screen_size.y < 4 ? 4 : in_screen_size.y;

		RenderingSystemEnums::SkyMode sky_mode = sky->mode;

		if (sky_mode == RenderingSystemEnums::SKY_MODE_AUTOMATIC) {
			bool sun_scatter_enabled = RendererSceneRenderRD::get_singleton()->environment_get_fog_enabled(in_render_data->environment) && RendererSceneRenderRD::get_singleton()->environment_get_fog_sun_scatter(in_render_data->environment) > 0.001;

			if ((shader_data->uses_time || shader_data->uses_position) && sky->radiance_size == Sky::REAL_TIME_SIZE) {
				sky_mode = RenderingSystemEnums::SKY_MODE_REALTIME;
			} else if (shader_data->uses_light || sun_scatter_enabled || shader_data->ubo_size > 0) {
				sky_mode = RenderingSystemEnums::SKY_MODE_INCREMENTAL;
			} else {
				sky_mode = RenderingSystemEnums::SKY_MODE_QUALITY;
			}

			if (sky_mode != sky->internal_mode) {
				sky->internal_mode = sky_mode;

				sky->free_radiance();
				sky->reflection.clear_reflection_data();
			}
		} else {
			sky->internal_mode = sky_mode;
		}

		// Trigger updating radiance buffers.
		if (sky->radiance.is_null()) {
			invalidate_sky(sky);
			update_dirty_skys();
		}

		if (shader_data->uses_time && in_render_data->scene_data->time - sky->prev_time > 0.00001) {
			sky->prev_time = in_render_data->scene_data->time;
			sky->reflection.dirty = true;
			RenderingSystemDefault::redraw_request();
		}

		if (RendererSceneRenderRD::get_singleton()->environment_get_fog_aerial_perspective(in_render_data->environment) != sky->prev_fog_aerial_perspective) {
			sky->prev_fog_aerial_perspective = RendererSceneRenderRD::get_singleton()->environment_get_fog_aerial_perspective(in_render_data->environment);
			sky->reflection.dirty = true;
			RenderingSystemDefault::redraw_request();
		}

		if (RendererSceneRenderRD::get_singleton()->environment_get_fog_light_color(in_render_data->environment) != sky->prev_fog_light_color) {
			sky->prev_fog_light_color = RendererSceneRenderRD::get_singleton()->environment_get_fog_light_color(in_render_data->environment);
			sky->reflection.dirty = true;
			RenderingSystemDefault::redraw_request();
		}

		if (RendererSceneRenderRD::get_singleton()->environment_get_fog_sun_scatter(in_render_data->environment) != sky->prev_fog_sun_scatter) {
			sky->prev_fog_sun_scatter = RendererSceneRenderRD::get_singleton()->environment_get_fog_sun_scatter(in_render_data->environment);
			sky->reflection.dirty = true;
			RenderingSystemDefault::redraw_request();
		}

		if (RendererSceneRenderRD::get_singleton()->environment_get_fog_enabled(in_render_data->environment) != sky->prev_fog_enabled) {
			sky->prev_fog_enabled = RendererSceneRenderRD::get_singleton()->environment_get_fog_enabled(in_render_data->environment);
			sky->reflection.dirty = true;
			RenderingSystemDefault::redraw_request();
		}

		if (RendererSceneRenderRD::get_singleton()->environment_get_fog_density(in_render_data->environment) != sky->prev_fog_density) {
			sky->prev_fog_density = RendererSceneRenderRD::get_singleton()->environment_get_fog_density(in_render_data->environment);
			sky->reflection.dirty = true;
			RenderingSystemDefault::redraw_request();
		}

		if (RendererSceneRenderRD::get_singleton()->environment_get_fog_sky_affect(in_render_data->environment) != sky->prev_fog_sky_affect) {
			sky->prev_fog_sky_affect = RendererSceneRenderRD::get_singleton()->environment_get_fog_sky_affect(in_render_data->environment);
			sky->reflection.dirty = true;
			RenderingSystemDefault::redraw_request();
		}

		if (RendererSceneRenderRD::get_singleton()->environment_get_fog_light_energy(in_render_data->environment) != sky->prev_fog_light_energy) {
			sky->prev_fog_light_energy = RendererSceneRenderRD::get_singleton()->environment_get_fog_light_energy(in_render_data->environment);
			sky->reflection.dirty = true;
			RenderingSystemDefault::redraw_request();
		}

		if (material_data != sky->prev_material_data) {
			sky->prev_material_data = material_data;
			sky->reflection.dirty = true;
		}

		if (material_data->uniform_set_updated) {
			material_data->uniform_set_updated = false;
			sky->reflection.dirty = true;
		}

		if (!in_render_data->scene_data->cam_transform.origin.is_equal_approx(sky->prev_position) && shader_data->uses_position) {
			sky->prev_position = in_render_data->scene_data->cam_transform.origin;
			sky->reflection.dirty = true;
		}
	}

	bool sun_scatter_enabled = RendererSceneRenderRD::get_singleton()->environment_get_fog_enabled(in_render_data->environment) && RendererSceneRenderRD::get_singleton()->environment_get_fog_sun_scatter(in_render_data->environment) > 0.001;
	sky_scene_state.ubo.directional_light_count = 0;
	if (shader_data->uses_light || sun_scatter_enabled) {
		const PagedArray<RID> &lights = *in_render_data->lights;
		// Run through the list of lights in the scene and pick out the Directional Lights.
		// This can't be done in RenderSceneRenderRD::_setup lights because that needs to be called
		// after the depth prepass, but this runs before the depth prepass.
		for (int i = 0; i < (int)lights.size(); i++) {
			if (!light_storage->owns_light_instance(lights[i])) {
				continue;
			}
			RID base = light_storage->light_instance_get_base_light(lights[i]);

			CONTINUE_IF(base.is_null());

			RenderingSystemEnums::LightType type = light_storage->light_get_type(base);
			if (type == RenderingSystemEnums::LIGHT_DIRECTIONAL && light_storage->light_directional_get_sky_mode(base) != RenderingSystemEnums::LIGHT_DIRECTIONAL_SKY_MODE_LIGHT_ONLY) {
				SkyDirectionalLightData &sky_light_data = sky_scene_state.directional_lights[sky_scene_state.ubo.directional_light_count];
				Transform3D light_transform = light_storage->light_instance_get_base_transform(lights[i]);
				Vector3 world_direction = light_transform.basis.xform(Vector3(0, 0, 1)).normalized();

				sky_light_data.direction[0] = world_direction.x;
				sky_light_data.direction[1] = world_direction.y;
				sky_light_data.direction[2] = world_direction.z;

				float sign = light_storage->light_is_negative(base) ? -1 : 1;
				sky_light_data.energy = sign * light_storage->light_get_param(base, RenderingSystemEnums::LIGHT_PARAM_ENERGY);

				if (RendererSceneRenderRD::get_singleton()->is_using_physical_light_units()) {
					sky_light_data.energy *= light_storage->light_get_param(base, RenderingSystemEnums::LIGHT_PARAM_INTENSITY);
				}

				if (in_render_data->camera_attributes.is_valid()) {
					sky_light_data.energy *= RSG::camera_attributes->camera_attributes_get_exposure_normalization_factor(in_render_data->camera_attributes);
				}

				Color linear_col = light_storage->light_get_color(base).srgb_to_linear();
				sky_light_data.color[0] = linear_col.r;
				sky_light_data.color[1] = linear_col.g;
				sky_light_data.color[2] = linear_col.b;

				sky_light_data.enabled = true;

				float angular_diameter = light_storage->light_get_param(base, RenderingSystemEnums::LIGHT_PARAM_SIZE);
				sky_light_data.size = Math::deg_to_rad(angular_diameter);
				sky_scene_state.ubo.directional_light_count++;
				if (sky_scene_state.ubo.directional_light_count >= sky_scene_state.max_directional_lights) {
					break;
				}
			}
		}
		// Check whether the directional_light_buffer changes.
		bool light_data_dirty = false;

		// Light buffer is dirty if we have fewer or more lights.
		// If we have fewer lights, make sure that old lights are disabled.
		if (sky_scene_state.ubo.directional_light_count != sky_scene_state.last_frame_directional_light_count) {
			light_data_dirty = true;
			for (uint32_t i = sky_scene_state.ubo.directional_light_count; i < sky_scene_state.max_directional_lights; i++) {
				sky_scene_state.directional_lights[i] = {};
				sky_scene_state.directional_lights[i].enabled = false;
				sky_scene_state.last_frame_directional_lights[i] = {};
				sky_scene_state.last_frame_directional_lights[i].enabled = false;
			}
		}

		if (!light_data_dirty) {
			for (uint32_t i = 0; i < sky_scene_state.ubo.directional_light_count; i++) {
				if (sky_scene_state.directional_lights[i].direction[0] != sky_scene_state.last_frame_directional_lights[i].direction[0] ||
						sky_scene_state.directional_lights[i].direction[1] != sky_scene_state.last_frame_directional_lights[i].direction[1] ||
						sky_scene_state.directional_lights[i].direction[2] != sky_scene_state.last_frame_directional_lights[i].direction[2] ||
						sky_scene_state.directional_lights[i].energy != sky_scene_state.last_frame_directional_lights[i].energy ||
						sky_scene_state.directional_lights[i].color[0] != sky_scene_state.last_frame_directional_lights[i].color[0] ||
						sky_scene_state.directional_lights[i].color[1] != sky_scene_state.last_frame_directional_lights[i].color[1] ||
						sky_scene_state.directional_lights[i].color[2] != sky_scene_state.last_frame_directional_lights[i].color[2] ||
						sky_scene_state.directional_lights[i].enabled != sky_scene_state.last_frame_directional_lights[i].enabled ||
						sky_scene_state.directional_lights[i].size != sky_scene_state.last_frame_directional_lights[i].size) {
					light_data_dirty = true;
					break;
				}
			}
		}

		if (light_data_dirty) {
			RenderingDevice::get_singleton()->buffer_update(sky_scene_state.directional_light_buffer, 0, sizeof(SkyDirectionalLightData) * sky_scene_state.max_directional_lights, sky_scene_state.directional_lights);

			SkyDirectionalLightData *temp = sky_scene_state.last_frame_directional_lights;
			sky_scene_state.last_frame_directional_lights = sky_scene_state.directional_lights;
			sky_scene_state.directional_lights = temp;
			sky_scene_state.last_frame_directional_light_count = sky_scene_state.ubo.directional_light_count;
			if (sky) {
				sky->reflection.dirty = true;
			}
		}
	}

	// Setup fog variables.
	sky_scene_state.ubo.volumetric_fog_enabled = false;
	if (in_render_data->render_buffers->has_custom_data(RB_SCOPE_FOG)) {
		Ref<RendererRD::Fog::VolumetricFog> fog = in_render_data->render_buffers->get_custom_data(RB_SCOPE_FOG);
		sky_scene_state.ubo.volumetric_fog_enabled = true;

		float fog_end = fog->length;
		if (fog_end > 0.0) {
			sky_scene_state.ubo.volumetric_fog_inv_length = 1.0 / fog_end;
		} else {
			sky_scene_state.ubo.volumetric_fog_inv_length = 1.0;
		}

		float fog_detail_spread = fog->spread; // Reverse lookup.
		if (fog_detail_spread > 0.0) {
			sky_scene_state.ubo.volumetric_fog_detail_spread = 1.0 / fog_detail_spread;
		} else {
			sky_scene_state.ubo.volumetric_fog_detail_spread = 1.0;
		}

		sky_scene_state.fog_uniform_set = fog->sky_uniform_set;
	}

	sky_scene_state.view_count = in_render_data->scene_data->view_count;
	sky_scene_state.cam_transform = in_render_data->scene_data->cam_transform;

	Projection correction;
	correction.set_depth_correction(in_render_data->scene_data->flip_y, true);
	correction.add_jitter_offset(in_render_data->scene_data->taa_jitter);

	Projection projection = in_render_data->scene_data->cam_projection;

	float custom_fov = RendererSceneRenderRD::get_singleton()->environment_get_sky_custom_fov(in_render_data->environment);

	if (custom_fov && sky_scene_state.view_count == 1) {
		// With custom fov we don't support stereo...
		float near_plane = projection.get_z_near();
		float far_plane = projection.get_z_far();
		float aspect = projection.get_aspect();

		projection.set_perspective(custom_fov, aspect, near_plane, far_plane);
	}

	sky_scene_state.cam_projection = correction * projection;

	// Our info in our UBO is only used if we're rendering stereo.
	for (uint32_t i = 0; i < in_render_data->scene_data->view_count; i++) {
		Projection view_inv_projection = (correction * in_render_data->scene_data->view_projection[i]).inverse();
		if (in_render_data->scene_data->view_count > 1) {
			// Reprojection is used when we need to have things in combined space.
			RendererRD::MaterialStorage::store_camera(sky_scene_state.cam_projection * view_inv_projection, sky_scene_state.ubo.combined_reprojection[i]);
		} else {
			// This is unused so just reset to identity.
			Projection ident;
			RendererRD::MaterialStorage::store_camera(ident, sky_scene_state.ubo.combined_reprojection[i]);
		}

		RendererRD::MaterialStorage::store_camera(view_inv_projection, sky_scene_state.ubo.view_inv_projections[i]);
		sky_scene_state.ubo.view_eye_offsets[i][0] = in_render_data->scene_data->view_eye_offset[i].x;
		sky_scene_state.ubo.view_eye_offsets[i][1] = in_render_data->scene_data->view_eye_offset[i].y;
		sky_scene_state.ubo.view_eye_offsets[i][2] = in_render_data->scene_data->view_eye_offset[i].z;
		sky_scene_state.ubo.view_eye_offsets[i][3] = 0.0;
	}

	sky_scene_state.ubo.z_far = in_render_data->scene_data->view_projection[0].get_z_far(); // Should be the same for all projection.
	sky_scene_state.ubo.fog_enabled = RendererSceneRenderRD::get_singleton()->environment_get_fog_enabled(in_render_data->environment);
	sky_scene_state.ubo.fog_density = RendererSceneRenderRD::get_singleton()->environment_get_fog_density(in_render_data->environment);
	sky_scene_state.ubo.fog_aerial_perspective = RendererSceneRenderRD::get_singleton()->environment_get_fog_aerial_perspective(in_render_data->environment);
	Color fog_color = RendererSceneRenderRD::get_singleton()->environment_get_fog_light_color(in_render_data->environment).srgb_to_linear();
	float fog_energy = RendererSceneRenderRD::get_singleton()->environment_get_fog_light_energy(in_render_data->environment);
	sky_scene_state.ubo.fog_light_color[0] = fog_color.r * fog_energy;
	sky_scene_state.ubo.fog_light_color[1] = fog_color.g * fog_energy;
	sky_scene_state.ubo.fog_light_color[2] = fog_color.b * fog_energy;
	sky_scene_state.ubo.fog_sun_scatter = RendererSceneRenderRD::get_singleton()->environment_get_fog_sun_scatter(in_render_data->environment);

	sky_scene_state.ubo.fog_sky_affect = RendererSceneRenderRD::get_singleton()->environment_get_fog_sky_affect(in_render_data->environment);
	sky_scene_state.ubo.volumetric_fog_sky_affect = RendererSceneRenderRD::get_singleton()->environment_get_volumetric_fog_sky_affect(in_render_data->environment);
	sky_scene_state.ubo.fog_use_legacy_blending = RendererSceneRenderRD::get_singleton()->fog_use_legacy_blending_get();

	RenderingDevice::get_singleton()->buffer_update(sky_scene_state.uniform_buffer, 0, sizeof(SkySceneState::UBO), &sky_scene_state.ubo);
}

void SkyRD::update_radiance_buffers(Ref<RenderSceneBuffersRD> in_render_buffers, RID in_env, const Vector3 &in_global_pos, double in_time, float in_luminance_multiplier, float in_brightness_multiplier) {
	RETURN_IF(in_render_buffers.is_null());
	RETURN_IF(in_env.is_null());

	SkyMaterialData *material_data = _get_sky_material_data(in_env);
	RETURN_IF_NULL(material_data);

	SkyShaderData *shader_data = material_data->shader_data;
	RETURN_IF_NULL(shader_data);

	Sky *sky = get_sky(RendererSceneRenderRD::get_singleton()->environment_get_sky(in_env));
	RenderingSystemEnums::SkyMode sky_mode = sky->internal_mode;
	bool update_single_frame = sky_mode == RenderingSystemEnums::SKY_MODE_REALTIME || sky_mode == RenderingSystemEnums::SKY_MODE_QUALITY;

	if (sky->processing_layer == 0 && sky_mode == RenderingSystemEnums::SKY_MODE_INCREMENTAL) {
		// On the first frame after creating sky, rebuild in single frame
		update_single_frame = true;
		sky_mode = RenderingSystemEnums::SKY_MODE_QUALITY;
	}

	int max_processing_layer = sky_use_octmap_array ? sky->reflection.layers.size() : sky->reflection.layers[0].mipmaps.size();

	// Update radiance octmap
	if (sky->reflection.dirty && (sky->processing_layer >= max_processing_layer || update_single_frame)) {
		Projection cm;
		cm.set_perspective(90, 1, 0.01, 10.0);
		Projection correction;
		correction.set_depth_correction(false);
		cm = correction * cm;

		// Note, we ignore environment_get_sky_orientation here as this is applied when we do our lookup in our scene shader.

		if (shader_data->uses_quarter_res && roughness_layers >= 3) {
			RenderingDevice::get_singleton()->draw_command_begin_label("Render Sky to Quarter-Resolution Cubemap");
			PipelineCacheRD *pipeline = &shader_data->pipelines[SKY_VERSION_OCTMAP_QUARTER_RES];

			Vector<Color> clear_colors;
			clear_colors.push_back(Color(0.0, 0.0, 0.0));
			RenderingDevice::DrawListID octmap_draw_list;

			RID texture_uniform_set = sky->get_textures(SKY_TEXTURE_SET_OCTMAP_QUARTER_RES, sky_shader.default_shader_rd, false, in_render_buffers);

			octmap_draw_list = RenderingDevice::get_singleton()->draw_list_begin(sky->reflection.layers[0].mipmaps[2].framebuffer, RenderingDevice::DRAW_IGNORE_COLOR_ALL);
			_render_sky(octmap_draw_list, in_time, sky->reflection.layers[0].mipmaps[2].framebuffer, pipeline, material_data->uniform_set, texture_uniform_set, cm, Basis(), in_global_pos, in_luminance_multiplier, in_brightness_multiplier, sky->uv_border_size);
			RenderingDevice::get_singleton()->draw_list_end();

			RenderingDevice::get_singleton()->draw_command_end_label();
		} else if (shader_data->uses_quarter_res && roughness_layers < 3) {
			PRINT_EDITOR_ERROR("Cannot use quarter res buffer in sky shader when roughness layers is less than 3. Please increase rendering/reflections/sky_reflections/roughness_layers.");
		}

		if (shader_data->uses_half_res && roughness_layers >= 2) {
			RenderingDevice::get_singleton()->draw_command_begin_label("Render Sky to Half-Resolution Cubemap");
			PipelineCacheRD *pipeline = &shader_data->pipelines[SKY_VERSION_OCTMAP_HALF_RES];

			Vector<Color> clear_colors;
			clear_colors.push_back(Color(0.0, 0.0, 0.0));

			RenderingDevice::DrawListID octmap_draw_list;
			RID texture_uniform_set = sky->get_textures(SKY_TEXTURE_SET_OCTMAP_HALF_RES, sky_shader.default_shader_rd, false, in_render_buffers);

			octmap_draw_list = RenderingDevice::get_singleton()->draw_list_begin(sky->reflection.layers[0].mipmaps[1].framebuffer, RenderingDevice::DRAW_IGNORE_COLOR_ALL);
			_render_sky(octmap_draw_list, in_time, sky->reflection.layers[0].mipmaps[1].framebuffer, pipeline, material_data->uniform_set, texture_uniform_set, cm, Basis(), in_global_pos, in_luminance_multiplier, in_brightness_multiplier, sky->uv_border_size);
			RenderingDevice::get_singleton()->draw_list_end();

			RenderingDevice::get_singleton()->draw_command_end_label();
		} else if (shader_data->uses_half_res && roughness_layers < 2) {
			PRINT_EDITOR_ERROR("Cannot use half res buffer in sky shader when roughness layers is less than 2. Please increase rendering/reflections/sky_reflections/roughness_layers.");
		}

		RenderingDevice::DrawListID octmap_draw_list;
		PipelineCacheRD *pipeline = &shader_data->pipelines[SKY_VERSION_OCTMAP];

		RenderingDevice::get_singleton()->draw_command_begin_label("Render Sky Octmap");

		RID texture_uniform_set = sky->get_textures(SKY_TEXTURE_SET_OCTMAP, sky_shader.default_shader_rd, false, in_render_buffers);

		octmap_draw_list = RenderingDevice::get_singleton()->draw_list_begin(sky->reflection.layers[0].mipmaps[0].framebuffer, RenderingDevice::DRAW_IGNORE_COLOR_ALL, Vector<Color>(), 1.0f, 0, Rect2(), RenderingDeviceDriver::BreadcrumbMarker::SKY_PASS);
		_render_sky(octmap_draw_list, in_time, sky->reflection.layers[0].mipmaps[0].framebuffer, pipeline, material_data->uniform_set, texture_uniform_set, cm, Basis(), in_global_pos, in_luminance_multiplier, in_brightness_multiplier, sky->uv_border_size);
		RenderingDevice::get_singleton()->draw_list_end();

		RenderingDevice::get_singleton()->draw_command_end_label();

		if (sky_mode == RenderingSystemEnums::SKY_MODE_REALTIME) {
			sky->reflection.create_reflection_fast_filter(sky_use_octmap_array);
			if (sky_use_octmap_array) {
				sky->reflection.update_reflection_mipmaps(0, sky->reflection.layers.size());
			}
		} else {
			if (update_single_frame) {
				for (int i = 1; i < max_processing_layer; i++) {
					sky->reflection.create_reflection_importance_sample(sky_use_octmap_array, i, sky_ggx_samples_quality);
				}
				if (sky_use_octmap_array) {
					sky->reflection.update_reflection_mipmaps(0, sky->reflection.layers.size());
				}
			} else {
				if (sky_use_octmap_array) {
					// Multi-Frame so just update the first array level
					sky->reflection.update_reflection_mipmaps(0, 1);
				}
			}
			sky->processing_layer = 1;
		}
		sky->baked_exposure = in_luminance_multiplier;
		sky->reflection.dirty = false;

	} else {
		if (sky_mode == RenderingSystemEnums::SKY_MODE_INCREMENTAL && sky->processing_layer < max_processing_layer) {
			sky->reflection.create_reflection_importance_sample(sky_use_octmap_array, sky->processing_layer, sky_ggx_samples_quality);

			if (sky_use_octmap_array) {
				sky->reflection.update_reflection_mipmaps(sky->processing_layer, sky->processing_layer + 1);
			}

			sky->processing_layer++;
		}
	}
}

void SkyRD::update_res_buffers(Ref<RenderSceneBuffersRD> in_render_buffers, RID in_env, double in_time, float in_luminance_multiplier, float in_brightness_multiplier, RID in_scene_depth) {
	RETURN_IF(in_render_buffers.is_null());
	RETURN_IF(in_env.is_null());

	RenderingSystemEnums::EnvironmentBG background = RendererSceneRenderRD::get_singleton()->environment_get_background(in_env);
	SkyMaterialData *material_data = (background == RenderingSystemEnums::ENV_BG_CLEAR_COLOR || background == RenderingSystemEnums::ENV_BG_COLOR) ? _get_flat_color_sky_material_data(in_env) : _get_sky_material_data(in_env);
	RETURN_IF_NULL(material_data);

	SkyShaderData *shader_data = material_data->shader_data;
	RETURN_IF_NULL(shader_data);

	if (!shader_data->uses_quarter_res && !shader_data->uses_half_res) {
		return;
	}

	material_data->set_as_used();

	RENDER_TIMESTAMP("Setup Sky Resolution Buffers");
	RenderingDevice::get_singleton()->draw_command_begin_label("Setup Sky Resolution Buffers");

	Basis sky_transform = RendererSceneRenderRD::get_singleton()->environment_get_sky_orientation(in_env);
	sky_transform.invert();

	// Camera
	Projection projection = sky_scene_state.cam_projection;
	sky_transform = sky_transform * sky_scene_state.cam_transform.basis;
	bool is_multiview = sky_scene_state.view_count > 1;

	Sky *sky = get_sky(RendererSceneRenderRD::get_singleton()->environment_get_sky(in_env));

	// The full pass reads the alpha these passes write, and the Mobile color format has two bits of it.
	const RenderingDevice::DataFormat res_format = RenderingDevice::DATA_FORMAT_R16G16B16A16_SFLOAT;

	if (shader_data->uses_quarter_res) {
		PipelineCacheRD *pipeline = &shader_data->pipelines[is_multiview ? SKY_VERSION_QUARTER_RES_MULTIVIEW : SKY_VERSION_QUARTER_RES];

		// Grab texture and framebuffer from cache, create if needed...
		uint32_t usage_bits = RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_COLOR_ATTACHMENT_BIT;
		Size2i quarter_size = sky->screen_size / 4;
		RID texture = in_render_buffers->create_texture(RB_SCOPE_SKY, RB_QUARTER_TEXTURE, res_format, usage_bits, RenderingDevice::TEXTURE_SAMPLES_1, quarter_size);
		RID framebuffer = FramebufferCacheRD::get_singleton()->get_cache_multiview(sky_scene_state.view_count, texture);

		RID texture_uniform_set = sky->get_textures(SKY_TEXTURE_SET_QUARTER_RES, sky_shader.get_default_shader_rd(is_multiview), is_multiview, in_render_buffers);

		RenderingDevice::DrawListID draw_list = RenderingDevice::get_singleton()->draw_list_begin(framebuffer, RenderingDevice::DRAW_IGNORE_COLOR_ALL);
		_render_sky(draw_list, in_time, framebuffer, pipeline, material_data->uniform_set, texture_uniform_set, projection, sky_transform, sky_scene_state.cam_transform.origin, in_luminance_multiplier, in_brightness_multiplier, sky->uv_border_size);
		RenderingDevice::get_singleton()->draw_list_end();
	}

	if (shader_data->uses_half_res) {
		PipelineCacheRD *pipeline = &shader_data->pipelines[is_multiview ? SKY_VERSION_HALF_RES_MULTIVIEW : SKY_VERSION_HALF_RES];

		// Grab texture and framebuffer from cache, create if needed...
		uint32_t usage_bits = RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_COLOR_ATTACHMENT_BIT;
		Size2i half_size = sky->screen_size / 2;
		RID texture = in_render_buffers->create_texture(RB_SCOPE_SKY, RB_HALF_TEXTURE, res_format, usage_bits, RenderingDevice::TEXTURE_SAMPLES_1, half_size);
		// A depth buffer on the framebuffer turns on the sky pipeline's own depth test.
		// shortcut: one view only. Stereo shades the hidden sky too.
		const bool occluded = in_scene_depth.is_valid() && !is_multiview;
		RID framebuffer;
		if (occluded) {
			RID depth = in_render_buffers->create_texture(RB_SCOPE_SKY, RB_HALF_DEPTH_TEXTURE, RenderingDevice::DATA_FORMAT_D32_SFLOAT, RenderingDevice::TEXTURE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, RenderingDevice::TEXTURE_SAMPLES_1, half_size);
			framebuffer = FramebufferCacheRD::get_singleton()->get_cache(texture, depth);
		} else {
			framebuffer = FramebufferCacheRD::get_singleton()->get_cache_multiview(sky_scene_state.view_count, texture);
		}

		RID texture_uniform_set = sky->get_textures(SKY_TEXTURE_SET_HALF_RES, sky_shader.get_default_shader_rd(is_multiview), is_multiview, in_render_buffers);

		// The hidden pixels are never read. Clearing them keeps the last frame out of them.
		const BitField<RenderingDevice::DrawFlags> load = occluded ? RenderingDevice::DRAW_CLEAR_COLOR_ALL | RenderingDevice::DRAW_IGNORE_DEPTH : RenderingDevice::DRAW_IGNORE_COLOR_ALL;
		RenderingDevice::DrawListID draw_list = RenderingDevice::get_singleton()->draw_list_begin(framebuffer, load, Vector<Color>({ Color(0, 0, 0, 0) }));
		if (occluded) {
			occlusion->draw(draw_list, framebuffer, in_scene_depth, half_size);
		}
		_render_sky(draw_list, in_time, framebuffer, pipeline, material_data->uniform_set, texture_uniform_set, projection, sky_transform, sky_scene_state.cam_transform.origin, in_luminance_multiplier, in_brightness_multiplier, sky->uv_border_size);
		RenderingDevice::get_singleton()->draw_list_end();
	}

	RenderingDevice::get_singleton()->draw_command_end_label(); // Setup Sky resolution buffers
}

void SkyRD::draw_sky(RenderingDevice::DrawListID in_draw_list, Ref<RenderSceneBuffersRD> in_render_buffers, RID in_env, RID in_fb, double in_time, float in_luminance_multiplier, float in_brightness_multiplier) {
	RETURN_IF(in_render_buffers.is_null());
	RETURN_IF(in_env.is_null());

	Sky *sky = get_sky(RendererSceneRenderRD::get_singleton()->environment_get_sky(in_env));

	RenderingSystemEnums::EnvironmentBG background = RendererSceneRenderRD::get_singleton()->environment_get_background(in_env);
	SkyMaterialData *material_data = (background == RenderingSystemEnums::ENV_BG_CLEAR_COLOR || background == RenderingSystemEnums::ENV_BG_COLOR) ? _get_flat_color_sky_material_data(in_env) : _get_sky_material_data(in_env);
	RETURN_IF_NULL(material_data);

	SkyShaderData *shader_data = material_data->shader_data;
	RETURN_IF_NULL(shader_data);

	material_data->set_as_used();

	Basis sky_transform = RendererSceneRenderRD::get_singleton()->environment_get_sky_orientation(in_env);
	sky_transform.invert();

	// Camera
	Projection projection = sky_scene_state.cam_projection;

	sky_transform = sky_transform * sky_scene_state.cam_transform.basis;

	bool is_multiview = sky_scene_state.view_count > 1;

	PipelineCacheRD *pipeline = &shader_data->pipelines[is_multiview ? SKY_VERSION_BACKGROUND_MULTIVIEW : SKY_VERSION_BACKGROUND];

	RID default_shader_rd = sky_shader.get_default_shader_rd(is_multiview);

	RID texture_uniform_set;
	float border_size = 0.0;
	if (sky) {
		texture_uniform_set = sky->get_textures(SKY_TEXTURE_SET_BACKGROUND, default_shader_rd, is_multiview, in_render_buffers);
		border_size = sky->uv_border_size;
	} else {
		texture_uniform_set = sky_scene_state.get_fog_only_texture_uniform_set(default_shader_rd, is_multiview);
	}

	_render_sky(in_draw_list, in_time, in_fb, pipeline, material_data->uniform_set, texture_uniform_set, projection, sky_transform, sky_scene_state.cam_transform.origin, in_luminance_multiplier, in_brightness_multiplier, border_size);
}

void SkyRD::invalidate_sky(Sky *in_sky) {
	if (!in_sky->dirty) {
		in_sky->dirty = true;
		in_sky->dirty_list = dirty_sky_list;
		dirty_sky_list = in_sky;
	}
}

void SkyRD::update_dirty_skys() {
	bool use_raster_effect = RendererRD::CopyEffects::get_singleton()->get_raster_effects().has_flag(RendererRD::CopyEffects::RASTER_EFFECT_OCTMAP);
	Sky *sky = dirty_sky_list;

	while (sky) {
		//update sky configuration if texture is missing

		// TODO See if we can move this into `update_radiance_buffers` and remove our dirty_sky logic.
		// As this is basically a duplicate of the logic in reflection probes we could move this logic
		// into RenderSceneBuffersRD and use that from both places.
		if (sky->radiance.is_null()) {
			int mipmaps = Image::get_image_required_mipmaps(sky->radiance_size, sky->radiance_size, Image::FORMAT_RGBAH) + 1;

			int layers = roughness_layers;
			bool use_realtime = sky->mode == RenderingSystemEnums::SKY_MODE_REALTIME || sky->internal_mode == RenderingSystemEnums::SKY_MODE_REALTIME;
			if (use_realtime) {
				layers = Sky::REAL_TIME_ROUGHNESS_LAYERS;
			}

			if (sky_use_octmap_array) {
				mipmaps -= 2; //  reduce the number of mipmaps to keep the border size reasonable.
				// Double size to approximate texel density of cubemaps + add border for proper filtering/mipmapping.
				uint32_t padding_pixels = (1 << (mipmaps - 1));
				uint32_t w = sky->radiance_size * 2 + padding_pixels * 2;
				uint32_t h = w;
				sky->uv_border_size = float(padding_pixels) / float(w);

				// Array (higher quality, more memory).
				RenderingDevice::TextureFormat tf;
				tf.array_layers = layers;
				tf.format = texture_format;
				tf.texture_type = RenderingDevice::TEXTURE_TYPE_2D_ARRAY;
				tf.mipmaps = mipmaps;
				tf.width = w;
				tf.height = h;
				tf.usage_bits = RenderingDevice::TEXTURE_USAGE_COLOR_ATTACHMENT_BIT | RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT;
				if (!use_raster_effect) {
					tf.usage_bits |= RenderingDevice::TEXTURE_USAGE_STORAGE_BIT;
				}

				sky->radiance = RenderingDevice::get_singleton()->texture_create(tf, RenderingDevice::TextureView());

				// Create view into the first layer slice for user shaders.
				sky->radiance_first_layer_slice = RenderingDevice::get_singleton()->texture_create_shared_from_slice(RenderingDevice::TextureView(), sky->radiance, 0, 0, mipmaps, RenderingDevice::TEXTURE_SLICE_2D, 1);

				sky->reflection.update_reflection_data(w, mipmaps, true, sky->radiance, 0, use_realtime, roughness_layers, texture_format, sky->uv_border_size);
			} else {
				// Double size to approximate texel density of cubemaps + add border for proper filtering/mipmapping.
				uint32_t padding_pixels = (1 << (MIN(mipmaps, layers) - 1));
				uint32_t w = sky->radiance_size * 2 + padding_pixels * 2;
				uint32_t h = w;
				sky->uv_border_size = float(padding_pixels) / float(w);

				// Single texture (lower quality, less memory).
				RenderingDevice::TextureFormat tf;
				tf.format = texture_format;
				tf.mipmaps = MIN(mipmaps, layers);
				tf.width = w;
				tf.height = h;
				tf.usage_bits = RenderingDevice::TEXTURE_USAGE_COLOR_ATTACHMENT_BIT | RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT;
				if (!use_raster_effect) {
					tf.usage_bits |= RenderingDevice::TEXTURE_USAGE_STORAGE_BIT;
				}

				sky->radiance = RenderingDevice::get_singleton()->texture_create(tf, RenderingDevice::TextureView());

				ASSERT_IN_DEV_BUILD(sky->radiance_first_layer_slice.is_null());

				sky->reflection.update_reflection_data(w, MIN(mipmaps, layers), false, sky->radiance, 0, use_realtime, roughness_layers, texture_format, sky->uv_border_size);
			}
		}

		sky->reflection.dirty = true;
		sky->processing_layer = 0;

		Sky *next = sky->dirty_list;
		sky->dirty_list = nullptr;
		sky->dirty = false;
		sky = next;
	}

	dirty_sky_list = nullptr;
}

SkyRD::SkyMaterialData *SkyRD::_get_flat_color_sky_material_data(RID in_env) {
	RETURN_VALUE_IF(in_env.is_null(), nullptr);

	RendererRD::MaterialStorage *material_storage = RendererRD::MaterialStorage::get_singleton();

	SkyMaterialData *material_data = nullptr;
	RID sky_material = sky_scene_state.fog_material;

	material_data = static_cast<SkyMaterialData *>(material_storage->material_get_data(sky_material, RendererRD::MaterialStorage::SHADER_TYPE_SKY));

	if (!material_data) {
		sky_material = sky_shader.default_material;
		material_data = static_cast<SkyMaterialData *>(material_storage->material_get_data(sky_material, RendererRD::MaterialStorage::SHADER_TYPE_SKY));
	}

	return material_data;
}

SkyRD::SkyMaterialData *SkyRD::_get_sky_material_data(RID in_env) {
	RETURN_VALUE_IF(in_env.is_null(), nullptr);

	RendererRD::MaterialStorage *material_storage = RendererRD::MaterialStorage::get_singleton();
	Sky *sky = get_sky(RendererSceneRenderRD::get_singleton()->environment_get_sky(in_env));

	SkyMaterialData *material_data = nullptr;
	RID sky_material;

	if (sky) {
		sky_material = sky_get_material(RendererSceneRenderRD::get_singleton()->environment_get_sky(in_env));

		if (sky_material.is_valid()) {
			material_data = static_cast<SkyMaterialData *>(material_storage->material_get_data(sky_material, RendererRD::MaterialStorage::SHADER_TYPE_SKY));
			if (!material_data || !material_data->shader_data->valid) {
				material_data = nullptr;
			}
		}
	}

	if (!material_data) {
		sky_material = sky_shader.default_material;
		material_data = static_cast<SkyMaterialData *>(material_storage->material_get_data(sky_material, RendererRD::MaterialStorage::SHADER_TYPE_SKY));
	}

	return material_data;
}

RID SkyRD::sky_get_material(RID in_sky) const {
	Sky *sky = get_sky(in_sky);
	RETURN_VALUE_IF_NULL(sky, RID());

	return sky->material;
}

float SkyRD::sky_get_baked_exposure(RID in_sky) const {
	Sky *sky = get_sky(in_sky);
	RETURN_VALUE_IF_NULL(sky, 1.0);

	return sky->baked_exposure;
}

RID SkyRD::allocate_sky_rid() {
	return sky_owner.allocate_rid();
}

void SkyRD::initialize_sky_rid(RID in_rid) {
	sky_owner.initialize_rid(in_rid, Sky());
}

SkyRD::Sky *SkyRD::get_sky(RID in_sky) const {
	return sky_owner.get_or_null(in_sky);
}

void SkyRD::free_sky(RID in_sky) {
	Sky *sky = get_sky(in_sky);
	RETURN_IF_NULL(sky);

	sky->free();
	sky_owner.free(in_sky);
}

void SkyRD::sky_set_radiance_size(RID in_sky, int in_radiance_size) {
	Sky *sky = get_sky(in_sky);
	RETURN_IF_NULL(sky);

	if (sky->set_radiance_size(in_radiance_size)) {
		invalidate_sky(sky);
	}
}

int SkyRD::sky_get_radiance_size(RID in_sky) const {
	Sky *sky = get_sky(in_sky);
	RETURN_VALUE_IF_NULL(sky, 0);

	return sky->get_radiance_size();
}

void SkyRD::sky_set_mode(RID in_sky, RenderingSystemEnums::SkyMode in_mode) {
	Sky *sky = get_sky(in_sky);
	RETURN_IF_NULL(sky);

	if (sky->set_mode(in_mode)) {
		invalidate_sky(sky);
	}
}

void SkyRD::sky_set_material(RID in_sky, RID in_material) {
	Sky *sky = get_sky(in_sky);
	RETURN_IF_NULL(sky);

	if (sky->set_material(in_material)) {
		invalidate_sky(sky);
	}
}

Ref<Image> SkyRD::sky_bake_panorama(RID in_sky, float in_energy, bool in_bake_irradiance, const Size2i &in_size_arg) {
	Sky *sky = get_sky(in_sky);
	RETURN_VALUE_IF_NULL(sky, Ref<Image>());

	update_dirty_skys();

	return sky->bake_panorama(in_energy, in_bake_irradiance ? roughness_layers : 0, sky_use_octmap_array, in_size_arg);
}

RID SkyRD::sky_get_radiance_texture_rd(RID in_sky) const {
	Sky *sky = get_sky(in_sky);
	RETURN_VALUE_IF_NULL(sky, RID());

	return sky->radiance;
}

float SkyRD::sky_get_uv_border_size(RID in_sky) {
	Sky *sky = get_sky(in_sky);
	RETURN_VALUE_IF_NULL(sky, 1.0);

	return sky->uv_border_size;
}
