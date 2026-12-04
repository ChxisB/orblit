/**************************************************************************/
/*  copy_effects.h                                                        */

#pragma once

#ifdef GLES3_ENABLED

#include "backends/opengl/shaders/effects/copy.glsl.gen.h"

namespace GLES3 {

class CopyEffects {
private:
	struct Copy {
		CopyShaderGLES3 shader;
		RID shader_version;
	} copy;

	static CopyEffects *singleton;

	// Use for full-screen effects. Slightly more efficient than screen_quad as this eliminates pixel overdraw along the diagonal.
	GLuint screen_triangle = 0;
	GLuint screen_triangle_array = 0;

	// Use for rect-based effects.
	GLuint quad = 0;
	GLuint quad_array = 0;

public:
	static CopyEffects *get_singleton();

	CopyEffects();
	~CopyEffects();

	// These functions assume that a framebuffer and texture are bound already. They only manage the shader, uniforms, and vertex array.
	void copy_to_rect(const Rect2 &in_rect_arg, bool in_linear_to_srgb = false);
	void copy_to_rect_3d(const Rect2 &in_rect_arg, float in_layer, int in_type_arg, float in_lod = 0.0f, bool in_linear_to_srgb = false);
	void copy_with_lens_distortion(const Rect2 &in_rect_arg, float in_layer, const Vector2 &in_eye_center, float in_k1, float in_k2, float in_upscale, float in_aspect_ration, bool in_linear_to_srgb = false);
	void copy_to_and_from_rect(const Rect2 &in_rect_arg);
	void copy_screen(float in_multiply = 1.0);
	void copy_with_exposure(float in_exposure, float in_multiply);
	void copy_cube_to_rect(const Rect2 &in_rect_arg);
	void copy_cube_to_panorama(float in_mip_level);
	void bilinear_blur(GLuint in_source_texture, int in_mipmap_count, const Rect2i &in_region_arg);
	void gaussian_blur(GLuint in_source_texture, int in_mipmap_count, const Rect2i &in_region_arg, const Size2i &in_size_arg);
	void set_color(const Color &in_color, const Rect2i &in_region_arg);
	void draw_screen_triangle();
	void draw_screen_quad();
};

} //namespace GLES3

#endif // GLES3_ENABLED
