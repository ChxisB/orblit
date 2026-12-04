/**************************************************************************/
/*  render_scene_buffers_opengl.h                                          */

#pragma once

#ifdef GLES3_ENABLED

#include "backends/opengl/effects/glow.h"
#include "systems/rendering/storage/render_scene_buffers.h"

#include <platform_gl.h>

class RenderSceneBuffersGLES3 : public RenderSceneBuffers {
	ORBLIT_CLASS(RenderSceneBuffersGLES3, RenderSceneBuffers);

public:
	Size2i internal_size; // Size of the buffer we render 3D content to.
	Size2i target_size; // Size of our output buffer (render target).
	RenderingSystemEnums::ViewportScaling3DMode scaling_3d_mode = RenderingSystemEnums::VIEWPORT_SCALING_3D_MODE_OFF;
	//float fsr_sharpness = 0.2f;
	//RenderingSystemEnums::ViewportScreenSpaceAA screen_space_aa = RenderingSystemEnums::VIEWPORT_SCREEN_SPACE_AA_DISABLED;
	//bool use_taa = false;
	//bool use_debanding = false;
	uint32_t view_count = 1;
	bool emulate_multiview = false;
	bool apply_environment_effects_in_post = false;
	bool apply_canvas_bg_exposure = false;

	RID render_target;

	// Color format details from our render target
	GLuint color_internal_format = GL_RGBA8;
	GLuint color_format = GL_RGBA;
	GLuint color_type = GL_UNSIGNED_BYTE;
	uint32_t color_format_size = 4;

	struct FBDEF {
		GLuint color = 0;
		GLuint depth = 0;
		GLuint fbo = 0;
	};

	struct RTMSAA3D {
		RenderingSystemEnums::ViewportMSAA mode = RenderingSystemEnums::VIEWPORT_MSAA_DISABLED;
		bool needs_resolve = false;
		GLsizei samples = 1;
		GLuint color = 0;
		GLuint depth = 0;
		GLuint fbo = 0;

		bool check_fbo_cache = false;
		Vector<FBDEF> cached_fbos;
	} msaa3d; // MSAA buffers used to render 3D

	FBDEF internal3d; // buffers used to either render 3D (scaled/post) or to resolve MSAA into

	FBDEF backbuffer3d; // our back buffer

	// Buffers for our glow implementation
	struct GLOW {
		GLES3::Glow::Level levels[4];
	} glow;

private:
	void _check_render_buffers();
	void _clear_msaa3d_buffers();
	void _clear_intermediate_buffers();
	void _clear_back_buffers();
	void _clear_glow_buffers();

	void _rt_attach_textures(GLuint in_color, GLuint in_depth, GLsizei in_samples_arg, uint32_t in_view_count, bool in_depth_has_stencil);
	GLuint _rt_get_cached_fbo(GLuint in_color, GLuint in_depth, GLsizei in_samples_arg, uint32_t in_view_count, bool in_depth_has_stencil);

public:
	RenderSceneBuffersGLES3();
	virtual ~RenderSceneBuffersGLES3();
	virtual void configure(const RenderSceneBuffersConfiguration *in_config) override;
	void configure_for_probe(Size2i in_size_arg);

	virtual void set_anisotropic_filtering_level(RenderingSystemEnums::ViewportAnisotropicFiltering in_anisotropic_filtering_level) override {}
	virtual void set_fsr_sharpness(float in_fsr_sharpness) override {}
	virtual void set_texture_mipmap_bias(float in_texture_mipmap_bias) override {}
	virtual void set_use_debanding(bool in_use_debanding) override {}
	void set_apply_environment_effects_in_post(bool in_apply_environment_effects_in_post);
	void set_apply_canvas_bg_exposure(bool in_apply_canvas_bg_exposure);

	void free_render_buffer_data();

	void check_backbuffer(bool in_need_color, bool in_need_depth); // Check if we need to initialize our backbuffer.
	void check_glow_buffers(); // Check if we need to initialize our glow buffers.

	GLuint get_render_fbo(int in_view = -1);
	void attach_backbuffer_layer(uint32_t in_view);

	GLuint get_msaa3d_fbo() {
		_check_render_buffers();
		return msaa3d.fbo;
	}
	GLuint get_msaa3d_color() {
		_check_render_buffers();
		return msaa3d.color;
	}
	GLuint get_msaa3d_depth() {
		_check_render_buffers();
		return msaa3d.depth;
	}
	bool get_msaa_needs_resolve() {
		_check_render_buffers();
		return msaa3d.needs_resolve;
	}
	GLuint get_internal_fbo() {
		_check_render_buffers();
		return internal3d.fbo;
	}
	GLuint get_internal_color() {
		_check_render_buffers();
		return internal3d.color;
	}
	GLuint get_internal_depth() {
		_check_render_buffers();
		return internal3d.depth;
	}
	GLuint get_backbuffer_fbo() const { return backbuffer3d.fbo; }
	GLuint get_backbuffer() const { return backbuffer3d.color; }
	GLuint get_backbuffer_depth() const { return backbuffer3d.depth; }

	const GLES3::Glow::Level *get_glow_buffers() const { return &glow.levels[0]; }

	// Getters

	_FORCE_INLINE_ RID get_render_target() const { return render_target; }
	_FORCE_INLINE_ uint32_t get_view_count() const { return view_count; }
	_FORCE_INLINE_ Size2i get_internal_size() const { return internal_size; }
	_FORCE_INLINE_ Size2i get_target_size() const { return target_size; }
	_FORCE_INLINE_ RenderingSystemEnums::ViewportScaling3DMode get_scaling_3d_mode() const { return scaling_3d_mode; }
	//_FORCE_INLINE_ float get_fsr_sharpness() const { return fsr_sharpness; }
	_FORCE_INLINE_ RenderingSystemEnums::ViewportMSAA get_msaa_3d() const { return msaa3d.mode; }
	//_FORCE_INLINE_ RenderingSystemEnums::ViewportScreenSpaceAA get_screen_space_aa() const { return screen_space_aa; }
	//_FORCE_INLINE_ bool get_use_taa() const { return use_taa; }
	//_FORCE_INLINE_ bool get_use_debanding() const { return use_debanding; }
};

#endif // GLES3_ENABLED
