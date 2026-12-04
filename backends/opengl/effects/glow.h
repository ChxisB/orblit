/**************************************************************************/
/*  glow.h                                                                */

#pragma once

#ifdef GLES3_ENABLED

#include "backends/opengl/shaders/effects/glow.glsl.gen.h"

namespace GLES3 {

class Glow {
private:
	static Glow *singleton;

	struct GlowShader {
		GlowShaderGLES3 shader;
		RID shader_version;
	} glow;

	float luminance_multiplier = 1.0;

	float glow_intensity = 1.0;
	float glow_bloom = 0.0;
	float glow_hdr_bleed_threshold = 1.0;
	float glow_hdr_bleed_scale = 2.0;
	float glow_hdr_luminance_cap = 12.0;

	// Use for full-screen effects. Slightly more efficient than screen_quad as this eliminates pixel overdraw along the diagonal.
	GLuint screen_triangle = 0;
	GLuint screen_triangle_array = 0;

	void _draw_screen_triangle();

public:
	struct Level {
		Size2i size;
		GLuint color = 0;
		GLuint fbo = 0;
	};

	static Glow *get_singleton();

	Glow();
	~Glow();

	void set_intensity(float in_value) { glow_intensity = in_value; }
	void set_luminance_multiplier(float in_luminance_multiplier) { luminance_multiplier = in_luminance_multiplier; }
	void set_glow_bloom(float in_bloom) { glow_bloom = in_bloom; }
	void set_glow_hdr_bleed_threshold(float in_threshold) { glow_hdr_bleed_threshold = in_threshold; }
	void set_glow_hdr_bleed_scale(float in_scale) { glow_hdr_bleed_scale = in_scale; }
	void set_glow_hdr_luminance_cap(float in_cap) { glow_hdr_luminance_cap = in_cap; }

	void process_glow(GLuint in_source_color, Size2i in_size_arg, const Level *in_glow_buffers, uint32_t in_view = 0, bool in_use_multiview = false);
};

} //namespace GLES3

#endif // GLES3_ENABLED
