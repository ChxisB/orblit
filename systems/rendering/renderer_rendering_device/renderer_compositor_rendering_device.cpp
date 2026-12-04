/**************************************************************************/
/*  renderer_compositor_rendering_device.cpp                                            */

#include "renderer_compositor_rendering_device.h"

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/io/dir_access.h"
#include "core/os/os.h"
#include "systems/display/display_system.h"
#include "systems/rendering/renderer_rendering_device/forward_clustered/render_forward_clustered.h"
#include "systems/rendering/renderer_rendering_device/forward_mobile/render_forward_mobile.h"
#include "systems/rendering/rendering_system_types.h"

void RendererCompositorRD::blit_render_targets_to_screen(DisplaySystemEnums::WindowID in_screen, const RenderingSystemTypes::BlitToScreen *in_render_targets, int in_amount) {
	Error err = RenderingDevice::get_singleton()->screen_prepare_for_drawing(in_screen);
	if (err != OK) {
		// Window is minimized and does not have valid swapchain, skip drawing without printing errors.
		return;
	}

	BlitPipelines blit_pipelines = _get_blit_pipelines_for_format(RenderingDevice::get_singleton()->screen_get_framebuffer_format(in_screen));

	RenderingDevice::DrawListID draw_list = RenderingDevice::get_singleton()->draw_list_begin_for_screen(in_screen);
	RETURN_IF(draw_list == RenderingDevice::INVALID_ID);

	const RenderingDevice::ColorSpace color_space = RenderingDevice::get_singleton()->screen_get_color_space(in_screen);
	const float reference_luminance = RenderingDevice::get_singleton()->get_context_driver()->window_get_hdr_output_reference_luminance(in_screen);
	const float linear_luminance_scale = RenderingDevice::get_singleton()->get_context_driver()->window_get_hdr_output_linear_luminance_scale(in_screen);
	const float output_max_value = RenderingDevice::get_singleton()->get_context_driver()->window_get_output_max_linear_value(in_screen);
	const float reference_multiplier = _compute_reference_multiplier(color_space, reference_luminance, linear_luminance_scale);

	for (int i = 0; i < in_amount; i++) {
		RID rd_texture = texture_storage->render_target_get_rd_texture(in_render_targets[i].render_target);
		CONTINUE_IF(rd_texture.is_null());

		BlitMode mode = in_render_targets[i].lens_distortion.apply ? BLIT_MODE_LENS : (in_render_targets[i].multi_view.use_layer ? BLIT_MODE_USE_LAYER : BLIT_MODE_NORMAL);

		HashMap<RID, RID>::Iterator it = render_target_descriptors.find(rd_texture);
		if (it == render_target_descriptors.end() || !RenderingDevice::get_singleton()->uniform_set_is_valid(it->value)) {
			Vector<RenderingDevice::Uniform> uniforms;
			RenderingDevice::Uniform u;
			u.uniform_type = RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE;
			u.binding = 0;
			u.append_id(blit.sampler);
			u.append_id(rd_texture);
			uniforms.push_back(u);
			RID uniform_set = RenderingDevice::get_singleton()->uniform_set_create(uniforms, blit.shader.version_get_shader(blit.shader_version, mode), 0);

			it = render_target_descriptors.insert(rd_texture, uniform_set);
		}

		Size2 screen_size(RenderingDevice::get_singleton()->screen_get_width(in_screen), RenderingDevice::get_singleton()->screen_get_height(in_screen));

		RenderingDevice::get_singleton()->draw_list_bind_render_pipeline(draw_list, blit_pipelines.pipelines[mode]);
		RenderingDevice::get_singleton()->draw_list_bind_index_array(draw_list, blit.array);
		RenderingDevice::get_singleton()->draw_list_bind_uniform_set(draw_list, it->value, 0);

		// We need to invert the phone rotation.
		const int screen_rotation_degrees = -RenderingDevice::get_singleton()->screen_get_pre_rotation_degrees(in_screen);
		float screen_rotation = Math::deg_to_rad((float)screen_rotation_degrees);

		blit.push_constant.rotation_cos = Math::cos(screen_rotation);
		blit.push_constant.rotation_sin = Math::sin(screen_rotation);
		// Swap width and height when the orientation is not the native one.
		if (screen_rotation_degrees % 180 != 0) {
			SWAP(screen_size.width, screen_size.height);
		}
		blit.push_constant.src_rect[0] = in_render_targets[i].src_rect.position.x;
		blit.push_constant.src_rect[1] = in_render_targets[i].src_rect.position.y;
		blit.push_constant.src_rect[2] = in_render_targets[i].src_rect.size.width;
		blit.push_constant.src_rect[3] = in_render_targets[i].src_rect.size.height;
		blit.push_constant.dst_rect[0] = in_render_targets[i].dst_rect.position.x / screen_size.width;
		blit.push_constant.dst_rect[1] = in_render_targets[i].dst_rect.position.y / screen_size.height;
		blit.push_constant.dst_rect[2] = in_render_targets[i].dst_rect.size.width / screen_size.width;
		blit.push_constant.dst_rect[3] = in_render_targets[i].dst_rect.size.height / screen_size.height;
		blit.push_constant.layer = in_render_targets[i].multi_view.layer;
		blit.push_constant.eye_center[0] = in_render_targets[i].lens_distortion.eye_center.x;
		blit.push_constant.eye_center[1] = in_render_targets[i].lens_distortion.eye_center.y;
		blit.push_constant.k1 = in_render_targets[i].lens_distortion.k1;
		blit.push_constant.k2 = in_render_targets[i].lens_distortion.k2;
		blit.push_constant.upscale = in_render_targets[i].lens_distortion.upscale;
		blit.push_constant.aspect_ratio = in_render_targets[i].lens_distortion.aspect_ratio;
		blit.push_constant.source_is_srgb = !texture_storage->render_target_is_using_hdr(in_render_targets[i].render_target);
		blit.push_constant.use_debanding = texture_storage->render_target_is_using_debanding(in_render_targets[i].render_target);
		blit.push_constant.target_color_space = color_space;
		blit.push_constant.reference_multiplier = reference_multiplier;
		blit.push_constant.output_max_value = output_max_value;

		RenderingDevice::get_singleton()->draw_list_set_push_constant(draw_list, &blit.push_constant, sizeof(BlitPushConstant));
		RenderingDevice::get_singleton()->draw_list_draw(draw_list, true);
	}

	RenderingDevice::get_singleton()->draw_list_end();
}

void RendererCompositorRD::begin_frame(double frame_step) {
	frame++;
	delta = frame_step;
	time += frame_step;

	double time_roll_over = GET_PROJECT_SETTING_CACHED(double, "rendering/limits/time/time_rollover_secs");
	time = Math::fmod(time, time_roll_over);

	canvas->set_time(time);
	scene->set_time(time, frame_step);
}

void RendererCompositorRD::end_frame(bool in_present) {
	RenderingDevice::get_singleton()->swap_buffers(in_present);
}

void RendererCompositorRD::initialize() {
	{
		// Initialize blit
		Vector<String> blit_modes;
		blit_modes.push_back("\n");
		blit_modes.push_back("\n#define USE_LAYER\n");
		blit_modes.push_back("\n#define USE_LAYER\n#define APPLY_LENS_DISTORTION\n");
		blit_modes.push_back("\n");

		blit.shader.initialize(blit_modes);
		blit.shader_version = blit.shader.version_create();

		//create index array for copy shader
		Vector<uint8_t> pv;
		pv.resize(6 * 2);
		{
			uint8_t *w = pv.ptrw();
			uint16_t *p16 = (uint16_t *)w;
			p16[0] = 0;
			p16[1] = 1;
			p16[2] = 2;
			p16[3] = 0;
			p16[4] = 2;
			p16[5] = 3;
		}
		blit.index_buffer = RenderingDevice::get_singleton()->index_buffer_create(6, RenderingDevice::INDEX_BUFFER_FORMAT_UINT16, pv);
		blit.array = RenderingDevice::get_singleton()->index_array_create(blit.index_buffer, 0, 6);

		blit.sampler = RenderingDevice::get_singleton()->sampler_create(RenderingDevice::SamplerState());
	}
}

uint64_t RendererCompositorRD::frame = 1;

void RendererCompositorRD::finalize() {
	texture_storage->_tex_blit_shader_free();
	heap_delete(scene);
	heap_delete(canvas);
	heap_delete(fog);
	heap_delete(particles_storage);
	heap_delete(light_storage);
	heap_delete(mesh_storage);
	heap_delete(material_storage);
	heap_delete(texture_storage);
	heap_delete(utilities);

	//only need to erase these, the rest are erased by cascade
	blit.shader.version_free(blit.shader_version);
	RenderingDevice::get_singleton()->free_rid(blit.index_buffer);
	RenderingDevice::get_singleton()->free_rid(blit.sampler);
}

RendererCompositorRD::BlitPipelines RendererCompositorRD::_get_blit_pipelines_for_format(RenderingDevice::FramebufferFormatID format) {
	HashMap<RenderingDevice::FramebufferFormatID, BlitPipelines>::Iterator it = blit.pipelines_by_format.find(format);
	if (it != blit.pipelines_by_format.end()) {
		return it->value;
	}

	BlitPipelines pipelines;
	for (int i = 0; i < BLIT_MODE_MAX; i++) {
		pipelines.pipelines[i] = RenderingDevice::get_singleton()->render_pipeline_create(blit.shader.version_get_shader(blit.shader_version, i), format, RenderingDevice::INVALID_ID, RenderingDevice::RENDER_PRIMITIVE_TRIANGLES, RenderingDevice::PipelineRasterizationState(), RenderingDevice::PipelineMultisampleState(), RenderingDevice::PipelineDepthStencilState(), i == BLIT_MODE_NORMAL_ALPHA ? RenderingDevice::PipelineColorBlendState::create_blend() : RenderingDevice::PipelineColorBlendState::create_disabled(), 0);
	}
	blit.pipelines_by_format.insert(format, pipelines);
	return pipelines;
}

float RendererCompositorRD::_compute_reference_multiplier(RenderingDevice::ColorSpace in_color_space_arg, const float in_reference_luminance, const float in_linear_luminance_scale) {
	switch (in_color_space_arg) {
		case RenderingDevice::COLOR_SPACE_REC709_LINEAR:
			return in_reference_luminance / in_linear_luminance_scale;
		default:
			return 1.0f;
	}
}

void RendererCompositorRD::set_boot_image_with_stretch(const Ref<Image> &in_image_arg, const Color &in_color, RenderingSystemEnums::SplashStretchMode in_stretch_mode, bool in_use_filter) {
	if (in_image_arg.is_null() || in_image_arg->is_empty()) {
		return;
	}

	Error err = RenderingDevice::get_singleton()->screen_prepare_for_drawing(DisplaySystemEnums::MAIN_WINDOW_ID);
	if (err != OK) {
		// Window is minimized and does not have valid swapchain, skip drawing without printing errors.
		return;
	}

	BlitPipelines blit_pipelines = _get_blit_pipelines_for_format(RenderingDevice::get_singleton()->screen_get_framebuffer_format(DisplaySystemEnums::MAIN_WINDOW_ID));

	RID texture = texture_storage->texture_allocate();
	texture_storage->texture_2d_initialize(texture, in_image_arg);
	RID rd_texture = texture_storage->texture_get_rd_texture(texture, false);

	RenderingDevice::SamplerState sampler_state;
	sampler_state.min_filter = in_use_filter ? RenderingDevice::SAMPLER_FILTER_LINEAR : RenderingDevice::SAMPLER_FILTER_NEAREST;
	sampler_state.mag_filter = in_use_filter ? RenderingDevice::SAMPLER_FILTER_LINEAR : RenderingDevice::SAMPLER_FILTER_NEAREST;
	sampler_state.max_lod = 0;
	RID sampler = RenderingDevice::get_singleton()->sampler_create(sampler_state);

	RID uset;
	{
		Vector<RenderingDevice::Uniform> uniforms;
		RenderingDevice::Uniform u;
		u.uniform_type = RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE;
		u.binding = 0;
		u.append_id(sampler);
		u.append_id(rd_texture);
		uniforms.push_back(u);
		uset = RenderingDevice::get_singleton()->uniform_set_create(uniforms, blit.shader.version_get_shader(blit.shader_version, BLIT_MODE_NORMAL), 0);
	}

	Size2 window_size = DisplaySystem::get_singleton()->window_get_size();

	Rect2 screenrect = RenderingSystemTypes::get_splash_stretched_screen_rect(in_image_arg->get_size(), window_size, in_stretch_mode);
	screenrect.position /= window_size;
	screenrect.size /= window_size;

	const RenderingDevice::ColorSpace color_space = RenderingDevice::get_singleton()->screen_get_color_space(DisplaySystemEnums::MAIN_WINDOW_ID);
	const float reference_luminance = RenderingDevice::get_singleton()->get_context_driver()->window_get_hdr_output_reference_luminance(DisplaySystemEnums::MAIN_WINDOW_ID);
	const float linear_luminance_scale = RenderingDevice::get_singleton()->get_context_driver()->window_get_hdr_output_linear_luminance_scale(DisplaySystemEnums::MAIN_WINDOW_ID);
	const float output_max_value = RenderingDevice::get_singleton()->get_context_driver()->window_get_output_max_linear_value(DisplaySystemEnums::MAIN_WINDOW_ID);
	const float reference_multiplier = _compute_reference_multiplier(color_space, reference_luminance, linear_luminance_scale);

	Color clear_color = in_color;
	if (color_space != RenderingDevice::COLOR_SPACE_REC709_NONLINEAR_SRGB) {
		// draw_list_begin_for_screen requires linear-encoded Color when using an HDR buffer.
		clear_color = in_color.srgb_to_linear();

		clear_color.r *= reference_multiplier;
		clear_color.g *= reference_multiplier;
		clear_color.b *= reference_multiplier;
	}

	RenderingDevice::DrawListID draw_list = RenderingDevice::get_singleton()->draw_list_begin_for_screen(DisplaySystemEnums::MAIN_WINDOW_ID, clear_color);

	RenderingDevice::get_singleton()->draw_list_bind_render_pipeline(draw_list, blit_pipelines.pipelines[BLIT_MODE_NORMAL_ALPHA]);
	RenderingDevice::get_singleton()->draw_list_bind_index_array(draw_list, blit.array);
	RenderingDevice::get_singleton()->draw_list_bind_uniform_set(draw_list, uset, 0);

	const int screen_rotation_degrees = -RenderingDevice::get_singleton()->screen_get_pre_rotation_degrees(DisplaySystemEnums::MAIN_WINDOW_ID);
	float screen_rotation = Math::deg_to_rad((float)screen_rotation_degrees);
	blit.push_constant.rotation_cos = Math::cos(screen_rotation);
	blit.push_constant.rotation_sin = Math::sin(screen_rotation);
	blit.push_constant.src_rect[0] = 0.0;
	blit.push_constant.src_rect[1] = 0.0;
	blit.push_constant.src_rect[2] = 1.0;
	blit.push_constant.src_rect[3] = 1.0;
	blit.push_constant.dst_rect[0] = screenrect.position.x;
	blit.push_constant.dst_rect[1] = screenrect.position.y;
	blit.push_constant.dst_rect[2] = screenrect.size.width;
	blit.push_constant.dst_rect[3] = screenrect.size.height;
	blit.push_constant.layer = 0;
	blit.push_constant.eye_center[0] = 0;
	blit.push_constant.eye_center[1] = 0;
	blit.push_constant.k1 = 0;
	blit.push_constant.k2 = 0;
	blit.push_constant.upscale = 1.0;
	blit.push_constant.aspect_ratio = 1.0;
	blit.push_constant.source_is_srgb = true;
	blit.push_constant.use_debanding = false;
	blit.push_constant.target_color_space = color_space;
	blit.push_constant.reference_multiplier = reference_multiplier;
	blit.push_constant.output_max_value = output_max_value;

	RenderingDevice::get_singleton()->draw_list_set_push_constant(draw_list, &blit.push_constant, sizeof(BlitPushConstant));
	RenderingDevice::get_singleton()->draw_list_draw(draw_list, true);

	RenderingDevice::get_singleton()->draw_list_end();

	RenderingDevice::get_singleton()->swap_buffers(true);

	texture_storage->texture_free(texture);
	RenderingDevice::get_singleton()->free_rid(sampler);
}

RendererCompositorRD *RendererCompositorRD::singleton = nullptr;

RendererCompositorRD::RendererCompositorRD() {
	uniform_set_cache = heap_new(UniformSetCacheRD);
	framebuffer_cache = heap_new(FramebufferCacheRD);

	bool shader_cache_enabled = GET_PROJECT_SETTING("rendering/shader_compiler/shader_cache/enabled");
	bool compress = GET_PROJECT_SETTING("rendering/shader_compiler/shader_cache/compress");
	bool use_zstd = GET_PROJECT_SETTING("rendering/shader_compiler/shader_cache/use_zstd_compression");
	bool strip_debug = GET_PROJECT_SETTING("rendering/shader_compiler/shader_cache/strip_debug");
	ShaderRD::set_shader_cache_save_compressed(compress);
	ShaderRD::set_shader_cache_save_compressed_zstd(use_zstd);
	ShaderRD::set_shader_cache_save_debug(!strip_debug);

	// Shader cache is forcefully enabled when running the editor.
	if (shader_cache_enabled || Engine::get_singleton()->is_editor_hint()) {
		// Attempt to create a folder for the shader cache that the user can write to. Shaders will only be attempted to be saved if this path exists.
		String shader_cache_user_dir = Engine::get_singleton()->get_shader_cache_path();
		if (shader_cache_user_dir.is_empty()) {
			shader_cache_user_dir = "user://";
		}

		Ref<DirAccess> user_da = DirAccess::open(shader_cache_user_dir);
		if (user_da.is_null()) {
			PRINT_ERROR("Can't create shader cache folder, no shader caching will happen: " + shader_cache_user_dir);
		} else {
			Error err = user_da->change_dir("shader_cache");
			if (err != OK) {
				err = user_da->make_dir("shader_cache");
			}

			if (err != OK) {
				PRINT_ERROR("Can't create shader cache folder, no shader caching will happen: " + shader_cache_user_dir);
			} else {
				shader_cache_user_dir = shader_cache_user_dir.path_join("shader_cache");
				ShaderRD::set_shader_cache_user_dir(shader_cache_user_dir);
			}
		}

		// Check if a directory exists for the shader cache to pull shaders from as read-only. This is used on exported projects with baked shaders.
		String shader_cache_res_dir = "res://.orblit/shader_cache";
		Ref<DirAccess> res_da = DirAccess::open(shader_cache_res_dir);
		if (res_da.is_valid()) {
			ShaderRD::set_shader_cache_res_dir(shader_cache_res_dir);
		}
	}

	RETURN_IF_MSG(singleton != nullptr, "A RendererCompositorRD singleton already exists.");
	singleton = this;

	utilities = heap_new(RendererRD::Utilities);
	texture_storage = heap_new(RendererRD::TextureStorage);
	material_storage = heap_new(RendererRD::MaterialStorage);
	mesh_storage = heap_new(RendererRD::MeshStorage);
	light_storage = heap_new(RendererRD::LightStorage);
	particles_storage = heap_new(RendererRD::ParticlesStorage);
	fog = heap_new(RendererRD::Fog);
	canvas = heap_new(RendererCanvasRenderRD());
	texture_storage->_tex_blit_shader_initialize();

	String rendering_method = OS::get_singleton()->get_current_rendering_method();
	uint64_t textures_per_stage = RenderingDevice::get_singleton()->limit_get(RenderingDevice::LIMIT_MAX_TEXTURES_PER_SHADER_STAGE);

	if (rendering_method == "mobile" || textures_per_stage < 48) {
		if (rendering_method == "forward_plus") {
			PRINT_WARNING_ONCE("Platform supports less than 48 textures per stage which is less than required by the Clustered renderer. Attempting to fallback to the Mobile renderer.");
		}
#ifdef MOBILE_RD_ENABLED
		scene = heap_new(RendererSceneRenderImplementation::RenderForwardMobile());
#endif // MOBILE_RD_ENABLED
	} else {
		if (rendering_method != "forward_plus") {
			// Fall back to our high end renderer.
			PRINT_ERROR(vformat("Cannot instantiate RenderingDevice-based renderer with renderer type '%s'. Attempting to fallback to the to Forward+ renderer.", rendering_method));
		}
#ifdef FORWARD_RD_ENABLED
		scene = heap_new(RendererSceneRenderImplementation::RenderForwardClustered());
#endif // FORWARD_RD_ENABLED
	}

	RETURN_IF_NULL_MSG(scene, "No RendererSceneRenderRDs available.");
	scene->init();
}

RendererCompositorRD::~RendererCompositorRD() {
	singleton = nullptr;
	heap_delete(uniform_set_cache);
	heap_delete(framebuffer_cache);
	ShaderRD::set_shader_cache_user_dir(String());
	ShaderRD::set_shader_cache_res_dir(String());
}
