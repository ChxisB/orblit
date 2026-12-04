/**************************************************************************/
/*  post_effects.h                                                        */

#pragma once

#ifdef GLES3_ENABLED

#include "backends/opengl/effects/glow.h"
#include "backends/opengl/shaders/effects/post.glsl.gen.h"

namespace GLES3 {

class PostEffects {
private:
	struct Post {
		PostShaderGLES3 shader;
		RID shader_version;
	} post;

	static PostEffects *singleton;

	// Use for full-screen effects. Slightly more efficient than screen_quad as this eliminates pixel overdraw along the diagonal.
	GLuint screen_triangle = 0;
	GLuint screen_triangle_array = 0;

	void _draw_screen_triangle();

public:
	static PostEffects *get_singleton();

	PostEffects();
	~PostEffects();

	void post_copy(GLuint in_dest_framebuffer, Size2i in_dest_size, GLuint in_source_color,
			GLuint in_source_depth, bool in_ssao_enabled, int in_ssao_quality_level, float in_ssao_strength, float in_ssao_radius,
			Size2i in_source_size, float in_luminance_multiplier, const Glow::Level *in_glow_buffers, float in_glow_intensity,
			float in_srgb_white, uint32_t in_view = 0, bool in_use_multiview = false, uint64_t in_spec_constants = 0, bool in_bilinear_filtering = true);
};

} //namespace GLES3

#endif // GLES3_ENABLED
