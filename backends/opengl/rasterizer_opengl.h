/**************************************************************************/
/*  rasterizer_opengl.h                                                    */

#pragma once

#ifdef GLES3_ENABLED

#include "backends/opengl/effects/copy_effects.h"
#include "backends/opengl/effects/cubemap_filter.h"
#include "backends/opengl/effects/feed_effects.h"
#include "backends/opengl/effects/glow.h"
#include "backends/opengl/effects/post_effects.h"
#include "backends/opengl/environment/fog.h"
#include "backends/opengl/environment/gi.h"
#include "backends/opengl/rasterizer_canvas_opengl.h"
#include "backends/opengl/rasterizer_scene_opengl.h"
#include "backends/opengl/storage/config.h"
#include "backends/opengl/storage/light_storage.h"
#include "backends/opengl/storage/material_storage.h"
#include "backends/opengl/storage/mesh_storage.h"
#include "backends/opengl/storage/particles_storage.h"
#include "backends/opengl/storage/texture_storage.h"
#include "backends/opengl/storage/utilities.h"
#include "systems/rendering/renderer_compositor.h"

class RasterizerGLES3 : public RendererCompositor {
private:
	uint64_t frame = 1;
	float delta = 0;

	double time_total = 0.0;

#ifdef WINDOWS_ENABLED
	static bool screen_flipped_y;
#endif

protected:
	GLES3::Config *config = nullptr;
	GLES3::Utilities *utilities = nullptr;
	GLES3::TextureStorage *texture_storage = nullptr;
	GLES3::MaterialStorage *material_storage = nullptr;
	GLES3::MeshStorage *mesh_storage = nullptr;
	GLES3::ParticlesStorage *particles_storage = nullptr;
	GLES3::LightStorage *light_storage = nullptr;
	GLES3::GI *gi = nullptr;
	GLES3::Fog *fog = nullptr;
	GLES3::CopyEffects *copy_effects = nullptr;
	GLES3::CubemapFilter *cubemap_filter = nullptr;
	GLES3::Glow *glow = nullptr;
	GLES3::PostEffects *post_effects = nullptr;
	GLES3::FeedEffects *feed_effects = nullptr;
	RasterizerCanvasGLES3 *canvas = nullptr;
	RasterizerSceneGLES3 *scene = nullptr;
	static RasterizerGLES3 *singleton;

	void _blit_render_target_to_screen(DisplaySystemEnums::WindowID in_screen, const RenderingSystemTypes::BlitToScreen &in_blit, bool in_first = true);

public:
	RendererUtilities *get_utilities() { return utilities; }
	RendererLightStorage *get_light_storage() { return light_storage; }
	RendererMaterialStorage *get_material_storage() { return material_storage; }
	RendererMeshStorage *get_mesh_storage() { return mesh_storage; }
	RendererParticlesStorage *get_particles_storage() { return particles_storage; }
	RendererTextureStorage *get_texture_storage() { return texture_storage; }
	RendererGI *get_gi() { return gi; }
	RendererFog *get_fog() { return fog; }
	RendererCanvasRender *get_canvas() { return canvas; }
	RendererSceneRender *get_scene() { return scene; }

	void set_boot_image_with_stretch(const Ref<Image> &in_image_arg, const Color &in_color, RenderingSystemEnums::SplashStretchMode in_stretch_mode, bool in_use_filter = true);

	void initialize();
	void begin_frame(double frame_step);

	void blit_render_targets_to_screen(DisplaySystemEnums::WindowID in_screen, const RenderingSystemTypes::BlitToScreen *in_render_targets, int in_amount);

	bool is_opengl() { return true; }
	void gl_end_frame(bool in_swap_buffers);
	void end_frame(bool in_swap_buffers);

	void finalize();

	static RendererCompositor *_create_current() {
		return heap_new(RasterizerGLES3);
	}

	static void make_current(bool in_gles_over_gl);

#ifdef WINDOWS_ENABLED
	static void set_screen_flipped_y(bool in_flipped) {
		screen_flipped_y = in_flipped;
	}
#endif

	_ALWAYS_INLINE_ uint64_t get_frame_number() const { return frame; }
	_ALWAYS_INLINE_ double get_frame_delta_time() const { return delta; }
	_ALWAYS_INLINE_ double get_total_time() const { return time_total; }
	_ALWAYS_INLINE_ bool can_create_resources_async() const { return false; }

	static RasterizerGLES3 *get_singleton() { return singleton; }
	RasterizerGLES3();
	~RasterizerGLES3();
};

#endif // GLES3_ENABLED
