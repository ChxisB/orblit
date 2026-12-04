/**************************************************************************/
/*  texture_storage.cpp                                                   */

#include "texture_storage.h"

#ifdef GLES3_ENABLED

#include "backends/opengl/effects/copy_effects.h"
#include "backends/opengl/rasterizer_opengl.h"
#include "backends/opengl/rasterizer_util_opengl.h"
#include "backends/opengl/storage/material_storage.h"
#include "backends/opengl/storage/utilities.h"
#include "core/config/engine.h"
#include "core/variant/typed_array.h"

using namespace GLES3;

TextureStorage *TextureStorage::singleton = nullptr;

TextureStorage *TextureStorage::get_singleton() {
	return singleton;
}

static const GLenum _cube_side_enum[6] = {
	GL_TEXTURE_CUBE_MAP_POSITIVE_X,
	GL_TEXTURE_CUBE_MAP_NEGATIVE_X,
	GL_TEXTURE_CUBE_MAP_POSITIVE_Y,
	GL_TEXTURE_CUBE_MAP_NEGATIVE_Y,
	GL_TEXTURE_CUBE_MAP_POSITIVE_Z,
	GL_TEXTURE_CUBE_MAP_NEGATIVE_Z,
};

TextureStorage::TextureStorage() {
	singleton = this;

	{ //create default textures
		{ // White Textures

			Ref<Image> image = Image::create_empty(4, 4, true, Image::FORMAT_RGBA8);
			image->fill(Color(1, 1, 1, 1));
			image->generate_mipmaps();

			default_gl_textures[DEFAULT_GL_TEXTURE_WHITE] = texture_allocate();
			texture_2d_initialize(default_gl_textures[DEFAULT_GL_TEXTURE_WHITE], image);

			Vector<Ref<Image>> images;
			images.push_back(image);

			default_gl_textures[DEFAULT_GL_TEXTURE_2D_ARRAY_WHITE] = texture_allocate();
			texture_2d_layered_initialize(default_gl_textures[DEFAULT_GL_TEXTURE_2D_ARRAY_WHITE], images, RenderingSystemEnums::TEXTURE_LAYERED_2D_ARRAY);

			for (int i = 0; i < 5; i++) {
				images.push_back(image);
			}

			default_gl_textures[DEFAULT_GL_TEXTURE_CUBEMAP_WHITE] = texture_allocate();
			texture_2d_layered_initialize(default_gl_textures[DEFAULT_GL_TEXTURE_CUBEMAP_WHITE], images, RenderingSystemEnums::TEXTURE_LAYERED_CUBEMAP);
		}

		{
			Ref<Image> image = Image::create_empty(4, 4, false, Image::FORMAT_RGBA8);
			image->fill(Color(1, 1, 1, 1));

			Vector<Ref<Image>> images;
			for (int i = 0; i < 4; i++) {
				images.push_back(image);
			}
			default_gl_textures[DEFAULT_GL_TEXTURE_3D_WHITE] = texture_allocate();
			texture_3d_initialize(default_gl_textures[DEFAULT_GL_TEXTURE_3D_WHITE], image->get_format(), 4, 4, 4, false, images);
		}

		{ // black
			Ref<Image> image = Image::create_empty(4, 4, true, Image::FORMAT_RGBA8);
			image->fill(Color(0, 0, 0, 1));
			image->generate_mipmaps();

			default_gl_textures[DEFAULT_GL_TEXTURE_BLACK] = texture_allocate();
			texture_2d_initialize(default_gl_textures[DEFAULT_GL_TEXTURE_BLACK], image);

			Vector<Ref<Image>> images;
			images.push_back(image);

			default_gl_textures[DEFAULT_GL_TEXTURE_2D_ARRAY_BLACK] = texture_allocate();
			texture_2d_layered_initialize(default_gl_textures[DEFAULT_GL_TEXTURE_2D_ARRAY_BLACK], images, RenderingSystemEnums::TEXTURE_LAYERED_2D_ARRAY);

			for (int i = 0; i < 5; i++) {
				images.push_back(image);
			}
			default_gl_textures[DEFAULT_GL_TEXTURE_CUBEMAP_BLACK] = texture_allocate();
			texture_2d_layered_initialize(default_gl_textures[DEFAULT_GL_TEXTURE_CUBEMAP_BLACK], images, RenderingSystemEnums::TEXTURE_LAYERED_CUBEMAP);
		}

		{
			Ref<Image> image = Image::create_empty(4, 4, false, Image::FORMAT_RGBA8);
			image->fill(Color());

			Vector<Ref<Image>> images;
			for (int i = 0; i < 4; i++) {
				images.push_back(image);
			}
			default_gl_textures[DEFAULT_GL_TEXTURE_3D_BLACK] = texture_allocate();
			texture_3d_initialize(default_gl_textures[DEFAULT_GL_TEXTURE_3D_BLACK], image->get_format(), 4, 4, 4, false, images);
		}

		{ // transparent black
			Ref<Image> image = Image::create_empty(4, 4, true, Image::FORMAT_RGBA8);
			image->fill(Color(0, 0, 0, 0));
			image->generate_mipmaps();

			default_gl_textures[DEFAULT_GL_TEXTURE_TRANSPARENT] = texture_allocate();
			texture_2d_initialize(default_gl_textures[DEFAULT_GL_TEXTURE_TRANSPARENT], image);

			Vector<Ref<Image>> images;
			images.push_back(image);

			default_gl_textures[DEFAULT_GL_TEXTURE_2D_ARRAY_TRANSPARENT] = texture_allocate();
			texture_2d_layered_initialize(default_gl_textures[DEFAULT_GL_TEXTURE_2D_ARRAY_TRANSPARENT], images, RenderingSystemEnums::TEXTURE_LAYERED_2D_ARRAY);

			for (int i = 0; i < 5; i++) {
				images.push_back(image);
			}

			default_gl_textures[DEFAULT_GL_TEXTURE_CUBEMAP_TRANSPARENT] = texture_allocate();
			texture_2d_layered_initialize(default_gl_textures[DEFAULT_GL_TEXTURE_CUBEMAP_TRANSPARENT], images, RenderingSystemEnums::TEXTURE_LAYERED_CUBEMAP);
		}

		{
			Ref<Image> image = Image::create_empty(4, 4, false, Image::FORMAT_RGBA8);
			image->fill(Color(0, 0, 0, 0));

			Vector<Ref<Image>> images;
			for (int i = 0; i < 4; i++) {
				images.push_back(image);
			}
			default_gl_textures[DEFAULT_GL_TEXTURE_3D_TRANSPARENT] = texture_allocate();
			texture_3d_initialize(default_gl_textures[DEFAULT_GL_TEXTURE_3D_TRANSPARENT], image->get_format(), 4, 4, 4, false, images);
		}

		{
			Ref<Image> image = Image::create_empty(4, 4, true, Image::FORMAT_RGBA8);
			image->fill(Color(0.5, 0.5, 1, 1));
			image->generate_mipmaps();

			default_gl_textures[DEFAULT_GL_TEXTURE_NORMAL] = texture_allocate();
			texture_2d_initialize(default_gl_textures[DEFAULT_GL_TEXTURE_NORMAL], image);
		}

		{
			Ref<Image> image = Image::create_empty(4, 4, true, Image::FORMAT_RGBA8);
			image->fill(Color(1.0, 0.5, 1, 1));
			image->generate_mipmaps();

			default_gl_textures[DEFAULT_GL_TEXTURE_ANISO] = texture_allocate();
			texture_2d_initialize(default_gl_textures[DEFAULT_GL_TEXTURE_ANISO], image);
		}

		{
			default_gl_textures[DEFAULT_GL_TEXTURE_EXT] = texture_allocate();
			texture_external_initialize(default_gl_textures[DEFAULT_GL_TEXTURE_EXT], 1, 1, 0);
		}

		{
			unsigned char pixel_data[4 * 4 * 4];
			for (int i = 0; i < 16; i++) {
				pixel_data[i * 4 + 0] = 0;
				pixel_data[i * 4 + 1] = 0;
				pixel_data[i * 4 + 2] = 0;
				pixel_data[i * 4 + 3] = 0;
			}

			default_gl_textures[DEFAULT_GL_TEXTURE_2D_UINT] = texture_allocate();
			Texture texture;
			texture.width = 4;
			texture.height = 4;
			texture.format = Image::FORMAT_RGBA8;
			texture.type = Texture::TYPE_2D;
			texture.target = GL_TEXTURE_2D;
			texture.active = true;
			glGenTextures(1, &texture.tex_id);
			texture_owner.initialize_rid(default_gl_textures[DEFAULT_GL_TEXTURE_2D_UINT], texture);

			glBindTexture(GL_TEXTURE_2D, texture.tex_id);
			glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8UI, 4, 4, 0, GL_RGBA_INTEGER, GL_UNSIGNED_BYTE, pixel_data);
			GLES3::Utilities::get_singleton()->texture_allocated_data(texture.tex_id, 4 * 4 * 4, "Default uint texture");
			texture.gl_set_filter(RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_NEAREST);
		}
		{
			uint16_t pixel_data[4 * 4];
			for (int i = 0; i < 16; i++) {
				pixel_data[i] = Math::make_half_float(1.0f);
			}

			default_gl_textures[DEFAULT_GL_TEXTURE_DEPTH] = texture_allocate();
			Texture texture;
			texture.width = 4;
			texture.height = 4;
			texture.format = Image::FORMAT_RGBA8;
			texture.type = Texture::TYPE_2D;
			texture.target = GL_TEXTURE_2D;
			texture.active = true;
			glGenTextures(1, &texture.tex_id);
			texture_owner.initialize_rid(default_gl_textures[DEFAULT_GL_TEXTURE_DEPTH], texture);

			glBindTexture(GL_TEXTURE_2D, texture.tex_id);
			glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT16, 4, 4, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_SHORT, pixel_data);
			GLES3::Utilities::get_singleton()->texture_allocated_data(texture.tex_id, 4 * 4 * 2, "Default depth texture");
			texture.gl_set_filter(RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_NEAREST);
		}
	}

	glBindTexture(GL_TEXTURE_2D, 0);

	{ // Atlas Texture initialize.
		uint8_t pixel_data[4 * 4 * 4];
		for (int i = 0; i < 16; i++) {
			pixel_data[i * 4 + 0] = 0;
			pixel_data[i * 4 + 1] = 0;
			pixel_data[i * 4 + 2] = 0;
			pixel_data[i * 4 + 3] = 255;
		}

		glGenTextures(1, &texture_atlas.texture);
		glBindTexture(GL_TEXTURE_2D, texture_atlas.texture);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 4, 4, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixel_data);
		GLES3::Utilities::get_singleton()->texture_allocated_data(texture_atlas.texture, 4 * 4 * 4, "Texture atlas (Default)");
	}

	glBindTexture(GL_TEXTURE_2D, 0);

	{
		sdf_shader.shader.initialize();
		sdf_shader.shader_version = sdf_shader.shader.version_create();
	}

	// Initialize texture placeholder data for the `texture_*_placeholder_initialize()` methods.

	constexpr int placeholder_size = 4;
	texture_2d_placeholder = Image::create_empty(placeholder_size, placeholder_size, false, Image::FORMAT_RGBA8);
	// Draw a magenta/black checkerboard pattern.
	for (int i = 0; i < placeholder_size * placeholder_size; i++) {
		const int x = i % placeholder_size;
		const int y = i / placeholder_size;
		texture_2d_placeholder->set_pixel(x, y, (x + y) % 2 == 0 ? Color(1, 0, 1) : Color(0, 0, 0));
	}

	texture_2d_array_placeholder.push_back(texture_2d_placeholder);

	for (int i = 0; i < 6; i++) {
		cubemap_placeholder.push_back(texture_2d_placeholder);
	}

	Ref<Image> texture_2d_placeholder_rotated;
	texture_2d_placeholder_rotated.instantiate();
	texture_2d_placeholder_rotated->copy_from(texture_2d_placeholder);
	texture_2d_placeholder_rotated->rotate_90(CLOCKWISE);
	for (int i = 0; i < 4; i++) {
		// Alternate checkerboard pattern on odd layers (by using a copy that is rotated 90 degrees).
		texture_3d_placeholder.push_back(i % 2 == 0 ? texture_2d_placeholder : texture_2d_placeholder_rotated);
	}

#ifdef GL_API_ENABLED
	if (RasterizerUtilGLES3::is_gles_over_gl()) {
		glEnable(GL_PROGRAM_POINT_SIZE);
	}
#endif // GL_API_ENABLED
}

TextureStorage::~TextureStorage() {
	free_decal_data();

	singleton = nullptr;
	for (int i = 0; i < DEFAULT_GL_TEXTURE_MAX; i++) {
		texture_free(default_gl_textures[i]);
	}

	if (texture_atlas.texture != 0) {
		GLES3::Utilities::get_singleton()->texture_free_data(texture_atlas.texture);
	}
	texture_atlas.texture = 0;
	glDeleteFramebuffers(1, &texture_atlas.framebuffer);
	texture_atlas.framebuffer = 0;

	if (decal_atlas.texture != 0) {
		GLES3::Utilities::get_singleton()->texture_free_data(decal_atlas.texture);
	}
	decal_atlas.texture = 0;
	glDeleteFramebuffers(1, &decal_atlas.framebuffer);
	decal_atlas.framebuffer = 0;

	sdf_shader.shader.version_free(sdf_shader.shader_version);
}

// Has to be a separate call from TextureStorage initialization due to interacting with MaterialStorage
void TextureStorage::_tex_blit_shader_initialize() {
	GLES3::MaterialStorage *material_storage = GLES3::MaterialStorage::get_singleton();

	{
		String global_defines;
		global_defines += "#define GLOBAL_SHADER_UNIFORM_TEXTURE_WIDTH_SHIFT " + itos(GLES3::GlobalShaderUniforms::TEXTURE_WIDTH_SHIFT) + "\n";
		material_storage->shaders.tex_blit_shader.initialize(global_defines, 1);
	}

	{
		// default material and shader for Texture Blit shader
		tex_blit_shader.default_shader = material_storage->shader_allocate();
		material_storage->shader_initialize(tex_blit_shader.default_shader);
		material_storage->shader_set_code(tex_blit_shader.default_shader, R"(
// Default Texture Blit shader.

shader_type texture_blit;
render_mode blend_mix;

uniform sampler2D source_texture0 : hint_blit_source0;
uniform sampler2D source_texture1 : hint_blit_source1;
uniform sampler2D source_texture2 : hint_blit_source2;
uniform sampler2D source_texture3 : hint_blit_source3;

void blit() {
	// Copies from each whole source texture to a rect on each output texture.
	COLOR0 = texture(source_texture0, UV) * MODULATE;
	COLOR1 = texture(source_texture1, UV) * MODULATE;
	COLOR2 = texture(source_texture2, UV) * MODULATE;
	COLOR3 = texture(source_texture3, UV) * MODULATE;
}
)");
		tex_blit_shader.default_material = material_storage->material_allocate();
		material_storage->material_initialize(tex_blit_shader.default_material);
		material_storage->material_set_shader(tex_blit_shader.default_material, tex_blit_shader.default_shader);
	}

	{
		// Set up Frame & Vertex Buffers for TextureBlit Shaders
		// Just a 1x1 Quad to draw
		glGenFramebuffers(1, &tex_blit_fbo);

		glGenBuffers(1, &tex_blit_quad);
		glBindBuffer(GL_ARRAY_BUFFER, tex_blit_quad);

		const float qv[12] = {
			-1.0f,
			-1.0f,
			1.0f,
			-1.0f,
			1.0f,
			1.0f,
			-1.0f,
			-1.0f,
			1.0f,
			1.0f,
			-1.0f,
			1.0f,
		};

		glBufferData(GL_ARRAY_BUFFER, sizeof(float) * 12, qv, GL_STATIC_DRAW);
		glBindBuffer(GL_ARRAY_BUFFER, 0); //unbind

		glGenVertexArrays(1, &tex_blit_quad_array);
		glBindVertexArray(tex_blit_quad_array);
		glBindBuffer(GL_ARRAY_BUFFER, tex_blit_quad);
		glVertexAttribPointer(RenderingSystemEnums::ARRAY_VERTEX, 2, GL_FLOAT, GL_FALSE, sizeof(float) * 2, nullptr);
		glEnableVertexAttribArray(RenderingSystemEnums::ARRAY_VERTEX);
		glBindVertexArray(0);
		glBindBuffer(GL_ARRAY_BUFFER, 0); //unbind
	}

	tex_blit_shader.initialized = true;
}

// Has to be a separate call from TextureStorage destruction due to interacting with Material Storage
void TextureStorage::_tex_blit_shader_free() {
	if (tex_blit_shader.initialized) {
		GLES3::MaterialStorage *material_storage = GLES3::MaterialStorage::get_singleton();
		glDeleteFramebuffers(1, &tex_blit_fbo);
		glDeleteBuffers(1, &tex_blit_quad);
		glDeleteVertexArrays(1, &tex_blit_quad_array);
		material_storage->material_free(tex_blit_shader.default_material);
		material_storage->shader_free(tex_blit_shader.default_shader);
	}
}

/* Canvas Texture API */

RID TextureStorage::canvas_texture_allocate() {
	return canvas_texture_owner.allocate_rid();
}

void TextureStorage::canvas_texture_initialize(RID in_rid) {
	canvas_texture_owner.initialize_rid(in_rid);
}

void TextureStorage::canvas_texture_free(RID in_rid) {
	canvas_texture_owner.free(in_rid);
}

void TextureStorage::canvas_texture_set_channel(RID in_canvas_texture, RenderingSystemEnums::CanvasTextureChannel in_channel, RID in_texture) {
	CanvasTexture *ct = canvas_texture_owner.get_or_null(in_canvas_texture);
	RETURN_IF_NULL(ct);

	switch (in_channel) {
		case RenderingSystemEnums::CANVAS_TEXTURE_CHANNEL_DIFFUSE: {
			ct->diffuse = in_texture;
		} break;
		case RenderingSystemEnums::CANVAS_TEXTURE_CHANNEL_NORMAL: {
			ct->normal_map = in_texture;
		} break;
		case RenderingSystemEnums::CANVAS_TEXTURE_CHANNEL_SPECULAR: {
			ct->specular = in_texture;
		} break;
	}
}

void TextureStorage::canvas_texture_set_shading_parameters(RID in_canvas_texture, const Color &in_specular_color, float in_shininess) {
	CanvasTexture *ct = canvas_texture_owner.get_or_null(in_canvas_texture);
	RETURN_IF_NULL(ct);

	ct->specular_color.r = in_specular_color.r;
	ct->specular_color.g = in_specular_color.g;
	ct->specular_color.b = in_specular_color.b;
	ct->specular_color.a = in_shininess;
}

void TextureStorage::canvas_texture_set_texture_filter(RID in_canvas_texture, RenderingSystemEnums::CanvasItemTextureFilter in_filter) {
	CanvasTexture *ct = canvas_texture_owner.get_or_null(in_canvas_texture);
	RETURN_IF_NULL(ct);

	ct->texture_filter = in_filter;
}

void TextureStorage::canvas_texture_set_texture_repeat(RID in_canvas_texture, RenderingSystemEnums::CanvasItemTextureRepeat in_repeat) {
	CanvasTexture *ct = canvas_texture_owner.get_or_null(in_canvas_texture);
	RETURN_IF_NULL(ct);

	ct->texture_repeat = in_repeat;
}

/* Texture API */

static inline Error _get_gl_uncompressed_format(const Ref<Image> &in_image_arg, Image::Format in_format_arg, Image::Format &out_real_format, GLenum &out_gl_format, GLenum &out_gl_internal_format, GLenum &out_gl_type) {
	Config *config = Config::get_singleton();

	switch (in_format_arg) {
		case Image::FORMAT_L8: {
			if (RasterizerUtilGLES3::is_gles_over_gl()) {
				out_gl_internal_format = GL_R8;
				out_gl_format = GL_RED;
				out_gl_type = GL_UNSIGNED_BYTE;
			} else {
				out_gl_internal_format = GL_LUMINANCE;
				out_gl_format = GL_LUMINANCE;
				out_gl_type = GL_UNSIGNED_BYTE;
			}
		} break;
		case Image::FORMAT_LA8: {
			if (RasterizerUtilGLES3::is_gles_over_gl()) {
				out_gl_internal_format = GL_RG8;
				out_gl_format = GL_RG;
				out_gl_type = GL_UNSIGNED_BYTE;
			} else {
				out_gl_internal_format = GL_LUMINANCE_ALPHA;
				out_gl_format = GL_LUMINANCE_ALPHA;
				out_gl_type = GL_UNSIGNED_BYTE;
			}
		} break;
		case Image::FORMAT_R8: {
			out_gl_internal_format = GL_R8;
			out_gl_format = GL_RED;
			out_gl_type = GL_UNSIGNED_BYTE;
		} break;
		case Image::FORMAT_RG8: {
			out_gl_internal_format = GL_RG8;
			out_gl_format = GL_RG;
			out_gl_type = GL_UNSIGNED_BYTE;
		} break;
		case Image::FORMAT_RGB8: {
			out_gl_internal_format = GL_RGB8;
			out_gl_format = GL_RGB;
			out_gl_type = GL_UNSIGNED_BYTE;
		} break;
		case Image::FORMAT_RGBA8: {
			out_gl_internal_format = GL_RGBA8;
			out_gl_format = GL_RGBA;
			out_gl_type = GL_UNSIGNED_BYTE;
		} break;
		case Image::FORMAT_RGBA4444: {
			out_gl_internal_format = GL_RGBA4;
			out_gl_format = GL_RGBA;
			out_gl_type = GL_UNSIGNED_SHORT_4_4_4_4;
		} break;
		case Image::FORMAT_RGB565: {
			out_gl_internal_format = GL_RGB565;
			out_gl_format = GL_RGB;
			out_gl_type = GL_UNSIGNED_SHORT_5_6_5;
		} break;
		case Image::FORMAT_RF: {
			if (config->float_texture_linear_supported) {
				out_gl_internal_format = GL_R32F;
				out_gl_format = GL_RED;
				out_gl_type = GL_FLOAT;
			} else {
				if (in_image_arg.is_valid()) {
					in_image_arg->convert(Image::FORMAT_RH);
				}
				out_real_format = Image::FORMAT_RH;
				out_gl_internal_format = GL_R16F;
				out_gl_format = GL_RED;
				out_gl_type = GL_HALF_FLOAT;
			}
		} break;
		case Image::FORMAT_RGF: {
			if (config->float_texture_linear_supported) {
				out_gl_internal_format = GL_RG32F;
				out_gl_format = GL_RG;
				out_gl_type = GL_FLOAT;
			} else {
				if (in_image_arg.is_valid()) {
					in_image_arg->convert(Image::FORMAT_RGH);
				}
				out_real_format = Image::FORMAT_RGH;
				out_gl_internal_format = GL_RG16F;
				out_gl_format = GL_RG;
				out_gl_type = GL_HALF_FLOAT;
			}
		} break;
		case Image::FORMAT_RGBF: {
			if (config->float_texture_linear_supported) {
				out_gl_internal_format = GL_RGB32F;
				out_gl_format = GL_RGB;
				out_gl_type = GL_FLOAT;
			} else {
				if (in_image_arg.is_valid()) {
					in_image_arg->convert(Image::FORMAT_RGBH);
				}
				out_real_format = Image::FORMAT_RGBH;
				out_gl_internal_format = GL_RGB16F;
				out_gl_format = GL_RGB;
				out_gl_type = GL_HALF_FLOAT;
			}
		} break;
		case Image::FORMAT_RGBAF: {
			if (config->float_texture_linear_supported) {
				out_gl_internal_format = GL_RGBA32F;
				out_gl_format = GL_RGBA;
				out_gl_type = GL_FLOAT;
			} else {
				if (in_image_arg.is_valid()) {
					in_image_arg->convert(Image::FORMAT_RGBAH);
				}
				out_real_format = Image::FORMAT_RGBAH;
				out_gl_internal_format = GL_RGBA16F;
				out_gl_format = GL_RGBA;
				out_gl_type = GL_HALF_FLOAT;
			}
		} break;
		case Image::FORMAT_RH: {
			out_gl_internal_format = GL_R16F;
			out_gl_format = GL_RED;
			out_gl_type = GL_HALF_FLOAT;
		} break;
		case Image::FORMAT_RGH: {
			out_gl_internal_format = GL_RG16F;
			out_gl_format = GL_RG;
			out_gl_type = GL_HALF_FLOAT;
		} break;
		case Image::FORMAT_RGBH: {
			out_gl_internal_format = GL_RGB16F;
			out_gl_format = GL_RGB;
			out_gl_type = GL_HALF_FLOAT;
		} break;
		case Image::FORMAT_RGBAH: {
			out_gl_internal_format = GL_RGBA16F;
			out_gl_format = GL_RGBA;
			out_gl_type = GL_HALF_FLOAT;
		} break;
		case Image::FORMAT_RGBE9995: {
			out_gl_internal_format = GL_RGB9_E5;
			out_gl_format = GL_RGB;
			out_gl_type = GL_UNSIGNED_INT_5_9_9_9_REV;
		} break;
		case Image::FORMAT_R16: {
			if (config->unorm16_texture_supported) {
				out_gl_internal_format = _EXT_R16;
				out_gl_format = GL_RED;
				out_gl_type = GL_UNSIGNED_SHORT;
			} else {
				if (config->float_texture_linear_supported) {
					if (in_image_arg.is_valid()) {
						in_image_arg->convert(Image::FORMAT_RF);
					}
					out_real_format = Image::FORMAT_RF;
					out_gl_internal_format = GL_R32F;
					out_gl_format = GL_RED;
					out_gl_type = GL_FLOAT;
				} else {
					if (in_image_arg.is_valid()) {
						in_image_arg->convert(Image::FORMAT_RH);
					}
					out_real_format = Image::FORMAT_RH;
					out_gl_internal_format = GL_R16F;
					out_gl_format = GL_RED;
					out_gl_type = GL_HALF_FLOAT;
				}
			}
		} break;
		case Image::FORMAT_RG16: {
			if (config->unorm16_texture_supported) {
				out_gl_internal_format = _EXT_RG16;
				out_gl_format = GL_RG;
				out_gl_type = GL_UNSIGNED_SHORT;
			} else {
				if (config->float_texture_linear_supported) {
					if (in_image_arg.is_valid()) {
						in_image_arg->convert(Image::FORMAT_RGF);
					}
					out_real_format = Image::FORMAT_RGF;
					out_gl_internal_format = GL_RG32F;
					out_gl_format = GL_RG;
					out_gl_type = GL_FLOAT;
				} else {
					if (in_image_arg.is_valid()) {
						in_image_arg->convert(Image::FORMAT_RGH);
					}
					out_real_format = Image::FORMAT_RGH;
					out_gl_internal_format = GL_RG16F;
					out_gl_format = GL_RG;
					out_gl_type = GL_HALF_FLOAT;
				}
			}
		} break;
		case Image::FORMAT_RGB16: {
			if (config->unorm16_texture_supported) {
				out_gl_internal_format = _EXT_RGB16;
				out_gl_format = GL_RGB;
				out_gl_type = GL_UNSIGNED_SHORT;
			} else {
				if (config->float_texture_linear_supported) {
					if (in_image_arg.is_valid()) {
						in_image_arg->convert(Image::FORMAT_RGBF);
					}
					out_real_format = Image::FORMAT_RGBF;
					out_gl_internal_format = GL_RGB32F;
					out_gl_format = GL_RGB;
					out_gl_type = GL_FLOAT;
				} else {
					if (in_image_arg.is_valid()) {
						in_image_arg->convert(Image::FORMAT_RGBH);
					}
					out_real_format = Image::FORMAT_RGBH;
					out_gl_internal_format = GL_RGB16F;
					out_gl_format = GL_RGB;
					out_gl_type = GL_HALF_FLOAT;
				}
			}
		} break;
		case Image::FORMAT_RGBA16: {
			if (config->unorm16_texture_supported) {
				out_gl_internal_format = _EXT_RGBA16;
				out_gl_format = GL_RGBA;
				out_gl_type = GL_UNSIGNED_SHORT;
			} else {
				if (config->float_texture_linear_supported) {
					if (in_image_arg.is_valid()) {
						in_image_arg->convert(Image::FORMAT_RGBAF);
					}
					out_real_format = Image::FORMAT_RGBAF;
					out_gl_internal_format = GL_RGBA32F;
					out_gl_format = GL_RGBA;
					out_gl_type = GL_FLOAT;
				} else {
					if (in_image_arg.is_valid()) {
						in_image_arg->convert(Image::FORMAT_RGH);
					}
					out_real_format = Image::FORMAT_RGH;
					out_gl_internal_format = GL_RGBA16F;
					out_gl_format = GL_RGBA;
					out_gl_type = GL_HALF_FLOAT;
				}
			}
		} break;
		case Image::FORMAT_R16I: {
			out_gl_internal_format = GL_R16UI;
			out_gl_format = GL_RED_INTEGER;
			out_gl_type = GL_UNSIGNED_SHORT;
		} break;
		case Image::FORMAT_RG16I: {
			out_gl_internal_format = GL_RG16UI;
			out_gl_format = GL_RG_INTEGER;
			out_gl_type = GL_UNSIGNED_SHORT;
		} break;
		case Image::FORMAT_RGB16I: {
			out_gl_internal_format = GL_RGB16UI;
			out_gl_format = GL_RGB_INTEGER;
			out_gl_type = GL_UNSIGNED_SHORT;
		} break;
		case Image::FORMAT_RGBA16I: {
			out_gl_internal_format = GL_RGBA16UI;
			out_gl_format = GL_RGBA_INTEGER;
			out_gl_type = GL_UNSIGNED_SHORT;
		} break;
		default: {
			return ERR_UNAVAILABLE;
		}
	}

	return OK;
}

Ref<Image> TextureStorage::_get_gl_image_and_format(const Ref<Image> &in_image_arg, Image::Format in_format_arg, Image::Format &out_real_format, GLenum &out_gl_format, GLenum &out_gl_internal_format, GLenum &out_gl_type, bool &out_compressed, bool in_force_decompress) const {
	Config *config = Config::get_singleton();
	out_gl_format = 0;
	Ref<Image> image = in_image_arg;
	out_compressed = false;
	out_real_format = in_format_arg;

	if (!Image::is_format_compressed(in_format_arg)) {
		Error err = _get_gl_uncompressed_format(in_image_arg, in_format_arg, out_real_format, out_gl_format, out_gl_internal_format, out_gl_type);
		RETURN_VALUE_IF_MSG(err != OK, Ref<Image>(), vformat("The image format %d is not supported by the Compatibility renderer.", in_format_arg));

		if (in_format_arg != out_real_format) {
			PRINT_WARNING(vformat("Image format %s not supported by hardware, converting to %s.", Image::get_format_name(in_format_arg), Image::get_format_name(out_real_format)));
		}

		return in_image_arg;
	}

	// For compressed images, some formats may not be supported by the current device and will require decompression.
	bool need_decompress = false;

	switch (in_format_arg) {
		case Image::FORMAT_DXT1: {
			if (config->s3tc_supported) {
				out_gl_internal_format = _EXT_COMPRESSED_RGB_S3TC_DXT1_EXT;
				out_gl_format = GL_RGB;
				out_gl_type = GL_UNSIGNED_BYTE;
				out_compressed = true;
			} else {
				need_decompress = true;
			}
		} break;
		case Image::FORMAT_DXT3: {
			if (config->s3tc_supported) {
				out_gl_internal_format = _EXT_COMPRESSED_RGBA_S3TC_DXT3_EXT;
				out_gl_format = GL_RGBA;
				out_gl_type = GL_UNSIGNED_BYTE;
				out_compressed = true;
			} else {
				need_decompress = true;
			}
		} break;
		case Image::FORMAT_DXT5: {
			if (config->s3tc_supported) {
				out_gl_internal_format = _EXT_COMPRESSED_RGBA_S3TC_DXT5_EXT;
				out_gl_format = GL_RGBA;
				out_gl_type = GL_UNSIGNED_BYTE;
				out_compressed = true;
			} else {
				need_decompress = true;
			}
		} break;
		case Image::FORMAT_RGTC_R: {
			if (config->rgtc_supported) {
				out_gl_internal_format = _EXT_COMPRESSED_RED_RGTC1_EXT;
				out_gl_format = GL_RGBA;
				out_gl_type = GL_UNSIGNED_BYTE;
				out_compressed = true;
			} else {
				need_decompress = true;
			}
		} break;
		case Image::FORMAT_RGTC_RG: {
			if (config->rgtc_supported) {
				out_gl_internal_format = _EXT_COMPRESSED_RED_GREEN_RGTC2_EXT;
				out_gl_format = GL_RGBA;
				out_gl_type = GL_UNSIGNED_BYTE;
				out_compressed = true;
			} else {
				need_decompress = true;
			}
		} break;
		case Image::FORMAT_BPTC_RGBA: {
			if (config->bptc_supported) {
				out_gl_internal_format = _EXT_COMPRESSED_RGBA_BPTC_UNORM;
				out_gl_format = GL_RGBA;
				out_gl_type = GL_UNSIGNED_BYTE;
				out_compressed = true;
			} else {
				need_decompress = true;
			}
		} break;
		case Image::FORMAT_BPTC_RGBF: {
			if (config->bptc_supported) {
				out_gl_internal_format = _EXT_COMPRESSED_RGB_BPTC_SIGNED_FLOAT;
				out_gl_format = GL_RGB;
				out_gl_type = GL_FLOAT;
				out_compressed = true;
			} else {
				need_decompress = true;
			}
		} break;
		case Image::FORMAT_BPTC_RGBFU: {
			if (config->bptc_supported) {
				out_gl_internal_format = _EXT_COMPRESSED_RGB_BPTC_UNSIGNED_FLOAT;
				out_gl_format = GL_RGB;
				out_gl_type = GL_FLOAT;
				out_compressed = true;
			} else {
				need_decompress = true;
			}
		} break;
		case Image::FORMAT_ETC2_R11: {
			if (config->etc2_supported) {
				out_gl_internal_format = _EXT_COMPRESSED_R11_EAC;
				out_gl_format = GL_RED;
				out_gl_type = GL_UNSIGNED_BYTE;
				out_compressed = true;
			} else {
				need_decompress = true;
			}
		} break;
		case Image::FORMAT_ETC2_R11S: {
			if (config->etc2_supported) {
				out_gl_internal_format = _EXT_COMPRESSED_SIGNED_R11_EAC;
				out_gl_format = GL_RED;
				out_gl_type = GL_UNSIGNED_BYTE;
				out_compressed = true;
			} else {
				need_decompress = true;
			}
		} break;
		case Image::FORMAT_ETC2_RG11: {
			if (config->etc2_supported) {
				out_gl_internal_format = _EXT_COMPRESSED_RG11_EAC;
				out_gl_format = GL_RG;
				out_gl_type = GL_UNSIGNED_BYTE;
				out_compressed = true;
			} else {
				need_decompress = true;
			}
		} break;
		case Image::FORMAT_ETC2_RG11S: {
			if (config->etc2_supported) {
				out_gl_internal_format = _EXT_COMPRESSED_SIGNED_RG11_EAC;
				out_gl_format = GL_RG;
				out_gl_type = GL_UNSIGNED_BYTE;
				out_compressed = true;
			} else {
				need_decompress = true;
			}
		} break;
		case Image::FORMAT_ETC:
		case Image::FORMAT_ETC2_RGB8: {
			if (config->etc2_supported) {
				out_gl_internal_format = _EXT_COMPRESSED_RGB8_ETC2;
				out_gl_format = GL_RGB;
				out_gl_type = GL_UNSIGNED_BYTE;
				out_compressed = true;
			} else {
				need_decompress = true;
			}
		} break;
		case Image::FORMAT_ETC2_RGBA8: {
			if (config->etc2_supported) {
				out_gl_internal_format = _EXT_COMPRESSED_RGBA8_ETC2_EAC;
				out_gl_format = GL_RGBA;
				out_gl_type = GL_UNSIGNED_BYTE;
				out_compressed = true;
			} else {
				need_decompress = true;
			}
		} break;
		case Image::FORMAT_ETC2_RGB8A1: {
			if (config->etc2_supported) {
				out_gl_internal_format = _EXT_COMPRESSED_RGB8_PUNCHTHROUGH_ALPHA1_ETC2;
				out_gl_format = GL_RGBA;
				out_gl_type = GL_UNSIGNED_BYTE;
				out_compressed = true;
			} else {
				need_decompress = true;
			}
		} break;
		case Image::FORMAT_ETC2_RA_AS_RG: {
#ifndef WEB_ENABLED
			if (config->etc2_supported) {
				out_gl_internal_format = _EXT_COMPRESSED_RGBA8_ETC2_EAC;
				out_gl_format = GL_RGBA;
				out_gl_type = GL_UNSIGNED_BYTE;
				out_compressed = true;
			} else
#endif
			{
				need_decompress = true;
			}
		} break;
		case Image::FORMAT_DXT5_RA_AS_RG: {
#ifndef WEB_ENABLED
			if (config->s3tc_supported) {
				out_gl_internal_format = _EXT_COMPRESSED_RGBA_S3TC_DXT5_EXT;
				out_gl_format = GL_RGBA;
				out_gl_type = GL_UNSIGNED_BYTE;
				out_compressed = true;
			} else
#endif
			{
				need_decompress = true;
			}
		} break;
		case Image::FORMAT_ASTC_4x4: {
			if (config->astc_supported) {
				out_gl_internal_format = _EXT_COMPRESSED_RGBA_ASTC_4x4_KHR;
				out_gl_format = GL_RGBA;
				out_gl_type = GL_UNSIGNED_BYTE;
				out_compressed = true;
			} else {
				need_decompress = true;
			}
		} break;
		case Image::FORMAT_ASTC_4x4_HDR: {
			if (config->astc_hdr_supported) {
				out_gl_internal_format = _EXT_COMPRESSED_RGBA_ASTC_4x4_KHR;
				out_gl_format = GL_RGBA;
				out_gl_type = GL_UNSIGNED_BYTE;
				out_compressed = true;
			} else {
				need_decompress = true;
			}
		} break;
		case Image::FORMAT_ASTC_6x6: {
			if (config->astc_supported) {
				out_gl_internal_format = _EXT_COMPRESSED_RGBA_ASTC_6x6_KHR;
				out_gl_format = GL_RGBA;
				out_gl_type = GL_UNSIGNED_BYTE;
				out_compressed = true;
			} else {
				need_decompress = true;
			}
		} break;
		case Image::FORMAT_ASTC_6x6_HDR: {
			if (config->astc_hdr_supported) {
				out_gl_internal_format = _EXT_COMPRESSED_RGBA_ASTC_6x6_KHR;
				out_gl_format = GL_RGBA;
				out_gl_type = GL_UNSIGNED_BYTE;
				out_compressed = true;
			} else {
				need_decompress = true;
			}
		} break;
		case Image::FORMAT_ASTC_8x8: {
			if (config->astc_supported) {
				out_gl_internal_format = _EXT_COMPRESSED_RGBA_ASTC_8x8_KHR;
				out_gl_format = GL_RGBA;
				out_gl_type = GL_UNSIGNED_BYTE;
				out_compressed = true;
			} else {
				need_decompress = true;
			}
		} break;
		case Image::FORMAT_ASTC_8x8_HDR: {
			if (config->astc_hdr_supported) {
				out_gl_internal_format = _EXT_COMPRESSED_RGBA_ASTC_8x8_KHR;
				out_gl_format = GL_RGBA;
				out_gl_type = GL_UNSIGNED_BYTE;
				out_compressed = true;
			} else {
				need_decompress = true;
			}
		} break;
		default: {
			RETURN_VALUE_AFTER_ERROR_MSG(Ref<Image>(), vformat("The image format %d is not supported by the Compatibility renderer.", in_format_arg));
		}
	}

	if (need_decompress || in_force_decompress) {
		if (image.is_valid()) {
			image = image->duplicate();
			image->decompress();
			RETURN_VALUE_IF(image->is_compressed(), image);

			Error err = _get_gl_uncompressed_format(image, image->get_format(), out_real_format, out_gl_format, out_gl_internal_format, out_gl_type);
			RETURN_VALUE_IF_MSG(err != OK, Ref<Image>(), vformat("The image format %d is not supported by the Compatibility renderer.", image->get_format()));

			out_real_format = image->get_format();
			out_compressed = false;

			if (in_format_arg != image->get_format()) {
				PRINT_WARNING(vformat("Image format %s not supported by hardware, converting to %s.", Image::get_format_name(in_format_arg), Image::get_format_name(image->get_format())));
			}
		}

		return image;
	}

	return in_image_arg;
}

RID TextureStorage::texture_allocate() {
	return texture_owner.allocate_rid();
}

void TextureStorage::texture_free(RID in_texture) {
	Texture *t = texture_owner.get_or_null(in_texture);
	RETURN_IF_NULL(t);
	RETURN_IF(t->is_render_target);

	heap_delete(t->canvas_texture);

	bool must_free_data = false;
	if (t->is_proxy) {
		if (t->proxy_to.is_valid()) {
			Texture *proxy_to = texture_owner.get_or_null(t->proxy_to);
			if (proxy_to) {
				proxy_to->proxies.erase(in_texture);
			}
		}
	} else {
		must_free_data = t->tex_id != 0 && !t->is_from_native_handle;
	}
	if (must_free_data) {
		GLES3::Utilities::get_singleton()->texture_free_data(t->tex_id);
		t->tex_id = 0;
	}

	// Remove from any atlas these are in.
	texture_atlas_remove_texture(in_texture);
	decal_atlas_remove_texture(in_texture);

	for (uint32_t i = 0; i < t->proxies.size(); i++) {
		Texture *p = texture_owner.get_or_null(t->proxies[i]);
		CONTINUE_IF(!p);
		p->proxy_to = RID();
		p->tex_id = 0;
	}

	texture_owner.free(in_texture);
}

void TextureStorage::texture_2d_initialize(RID in_texture, const Ref<Image> &in_image_arg) {
	RETURN_IF(in_image_arg.is_null());

	Texture texture;
	texture.width = in_image_arg->get_width();
	texture.height = in_image_arg->get_height();
	texture.alloc_width = texture.width;
	texture.alloc_height = texture.height;
	texture.mipmaps = in_image_arg->get_mipmap_count() + 1;
	texture.format = in_image_arg->get_format();
	texture.type = Texture::TYPE_2D;
	texture.target = GL_TEXTURE_2D;
	_get_gl_image_and_format(Ref<Image>(), texture.format, texture.real_format, texture.gl_format_cache, texture.gl_internal_format_cache, texture.gl_type_cache, texture.compressed, false);
	texture.total_data_size = in_image_arg->get_image_data_size(texture.width, texture.height, texture.format, texture.mipmaps);
	texture.active = true;
	glGenTextures(1, &texture.tex_id);
	GLES3::Utilities::get_singleton()->texture_allocated_data(texture.tex_id, texture.total_data_size, "Texture 2D");
	texture_owner.initialize_rid(in_texture, texture);
	texture_set_data(in_texture, in_image_arg);
}

void TextureStorage::texture_external_initialize(RID in_texture, int in_width_arg, int in_height_arg, uint64_t in_external_buffer) {
	Texture texture;
	texture.active = true;
	texture.alloc_width = texture.width = in_width_arg;
	texture.alloc_height = texture.height = in_height_arg;
	texture.real_format = texture.format = Image::FORMAT_RGB8;
	texture.type = Texture::TYPE_2D;

	if (GLES3::Config::get_singleton()->external_texture_supported) {
		texture.target = _GL_TEXTURE_EXTERNAL_OES;
	} else {
		texture.target = GL_TEXTURE_2D;
	}

	glGenTextures(1, &texture.tex_id);
	glBindTexture(texture.target, texture.tex_id);

#ifdef ANDROID_ENABLED
	if (texture.target == _GL_TEXTURE_EXTERNAL_OES) {
		if (in_external_buffer) {
			GLES3::Config::get_singleton()->eglEGLImageTargetTexture2DOES(_GL_TEXTURE_EXTERNAL_OES, reinterpret_cast<void *>(in_external_buffer));
		}
		texture.total_data_size = 0;
	} else
#endif
	{
		// If external textures aren't supported, allocate an empty 1x1 texture.
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, 1, 1, 0, GL_RGB, GL_UNSIGNED_BYTE, nullptr);
		texture.total_data_size = 3;
	}

	glTexParameteri(texture.target, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	glTexParameteri(texture.target, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glTexParameteri(texture.target, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameteri(texture.target, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

	GLES3::Utilities::get_singleton()->texture_allocated_data(texture.tex_id, texture.total_data_size, "Texture External");
	texture_owner.initialize_rid(in_texture, texture);

	glBindTexture(texture.target, 0);
}

void TextureStorage::texture_2d_layered_initialize(RID in_texture, const Vector<Ref<Image>> &in_layers, RenderingSystemEnums::TextureLayeredType in_layered_type) {
	RETURN_IF(in_layers.is_empty());

	RETURN_IF(in_layered_type == RenderingSystemEnums::TEXTURE_LAYERED_CUBEMAP && in_layers.size() != 6);
	RETURN_IF_MSG(in_layered_type == RenderingSystemEnums::TEXTURE_LAYERED_CUBEMAP_ARRAY, "Cubemap Arrays are not supported in the Compatibility renderer.");

	const Ref<Image> &image = in_layers[0];
	{
		int valid_width = 0;
		int valid_height = 0;
		bool valid_mipmaps = false;
		Image::Format valid_format = Image::FORMAT_MAX;

		for (int i = 0; i < in_layers.size(); i++) {
			RETURN_IF(in_layers[i]->is_empty());

			if (i == 0) {
				valid_width = in_layers[i]->get_width();
				valid_height = in_layers[i]->get_height();
				valid_format = in_layers[i]->get_format();
				valid_mipmaps = in_layers[i]->has_mipmaps();
			} else {
				RETURN_IF(in_layers[i]->get_width() != valid_width);
				RETURN_IF(in_layers[i]->get_height() != valid_height);
				RETURN_IF(in_layers[i]->get_format() != valid_format);
				RETURN_IF(in_layers[i]->has_mipmaps() != valid_mipmaps);
			}
		}
	}

	Texture texture;
	texture.width = image->get_width();
	texture.height = image->get_height();
	texture.alloc_width = texture.width;
	texture.alloc_height = texture.height;
	texture.mipmaps = image->get_mipmap_count() + 1;
	texture.format = image->get_format();
	texture.type = Texture::TYPE_LAYERED;
	texture.layered_type = in_layered_type;
	texture.target = in_layered_type == RenderingSystemEnums::TEXTURE_LAYERED_CUBEMAP ? GL_TEXTURE_CUBE_MAP : GL_TEXTURE_2D_ARRAY;
	texture.layers = in_layers.size();
	_get_gl_image_and_format(Ref<Image>(), texture.format, texture.real_format, texture.gl_format_cache, texture.gl_internal_format_cache, texture.gl_type_cache, texture.compressed, false);
	texture.total_data_size = in_layers[0]->get_image_data_size(texture.width, texture.height, texture.format, texture.mipmaps) * texture.layers;
	texture.active = true;
	glGenTextures(1, &texture.tex_id);
	GLES3::Utilities::get_singleton()->texture_allocated_data(texture.tex_id, texture.total_data_size, "Texture Layered");
	texture_owner.initialize_rid(in_texture, texture);
	for (int i = 0; i < in_layers.size(); i++) {
		_texture_set_data(in_texture, in_layers[i], i, i == 0);
	}
}

void TextureStorage::texture_3d_initialize(RID in_texture, Image::Format in_format_arg, int in_width_arg, int in_height_arg, int in_depth, bool in_mipmaps, const Vector<Ref<Image>> &in_data_arg) {
	RETURN_IF(in_data_arg.is_empty());

	Image::Image3DValidateError verr = Image::validate_3d_image(in_format_arg, in_width_arg, in_height_arg, in_depth, in_mipmaps, in_data_arg);
	RETURN_IF_MSG(verr != Image::VALIDATE_3D_OK, Image::get_3d_image_validation_error_text(verr));

	Ref<Image> image = in_data_arg[0];
	int mipmap_count = 0;
	{
		Size2i prev_size;
		for (int i = 0; i < in_data_arg.size(); i++) {
			Size2i img_size(in_data_arg[i]->get_width(), in_data_arg[i]->get_height());
			if (img_size != prev_size) {
				mipmap_count++;
			}
			prev_size = img_size;
		}
	}

	Texture texture;
	texture.width = in_width_arg;
	texture.height = in_height_arg;
	texture.depth = in_depth;
	texture.alloc_width = texture.width;
	texture.alloc_height = texture.height;
	texture.mipmaps = mipmap_count;
	texture.format = image->get_format();
	texture.type = Texture::TYPE_3D;
	texture.target = GL_TEXTURE_3D;
	_get_gl_image_and_format(Ref<Image>(), texture.format, texture.real_format, texture.gl_format_cache, texture.gl_internal_format_cache, texture.gl_type_cache, texture.compressed, false);
	texture.total_data_size = in_data_arg[0]->get_image_data_size(texture.width, texture.height, texture.format, texture.mipmaps) * texture.depth;
	texture.active = true;
	glGenTextures(1, &texture.tex_id);
	GLES3::Utilities::get_singleton()->texture_allocated_data(texture.tex_id, texture.total_data_size, "Texture 3D");
	texture_owner.initialize_rid(in_texture, texture);
	_texture_set_3d_data(in_texture, in_data_arg, true);
}

// Called internally when texture_proxy_create(in_base) is called.
// Note: in_base is the root and in_texture is the proxy.
void TextureStorage::texture_proxy_initialize(RID in_texture, RID in_base) {
	Texture *texture = texture_owner.get_or_null(in_base);
	RETURN_IF_NULL(texture);
	Texture proxy_tex;
	proxy_tex.copy_from(*texture);
	proxy_tex.proxy_to = in_base;
	proxy_tex.is_render_target = false;
	proxy_tex.is_proxy = true;
	proxy_tex.proxies.clear();
	texture->proxies.push_back(in_texture);
	texture_owner.initialize_rid(in_texture, proxy_tex);
}

void TextureStorage::texture_drawable_initialize(RID in_texture, int in_width_arg, int in_height_arg, RenderingSystemEnums::TextureDrawableFormat in_format_arg, const Color &in_color, bool in_with_mipmaps) {
	// Behaves identically to Texture_2D_Initialize by generating a white image based on parameters.

	// GUARDRAIL: Bad Widths/Heights
	RETURN_IF_MSG(in_width_arg <= 0 || in_height_arg <= 0, "Drawable Texture Width or Height cannot be less than 1.");
	RETURN_IF_MSG(in_width_arg >= 16384 || in_height_arg >= 16384, "Drawable Texture Width or Height cannot be greater than 16383.");

	Image::Format format;
	switch (in_format_arg) {
		case RenderingSystemEnums::TEXTURE_DRAWABLE_FORMAT_RGBA8:
			format = Image::FORMAT_RGBA8;
			break;
		case RenderingSystemEnums::TEXTURE_DRAWABLE_FORMAT_RGBA8_SRGB:
			format = Image::FORMAT_RGBA8;
			break;
		case RenderingSystemEnums::TEXTURE_DRAWABLE_FORMAT_RGBAH:
			format = Image::FORMAT_RGBAH;
			break;
		case RenderingSystemEnums::TEXTURE_DRAWABLE_FORMAT_RGBAF:
			format = Image::FORMAT_RGBAF;
			break;
		default:
			format = Image::FORMAT_RGBA8;
	}

	Ref<Image> image = Image::create_empty(in_width_arg, in_height_arg, in_with_mipmaps, format);
	image->fill(in_color);
	Texture texture;
	texture.width = image->get_width();
	texture.height = image->get_height();
	texture.alloc_width = texture.width;
	texture.alloc_height = texture.height;
	texture.mipmaps = image->get_mipmap_count() + 1;
	texture.format = image->get_format();
	texture.drawable_type = in_format_arg;
	texture.type = Texture::TYPE_2D;
	texture.target = GL_TEXTURE_2D;
	_get_gl_image_and_format(Ref<Image>(), texture.format, texture.real_format, texture.gl_format_cache, texture.gl_internal_format_cache, texture.gl_type_cache, texture.compressed, false);
	texture.total_data_size = image->get_image_data_size(texture.width, texture.height, texture.format, texture.mipmaps);
	texture.active = true;
	glGenTextures(1, &texture.tex_id);
	GLES3::Utilities::get_singleton()->texture_allocated_data(texture.tex_id, texture.total_data_size, "Texture 2D");
	texture_owner.initialize_rid(in_texture, texture);
	texture_set_data(in_texture, image);
}

RID TextureStorage::texture_create_from_native_handle(RenderingSystemEnums::TextureType in_type_arg, Image::Format in_format_arg, uint64_t in_native_handle, int in_width_arg, int in_height_arg, int in_depth, int in_layers, RenderingSystemEnums::TextureLayeredType in_layered_type) {
	Texture texture;
	texture.active = true;
	texture.is_from_native_handle = true;

	switch (in_type_arg) {
		case RenderingSystemEnums::TEXTURE_TYPE_2D: {
			texture.type = Texture::TYPE_2D;
			texture.target = GL_TEXTURE_2D;
		} break;
		case RenderingSystemEnums::TEXTURE_TYPE_3D: {
			texture.type = Texture::TYPE_3D;
			texture.target = GL_TEXTURE_3D;
		} break;
		case RenderingSystemEnums::TEXTURE_TYPE_LAYERED: {
			texture.type = Texture::TYPE_LAYERED;
			texture.target = GL_TEXTURE_2D_ARRAY;
		} break;
	}

	texture.real_format = texture.format = in_format_arg;
	texture.tex_id = in_native_handle;
	texture.alloc_width = texture.width = in_width_arg;
	texture.alloc_height = texture.height = in_height_arg;
	texture.depth = in_depth;
	texture.layers = in_layers;
	texture.layered_type = in_layered_type;

	return texture_owner.make_rid(texture);
}

void TextureStorage::texture_2d_update(RID in_texture, const Ref<Image> &in_image_arg, int in_layer) {
	texture_set_data(in_texture, in_image_arg, in_layer);

	Texture *tex = texture_owner.get_or_null(in_texture);
	RETURN_IF_NULL(tex);
	GLES3::Utilities::get_singleton()->texture_resize_data(tex->tex_id, tex->total_data_size);

#ifdef TOOLS_ENABLED
	tex->image_cache_2d.unref();
#endif
}

void TextureStorage::texture_3d_update(RID in_texture, const Vector<Ref<Image>> &in_data_arg) {
	Texture *tex = texture_owner.get_or_null(in_texture);
	RETURN_IF_NULL(tex);
	RETURN_IF(tex->type != Texture::TYPE_3D);

	Image::Image3DValidateError verr = Image::validate_3d_image(tex->format, tex->width, tex->height, tex->depth, tex->mipmaps > 1, in_data_arg);
	RETURN_IF_MSG(verr != Image::VALIDATE_3D_OK, Image::get_3d_image_validation_error_text(verr));

	_texture_set_3d_data(in_texture, in_data_arg, false);

	GLES3::Utilities::get_singleton()->texture_resize_data(tex->tex_id, tex->total_data_size);
}

void TextureStorage::texture_external_update(RID in_texture, int in_width_arg, int in_height_arg, uint64_t in_external_buffer) {
	Texture *tex = texture_owner.get_or_null(in_texture);
	RETURN_IF_NULL(tex);

	tex->alloc_width = tex->width = in_width_arg;
	tex->alloc_height = tex->height = in_height_arg;

#ifdef ANDROID_ENABLED
	if (tex->target == _GL_TEXTURE_EXTERNAL_OES && in_external_buffer) {
		glBindTexture(_GL_TEXTURE_EXTERNAL_OES, tex->tex_id);
		GLES3::Config::get_singleton()->eglEGLImageTargetTexture2DOES(_GL_TEXTURE_EXTERNAL_OES, reinterpret_cast<void *>(in_external_buffer));
		glBindTexture(_GL_TEXTURE_EXTERNAL_OES, 0);
	}
#endif
}

void TextureStorage::texture_proxy_update(RID in_texture, RID in_proxy_to) {
	Texture *tex = texture_owner.get_or_null(in_texture);
	RETURN_IF_NULL(tex);
	RETURN_IF(!tex->is_proxy);
	Texture *proxy_to = texture_owner.get_or_null(in_proxy_to);
	RETURN_IF_NULL(proxy_to);
	RETURN_IF(proxy_to->is_proxy);

	if (tex->proxy_to.is_valid()) {
		Texture *prev_tex = texture_owner.get_or_null(tex->proxy_to);
		RETURN_IF_NULL(prev_tex);
		prev_tex->proxies.erase(in_texture);
	}

	*tex = *proxy_to;

	tex->proxy_to = in_proxy_to;
	tex->is_render_target = false;
	tex->is_proxy = true;
	tex->proxies.clear();
	tex->canvas_texture = nullptr;
	tex->tex_id = 0;
	proxy_to->proxies.push_back(in_texture);
}

void TextureStorage::texture_remap_proxies(RID in_from_texture, RID in_to_texture) {
	Texture *from_tex = texture_owner.get_or_null(in_from_texture);
	RETURN_IF_NULL(from_tex);
	RETURN_IF(from_tex->is_proxy);
	Texture *to_tex = texture_owner.get_or_null(in_to_texture);
	RETURN_IF_NULL(to_tex);
	RETURN_IF(to_tex->is_proxy);

	if (from_tex == to_tex) {
		return;
	}

	// Make a local copy, we're about to change the content of the original.
	thread_local LocalVector<RID> proxies(from_tex->proxies);

	// Now change them to our new texture.
	for (RID &proxy : proxies) {
		texture_proxy_update(proxy, in_to_texture);
	}
}

// Output textures in in_textures must ALL BE THE SAME SIZE
void TextureStorage::texture_drawable_blit_rect(const TypedArray<RID> &in_textures, const Rect2i &in_rect_arg, RID in_material, const Color &in_modulate, const TypedArray<RID> &in_source_textures, int in_to_mipmap) {
	RETURN_IF_MSG(!tex_blit_shader.initialized, "Texture Blit shader & materials not yet initialized.");
	RETURN_IF_MSG(in_textures.size() == 0 || in_source_textures.size() == 0, "Blit Rect texture output and source arrays must contain at least 1 texture.");
	GLES3::MaterialStorage *material_storage = GLES3::MaterialStorage::get_singleton();

	TexBlitMaterialData *m = static_cast<TexBlitMaterialData *>(material_storage->material_get_data(in_material, RenderingSystemEnums::SHADER_TEXTURE_BLIT));
	if (!m) {
		m = static_cast<TexBlitMaterialData *>(material_storage->material_get_data(tex_blit_shader.default_material, RenderingSystemEnums::SHADER_TEXTURE_BLIT));
	}
	// GUARDRAIL: in_material MUST BE ShaderType TextureBlit
	RETURN_IF_NULL(m);

	TexBlitShaderGLES3::ShaderVariant variant = TexBlitShaderGLES3::MODE_DEFAULT;
	RID version = tex_blit_shader.default_shader_version;
	if (m->shader_data->version.is_valid() && m->shader_data->valid) {
		// Must be called to force user ShaderMaterials to actually populate uniform buffer before binding
		// NOTE: Not an ideal work around, maybe in the future this can only update this MaterialData and remove it from the queue, instead of processing all queued updates
		material_storage->_update_queued_materials();
		// Bind material uniform buffer and textures.
		m->bind_uniforms();
		version = m->shader_data->version;
	}

	glActiveTexture(GL_TEXTURE0 + GLES3::Config::get_singleton()->max_texture_image_units - 4);
	glBindTexture(GL_TEXTURE_2D, GLES3::MaterialStorage::get_singleton()->global_shader_parameters_get_texture());

	glBindFramebuffer(GL_FRAMEBUFFER, tex_blit_fbo);
	TightLocalVector<GLenum> draw_buffers;

	Texture *tar_textures[4];
	uint32_t convert_to_srgb_mask = 0;
	Texture *src_textures[4];

	int i = 0;
	uint32_t specialization = 0;
	const int outputFlagArray[4] = { 0, TexBlitShaderGLES3::USE_OUTPUT1, TexBlitShaderGLES3::USE_OUTPUT2, TexBlitShaderGLES3::USE_OUTPUT3 };
	const int srgbMaskArray[4] = { 1, 2, 4, 8 };
	while (i < 4) {
		// Attach Targets to Framebuffer
		if (i < in_textures.size()) {
			tar_textures[i] = get_texture(in_textures[i]);
			RETURN_IF_NULL_MSG(tar_textures[i], "Drawable Texture target cannot be null.");
			if (i > 0) {
				RETURN_IF_MSG(texture_get_size(in_textures[i - 1]) != texture_get_size(in_textures[i]), "All Blit_Rect output textures must be same size.");
			}
			specialization |= outputFlagArray[i];
			draw_buffers.push_back(GL_COLOR_ATTACHMENT0 + i);
			RETURN_IF_MSG(in_to_mipmap >= tar_textures[i]->mipmaps, vformat("Drawable Texture Target does not have mipmap level %d.", in_to_mipmap));
			glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0 + i, GL_TEXTURE_2D, tar_textures[i]->tex_id, in_to_mipmap);
			convert_to_srgb_mask += tar_textures[i]->drawable_type == RenderingSystemEnums::TEXTURE_DRAWABLE_FORMAT_RGBA8_SRGB ? srgbMaskArray[i] : 0;
		}

		// Bind Sources to buffer. Use placeholder Black Texture if source is bad.
		if (i < in_source_textures.size()) {
			src_textures[i] = get_texture(in_source_textures[i]);
			if (!src_textures[i]) {
				src_textures[i] = get_texture(default_gl_textures[DEFAULT_GL_TEXTURE_WHITE]);
			}
		} else {
			src_textures[i] = get_texture(default_gl_textures[DEFAULT_GL_TEXTURE_WHITE]);
		}
		int shift = i == 0 ? 0 : GLES3::Config::get_singleton()->max_texture_image_units - i;
		glActiveTexture(GL_TEXTURE0 + shift);
		glBindTexture(GL_TEXTURE_2D, src_textures[i]->tex_id);

		i += 1;
	}

	bool success = material_storage->shaders.tex_blit_shader.version_bind_shader(version, variant, specialization);
	if (!success) {
		return;
	}

	// Calculates the Rects Offset & Size in UV space for Shader to scale Vertex Quad correctly
	Vector3 size = texture_get_size(in_textures[0]);
	Vector2 offset = Vector2(in_rect_arg.position.x / size.x, in_rect_arg.position.y / size.y);
	Vector2 rect_size = Vector2(in_rect_arg.size.x / size.x, in_rect_arg.size.y / size.y);
	Vector2i vp_size = Vector2i(tar_textures[0]->alloc_width, tar_textures[0]->alloc_height);
	if (in_to_mipmap != 0) {
		vp_size.x >>= in_to_mipmap;
		vp_size.y >>= in_to_mipmap;
	}

	glViewport(0, 0, vp_size.x, vp_size.y);

	material_storage->shaders.tex_blit_shader.version_set_uniform(TexBlitShaderGLES3::CONVERT_TO_SRGB, convert_to_srgb_mask, version, variant, specialization);
	material_storage->shaders.tex_blit_shader.version_set_uniform(TexBlitShaderGLES3::SIZE, rect_size, version, variant, specialization);
	material_storage->shaders.tex_blit_shader.version_set_uniform(TexBlitShaderGLES3::OFFSET, offset, version, variant, specialization);
	material_storage->shaders.tex_blit_shader.version_set_uniform(TexBlitShaderGLES3::MODULATE, in_modulate, version, variant, specialization);
	material_storage->shaders.tex_blit_shader.version_set_uniform(TexBlitShaderGLES3::TIME, RasterizerGLES3::get_singleton()->get_total_time(), version, variant, specialization);

	// Set Blend_Mode correctly
	GLES3::TexBlitShaderData::BlendMode blend_mode = m->shader_data->blend_mode;
	glEnable(GL_BLEND);
	switch (blend_mode) {
		case GLES3::TexBlitShaderData::BLEND_MODE_ADD:
			glBlendEquation(GL_FUNC_ADD);
			glBlendFuncSeparate(GL_ONE, GL_ONE, GL_ONE, GL_ONE);
			break;

		case GLES3::TexBlitShaderData::BLEND_MODE_SUB:
			glBlendEquation(GL_FUNC_REVERSE_SUBTRACT);
			glBlendFuncSeparate(GL_ONE, GL_ONE, GL_ONE, GL_ONE);
			break;

		case GLES3::TexBlitShaderData::BLEND_MODE_MIX:
			glBlendEquation(GL_FUNC_ADD);
			glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
			break;

		case GLES3::TexBlitShaderData::BLEND_MODE_MUL:
			glBlendEquation(GL_FUNC_ADD);
			glBlendFuncSeparate(GL_DST_COLOR, GL_ZERO, GL_DST_ALPHA, GL_ZERO);
			break;

		case GLES3::TexBlitShaderData::BLEND_MODE_DISABLED:
			glDisable(GL_BLEND);
			break;

		case GLES3::TexBlitShaderData::BLEND_MODE_PREMULTIPLIED_ALPHA:
			glBlendEquation(GL_FUNC_ADD);
			glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
			break;
	}

	glDrawBuffers(draw_buffers.size(), draw_buffers.ptr());

	// DRAW!!
	glBindVertexArray(tex_blit_quad_array);
	glDrawArrays(GL_TRIANGLES, 0, 6);
	glBindVertexArray(0);

	i = 0;
	while (i < in_textures.size()) {
		texture_atlas_mark_draw_on_texture(in_textures[i]);
		i += 1;
	}
	// Reset to system FBO
	glBindFramebuffer(GL_FRAMEBUFFER, GLES3::TextureStorage::system_fbo);
}

void TextureStorage::texture_2d_placeholder_initialize(RID in_texture) {
	texture_2d_initialize(in_texture, texture_2d_placeholder);
}

void TextureStorage::texture_2d_layered_placeholder_initialize(RID in_texture, RenderingSystemEnums::TextureLayeredType in_layered_type) {
	if (in_layered_type == RenderingSystemEnums::TEXTURE_LAYERED_2D_ARRAY) {
		texture_2d_layered_initialize(in_texture, texture_2d_array_placeholder, in_layered_type);
	} else {
		texture_2d_layered_initialize(in_texture, cubemap_placeholder, in_layered_type);
	}
}

void TextureStorage::texture_3d_placeholder_initialize(RID in_texture) {
	texture_3d_initialize(in_texture, Image::FORMAT_RGBA8, 4, 4, 4, false, texture_3d_placeholder);
}

Ref<Image> TextureStorage::texture_2d_get(RID in_texture) const {
	Texture *texture = texture_owner.get_or_null(in_texture);
	RETURN_VALUE_IF_NULL(texture, Ref<Image>());

#ifdef TOOLS_ENABLED
	if (texture->image_cache_2d.is_valid() && !texture->is_render_target) {
		return texture->image_cache_2d;
	}
#endif

	Ref<Image> image;
#ifdef GL_API_ENABLED
	if (RasterizerUtilGLES3::is_gles_over_gl()) {
		// OpenGL 3.3 supports glGetTexImage which is faster and simpler than glReadPixels.
		// It also allows for reading compressed textures, mipmaps, and more formats.
		Vector<uint8_t> data;

		int64_t data_size = Image::get_image_data_size(texture->alloc_width, texture->alloc_height, texture->real_format, texture->mipmaps > 1);

		data.resize(data_size * 2); // Add some memory at the end, just in case for buggy drivers.
		uint8_t *w = data.ptrw();

		glActiveTexture(GL_TEXTURE0);

		glBindTexture(texture->target, texture->tex_id);

		glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);

		for (int i = 0; i < texture->mipmaps; i++) {
			int64_t ofs = Image::get_image_mipmap_offset(texture->alloc_width, texture->alloc_height, texture->real_format, i);

			if (texture->compressed) {
				glPixelStorei(GL_PACK_ALIGNMENT, 4);
				glGetCompressedTexImage(texture->target, i, &w[ofs]);
			} else {
				glPixelStorei(GL_PACK_ALIGNMENT, 1);
				glGetTexImage(texture->target, i, texture->gl_format_cache, texture->gl_type_cache, &w[ofs]);
			}
		}

		data.resize(data_size);

		RETURN_VALUE_IF(data.is_empty(), Ref<Image>());
		image = Image::create_from_data(texture->alloc_width, texture->alloc_height, texture->mipmaps > 1, texture->real_format, data);
		if (image->is_empty()) {
			const String &path_str = texture->path.is_empty() ? "with no path" : vformat("with path '%s'", texture->path);
			RETURN_VALUE_AFTER_ERROR_MSG(Ref<Image>(), vformat("Texture %s has no data.", path_str));
		}

		if (texture->format != texture->real_format && !Image::is_format_compressed(texture->real_format)) {
			image->convert(texture->format);
		}
	}
#endif // GL_API_ENABLED
#ifdef GLES_API_ENABLED
	if (!RasterizerUtilGLES3::is_gles_over_gl()) {
		Vector<uint8_t> data;

		// On web and mobile we always read an RGBA8 image with no mipmaps.
		int64_t data_size = Image::get_image_data_size(texture->alloc_width, texture->alloc_height, Image::FORMAT_RGBA8, false);

		data.resize(data_size * 2); // Add some memory at the end, just in case for buggy drivers.
		uint8_t *w = data.ptrw();

		GLuint temp_framebuffer;
		glGenFramebuffers(1, &temp_framebuffer);

		GLuint temp_color_texture;
		glGenTextures(1, &temp_color_texture);

		glBindFramebuffer(GL_FRAMEBUFFER, temp_framebuffer);

		glBindTexture(GL_TEXTURE_2D, temp_color_texture);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, texture->alloc_width, texture->alloc_height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);

		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, temp_color_texture, 0);

		glDepthMask(GL_FALSE);
		glDisable(GL_DEPTH_TEST);
		glDisable(GL_CULL_FACE);
		glDisable(GL_BLEND);
		glDepthFunc(GL_GEQUAL);
		glColorMask(1, 1, 1, 1);
		glActiveTexture(GL_TEXTURE0);
		glBindTexture(GL_TEXTURE_2D, texture->tex_id);

		glViewport(0, 0, texture->alloc_width, texture->alloc_height);
		glClearColor(0.0, 0.0, 0.0, 0.0);
		glClear(GL_COLOR_BUFFER_BIT);

		CopyEffects::get_singleton()->copy_to_rect(Rect2i(0, 0, 1.0, 1.0));

		glReadPixels(0, 0, texture->alloc_width, texture->alloc_height, GL_RGBA, GL_UNSIGNED_BYTE, &w[0]);

		glBindFramebuffer(GL_FRAMEBUFFER, GLES3::TextureStorage::system_fbo);
		glDeleteTextures(1, &temp_color_texture);
		glDeleteFramebuffers(1, &temp_framebuffer);

		data.resize(data_size);

		RETURN_VALUE_IF(data.is_empty(), Ref<Image>());
		image = Image::create_from_data(texture->alloc_width, texture->alloc_height, false, Image::FORMAT_RGBA8, data);
		if (image->is_empty()) {
			const String &path_str = texture->path.is_empty() ? "with no path" : vformat("with path '%s'", texture->path);
			RETURN_VALUE_AFTER_ERROR_MSG(Ref<Image>(), vformat("Texture %s has no data.", path_str));
		}

		if (texture->format != Image::FORMAT_RGBA8 && !Image::is_format_compressed(texture->format)) {
			image->convert(texture->format);
		}

		if (texture->mipmaps > 1) {
			image->generate_mipmaps();
		}
	}
#endif // GLES_API_ENABLED

#ifdef TOOLS_ENABLED
	if (Engine::get_singleton()->is_editor_hint() && !texture->is_render_target) {
		texture->image_cache_2d = image;
	}
#endif

	return image;
}

Ref<Image> TextureStorage::texture_2d_layer_get(RID in_texture, int in_layer) const {
	Texture *texture = texture_owner.get_or_null(in_texture);
	RETURN_VALUE_IF_NULL(texture, Ref<Image>());

	Vector<uint8_t> data;

	int64_t data_size = Image::get_image_data_size(texture->alloc_width, texture->alloc_height, Image::FORMAT_RGBA8, false);

	data.resize(data_size * 2); //add some memory at the end, just in case for buggy drivers
	uint8_t *w = data.ptrw();

	GLuint temp_framebuffer;
	glGenFramebuffers(1, &temp_framebuffer);

	GLuint temp_color_texture;
	glGenTextures(1, &temp_color_texture);

	glBindFramebuffer(GL_FRAMEBUFFER, temp_framebuffer);

	glBindTexture(GL_TEXTURE_2D, temp_color_texture);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, texture->alloc_width, texture->alloc_height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);

	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, temp_color_texture, 0);

	glDepthMask(GL_FALSE);
	glDisable(GL_DEPTH_TEST);
	glDisable(GL_CULL_FACE);
	glDisable(GL_BLEND);
	glDepthFunc(GL_LEQUAL);
	glColorMask(1, 1, 1, 1);
	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D_ARRAY, texture->tex_id);

	glViewport(0, 0, texture->alloc_width, texture->alloc_height);
	glClearColor(0.0, 0.0, 0.0, 0.0);
	glClear(GL_COLOR_BUFFER_BIT);

	CopyEffects::get_singleton()->copy_to_rect_3d(Rect2i(0, 0, 1, 1), in_layer, Texture::TYPE_LAYERED);

	glReadPixels(0, 0, texture->alloc_width, texture->alloc_height, GL_RGBA, GL_UNSIGNED_BYTE, &w[0]);

	glBindFramebuffer(GL_FRAMEBUFFER, GLES3::TextureStorage::system_fbo);
	glDeleteTextures(1, &temp_color_texture);
	glDeleteFramebuffers(1, &temp_framebuffer);

	data.resize(data_size);

	RETURN_VALUE_IF(data.is_empty(), Ref<Image>());
	Ref<Image> image = Image::create_from_data(texture->width, texture->height, false, Image::FORMAT_RGBA8, data);
	if (image->is_empty()) {
		const String &path_str = texture->path.is_empty() ? "with no path" : vformat("with path '%s'", texture->path);
		RETURN_VALUE_AFTER_ERROR_MSG(Ref<Image>(), vformat("Texture %s has no data.", path_str));
	}

	if (texture->format != Image::FORMAT_RGBA8 && !Image::is_format_compressed(texture->format)) {
		image->convert(texture->format);
	}

	if (texture->mipmaps > 1) {
		image->generate_mipmaps();
	}

	return image;
}

Vector<Ref<Image>> TextureStorage::_texture_3d_read_framebuffer(GLES3::Texture *in_texture) const {
	RETURN_VALUE_IF_NULL(in_texture, Vector<Ref<Image>>());

	Vector<Ref<Image>> ret;
	Vector<uint8_t> data;

	int width = in_texture->width;
	int height = in_texture->height;
	int depth = in_texture->depth;

	for (int mipmap_level = 0; mipmap_level < in_texture->mipmaps; mipmap_level++) {
		int64_t data_size = Image::get_image_data_size(width, height, Image::FORMAT_RGBA8, false);
		glViewport(0, 0, width, height);
		glClearColor(0.0, 0.0, 0.0, 0.0);
		glClear(GL_COLOR_BUFFER_BIT);

		for (int layer = 0; layer < depth; layer++) {
			data.resize(data_size * 2); //add some memory at the end, just in case for buggy drivers
			uint8_t *w = data.ptrw();

			float layer_f = layer / float(depth);
			CopyEffects::get_singleton()->copy_to_rect_3d(Rect2i(0, 0, 1, 1), layer_f, Texture::TYPE_3D, mipmap_level);
			glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, &w[0]);

			data.resize(data_size);
			RETURN_VALUE_IF(data.is_empty(), Vector<Ref<Image>>());

			Ref<Image> img = Image::create_from_data(width, height, false, Image::FORMAT_RGBA8, data);
			RETURN_VALUE_IF(img->is_empty(), Vector<Ref<Image>>());

			if (in_texture->format != Image::FORMAT_RGBA8 && !Image::is_format_compressed(in_texture->format)) {
				img->convert(in_texture->format);
			}

			ret.push_back(img);
		}

		width = MAX(1, width >> 1);
		height = MAX(1, height >> 1);
		depth = MAX(1, depth >> 1);
	}

	return ret;
}

Vector<Ref<Image>> TextureStorage::texture_3d_get(RID in_texture) const {
	Texture *texture = texture_owner.get_or_null(in_texture);
	RETURN_VALUE_IF_NULL(texture, Vector<Ref<Image>>());
	RETURN_VALUE_IF(texture->type != Texture::TYPE_3D, Vector<Ref<Image>>());

#ifdef TOOLS_ENABLED
	if (!texture->image_cache_3d.is_empty() && !texture->is_render_target) {
		return texture->image_cache_3d;
	}
#endif

	GLuint temp_framebuffer;
	glGenFramebuffers(1, &temp_framebuffer);

	GLuint temp_color_texture;
	glGenTextures(1, &temp_color_texture);

	glBindFramebuffer(GL_FRAMEBUFFER, temp_framebuffer);

	glBindTexture(GL_TEXTURE_2D, temp_color_texture);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, texture->alloc_width, texture->alloc_height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);

	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, temp_color_texture, 0);

	glDepthMask(GL_FALSE);
	glDisable(GL_DEPTH_TEST);
	glDisable(GL_CULL_FACE);
	glDisable(GL_BLEND);
	glDepthFunc(GL_LEQUAL);
	glColorMask(1, 1, 1, 1);
	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_3D, texture->tex_id);

	Vector<Ref<Image>> ret = _texture_3d_read_framebuffer(texture);

	glBindFramebuffer(GL_FRAMEBUFFER, GLES3::TextureStorage::system_fbo);
	glDeleteTextures(1, &temp_color_texture);
	glDeleteFramebuffers(1, &temp_framebuffer);

#ifdef TOOLS_ENABLED
	if (Engine::get_singleton()->is_editor_hint() && !texture->is_render_target) {
		texture->image_cache_3d = ret;
	}
#endif

	return ret;
}

void TextureStorage::texture_drawable_generate_mipmaps(RID in_texture) {
	Texture *texture = get_texture(in_texture);
	Vector3i size = texture_get_size(in_texture);
	CopyEffects::get_singleton()->bilinear_blur(texture->tex_id, texture->mipmaps, Rect2i(0, 0, size.x, size.y));
}

RID TextureStorage::texture_drawable_get_default_material() const {
	// This should never be called before DrawableTexture stuff is initialized.
	return tex_blit_shader.default_material;
}

void TextureStorage::texture_replace(RID in_texture, RID in_by_texture) {
	Texture *tex_to = texture_owner.get_or_null(in_texture);
	RETURN_IF_NULL(tex_to);
	RETURN_IF(tex_to->is_proxy); //can't replace proxy
	Texture *tex_from = texture_owner.get_or_null(in_by_texture);
	RETURN_IF_NULL(tex_from);
	RETURN_IF(tex_from->is_proxy); //can't replace proxy

	if (tex_to == tex_from) {
		return;
	}

	if (tex_to->canvas_texture) {
		heap_delete(tex_to->canvas_texture);
		tex_to->canvas_texture = nullptr;
	}

	if (tex_to->tex_id) {
		GLES3::Utilities::get_singleton()->texture_free_data(tex_to->tex_id);
		tex_to->tex_id = 0;
	}

	Vector<RID> proxies_to_update = Vector<RID>(tex_to->proxies);
	Vector<RID> proxies_to_redirect = Vector<RID>(tex_from->proxies);

	*tex_to = *tex_from;

	tex_to->proxies = proxies_to_update; //restore proxies, so they can be updated

	if (tex_to->canvas_texture) {
		tex_to->canvas_texture->diffuse = in_texture; //update
	}

	for (int i = 0; i < proxies_to_update.size(); i++) {
		texture_proxy_update(proxies_to_update[i], in_texture);
	}
	for (int i = 0; i < proxies_to_redirect.size(); i++) {
		texture_proxy_update(proxies_to_redirect[i], in_texture);
	}
	//delete last, so proxies can be updated
	texture_owner.free(in_by_texture);

	// Mark any atlas that has this texture in it as dirty.
	texture_atlas_mark_dirty_on_texture(in_texture);
	decal_atlas_mark_dirty_on_texture(in_texture);
}

void TextureStorage::texture_set_size_override(RID in_texture, int in_width_arg, int in_height_arg) {
	Texture *texture = texture_owner.get_or_null(in_texture);

	RETURN_IF_NULL(texture);
	RETURN_IF(texture->is_render_target);

	RETURN_IF(in_width_arg <= 0 || in_width_arg > 16384);
	RETURN_IF(in_height_arg <= 0 || in_height_arg > 16384);
	//real texture size is in alloc width and height
	texture->width = in_width_arg;
	texture->height = in_height_arg;
}

void TextureStorage::texture_set_path(RID in_texture, const String &in_path) {
	Texture *texture = texture_owner.get_or_null(in_texture);
	RETURN_IF_NULL(texture);

	texture->path = in_path;
}

String TextureStorage::texture_get_path(RID in_texture) const {
	Texture *texture = texture_owner.get_or_null(in_texture);
	RETURN_VALUE_IF_NULL(texture, "");

	return texture->path;
}

void TextureStorage::texture_set_detect_3d_callback(RID in_texture, RenderingSystemTypes::TextureDetectCallback in_callback, void *in_userdata) {
	Texture *texture = texture_owner.get_or_null(in_texture);
	RETURN_IF_NULL(texture);

	texture->detect_3d_callback = in_callback;
	texture->detect_3d_callback_ud = in_userdata;
}

void TextureStorage::texture_set_detect_srgb_callback(RID in_texture, RenderingSystemTypes::TextureDetectCallback in_callback, void *in_userdata) {
}

void TextureStorage::texture_set_detect_normal_callback(RID in_texture, RenderingSystemTypes::TextureDetectCallback in_callback, void *in_userdata) {
	Texture *texture = texture_owner.get_or_null(in_texture);
	RETURN_IF_NULL(texture);

	texture->detect_normal_callback = in_callback;
	texture->detect_normal_callback_ud = in_userdata;
}

void TextureStorage::texture_set_detect_roughness_callback(RID in_texture, RenderingSystemTypes::TextureDetectRoughnessCallback in_callback, void *in_userdata) {
	Texture *texture = texture_owner.get_or_null(in_texture);
	RETURN_IF_NULL(texture);

	texture->detect_roughness_callback = in_callback;
	texture->detect_roughness_callback_ud = in_userdata;
}

void TextureStorage::texture_debug_usage(List<RenderingSystemTypes::TextureInfo> *out_info_arg) {
	for (const RID &rid : texture_owner.get_owned_list()) {
		Texture *t = texture_owner.get_or_null(rid);
		if (!t) {
			continue;
		}
		RenderingSystemTypes::TextureInfo tinfo;
		tinfo.path = t->path;
		tinfo.format = t->format;
		tinfo.width = t->alloc_width;
		tinfo.height = t->alloc_height;
		tinfo.bytes = t->total_data_size;
		tinfo.type = static_cast<RenderingSystemEnums::TextureType>(t->type);

		switch (t->type) {
			case Texture::TYPE_3D:
				tinfo.depth = t->depth;
				break;

			case Texture::TYPE_LAYERED:
				tinfo.depth = t->layers;
				break;

			default:
				tinfo.depth = 0;
				break;
		}

		out_info_arg->push_back(tinfo);
	}
}

void TextureStorage::texture_set_force_redraw_if_visible(RID in_texture, bool in_enable) {
	Texture *texture = texture_owner.get_or_null(in_texture);
	RETURN_IF_NULL(texture);

	texture->redraw_if_visible = in_enable;
}

Size2 TextureStorage::texture_size_with_proxy(RID in_texture) {
	const Texture *texture = texture_owner.get_or_null(in_texture);
	RETURN_VALUE_IF_NULL(texture, Size2());
	if (texture->is_proxy) {
		const Texture *proxy = texture_owner.get_or_null(texture->proxy_to);
		return Size2(proxy->width, proxy->height);
	} else {
		return Size2(texture->width, texture->height);
	}
}

void TextureStorage::texture_rd_initialize(RID in_texture, const RID &in_rd_texture, const RenderingSystemEnums::TextureLayeredType in_layer_type) {
}

RID TextureStorage::texture_get_rd_texture(RID in_texture, bool in_srgb) const {
	return RID();
}

uint64_t TextureStorage::texture_get_native_handle(RID in_texture, bool in_srgb) const {
	const Texture *texture = texture_owner.get_or_null(in_texture);
	RETURN_VALUE_IF_NULL(texture, 0);

	return texture->tex_id;
}

void TextureStorage::texture_set_data(RID in_texture, const Ref<Image> &in_image_arg, int in_layer) {
	_texture_set_data(in_texture, in_image_arg, in_layer, false);
}

void TextureStorage::_texture_set_data(RID in_texture, const Ref<Image> &in_image_arg, int in_layer, bool in_initialize) {
	Texture *texture = texture_owner.get_or_null(in_texture);

	RETURN_IF_NULL(texture);
	if (texture->target == GL_TEXTURE_3D) {
		// Target is set to a 3D texture or array texture, exit early to avoid spamming errors
		return;
	}
	RETURN_IF(!texture->active);
	RETURN_IF(texture->is_render_target);
	RETURN_IF(in_image_arg.is_null());
	RETURN_IF(texture->format != in_image_arg->get_format());

	RETURN_IF(!in_image_arg->get_width());
	RETURN_IF(!in_image_arg->get_height());

	GLenum type;
	GLenum format;
	GLenum internal_format;
	bool compressed = false;

	bool needs_decompress = texture->resize_to_po2;

	// Support for RGTC-compressed Texture Arrays isn't mandated by GLES3/WebGL.
	if (!RasterizerUtilGLES3::is_gles_over_gl() && texture->target == GL_TEXTURE_2D_ARRAY) {
		if (in_image_arg->get_format() == Image::FORMAT_RGTC_R || in_image_arg->get_format() == Image::FORMAT_RGTC_RG) {
			needs_decompress = true;
		}
	}

	Image::Format real_format;
	Ref<Image> img = _get_gl_image_and_format(in_image_arg, in_image_arg->get_format(), real_format, format, internal_format, type, compressed, needs_decompress);
	RETURN_IF(img.is_null());
	if (texture->resize_to_po2) {
		if (in_image_arg->is_compressed()) {
			PRINT_ERROR("Texture '" + texture->path + "' is required to be a power of 2 because it uses either mipmaps or repeat, so it was decompressed. This will hurt performance and memory usage.");
		}

		if (img == in_image_arg) {
			img = img->duplicate();
		}
		img->resize_to_po2(false);
	}

	GLenum blit_target = (texture->target == GL_TEXTURE_CUBE_MAP) ? _cube_side_enum[in_layer] : texture->target;

	Vector<uint8_t> read = img->get_data();

	glActiveTexture(GL_TEXTURE0);
	glBindTexture(texture->target, texture->tex_id);
	_texture_set_swizzle(texture, real_format);

	int mipmaps = img->has_mipmaps() ? img->get_mipmap_count() + 1 : 1;

	// Set filtering and repeat state to default.
	if (mipmaps > 1) {
		texture->gl_set_filter(RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_NEAREST_WITH_MIPMAPS);
	} else {
		texture->gl_set_filter(RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_NEAREST);
	}

	texture->gl_set_repeat(RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_ENABLED);

	int w = img->get_width();
	int h = img->get_height();

	int tsize = 0;

	for (int i = 0; i < mipmaps; i++) {
		int64_t size, ofs;
		img->get_mipmap_offset_and_size(i, ofs, size);
		if (compressed) {
			glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
			if (texture->target == GL_TEXTURE_2D_ARRAY) {
				if (in_initialize) {
					glCompressedTexImage3D(GL_TEXTURE_2D_ARRAY, i, internal_format, w, h, texture->layers, 0, size * texture->layers, nullptr);
				}
				glCompressedTexSubImage3D(GL_TEXTURE_2D_ARRAY, i, 0, 0, in_layer, w, h, 1, internal_format, size, &read[ofs]);
			} else {
				glCompressedTexImage2D(blit_target, i, internal_format, w, h, 0, size, &read[ofs]);
			}
		} else {
			glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
			if (texture->target == GL_TEXTURE_2D_ARRAY) {
				if (in_initialize) {
					glTexImage3D(GL_TEXTURE_2D_ARRAY, i, internal_format, w, h, texture->layers, 0, format, type, nullptr);
				}
				glTexSubImage3D(GL_TEXTURE_2D_ARRAY, i, 0, 0, in_layer, w, h, 1, format, type, &read[ofs]);
			} else {
				glTexImage2D(blit_target, i, internal_format, w, h, 0, format, type, &read[ofs]);
			}
		}

		tsize += size;

		w = MAX(1, w >> 1);
		h = MAX(1, h >> 1);
	}

	if (texture->target == GL_TEXTURE_CUBE_MAP || texture->target == GL_TEXTURE_2D_ARRAY) {
		texture->total_data_size = tsize * texture->layers;
	} else {
		texture->total_data_size = tsize;
	}

	texture->stored_cube_sides |= (1 << in_layer);

	texture->mipmaps = mipmaps;
}

void TextureStorage::_texture_set_3d_data(RID in_texture, const Vector<Ref<Image>> &in_data_arg, bool in_initialize) {
	Texture *texture = texture_owner.get_or_null(in_texture);

	RETURN_IF_NULL(texture);
	RETURN_IF(!texture->active);
	RETURN_IF(texture->is_render_target);
	RETURN_IF(texture->target != GL_TEXTURE_3D);
	RETURN_IF(in_data_arg.is_empty());

	GLenum type;
	GLenum format;
	GLenum internal_format;
	bool compressed = false;

	Image::Format real_format;
	Ref<Image> img = _get_gl_image_and_format(in_data_arg[0], in_data_arg[0]->get_format(), real_format, format, internal_format, type, compressed, texture->resize_to_po2);
	RETURN_IF(img.is_null());

	RETURN_IF_MSG(compressed, "Compressed 3D textures are not supported in the Compatibility renderer.");

	glActiveTexture(GL_TEXTURE0);
	glBindTexture(texture->target, texture->tex_id);
	_texture_set_swizzle(texture, texture->real_format);

	// Set filtering and repeat state to default.
	if (texture->mipmaps > 1) {
		texture->gl_set_filter(RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_NEAREST_WITH_MIPMAPS);
	} else {
		texture->gl_set_filter(RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_NEAREST);
	}

	texture->gl_set_repeat(RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_ENABLED);

	Vector<Ref<Image>> images;
	images.resize(in_data_arg.size());
	for (int i = 0; i < in_data_arg.size(); i++) {
		Ref<Image> image = in_data_arg[i];
		if (image->get_format() != texture->format) {
			image = image->duplicate();
			image->convert(texture->format);
		}
		images.write[i] = image;
	}

	glPixelStorei(GL_UNPACK_ALIGNMENT, 1);

	int all_data_size = 0;
	int mipmap_level = 0;
	int layer = 0;
	int depth = texture->depth;
	Size2i prev_size(images[0]->get_width(), images[0]->get_height());
	for (int i = 0; i < images.size(); i++) {
		Ref<Image> image = images[i];
		Size2i img_size(image->get_width(), image->get_height());

		if (img_size != prev_size) {
			mipmap_level++;
			depth = MAX(1, depth >> 1);
			layer = 0;
		}
		prev_size = img_size;
		all_data_size += image->get_data().size();

		if (layer == 0 && in_initialize) {
			glTexImage3D(GL_TEXTURE_3D, mipmap_level, internal_format, img_size.width, img_size.height, depth, 0, format, type, nullptr);
		}

		glTexSubImage3D(GL_TEXTURE_3D, mipmap_level, 0, 0, layer, img_size.width, img_size.height, 1, format, type, image->get_data().ptr());

		layer++;
	}

	texture->total_data_size = all_data_size;
	texture->mipmaps = mipmap_level + 1;

#ifdef TOOLS_ENABLED
	if (Engine::get_singleton()->is_editor_hint() && !texture->is_render_target) {
		texture->image_cache_3d = images;
	}
#endif
}

void TextureStorage::_texture_set_swizzle(GLES3::Texture *in_texture, Image::Format in_real_format) {
#ifndef WEB_ENABLED
	switch (in_texture->format) {
		case Image::FORMAT_L8: {
			if (RasterizerUtilGLES3::is_gles_over_gl()) {
				glTexParameteri(in_texture->target, GL_TEXTURE_SWIZZLE_R, GL_RED);
				glTexParameteri(in_texture->target, GL_TEXTURE_SWIZZLE_G, GL_RED);
				glTexParameteri(in_texture->target, GL_TEXTURE_SWIZZLE_B, GL_RED);
				glTexParameteri(in_texture->target, GL_TEXTURE_SWIZZLE_A, GL_ONE);
			} else {
				glTexParameteri(in_texture->target, GL_TEXTURE_SWIZZLE_R, GL_RED);
				glTexParameteri(in_texture->target, GL_TEXTURE_SWIZZLE_G, GL_GREEN);
				glTexParameteri(in_texture->target, GL_TEXTURE_SWIZZLE_B, GL_BLUE);
				glTexParameteri(in_texture->target, GL_TEXTURE_SWIZZLE_A, GL_ALPHA);
			}
		} break;
		case Image::FORMAT_LA8: {
			if (RasterizerUtilGLES3::is_gles_over_gl()) {
				glTexParameteri(in_texture->target, GL_TEXTURE_SWIZZLE_R, GL_RED);
				glTexParameteri(in_texture->target, GL_TEXTURE_SWIZZLE_G, GL_RED);
				glTexParameteri(in_texture->target, GL_TEXTURE_SWIZZLE_B, GL_RED);
				glTexParameteri(in_texture->target, GL_TEXTURE_SWIZZLE_A, GL_GREEN);
			} else {
				glTexParameteri(in_texture->target, GL_TEXTURE_SWIZZLE_R, GL_RED);
				glTexParameteri(in_texture->target, GL_TEXTURE_SWIZZLE_G, GL_GREEN);
				glTexParameteri(in_texture->target, GL_TEXTURE_SWIZZLE_B, GL_BLUE);
				glTexParameteri(in_texture->target, GL_TEXTURE_SWIZZLE_A, GL_ALPHA);
			}
		} break;
		case Image::FORMAT_ETC2_RA_AS_RG:
		case Image::FORMAT_DXT5_RA_AS_RG: {
			glTexParameteri(in_texture->target, GL_TEXTURE_SWIZZLE_R, GL_RED);
			if (in_texture->format == in_real_format) {
				// Swizzle RA from compressed texture into RG.
				glTexParameteri(in_texture->target, GL_TEXTURE_SWIZZLE_G, GL_ALPHA);
			} else {
				// Converted textures are already in RG, leave as-is.
				glTexParameteri(in_texture->target, GL_TEXTURE_SWIZZLE_G, GL_GREEN);
			}
			glTexParameteri(in_texture->target, GL_TEXTURE_SWIZZLE_B, GL_ZERO);
			glTexParameteri(in_texture->target, GL_TEXTURE_SWIZZLE_A, GL_ONE);
		} break;
		default: {
			glTexParameteri(in_texture->target, GL_TEXTURE_SWIZZLE_R, GL_RED);
			glTexParameteri(in_texture->target, GL_TEXTURE_SWIZZLE_G, GL_GREEN);
			glTexParameteri(in_texture->target, GL_TEXTURE_SWIZZLE_B, GL_BLUE);
			glTexParameteri(in_texture->target, GL_TEXTURE_SWIZZLE_A, GL_ALPHA);
		} break;
	}
#endif // WEB_ENABLED
}

Image::Format TextureStorage::texture_get_format(RID in_texture) const {
	Texture *texture = texture_owner.get_or_null(in_texture);

	RETURN_VALUE_IF_NULL(texture, Image::FORMAT_L8);

	return texture->format;
}

uint32_t TextureStorage::texture_get_texid(RID in_texture) const {
	Texture *texture = texture_owner.get_or_null(in_texture);

	RETURN_VALUE_IF_NULL(texture, 0);

	return texture->tex_id;
}

Vector3i TextureStorage::texture_get_size(RID in_texture) const {
	Texture *texture = texture_owner.get_or_null(in_texture);

	RETURN_VALUE_IF_NULL(texture, Vector3i(0, 0, 0));

	return Vector3i(texture->width, texture->height, texture->depth);
}

uint32_t TextureStorage::texture_get_width(RID in_texture) const {
	Texture *texture = texture_owner.get_or_null(in_texture);

	RETURN_VALUE_IF_NULL(texture, 0);

	return texture->width;
}

uint32_t TextureStorage::texture_get_height(RID in_texture) const {
	Texture *texture = texture_owner.get_or_null(in_texture);

	RETURN_VALUE_IF_NULL(texture, 0);

	return texture->height;
}

uint32_t TextureStorage::texture_get_depth(RID in_texture) const {
	Texture *texture = texture_owner.get_or_null(in_texture);

	RETURN_VALUE_IF_NULL(texture, 0);

	return texture->depth;
}

void TextureStorage::texture_bind(RID in_texture, uint32_t in_texture_no) {
	Texture *texture = texture_owner.get_or_null(in_texture);

	RETURN_IF_NULL(texture);

	glActiveTexture(GL_TEXTURE0 + in_texture_no);
	glBindTexture(texture->target, texture->tex_id);
}

/* TEXTURE ATLAS API */

void TextureStorage::texture_add_to_texture_atlas(RID in_texture) {
	if (!texture_atlas.textures.has(in_texture)) {
		TextureAtlas::Texture t;
		t.users = 1;
		texture_atlas.textures[in_texture] = t;
		texture_atlas.dirty = true;
	} else {
		TextureAtlas::Texture *t = texture_atlas.textures.getptr(in_texture);
		t->users++;
	}
}

void TextureStorage::texture_remove_from_texture_atlas(RID in_texture) {
	TextureAtlas::Texture *t = texture_atlas.textures.getptr(in_texture);
	RETURN_IF_NULL(t);
	t->users--;
	if (t->users == 0) {
		texture_atlas.textures.erase(in_texture);
		// Do not mark it dirty, there is no need to since it remains working.
	}
}

void TextureStorage::texture_atlas_mark_dirty_on_texture(RID in_texture) {
	if (texture_atlas.textures.has(in_texture)) {
		texture_atlas.dirty = true; // Mark it dirty since it was most likely modified.
	}
}

void TextureStorage::texture_atlas_mark_draw_on_texture(RID in_texture) {
	if (texture_atlas.dirty) {
		return; // Don't mess with it while it's dirty anyway.
	}

	if (texture_atlas.textures.has(in_texture)) {
		TextureAtlas::Texture *t = texture_atlas.textures.getptr(in_texture);
		t->drawn = true;
		texture_atlas.draw_dirty = true;
	}
}

void TextureStorage::texture_atlas_remove_texture(RID in_texture) {
	if (texture_atlas.textures.has(in_texture)) {
		texture_atlas.textures.erase(in_texture);
		// There is not much a point of making it dirty, texture can be removed next time the atlas is updated.
	}
}

GLuint TextureStorage::texture_atlas_get_texture() const {
	return texture_atlas.texture;
}

void TextureStorage::update_texture_atlas() {
	CopyEffects *copy_effects = CopyEffects::get_singleton();
	RETURN_IF_NULL(copy_effects);

	if (!texture_atlas.dirty) {
		return; //nothing to do
	}

	texture_atlas.dirty = false;

	if (texture_atlas.texture != 0) {
		GLES3::Utilities::get_singleton()->texture_free_data(texture_atlas.texture);
		texture_atlas.texture = 0;
		glDeleteFramebuffers(1, &texture_atlas.framebuffer);
		texture_atlas.framebuffer = 0;
	}

	const int border = 2;

	if (texture_atlas.textures.size()) {
		//generate atlas
		Vector<TextureAtlas::SortItem> itemsv;
		itemsv.resize(texture_atlas.textures.size());
		uint32_t base_size = 8;

		int idx = 0;

		for (const KeyValue<RID, TextureAtlas::Texture> &E : texture_atlas.textures) {
			TextureAtlas::SortItem &si = itemsv.write[idx];

			Texture *src_tex = get_texture(E.key);

			si.size.width = (src_tex->width / border) + 1;
			si.size.height = (src_tex->height / border) + 1;
			si.pixel_size = Size2i(src_tex->width, src_tex->height);

			if (base_size < (uint32_t)si.size.width) {
				base_size = Math::nearest_power_of_2_templated(si.size.width);
			}

			si.texture = E.key;
			idx++;
		}

		//sort items by size
		itemsv.sort();

		//attempt to create atlas
		int item_count = itemsv.size();
		TextureAtlas::SortItem *items = itemsv.ptrw();

		int atlas_height = 0;

		while (true) {
			Vector<int> v_offsetsv;
			v_offsetsv.resize(base_size);

			int *v_offsets = v_offsetsv.ptrw();
			memset(v_offsets, 0, sizeof(int) * base_size);

			int max_height = 0;

			for (int i = 0; i < item_count; i++) {
				//best fit
				TextureAtlas::SortItem &si = items[i];
				int best_idx = -1;
				int best_height = 0x7FFFFFFF;
				for (uint32_t j = 0; j <= base_size - si.size.width; j++) {
					int height = 0;
					for (int k = 0; k < si.size.width; k++) {
						int h = v_offsets[k + j];
						if (h > height) {
							height = h;
							if (height > best_height) {
								break; //already bad
							}
						}
					}

					if (height < best_height) {
						best_height = height;
						best_idx = j;
					}
				}

				//update
				for (int k = 0; k < si.size.width; k++) {
					v_offsets[k + best_idx] = best_height + si.size.height;
				}

				si.pos.x = best_idx;
				si.pos.y = best_height;

				if (si.pos.y + si.size.height > max_height) {
					max_height = si.pos.y + si.size.height;
				}
			}

			if ((uint32_t)max_height <= base_size * 2) {
				atlas_height = max_height;
				break; //good ratio, break;
			}

			base_size *= 2;
		}

		texture_atlas.size.width = base_size * border;
		texture_atlas.size.height = Math::nearest_power_of_2_templated(atlas_height * border);

		for (int i = 0; i < item_count; i++) {
			TextureAtlas::Texture *t = texture_atlas.textures.getptr(items[i].texture);
			t->uv_rect.position = items[i].pos * border + Vector2i(border / 2, border / 2);
			t->uv_rect.size = items[i].pixel_size;

			t->uv_rect.position /= Size2(texture_atlas.size);
			t->uv_rect.size /= Size2(texture_atlas.size);
		}
	} else {
		texture_atlas.size.width = 4;
		texture_atlas.size.height = 4;
	}

	{ // Atlas Texture initialize.
		Config *config = Config::get_singleton();
		RETURN_IF_NULL(config);

		// Validate texture atlas size with maximum texture size
		RETURN_IF_MSG(texture_atlas.size.width >= config->max_texture_size || texture_atlas.size.height >= config->max_texture_size, "Texture atlas texture size (" + itos(texture_atlas.size.width) + ", " + itos(texture_atlas.size.height) + " exceeds (" + itos(config->max_texture_size) + ", " + itos(config->max_texture_size) + ")");

		glGenTextures(1, &texture_atlas.texture);
		glActiveTexture(GL_TEXTURE0);
		glBindTexture(GL_TEXTURE_2D, texture_atlas.texture);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, texture_atlas.size.width, texture_atlas.size.height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
		GLES3::Utilities::get_singleton()->texture_allocated_data(texture_atlas.texture, texture_atlas.size.width * texture_atlas.size.height * 4, "Texture atlas");

		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_BASE_LEVEL, 0);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 1);

		glGenFramebuffers(1, &texture_atlas.framebuffer);
		glBindFramebuffer(GL_FRAMEBUFFER, texture_atlas.framebuffer);
		glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture_atlas.texture, 0);

		GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);

		if (status != GL_FRAMEBUFFER_COMPLETE) {
			glDeleteFramebuffers(1, &texture_atlas.framebuffer);
			texture_atlas.framebuffer = 0;
			GLES3::Utilities::get_singleton()->texture_free_data(texture_atlas.texture);
			texture_atlas.texture = 0;
			PRINT_WARNING("Could not create texture atlas, status: " + get_framebuffer_error(status));
			return;
		}
		glViewport(0, 0, texture_atlas.size.width, texture_atlas.size.height);
		glClearColor(0.0, 0.0, 0.0, 0.0);
		glClear(GL_COLOR_BUFFER_BIT);
		glBindTexture(GL_TEXTURE_2D, 0);
	}

	glDisable(GL_BLEND);

	if (texture_atlas.textures.size()) {
		for (const KeyValue<RID, TextureAtlas::Texture> &E : texture_atlas.textures) {
			TextureAtlas::Texture *t = texture_atlas.textures.getptr(E.key);
			Texture *src_tex = get_texture(E.key);
			glActiveTexture(GL_TEXTURE0);
			glBindTexture(GL_TEXTURE_2D, src_tex->tex_id);
			copy_effects->copy_to_rect(t->uv_rect);
			t->drawn = false;
		}
	}
	glBindFramebuffer(GL_FRAMEBUFFER, GLES3::TextureStorage::system_fbo);
}

void TextureStorage::texture_atlas_redraw_textures() {
	if (texture_atlas.dirty) {
		return; // Don't mess with it while it's dirty anyway.
	}

	if (!texture_atlas.draw_dirty) {
		return; // Nothing to do.
	}

	texture_atlas.draw_dirty = false;

	CopyEffects *copy_effects = CopyEffects::get_singleton();
	RETURN_IF_NULL(copy_effects);
	RETURN_IF(texture_atlas.texture == 0);

	glBindFramebuffer(GL_FRAMEBUFFER, texture_atlas.framebuffer);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture_atlas.texture, 0);
	glViewport(0, 0, texture_atlas.size.width, texture_atlas.size.height);

	glDisable(GL_BLEND);

	for (const KeyValue<RID, TextureAtlas::Texture> &E : texture_atlas.textures) {
		TextureAtlas::Texture *t = texture_atlas.textures.getptr(E.key);
		if (t->drawn) {
			Texture *src_tex = get_texture(E.key);
			glActiveTexture(GL_TEXTURE0);
			glBindTexture(GL_TEXTURE_2D, src_tex->tex_id);
			copy_effects->copy_to_rect(t->uv_rect);
		}
	}
	glBindFramebuffer(GL_FRAMEBUFFER, GLES3::TextureStorage::system_fbo);
}

/* DECAL API */

RID TextureStorage::decal_allocate() {
	return decal_owner.allocate_rid();
}

void TextureStorage::decal_initialize(RID in_decal) {
	decal_owner.initialize_rid(in_decal, Decal());
}

void TextureStorage::decal_free(RID in_decal) {
	Decal *decal = decal_owner.get_or_null(in_decal);
	RETURN_IF_NULL(decal);
	for (int i = 0; i < RenderingSystemEnums::DECAL_TEXTURE_MAX; i++) {
		if (decal->textures[i].is_valid() && owns_texture(decal->textures[i])) {
			texture_remove_from_decal_atlas(decal->textures[i]);
		}
	}
	decal->dependency.deleted_notify(in_decal);
	decal_owner.free(in_decal);
}

void TextureStorage::decal_set_size(RID in_decal, const Vector3 &in_size_arg) {
	Decal *decal = decal_owner.get_or_null(in_decal);
	RETURN_IF_NULL(decal);
	decal->size = in_size_arg;
	decal->dependency.changed_notify(Dependency::DEPENDENCY_CHANGED_AABB);
}

void TextureStorage::decal_set_texture(RID in_decal, RenderingSystemEnums::DecalTexture in_type_arg, RID in_texture) {
	Decal *decal = decal_owner.get_or_null(in_decal);
	RETURN_IF_NULL(decal);
	RETURN_IF_BAD_INDEX(in_type_arg, RenderingSystemEnums::DECAL_TEXTURE_MAX);

	if (decal->textures[in_type_arg] == in_texture) {
		return;
	}

	RETURN_IF(in_texture.is_valid() && !owns_texture(in_texture));

	if (decal->textures[in_type_arg].is_valid() && owns_texture(decal->textures[in_type_arg])) {
		texture_remove_from_decal_atlas(decal->textures[in_type_arg]);
	}

	decal->textures[in_type_arg] = in_texture;

	if (decal->textures[in_type_arg].is_valid()) {
		texture_add_to_decal_atlas(decal->textures[in_type_arg]);
	}

	decal->dependency.changed_notify(Dependency::DEPENDENCY_CHANGED_DECAL);
}

void TextureStorage::decal_set_emission_energy(RID in_decal, float in_energy) {
	Decal *decal = decal_owner.get_or_null(in_decal);
	RETURN_IF_NULL(decal);
	decal->emission_energy = in_energy;
}

void TextureStorage::decal_set_albedo_mix(RID in_decal, float in_mix) {
	Decal *decal = decal_owner.get_or_null(in_decal);
	RETURN_IF_NULL(decal);
	decal->albedo_mix = in_mix;
}

void TextureStorage::decal_set_modulate(RID in_decal, const Color &in_modulate) {
	Decal *decal = decal_owner.get_or_null(in_decal);
	RETURN_IF_NULL(decal);
	decal->modulate = in_modulate;
}

void TextureStorage::decal_set_cull_mask(RID in_decal, uint32_t in_layers) {
	Decal *decal = decal_owner.get_or_null(in_decal);
	RETURN_IF_NULL(decal);
	decal->cull_mask = in_layers;
	decal->dependency.changed_notify(Dependency::DEPENDENCY_CHANGED_CULL_MASK);
}

void TextureStorage::decal_set_distance_fade(RID in_decal, bool in_enabled, float in_begin, float in_length_arg) {
	Decal *decal = decal_owner.get_or_null(in_decal);
	RETURN_IF_NULL(decal);
	decal->distance_fade = in_enabled;
	decal->distance_fade_begin = in_begin;
	decal->distance_fade_length = in_length_arg;
}

void TextureStorage::decal_set_fade(RID in_decal, float in_above, float in_below) {
	Decal *decal = decal_owner.get_or_null(in_decal);
	RETURN_IF_NULL(decal);
	decal->upper_fade = in_above;
	decal->lower_fade = in_below;
}

void TextureStorage::decal_set_normal_fade(RID in_decal, float in_fade) {
	Decal *decal = decal_owner.get_or_null(in_decal);
	RETURN_IF_NULL(decal);
	decal->normal_fade = in_fade;
}

AABB TextureStorage::decal_get_aabb(RID in_decal) const {
	Decal *decal = decal_owner.get_or_null(in_decal);
	RETURN_VALUE_IF_NULL(decal, AABB());

	return AABB(-decal->size / 2, decal->size);
}

uint32_t TextureStorage::decal_get_cull_mask(RID in_decal) const {
	Decal *decal = decal_owner.get_or_null(in_decal);
	RETURN_VALUE_IF_NULL(decal, 0);

	return decal->cull_mask;
}

Dependency *TextureStorage::decal_get_dependency(RID in_decal) {
	Decal *decal = decal_owner.get_or_null(in_decal);
	RETURN_VALUE_IF_NULL(decal, nullptr);

	return &decal->dependency;
}

void TextureStorage::update_decal_atlas() {
	CopyEffects *copy_effects = CopyEffects::get_singleton();
	RETURN_IF_NULL(copy_effects);

	if (!decal_atlas.dirty) {
		return; //nothing to do
	}

	decal_atlas.dirty = false;

	if (decal_atlas.texture != 0) {
		GLES3::Utilities::get_singleton()->texture_free_data(decal_atlas.texture);
		decal_atlas.texture = 0;
		glDeleteFramebuffers(1, &decal_atlas.framebuffer);
		decal_atlas.framebuffer = 0;
	}

	int border = 1 << decal_atlas.mipmaps;

	if (decal_atlas.textures.size()) {
		//generate atlas
		Vector<DecalAtlas::SortItem> itemsv;
		itemsv.resize(decal_atlas.textures.size());
		uint32_t base_size = 8;

		int idx = 0;

		for (const KeyValue<RID, DecalAtlas::Texture> &E : decal_atlas.textures) {
			DecalAtlas::SortItem &si = itemsv.write[idx];

			Texture *src_tex = get_texture(E.key);

			si.size.width = (src_tex->width / border) + 1;
			si.size.height = (src_tex->height / border) + 1;
			si.pixel_size = Size2i(src_tex->width, src_tex->height);

			if (base_size < (uint32_t)si.size.width) {
				base_size = Math::nearest_power_of_2_templated(si.size.width);
			}

			si.texture = E.key;
			idx++;
		}

		//sort items by size
		itemsv.sort();

		//attempt to create atlas
		int item_count = itemsv.size();
		DecalAtlas::SortItem *items = itemsv.ptrw();

		int atlas_height = 0;

		while (true) {
			Vector<int> v_offsetsv;
			v_offsetsv.resize(base_size);

			int *v_offsets = v_offsetsv.ptrw();
			memset(v_offsets, 0, sizeof(int) * base_size);

			int max_height = 0;

			for (int i = 0; i < item_count; i++) {
				//best fit
				DecalAtlas::SortItem &si = items[i];
				int best_idx = -1;
				int best_height = 0x7FFFFFFF;
				for (uint32_t j = 0; j <= base_size - si.size.width; j++) {
					int height = 0;
					for (int k = 0; k < si.size.width; k++) {
						int h = v_offsets[k + j];
						if (h > height) {
							height = h;
							if (height > best_height) {
								break; //already bad
							}
						}
					}

					if (height < best_height) {
						best_height = height;
						best_idx = j;
					}
				}

				//update
				for (int k = 0; k < si.size.width; k++) {
					v_offsets[k + best_idx] = best_height + si.size.height;
				}

				si.pos.x = best_idx;
				si.pos.y = best_height;

				if (si.pos.y + si.size.height > max_height) {
					max_height = si.pos.y + si.size.height;
				}
			}

			if ((uint32_t)max_height <= base_size * 2) {
				atlas_height = max_height;
				break; //good ratio, break;
			}

			base_size *= 2;
		}

		decal_atlas.size.width = base_size * border;
		decal_atlas.size.height = Math::nearest_power_of_2_templated(atlas_height * border);

		for (int i = 0; i < item_count; i++) {
			DecalAtlas::Texture *t = decal_atlas.textures.getptr(items[i].texture);
			t->uv_rect.position = items[i].pos * border + Vector2i(border / 2, border / 2);
			t->uv_rect.size = items[i].pixel_size;

			t->uv_rect.position /= Size2(decal_atlas.size);
			t->uv_rect.size /= Size2(decal_atlas.size);
		}
	} else {
		decal_atlas.size.width = 4;
		decal_atlas.size.height = 4;
	}

	{ // Atlas Texture initialize.
		Config *config = Config::get_singleton();
		RETURN_IF_NULL(config);

		// Validate texture atlas size with maximum texture size
		RETURN_IF_MSG(decal_atlas.size.width >= config->max_texture_size || decal_atlas.size.height >= config->max_texture_size, "Decal atlas texture size (" + itos(decal_atlas.size.width) + ", " + itos(decal_atlas.size.height) + " exceeds (" + itos(config->max_texture_size) + ", " + itos(config->max_texture_size) + ")");

		glGenTextures(1, &decal_atlas.texture);
		glActiveTexture(GL_TEXTURE0);
		glBindTexture(GL_TEXTURE_2D, decal_atlas.texture);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, decal_atlas.size.width, decal_atlas.size.height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
		GLES3::Utilities::get_singleton()->texture_allocated_data(decal_atlas.texture, decal_atlas.size.width * decal_atlas.size.height * 4, "Decal atlas");

		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

		glGenFramebuffers(1, &decal_atlas.framebuffer);
		glBindFramebuffer(GL_FRAMEBUFFER, decal_atlas.framebuffer);
		glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, decal_atlas.texture, 0);

		GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);

		if (status != GL_FRAMEBUFFER_COMPLETE) {
			glDeleteFramebuffers(1, &decal_atlas.framebuffer);
			decal_atlas.framebuffer = 0;
			GLES3::Utilities::get_singleton()->texture_free_data(decal_atlas.texture);
			decal_atlas.texture = 0;
			PRINT_WARNING("Could not create decal atlas, status: " + get_framebuffer_error(status));
			return;
		}
		glViewport(0, 0, decal_atlas.size.width, decal_atlas.size.height);
		glClearColor(0.0, 0.0, 0.0, 0.0);
		glClear(GL_COLOR_BUFFER_BIT);
		glBindTexture(GL_TEXTURE_2D, 0);
	}

	glDisable(GL_BLEND);

	if (decal_atlas.textures.size()) {
		for (const KeyValue<RID, DecalAtlas::Texture> &E : decal_atlas.textures) {
			DecalAtlas::Texture *t = decal_atlas.textures.getptr(E.key);
			Texture *src_tex = get_texture(E.key);
			glActiveTexture(GL_TEXTURE0);
			glBindTexture(GL_TEXTURE_2D, src_tex->tex_id);
			copy_effects->copy_to_rect(t->uv_rect);
		}
	}
	glBindFramebuffer(GL_FRAMEBUFFER, GLES3::TextureStorage::system_fbo);

	glBindTexture(GL_TEXTURE_2D, decal_atlas.texture);
	glGenerateMipmap(GL_TEXTURE_2D);
	decal_atlas_set_filter(decal_atlas.filter_state, true);
	glBindTexture(GL_TEXTURE_2D, 0);
}

void TextureStorage::decal_atlas_set_filter(RenderingSystemEnums::DecalFilter in_filter, bool in_force) {
	Config *config = Config::get_singleton();

	if (decal_atlas.filter_state == in_filter && !in_force) {
		// We're good.
		return;
	}
	decal_atlas.filter_state = in_filter;

	if (decal_atlas.texture == 0) {
		// Not yet created, we will apply the correct filter after we've created our texture.
		return;
	}

	GLenum pmin = GL_NEAREST;
	GLenum pmag = GL_NEAREST;
	GLint max_lod = 0;
	GLfloat anisotropy = 1.0f;

	switch (decal_atlas.filter_state) {
		case RenderingSystemEnums::DECAL_FILTER_NEAREST: {
			pmin = GL_NEAREST;
			pmag = GL_NEAREST;
			max_lod = 0;
		} break;
		case RenderingSystemEnums::DECAL_FILTER_LINEAR: {
			pmin = GL_LINEAR;
			pmag = GL_LINEAR;
			max_lod = 0;
		} break;
		case RenderingSystemEnums::DECAL_FILTER_NEAREST_MIPMAPS_ANISOTROPIC: {
			anisotropy = config->anisotropic_level;
		};
			[[fallthrough]];
		case RenderingSystemEnums::DECAL_FILTER_NEAREST_MIPMAPS: {
			pmag = GL_NEAREST;
			if (decal_atlas.mipmaps <= 1) {
				pmin = GL_NEAREST;
				max_lod = 0;
			} else if (config->use_nearest_mip_filter) {
				pmin = GL_NEAREST_MIPMAP_NEAREST;
				max_lod = decal_atlas.mipmaps - 1;
			} else {
				pmin = GL_NEAREST_MIPMAP_LINEAR;
				max_lod = decal_atlas.mipmaps - 1;
			}
		} break;
		case RenderingSystemEnums::DECAL_FILTER_LINEAR_MIPMAPS_ANISOTROPIC: {
			anisotropy = config->anisotropic_level;
		};
			[[fallthrough]];
		case RenderingSystemEnums::DECAL_FILTER_LINEAR_MIPMAPS: {
			pmag = GL_LINEAR;
			if (decal_atlas.mipmaps <= 1) {
				pmin = GL_LINEAR;
				max_lod = 0;
			} else if (config->use_nearest_mip_filter) {
				pmin = GL_LINEAR_MIPMAP_NEAREST;
				max_lod = decal_atlas.mipmaps - 1;
			} else {
				pmin = GL_LINEAR_MIPMAP_LINEAR;
				max_lod = decal_atlas.mipmaps - 1;
			}
		} break;
	}

	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, pmag);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, pmin);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_BASE_LEVEL, 0);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, max_lod);
	if (config->support_anisotropic_filter) {
		glTexParameterf(GL_TEXTURE_2D, _GL_TEXTURE_MAX_ANISOTROPY_EXT, anisotropy);
	}
}

GLuint TextureStorage::decal_atlas_get_texture() const {
	return decal_atlas.texture;
}

void TextureStorage::texture_add_to_decal_atlas(RID in_texture, bool in_panorama_to_dp) {
#ifdef TOOLS_ENABLED
	// Decals and light projectors are 3D uses that no material reports.
	Texture *tex = get_texture(in_texture);
	if (tex && tex->detect_3d_callback) {
		tex->detect_3d_callback(tex->detect_3d_callback_ud);
	}
#endif
	// TODO: in_panorama_to_dp is used for light projectors, possibly add support for it at some point?
	if (!decal_atlas.textures.has(in_texture)) {
		DecalAtlas::Texture t;
		t.users = 1;
		decal_atlas.textures[in_texture] = t;
		decal_atlas.dirty = true;
	} else {
		DecalAtlas::Texture *t = decal_atlas.textures.getptr(in_texture);
		t->users++;
	}
}

void TextureStorage::texture_remove_from_decal_atlas(RID in_texture, bool in_panorama_to_dp) {
	DecalAtlas::Texture *t = decal_atlas.textures.getptr(in_texture);
	RETURN_IF_NULL(t);
	t->users--;
	if (t->users == 0) {
		decal_atlas.textures.erase(in_texture);
		// Do not mark it dirty, there is no need to since it remains working.
	}
}

void TextureStorage::decal_atlas_mark_dirty_on_texture(RID in_texture) {
	if (decal_atlas.textures.has(in_texture)) {
		decal_atlas.dirty = true; // Mark it dirty since it was most likely modified.
	}
}

void TextureStorage::decal_atlas_remove_texture(RID in_texture) {
	if (decal_atlas.textures.has(in_texture)) {
		decal_atlas.textures.erase(in_texture);
		// There is not much a point of making it dirty, texture can be removed next time the atlas is updated.
	}
}

/* DECAL INSTANCE */

int32_t TextureStorage::allocate_decal_id() {
	int32_t index = -1;
	for (uint32_t i = 0; i < decal_id_allocator.allocations.size(); i++) {
		if (decal_id_allocator.allocations[i] == false) {
			index = i;
			break;
		}
	}

	if (index == -1) {
		index = decal_id_allocator.allocations.size();
		decal_id_allocator.allocations.push_back(true);
		decal_id_allocator.map.push_back(0xFF);
		decal_id_allocator.last_pass.push_back(0);
	} else {
		decal_id_allocator.allocations[index] = true;
	}

	return index;
}

void TextureStorage::free_decal_id(int32_t in_id_arg) {
	RETURN_IF_BAD_INDEX(in_id_arg, (int32_t)decal_id_allocator.allocations.size());
	decal_id_allocator.allocations[in_id_arg] = false;
}

void TextureStorage::map_decal_id(int32_t in_id_arg, uint32_t in_index, uint64_t in_last_pass) {
	decal_id_allocator.map[in_id_arg] = in_index;
	decal_id_allocator.last_pass[in_id_arg] = in_last_pass;
}

RID TextureStorage::decal_instance_create(RID in_decal) {
	DecalInstance di;
	di.decal = in_decal;
	di.decal_id = allocate_decal_id();
	return decal_instance_owner.make_rid(di);
}

void TextureStorage::decal_instance_free(RID in_decal_instance) {
	DecalInstance *di = decal_instance_owner.get_or_null(in_decal_instance);
	free_decal_id(di->decal_id);
	decal_instance_owner.free(in_decal_instance);
}

void TextureStorage::decal_instance_set_transform(RID in_decal_instance, const Transform3D &in_transform) {
	DecalInstance *di = decal_instance_owner.get_or_null(in_decal_instance);
	RETURN_IF_NULL(di);
	di->transform = in_transform;
}

void TextureStorage::decal_instance_set_sorting_offset(RID in_decal_instance, float in_sorting_offset) {
	DecalInstance *di = decal_instance_owner.get_or_null(in_decal_instance);
	RETURN_IF_NULL(di);
	di->sorting_offset = in_sorting_offset;
}

/* DECAL DATA API */

void TextureStorage::free_decal_data() {
	if (decal_buffer > 0) {
		GLES3::Utilities::get_singleton()->buffer_free_data(decal_buffer);
		decal_buffer = 0;
	}

	if (decals != nullptr) {
		heap_delete_array(decals);
		decals = nullptr;
	}

	if (decal_sort != nullptr) {
		heap_delete_array(decal_sort);
		decal_sort = nullptr;
	}
}

void TextureStorage::set_max_decals(const uint32_t in_max_decals) {
	max_decals = in_max_decals;
	uint32_t decal_buffer_size = max_decals * sizeof(DecalData);
	decals = heap_new_array(DecalData, max_decals);
	decal_sort = heap_new_array(DecalInstanceSort, max_decals);

	glGenBuffers(1, &decal_buffer);
	glBindBufferBase(GL_UNIFORM_BUFFER, SCENE_DECAL_DATA, decal_buffer);
	GLES3::Utilities::get_singleton()->buffer_allocate_data(GL_UNIFORM_BUFFER, decal_buffer, decal_buffer_size, nullptr, GL_STREAM_DRAW, "Decal buffer");
	glBindBuffer(GL_UNIFORM_BUFFER, 0);
}

void TextureStorage::update_decal_buffer(const PagedArray<RID> &in_decals, const Transform3D &in_camera_xform) {
	Transform3D uv_xform;
	uv_xform.basis.scale(Vector3(2.0, 1.0, 2.0));
	uv_xform.origin = Vector3(-1.0, 0.0, -1.0);

	uint32_t decals_size = in_decals.size();

	decal_count = 0;

	for (uint32_t i = 0; i < decals_size; i++) {
		if (decal_count == max_decals) {
			break;
		}

		DecalInstance *decal_instance = decal_instance_owner.get_or_null(in_decals[i]);
		if (!decal_instance) {
			continue;
		}
		Decal *decal = decal_owner.get_or_null(decal_instance->decal);

		Transform3D xform = decal_instance->transform;

		real_t distance = in_camera_xform.origin.distance_to(xform.origin);

		if (decal->distance_fade) {
			float fade_begin = decal->distance_fade_begin;
			float fade_length = decal->distance_fade_length;

			if (distance > fade_begin) {
				if (distance > fade_begin + fade_length) {
					continue; // do not use this decal, its invisible
				}
			}
		}

		decal_sort[decal_count].decal_instance = decal_instance;
		decal_sort[decal_count].decal = decal;
		decal_sort[decal_count].depth = distance - decal_instance->sorting_offset;
		decal_count++;
	}

	if (decal_count > 0) {
		SortArray<DecalInstanceSort> sort_array;
		sort_array.sort(decal_sort, decal_count);
	}

	for (uint32_t i = 0; i < decal_count; i++) {
		DecalInstance *decal_instance = decal_sort[i].decal_instance;
		Decal *decal = decal_sort[i].decal;

		map_decal_id(decal_instance->decal_id, i, RSG::rasterizer->get_frame_number());

		decal_instance->cull_mask = decal->cull_mask;

		float fade = 1.0;

		if (decal->distance_fade) {
			const real_t distance = decal_sort[i].depth + decal_instance->sorting_offset;
			const float fade_begin = decal->distance_fade_begin;
			const float fade_length = decal->distance_fade_length;

			if (distance > fade_begin) {
				// Use `smoothstep()` to make opacity changes more gradual and less noticeable to the player.
				fade = Math::smoothstep(0.0f, 1.0f, 1.0f - float(distance - fade_begin) / fade_length);
			}
		}

		DecalData &dd = decals[i];

		Vector3 decal_extents = decal->size / 2;

		Transform3D scale_xform;
		scale_xform.basis.scale(decal_extents);

		Transform3D xform = decal_instance->transform;

		Transform3D camera_inverse_xform = in_camera_xform.affine_inverse();

		Transform3D to_decal_xform = (camera_inverse_xform * xform * scale_xform * uv_xform).affine_inverse();
		MaterialStorage::store_transform(to_decal_xform, dd.xform);

		Vector3 normal = xform.basis.get_column(Vector3::AXIS_Y).normalized();
		normal = camera_inverse_xform.basis.xform(normal); //camera is normalized, so fine

		dd.normal[0] = normal.x;
		dd.normal[1] = normal.y;
		dd.normal[2] = normal.z;
		dd.normal_fade = decal->normal_fade;

		RID albedo_tex = decal->textures[RenderingSystemEnums::DECAL_TEXTURE_ALBEDO];
		RID emission_tex = decal->textures[RenderingSystemEnums::DECAL_TEXTURE_EMISSION];
		if (albedo_tex.is_valid()) {
			Rect2 rect = decal_atlas_get_texture_rect(albedo_tex);
			dd.albedo_rect[0] = rect.position.x;
			dd.albedo_rect[1] = rect.position.y;
			dd.albedo_rect[2] = rect.size.x;
			dd.albedo_rect[3] = rect.size.y;
		} else {
			if (!emission_tex.is_valid()) {
				continue; //no albedo, no emission, no decal.
			}
			dd.albedo_rect[0] = 0;
			dd.albedo_rect[1] = 0;
			dd.albedo_rect[2] = 0;
			dd.albedo_rect[3] = 0;
		}

		RID normal_tex = decal->textures[RenderingSystemEnums::DECAL_TEXTURE_NORMAL];

		if (normal_tex.is_valid()) {
			Rect2 rect = decal_atlas_get_texture_rect(normal_tex);
			dd.normal_rect[0] = rect.position.x;
			dd.normal_rect[1] = rect.position.y;
			dd.normal_rect[2] = rect.size.x;
			dd.normal_rect[3] = rect.size.y;

			Basis normal_xform = camera_inverse_xform.basis * xform.basis.orthonormalized();
			MaterialStorage::store_transform_3x3(normal_xform, dd.normal_xform);
		} else {
			dd.normal_rect[0] = 0;
			dd.normal_rect[1] = 0;
			dd.normal_rect[2] = 0;
			dd.normal_rect[3] = 0;
		}

		RID orm_tex = decal->textures[RenderingSystemEnums::DECAL_TEXTURE_ORM];
		if (orm_tex.is_valid()) {
			Rect2 rect = decal_atlas_get_texture_rect(orm_tex);
			dd.orm_rect[0] = rect.position.x;
			dd.orm_rect[1] = rect.position.y;
			dd.orm_rect[2] = rect.size.x;
			dd.orm_rect[3] = rect.size.y;
		} else {
			dd.orm_rect[0] = 0;
			dd.orm_rect[1] = 0;
			dd.orm_rect[2] = 0;
			dd.orm_rect[3] = 0;
		}

		if (emission_tex.is_valid()) {
			Rect2 rect = decal_atlas_get_texture_rect(emission_tex);
			dd.emission_rect[0] = rect.position.x;
			dd.emission_rect[1] = rect.position.y;
			dd.emission_rect[2] = rect.size.x;
			dd.emission_rect[3] = rect.size.y;
		} else {
			dd.emission_rect[0] = 0;
			dd.emission_rect[1] = 0;
			dd.emission_rect[2] = 0;
			dd.emission_rect[3] = 0;
		}

		Color modulate = decal->modulate.srgb_to_linear();
		dd.modulate[0] = modulate.r;
		dd.modulate[1] = modulate.g;
		dd.modulate[2] = modulate.b;
		dd.modulate[3] = modulate.a * fade;
		dd.emission_energy = decal->emission_energy * fade;
		dd.albedo_mix = decal->albedo_mix;
		dd.mask = decal->cull_mask;
		dd.upper_fade = decal->upper_fade;
		dd.lower_fade = decal->lower_fade;
	}

	if (decal_count > 0) {
		glBindBufferBase(GL_UNIFORM_BUFFER, SCENE_DECAL_DATA, decal_buffer);
		glBufferSubData(GL_UNIFORM_BUFFER, 0, decal_count * sizeof(DecalData), decals);
		glBindBuffer(GL_UNIFORM_BUFFER, 0);
	}
}

/* RENDER TARGET API */

GLuint TextureStorage::system_fbo = 0;

void TextureStorage::_update_render_target_color(RenderTarget *rt) {
	// do not allocate a render target with no size
	if (rt->size.x <= 0 || rt->size.y <= 0) {
		return;
	}

	// do not allocate a render target that is attached to the screen
	if (rt->direct_to_screen) {
		rt->fbo = system_fbo;
		return;
	}

#ifndef IOS_ENABLED
	Config *config = Config::get_singleton();
#endif

	if (rt->hdr) {
		rt->color_internal_format = GL_RGBA16F;
		rt->color_format = GL_RGBA;
		rt->color_type = GL_FLOAT;
		rt->color_format_size = 8;
		rt->image_format = Image::FORMAT_RGBAF;
	} else if (rt->is_transparent) {
		rt->color_internal_format = GL_RGBA8;
		rt->color_format = GL_RGBA;
		rt->color_type = GL_UNSIGNED_BYTE;
		rt->color_format_size = 4;
		rt->image_format = Image::FORMAT_RGBA8;
	} else {
		rt->color_internal_format = GL_RGB10_A2;
		rt->color_format = GL_RGBA;
		rt->color_type = GL_UNSIGNED_INT_2_10_10_10_REV;
		rt->color_format_size = 4;
		rt->image_format = Image::FORMAT_RGBA8;
	}

	glDisable(GL_SCISSOR_TEST);
	glColorMask(1, 1, 1, 1);
	glDepthMask(GL_FALSE);

	{
		Texture *texture;
		bool use_array = rt->view_count > 1;
		GLenum texture_target = use_array ? GL_TEXTURE_2D_ARRAY : GL_TEXTURE_2D;

		/* Front FBO */

		glGenFramebuffers(1, &rt->fbo);
		glBindFramebuffer(GL_FRAMEBUFFER, rt->fbo);

		// color
		if (rt->overridden.color.is_valid()) {
			texture = get_texture(rt->overridden.color);
			RETURN_IF_NULL(texture);

			rt->color = texture->tex_id;
			rt->size = Size2i(texture->width, texture->height);
		} else {
			texture = get_texture(rt->texture);
			RETURN_IF_NULL(texture);

			glGenTextures(1, &rt->color);
			glBindTexture(texture_target, rt->color);

			if (use_array) {
				glTexImage3D(texture_target, 0, rt->color_internal_format, rt->size.x, rt->size.y, rt->view_count, 0, rt->color_format, rt->color_type, nullptr);
			} else {
				glTexImage2D(texture_target, 0, rt->color_internal_format, rt->size.x, rt->size.y, 0, rt->color_format, rt->color_type, nullptr);
			}

			texture->target = texture_target;
			texture->gl_set_filter(RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_NEAREST);
			texture->gl_set_repeat(RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED);

			GLES3::Utilities::get_singleton()->texture_allocated_data(rt->color, rt->size.x * rt->size.y * rt->view_count * rt->color_format_size, "Render target color texture");
		}
#ifndef IOS_ENABLED
		if (use_array && !config->multiview_supported) {
			// Attach the first layer now so the FBO is complete.
			// Layer per eye is attached in RasterizerSceneGLES3::render_scene().
			glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, rt->color, 0, 0);
		} else if (use_array) {
			glFramebufferTextureMultiviewOVR(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, rt->color, 0, 0, rt->view_count);
		} else {
#else
		{
#endif
			glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, texture_target, rt->color, 0);
		}

		// depth
		if (rt->overridden.depth.is_valid()) {
			texture = get_texture(rt->overridden.depth);
			RETURN_IF_NULL(texture);

			rt->depth = texture->tex_id;
			rt->depth_has_stencil = rt->overridden.depth_has_stencil;
		} else {
			glGenTextures(1, &rt->depth);
			glBindTexture(texture_target, rt->depth);

			if (use_array) {
				glTexImage3D(texture_target, 0, GL_DEPTH24_STENCIL8, rt->size.x, rt->size.y, rt->view_count, 0, GL_DEPTH_STENCIL, GL_UNSIGNED_INT_24_8, nullptr);
			} else {
				glTexImage2D(texture_target, 0, GL_DEPTH24_STENCIL8, rt->size.x, rt->size.y, 0, GL_DEPTH_STENCIL, GL_UNSIGNED_INT_24_8, nullptr);
			}

			glTexParameteri(texture_target, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
			glTexParameteri(texture_target, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
			glTexParameteri(texture_target, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
			glTexParameteri(texture_target, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

			rt->depth_has_stencil = true;

			GLES3::Utilities::get_singleton()->texture_allocated_data(rt->depth, rt->size.x * rt->size.y * rt->view_count * 4, "Render target depth texture");
		}

#ifndef IOS_ENABLED
		if (use_array && !config->multiview_supported) {
			glFramebufferTextureLayer(GL_FRAMEBUFFER, rt->depth_has_stencil ? GL_DEPTH_STENCIL_ATTACHMENT : GL_DEPTH_ATTACHMENT, rt->depth, 0, 0);
		} else if (use_array) {
			glFramebufferTextureMultiviewOVR(GL_FRAMEBUFFER, rt->depth_has_stencil ? GL_DEPTH_STENCIL_ATTACHMENT : GL_DEPTH_ATTACHMENT, rt->depth, 0, 0, rt->view_count);
		} else {
#else
		{
#endif
			glFramebufferTexture2D(GL_FRAMEBUFFER, rt->depth_has_stencil ? GL_DEPTH_STENCIL_ATTACHMENT : GL_DEPTH_ATTACHMENT, texture_target, rt->depth, 0);
		}

		GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
		if (status != GL_FRAMEBUFFER_COMPLETE) {
			glDeleteFramebuffers(1, &rt->fbo);
			if (rt->overridden.color.is_null()) {
				GLES3::Utilities::get_singleton()->texture_free_data(rt->color);
			}
			if (rt->overridden.depth.is_null()) {
				GLES3::Utilities::get_singleton()->texture_free_data(rt->depth);
			}
			rt->fbo = 0;
			rt->size.x = 0;
			rt->size.y = 0;
			rt->color = 0;
			rt->depth = 0;
			if (rt->overridden.color.is_null()) {
				texture->tex_id = 0;
				texture->active = false;
			}
			PRINT_WARNING("Could not create render target, status: " + get_framebuffer_error(status));
			return;
		}

		texture->is_render_target = true;
		texture->render_target = rt;
		if (rt->overridden.color.is_null()) {
			texture->format = rt->image_format;
			texture->real_format = rt->image_format;
			texture->target = texture_target;
			if (rt->view_count > 1) {
				texture->type = Texture::TYPE_LAYERED;
				texture->layers = rt->view_count;
			} else {
				texture->type = Texture::TYPE_2D;
				texture->layers = 1;
			}
			texture->gl_format_cache = rt->color_format;
			texture->gl_type_cache = !rt->hdr ? GL_UNSIGNED_BYTE : GL_FLOAT; // to set HDR format size to 8 and keep 4 for LDR format
			texture->gl_internal_format_cache = rt->color_internal_format;
			texture->tex_id = rt->color;
			texture->width = rt->size.x;
			texture->alloc_width = rt->size.x;
			texture->height = rt->size.y;
			texture->alloc_height = rt->size.y;
			texture->active = true;
		}
	}

	glClearColor(0, 0, 0, 0);
	glClear(GL_COLOR_BUFFER_BIT);
	glBindFramebuffer(GL_FRAMEBUFFER, system_fbo);
}

void TextureStorage::_update_render_target_velocity(RenderTarget *rt) {
	GLuint new_velocity_fbo;
	glGenFramebuffers(1, &new_velocity_fbo);
	glBindFramebuffer(GL_FRAMEBUFFER, new_velocity_fbo);

	uint32_t view_count = rt->view_count;
	GLuint texture_target = view_count > 1 ? GL_TEXTURE_2D_ARRAY : GL_TEXTURE_2D;

	GLuint velocity_texture_id = texture_get_texid(rt->overridden.velocity);
	glBindTexture(texture_target, velocity_texture_id);
	glTexParameteri(texture_target, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameteri(texture_target, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	glTexParameteri(texture_target, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	glTexParameteri(texture_target, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

#ifndef IOS_ENABLED
	if (view_count > 1 && !GLES3::Config::get_singleton()->multiview_supported) {
		glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, velocity_texture_id, 0, 0);
	} else if (view_count > 1) {
		glFramebufferTextureMultiviewOVR(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, velocity_texture_id, 0, 0, view_count);
	} else {
#else
	{
#endif
		glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, velocity_texture_id, 0);
	}

	GLuint velocity_depth_texture_id = texture_get_texid(rt->overridden.velocity_depth);
	glBindTexture(texture_target, velocity_depth_texture_id);
	glTexParameteri(texture_target, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameteri(texture_target, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	glTexParameteri(texture_target, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	glTexParameteri(texture_target, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

#ifndef IOS_ENABLED
	if (view_count > 1 && !GLES3::Config::get_singleton()->multiview_supported) {
		glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, velocity_depth_texture_id, 0, 0);
	} else if (view_count > 1) {
		glFramebufferTextureMultiviewOVR(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, velocity_depth_texture_id, 0, 0, view_count);
	} else {
#else
	{
#endif
		glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, velocity_depth_texture_id, 0);
	}

	GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
	if (status != GL_FRAMEBUFFER_COMPLETE) {
		glDeleteFramebuffers(1, &new_velocity_fbo);
		PRINT_WARNING(vformat("Could not create motion vector render target, status: %s.", GLES3::TextureStorage::get_singleton()->get_framebuffer_error(status)));
	} else {
		rt->overridden.velocity_fbo = new_velocity_fbo;
	}

	glBindTexture(texture_target, 0);
	glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void TextureStorage::_create_render_target_backbuffer(RenderTarget *rt) {
	RETURN_IF_MSG(rt->backbuffer_fbo != 0, "Cannot allocate RenderTarget backbuffer: already initialized.");
	RETURN_IF_MSG(rt->size.x <= 0 || rt->size.y <= 0, "Cannot allocate RenderTarget backbuffer: invalid size.");
	RETURN_IF(rt->direct_to_screen);

	// Allocate mipmap chains for full screen blur
	// Limit mipmaps so smallest is 32x32 to avoid unnecessary framebuffer switches
	int count = MAX(1, Image::get_image_required_mipmaps(rt->size.x, rt->size.y, Image::FORMAT_RGBA8) - 4);
	GLsizei width = rt->size.x;
	GLsizei height = rt->size.y;

	rt->mipmap_count = count;

	glGenTextures(1, &rt->backbuffer);
	glBindTexture(GL_TEXTURE_2D, rt->backbuffer);
	uint32_t texture_size_bytes = 0;

	for (int l = 0; l < count; l++) {
		texture_size_bytes += width * height * 4;
		glTexImage2D(GL_TEXTURE_2D, l, rt->color_internal_format, width, height, 0, rt->color_format, rt->color_type, nullptr);
		width = MAX(1, (width / 2));
		height = MAX(1, (height / 2));
	}

	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_BASE_LEVEL, 0);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, count - 1);

	glGenFramebuffers(1, &rt->backbuffer_fbo);
	glBindFramebuffer(GL_FRAMEBUFFER, rt->backbuffer_fbo);

	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, rt->backbuffer, 0);

	GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
	if (status != GL_FRAMEBUFFER_COMPLETE) {
		PRINT_WARNING_ONCE("Cannot allocate RenderTarget backbuffer. Status: " + get_framebuffer_error(status));
		glBindFramebuffer(GL_FRAMEBUFFER, system_fbo);
		return;
	}
	GLES3::Utilities::get_singleton()->texture_allocated_data(rt->backbuffer, texture_size_bytes, "Render target backbuffer color texture");

	// Initialize all levels to clear black.
	for (int j = 0; j < count; j++) {
		glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, rt->backbuffer, j);
		glClearColor(0.0, 0.0, 0.0, 0.0);
		glClear(GL_COLOR_BUFFER_BIT);
	}

	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, rt->backbuffer, 0);

	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}

void TextureStorage::_clear_render_target(RenderTarget *rt) {
	// there is nothing else to clear when DIRECT_TO_SCREEN is used
	if (rt->direct_to_screen) {
		return;
	}

	for (KeyValue<uint32_t, GLuint> &E : rt->overridden.velocity_fbo_cache) {
		glDeleteFramebuffers(1, &E.value);
	}
	rt->overridden.velocity_fbo_cache.clear();
	rt->overridden.velocity_fbo = 0;

	// Dispose of the cached fbo's and the allocated textures
	for (KeyValue<uint32_t, RenderTarget::RTOverridden::FBOCacheEntry> &E : rt->overridden.fbo_cache) {
		glDeleteTextures(E.value.allocated_textures.size(), E.value.allocated_textures.ptr());
		// Don't delete the current FBO, we'll do that a couple lines down.
		if (E.value.fbo != rt->fbo) {
			glDeleteFramebuffers(1, &E.value.fbo);
		}
	}
	rt->overridden.fbo_cache.clear();

	if (rt->fbo) {
		glDeleteFramebuffers(1, &rt->fbo);
		rt->fbo = 0;
	}

	if (rt->overridden.color.is_null()) {
		if (rt->texture.is_valid()) {
			Texture *tex = get_texture(rt->texture);
			tex->alloc_height = 0;
			tex->alloc_width = 0;
			tex->width = 0;
			tex->height = 0;
			tex->active = false;
			tex->render_target = nullptr;
			tex->is_render_target = false;
			tex->gl_set_filter(RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_MAX);
			tex->gl_set_repeat(RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_MAX);
		}
	} else {
		Texture *tex = get_texture(rt->overridden.color);
		tex->render_target = nullptr;
		tex->is_render_target = false;
	}

	if (rt->overridden.color.is_valid()) {
		rt->overridden.color = RID();
	} else if (rt->color) {
		GLES3::Utilities::get_singleton()->texture_free_data(rt->color);
		if (rt->texture.is_valid()) {
			Texture *tex = get_texture(rt->texture);
			tex->tex_id = 0;
		}
	}
	rt->color = 0;

	if (rt->overridden.depth.is_valid()) {
		rt->overridden.depth = RID();
	} else if (rt->depth) {
		GLES3::Utilities::get_singleton()->texture_free_data(rt->depth);
	}
	rt->depth = 0;

	rt->overridden.is_overridden = false;

	if (rt->backbuffer_fbo != 0) {
		glDeleteFramebuffers(1, &rt->backbuffer_fbo);
		rt->backbuffer_fbo = 0;
	}
	if (rt->backbuffer != 0) {
		GLES3::Utilities::get_singleton()->texture_free_data(rt->backbuffer);
		rt->backbuffer = 0;
	}
	if (rt->backbuffer_depth != 0) {
		GLES3::Utilities::get_singleton()->texture_free_data(rt->backbuffer_depth);
		rt->backbuffer_depth = 0;
	}
	_render_target_clear_sdf(rt);
}

RID TextureStorage::render_target_create() {
	RID rid = render_target_owner.make_rid(RenderTarget());
	RenderTarget *rt = render_target_owner.get_or_null(rid);
	rt->self = rid;
	rt->used_in_frame = false;
	rt->clear_requested = false;

	Texture t;
	t.active = true;
	t.render_target = rt;
	t.is_render_target = true;

	rt->texture = texture_owner.make_rid(t);
	_update_render_target_color(rt);

	return rid;
}

void TextureStorage::render_target_free(RID in_rid) {
	RenderTarget *rt = render_target_owner.get_or_null(in_rid);
	_clear_render_target(rt);

	Texture *t = get_texture(rt->texture);
	if (t) {
		t->is_render_target = false;
		if (rt->overridden.color.is_null()) {
			texture_free(rt->texture);
		}
		//heap_delete(t);
	}
	render_target_owner.free(in_rid);
}

void TextureStorage::render_target_set_position(RID in_render_target, int in_x_arg, int in_y_arg) {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_IF_NULL(rt);

	rt->position = Point2i(in_x_arg, in_y_arg);
}

Point2i TextureStorage::render_target_get_position(RID in_render_target) const {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_VALUE_IF_NULL(rt, Point2i());

	return rt->position;
}

void TextureStorage::render_target_set_size(RID in_render_target, int in_width_arg, int in_height_arg, uint32_t in_view_count) {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_IF_NULL(rt);

	if (in_width_arg == rt->size.x && in_height_arg == rt->size.y && in_view_count == rt->view_count) {
		return;
	}
	if (rt->overridden.color.is_valid()) {
		return;
	}

	_clear_render_target(rt);

	rt->size = Size2i(in_width_arg, in_height_arg);
	rt->view_count = in_view_count;

	_update_render_target_color(rt);
}

// TODO: convert to Size2i internally
Size2i TextureStorage::render_target_get_size(RID in_render_target) const {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_VALUE_IF_NULL(rt, Size2i());

	return rt->size;
}

void TextureStorage::render_target_set_override(RID in_render_target, RID in_color_texture, RID in_depth_texture, RID in_velocity_texture, RID in_velocity_depth_texture) {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_IF_NULL(rt);
	RETURN_IF(rt->direct_to_screen);

	// Remember what our current color output is.
	RID was_color_texture = render_target_get_texture(in_render_target);

	bool create_new_color_fbo = true;
	bool create_new_velocity_fbo = true;
	bool needs_clear = !rt->overridden.is_overridden;

	if (rt->overridden.color == in_color_texture && rt->overridden.depth == in_depth_texture && rt->overridden.velocity == in_velocity_texture && rt->overridden.velocity_depth == in_velocity_depth_texture) {
		return;
	}

	if (in_color_texture.is_null() && in_depth_texture.is_null()) {
		// Set this back to our default textures.
		if (was_color_texture.is_valid()) {
			texture_remap_proxies(was_color_texture, rt->texture);
		}

		_clear_render_target(rt);
		_update_render_target_color(rt);
		create_new_color_fbo = false;
		needs_clear = false;
	}

	if (needs_clear) {
		_clear_render_target(rt);
	}

	rt->overridden.color = in_color_texture;
	rt->overridden.depth = in_depth_texture;
	rt->overridden.depth_has_stencil = in_depth_texture.is_null();
	rt->overridden.velocity = in_velocity_texture;
	rt->overridden.velocity_depth = in_velocity_depth_texture;
	rt->overridden.is_overridden = in_color_texture.is_valid() || in_depth_texture.is_valid() || in_velocity_texture.is_valid() || in_velocity_depth_texture.is_valid();

	// Update to our new color output.
	RID new_color_texture = render_target_get_texture(in_render_target);
	if (was_color_texture.is_valid() && new_color_texture.is_valid()) {
		texture_remap_proxies(was_color_texture, new_color_texture);
	}

	uint32_t hash_key = hash_murmur3_one_64(in_color_texture.get_id());
	hash_key = hash_murmur3_one_64(in_depth_texture.get_id(), hash_key);
	hash_key = hash_fmix32(hash_key);

	RBMap<uint32_t, RenderTarget::RTOverridden::FBOCacheEntry>::Element *cache;
	if ((cache = rt->overridden.fbo_cache.find(hash_key)) != nullptr) {
		rt->fbo = cache->get().fbo;
		rt->color = cache->get().color;
		rt->depth = cache->get().depth;
		rt->depth_has_stencil = cache->get().depth_has_stencil;
		rt->size = cache->get().size;
		create_new_color_fbo = false;
	}

	uint32_t velocity_hash_key = hash_murmur3_one_64(in_velocity_texture.get_id());
	velocity_hash_key = hash_murmur3_one_64(in_velocity_depth_texture.get_id(), velocity_hash_key);
	velocity_hash_key = hash_fmix32(velocity_hash_key);

	RBMap<uint32_t, GLuint>::Element *fbo = rt->overridden.velocity_fbo_cache.find(velocity_hash_key);
	if (fbo != nullptr) {
		rt->overridden.velocity_fbo = fbo->get();
		create_new_velocity_fbo = false;
	}

	if (in_velocity_texture.is_null()) {
		for (KeyValue<uint32_t, GLuint> &E : rt->overridden.velocity_fbo_cache) {
			glDeleteFramebuffers(1, &E.value);
		}

		rt->overridden.velocity_fbo_cache.clear();
		rt->overridden.velocity_fbo = 0;
		create_new_velocity_fbo = false;
	}

	if (create_new_color_fbo) {
		_update_render_target_color(rt);

		RenderTarget::RTOverridden::FBOCacheEntry new_entry;
		new_entry.fbo = rt->fbo;
		new_entry.color = rt->color;
		new_entry.depth = rt->depth;
		new_entry.size = rt->size;
		// Keep track of any textures we had to allocate because they weren't overridden.
		if (in_color_texture.is_null()) {
			new_entry.allocated_textures.push_back(rt->color);
		}
		if (in_depth_texture.is_null()) {
			new_entry.allocated_textures.push_back(rt->depth);
		}
		rt->overridden.fbo_cache.insert(hash_key, new_entry);
	}

	if (create_new_velocity_fbo) {
		_update_render_target_velocity(rt);
		rt->overridden.velocity_fbo_cache.insert(velocity_hash_key, rt->overridden.velocity_fbo);
	}
}

RID TextureStorage::render_target_get_override_color(RID in_render_target) const {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_VALUE_IF_NULL(rt, RID());

	return rt->overridden.color;
}

RID TextureStorage::render_target_get_override_depth(RID in_render_target) const {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_VALUE_IF_NULL(rt, RID());

	return rt->overridden.depth;
}

RID TextureStorage::render_target_get_override_velocity(RID in_render_target) const {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_VALUE_IF_NULL(rt, RID());

	return rt->overridden.velocity;
}

RID TextureStorage::render_target_get_override_velocity_depth(RID in_render_target) const {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_VALUE_IF_NULL(rt, RID());

	return rt->overridden.velocity_depth;
}

void TextureStorage::render_target_set_render_region(RID in_render_target, const Rect2i &in_render_region) {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_IF_NULL(rt);

	rt->render_region = in_render_region;
}

Rect2i TextureStorage::render_target_get_render_region(RID in_render_target) const {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_VALUE_IF_NULL(rt, Rect2i());

	return rt->render_region;
}

RID TextureStorage::render_target_get_texture(RID in_render_target) {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_VALUE_IF_NULL(rt, RID());

	if (rt->overridden.color.is_valid()) {
		return rt->overridden.color;
	}

	return rt->texture;
}

void TextureStorage::render_target_set_velocity_target_size(RID in_render_target, const Size2i &in_target_size) {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_IF_NULL(rt);

	rt->velocity_target_size = in_target_size;
}

Size2i TextureStorage::render_target_get_velocity_target_size(RID in_render_target) const {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_VALUE_IF_NULL(rt, Size2i(0, 0));

	return rt->velocity_target_size;
}

void TextureStorage::render_target_set_transparent(RID in_render_target, bool in_transparent) {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_IF_NULL(rt);

	rt->is_transparent = in_transparent;

	if (rt->overridden.color.is_null()) {
		_clear_render_target(rt);
		_update_render_target_color(rt);
	}
}

bool TextureStorage::render_target_get_transparent(RID in_render_target) const {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_VALUE_IF_NULL(rt, false);

	return rt->is_transparent;
}

void TextureStorage::render_target_set_direct_to_screen(RID in_render_target, bool in_direct_to_screen) {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_IF_NULL(rt);

	if (in_direct_to_screen == rt->direct_to_screen) {
		return;
	}
	// When setting DIRECT_TO_SCREEN, you need to clear before the value is set, but allocate after as
	// those functions change how they operate depending on the value of DIRECT_TO_SCREEN
	_clear_render_target(rt);
	rt->direct_to_screen = in_direct_to_screen;
	if (rt->direct_to_screen) {
		rt->overridden.color = RID();
		rt->overridden.depth = RID();
		rt->overridden.velocity = RID();
		rt->overridden.velocity_depth = RID();
	}
	_update_render_target_color(rt);
}

bool TextureStorage::render_target_get_direct_to_screen(RID in_render_target) const {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_VALUE_IF_NULL(rt, false);

	return rt->direct_to_screen;
}

bool TextureStorage::render_target_was_used(RID in_render_target) const {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_VALUE_IF_NULL(rt, false);

	return rt->used_in_frame;
}

void TextureStorage::render_target_clear_used(RID in_render_target) {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_IF_NULL(rt);

	rt->used_in_frame = false;
}

void TextureStorage::render_target_set_msaa(RID in_render_target, RenderingSystemEnums::ViewportMSAA in_msaa) {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_IF_NULL(rt);
	RETURN_IF(rt->direct_to_screen);
	if (in_msaa == rt->msaa) {
		return;
	}

	PRINT_WARNING("2D MSAA is not yet supported for GLES3.");

	if (rt->overridden.color.is_null()) {
		_clear_render_target(rt);
		rt->msaa = in_msaa;
		_update_render_target_color(rt);
	}
}

RenderingSystemEnums::ViewportMSAA TextureStorage::render_target_get_msaa(RID in_render_target) const {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_VALUE_IF_NULL(rt, RenderingSystemEnums::VIEWPORT_MSAA_DISABLED);

	return rt->msaa;
}

void TextureStorage::render_target_set_use_hdr(RID in_render_target, bool in_use_hdr_2d) {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_IF_NULL(rt);
	RETURN_IF(rt->direct_to_screen);
	if (in_use_hdr_2d == rt->hdr) {
		return;
	}

	if (rt->overridden.color.is_null()) {
		_clear_render_target(rt);
		rt->hdr = in_use_hdr_2d;
		_update_render_target_color(rt);
	}
}

bool TextureStorage::render_target_is_using_hdr(RID in_render_target) const {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_VALUE_IF_NULL(rt, false);

	return rt->hdr;
}

GLuint TextureStorage::render_target_get_color_internal_format(RID in_render_target) const {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_VALUE_IF_NULL(rt, GL_RGBA8);

	return rt->color_internal_format;
}

GLuint TextureStorage::render_target_get_color_format(RID in_render_target) const {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_VALUE_IF_NULL(rt, GL_RGBA);

	return rt->color_format;
}

GLuint TextureStorage::render_target_get_color_type(RID in_render_target) const {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_VALUE_IF_NULL(rt, GL_UNSIGNED_BYTE);

	return rt->color_type;
}

uint32_t TextureStorage::render_target_get_color_format_size(RID in_render_target) const {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_VALUE_IF_NULL(rt, 4);

	return rt->color_format_size;
}

void TextureStorage::render_target_request_clear(RID in_render_target, const Color &in_clear_color) {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_IF_NULL(rt);
	rt->clear_requested = true;
	rt->clear_color = in_clear_color;
}

bool TextureStorage::render_target_is_clear_requested(RID in_render_target) {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_VALUE_IF_NULL(rt, false);
	return rt->clear_requested;
}
Color TextureStorage::render_target_get_clear_request_color(RID in_render_target) {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_VALUE_IF_NULL(rt, Color());
	return rt->clear_color;
}

void TextureStorage::render_target_disable_clear_request(RID in_render_target) {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_IF_NULL(rt);
	rt->clear_requested = false;
}

void TextureStorage::render_target_do_clear_request(RID in_render_target) {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_IF_NULL(rt);
	if (!rt->clear_requested) {
		return;
	}
	glBindFramebuffer(GL_FRAMEBUFFER, rt->fbo);

	glClearBufferfv(GL_COLOR, 0, rt->clear_color.as_float4_buffer());
	rt->clear_requested = false;
	glBindFramebuffer(GL_FRAMEBUFFER, system_fbo);
}

GLuint TextureStorage::render_target_get_fbo(RID in_render_target) const {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_VALUE_IF_NULL(rt, 0);

	return rt->fbo;
}

GLuint TextureStorage::render_target_get_color(RID in_render_target) const {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_VALUE_IF_NULL(rt, 0);

	if (rt->overridden.color.is_valid()) {
		Texture *texture = get_texture(rt->overridden.color);
		RETURN_VALUE_IF_NULL(texture, 0);

		return texture->tex_id;
	} else {
		return rt->color;
	}
}

GLuint TextureStorage::render_target_get_depth(RID in_render_target) const {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_VALUE_IF_NULL(rt, 0);

	if (rt->overridden.depth.is_valid()) {
		Texture *texture = get_texture(rt->overridden.depth);
		RETURN_VALUE_IF_NULL(texture, 0);

		return texture->tex_id;
	} else {
		return rt->depth;
	}
}

bool TextureStorage::render_target_get_depth_has_stencil(RID in_render_target) const {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_VALUE_IF_NULL(rt, false);

	return rt->depth_has_stencil;
}

void TextureStorage::render_target_set_reattach_textures(RID in_render_target, bool in_reattach_textures) const {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_IF_NULL(rt);

	rt->reattach_textures = in_reattach_textures;
}

bool TextureStorage::render_target_is_reattach_textures(RID in_render_target) const {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_VALUE_IF_NULL(rt, false);

	return rt->reattach_textures;
}

void TextureStorage::render_target_set_sdf_size_and_scale(RID in_render_target, RenderingSystemEnums::ViewportSDFOversize in_size_arg, RenderingSystemEnums::ViewportSDFScale in_scale) {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_IF_NULL(rt);
	if (rt->sdf_oversize == in_size_arg && rt->sdf_scale == in_scale) {
		return;
	}

	rt->sdf_oversize = in_size_arg;
	rt->sdf_scale = in_scale;

	_render_target_clear_sdf(rt);
}

Rect2i TextureStorage::_render_target_get_sdf_rect(const RenderTarget *rt) const {
	Size2i margin;
	int scale;
	switch (rt->sdf_oversize) {
		case RenderingSystemEnums::VIEWPORT_SDF_OVERSIZE_100_PERCENT: {
			scale = 100;
		} break;
		case RenderingSystemEnums::VIEWPORT_SDF_OVERSIZE_120_PERCENT: {
			scale = 120;
		} break;
		case RenderingSystemEnums::VIEWPORT_SDF_OVERSIZE_150_PERCENT: {
			scale = 150;
		} break;
		case RenderingSystemEnums::VIEWPORT_SDF_OVERSIZE_200_PERCENT: {
			scale = 200;
		} break;
		default: {
			PRINT_ERROR("Invalid viewport SDF oversize, defaulting to 100%.");
			scale = 100;
		} break;
	}

	margin = (rt->size * scale / 100) - rt->size;

	Rect2i r(Vector2i(), rt->size);
	r.position -= margin;
	r.size += margin * 2;

	return r;
}

Rect2i TextureStorage::render_target_get_sdf_rect(RID in_render_target) const {
	const RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_VALUE_IF_NULL(rt, Rect2i());

	return _render_target_get_sdf_rect(rt);
}

void TextureStorage::render_target_mark_sdf_enabled(RID in_render_target, bool in_enabled) {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_IF_NULL(rt);

	rt->sdf_enabled = in_enabled;
}

bool TextureStorage::render_target_is_sdf_enabled(RID in_render_target) const {
	const RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_VALUE_IF_NULL(rt, false);

	return rt->sdf_enabled;
}

GLuint TextureStorage::render_target_get_sdf_texture(RID in_render_target) {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_VALUE_IF_NULL(rt, 0);
	if (rt->sdf_texture_read == 0) {
		Texture *texture = texture_owner.get_or_null(default_gl_textures[DEFAULT_GL_TEXTURE_BLACK]);
		return texture->tex_id;
	}

	return rt->sdf_texture_read;
}

void TextureStorage::_render_target_allocate_sdf(RenderTarget *rt) {
	RETURN_IF(rt->sdf_texture_write_fb != 0);

	Size2i size = _render_target_get_sdf_rect(rt).size;

	glGenTextures(1, &rt->sdf_texture_write);
	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, rt->sdf_texture_write);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, size.width, size.height, 0, GL_RED, GL_UNSIGNED_BYTE, nullptr);
	GLES3::Utilities::get_singleton()->texture_allocated_data(rt->sdf_texture_write, size.width * size.height, "SDF texture");
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_BASE_LEVEL, 0);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 1);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

	glGenFramebuffers(1, &rt->sdf_texture_write_fb);
	glBindFramebuffer(GL_FRAMEBUFFER, rt->sdf_texture_write_fb);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, rt->sdf_texture_write, 0);

	int scale;
	switch (rt->sdf_scale) {
		case RenderingSystemEnums::VIEWPORT_SDF_SCALE_100_PERCENT: {
			scale = 100;
		} break;
		case RenderingSystemEnums::VIEWPORT_SDF_SCALE_50_PERCENT: {
			scale = 50;
		} break;
		case RenderingSystemEnums::VIEWPORT_SDF_SCALE_25_PERCENT: {
			scale = 25;
		} break;
		default: {
			PRINT_ERROR("Invalid viewport SDF scale, defaulting to 100%.");
			scale = 100;
		} break;
	}

	rt->process_size = size * scale / 100;
	rt->process_size = rt->process_size.maxi(1);

	glGenTextures(2, rt->sdf_texture_process);
	glBindTexture(GL_TEXTURE_2D, rt->sdf_texture_process[0]);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RG16I, rt->process_size.width, rt->process_size.height, 0, GL_RG_INTEGER, GL_SHORT, nullptr);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_BASE_LEVEL, 0);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 1);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	GLES3::Utilities::get_singleton()->texture_allocated_data(rt->sdf_texture_process[0], rt->process_size.width * rt->process_size.height * 4, "SDF process texture[0]");

	glBindTexture(GL_TEXTURE_2D, rt->sdf_texture_process[1]);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RG16I, rt->process_size.width, rt->process_size.height, 0, GL_RG_INTEGER, GL_SHORT, nullptr);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_BASE_LEVEL, 0);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 1);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	GLES3::Utilities::get_singleton()->texture_allocated_data(rt->sdf_texture_process[1], rt->process_size.width * rt->process_size.height * 4, "SDF process texture[1]");

	glGenTextures(1, &rt->sdf_texture_read);
	glBindTexture(GL_TEXTURE_2D, rt->sdf_texture_read);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, rt->process_size.width, rt->process_size.height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_BASE_LEVEL, 0);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 1);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	GLES3::Utilities::get_singleton()->texture_allocated_data(rt->sdf_texture_read, rt->process_size.width * rt->process_size.height * 4, "SDF texture (read)");
}

void TextureStorage::_render_target_clear_sdf(RenderTarget *rt) {
	if (rt->sdf_texture_write_fb != 0) {
		GLES3::Utilities::get_singleton()->texture_free_data(rt->sdf_texture_read);
		GLES3::Utilities::get_singleton()->texture_free_data(rt->sdf_texture_write);
		GLES3::Utilities::get_singleton()->texture_free_data(rt->sdf_texture_process[0]);
		GLES3::Utilities::get_singleton()->texture_free_data(rt->sdf_texture_process[1]);

		glDeleteFramebuffers(1, &rt->sdf_texture_write_fb);
		rt->sdf_texture_read = 0;
		rt->sdf_texture_write = 0;
		rt->sdf_texture_process[0] = 0;
		rt->sdf_texture_process[1] = 0;
		rt->sdf_texture_write_fb = 0;
	}
}

GLuint TextureStorage::render_target_get_sdf_framebuffer(RID in_render_target) {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_VALUE_IF_NULL(rt, 0);

	if (rt->sdf_texture_write_fb == 0) {
		_render_target_allocate_sdf(rt);
	}

	return rt->sdf_texture_write_fb;
}
void TextureStorage::render_target_sdf_process(RID in_render_target) {
	CopyEffects *copy_effects = CopyEffects::get_singleton();

	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_IF_NULL(rt);
	RETURN_IF(rt->sdf_texture_write_fb == 0);

	Rect2i r = _render_target_get_sdf_rect(rt);

	Size2i size = r.size;
	int32_t shift = 0;

	bool shrink = false;

	switch (rt->sdf_scale) {
		case RenderingSystemEnums::VIEWPORT_SDF_SCALE_50_PERCENT: {
			size[0] >>= 1;
			size[1] >>= 1;
			shift = 1;
			shrink = true;
		} break;
		case RenderingSystemEnums::VIEWPORT_SDF_SCALE_25_PERCENT: {
			size[0] >>= 2;
			size[1] >>= 2;
			shift = 2;
			shrink = true;
		} break;
		default: {
		};
	}

	GLuint temp_fb;
	glGenFramebuffers(1, &temp_fb);
	glBindFramebuffer(GL_FRAMEBUFFER, temp_fb);

	// Load
	CanvasSdfShaderGLES3::ShaderVariant variant = shrink ? CanvasSdfShaderGLES3::MODE_LOAD_SHRINK : CanvasSdfShaderGLES3::MODE_LOAD;
	bool success = sdf_shader.shader.version_bind_shader(sdf_shader.shader_version, variant);
	if (!success) {
		return;
	}

	sdf_shader.shader.version_set_uniform(CanvasSdfShaderGLES3::BASE_SIZE, r.size, sdf_shader.shader_version, variant);
	sdf_shader.shader.version_set_uniform(CanvasSdfShaderGLES3::SIZE, size, sdf_shader.shader_version, variant);
	sdf_shader.shader.version_set_uniform(CanvasSdfShaderGLES3::STRIDE, 0, sdf_shader.shader_version, variant);
	sdf_shader.shader.version_set_uniform(CanvasSdfShaderGLES3::SHIFT, shift, sdf_shader.shader_version, variant);

	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, rt->sdf_texture_write);

	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, rt->sdf_texture_process[0], 0);
	glViewport(0, 0, size.width, size.height);
	glEnable(GL_SCISSOR_TEST);
	glScissor(0, 0, size.width, size.height);

	copy_effects->draw_screen_triangle();

	// Process

	int stride = Math::nearest_power_of_2_templated(MAX(size.width, size.height) / 2);

	variant = CanvasSdfShaderGLES3::MODE_PROCESS;
	success = sdf_shader.shader.version_bind_shader(sdf_shader.shader_version, variant);
	if (!success) {
		return;
	}

	sdf_shader.shader.version_set_uniform(CanvasSdfShaderGLES3::BASE_SIZE, r.size, sdf_shader.shader_version, variant);
	sdf_shader.shader.version_set_uniform(CanvasSdfShaderGLES3::SIZE, size, sdf_shader.shader_version, variant);
	sdf_shader.shader.version_set_uniform(CanvasSdfShaderGLES3::STRIDE, stride, sdf_shader.shader_version, variant);
	sdf_shader.shader.version_set_uniform(CanvasSdfShaderGLES3::SHIFT, shift, sdf_shader.shader_version, variant);

	bool swap = false;

	//jumpflood
	while (stride > 0) {
		glBindTexture(GL_TEXTURE_2D, 0);
		glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, rt->sdf_texture_process[swap ? 0 : 1], 0);
		glBindTexture(GL_TEXTURE_2D, rt->sdf_texture_process[swap ? 1 : 0]);

		sdf_shader.shader.version_set_uniform(CanvasSdfShaderGLES3::STRIDE, stride, sdf_shader.shader_version, variant);

		copy_effects->draw_screen_triangle();

		stride /= 2;
		swap = !swap;
	}

	// Store
	variant = shrink ? CanvasSdfShaderGLES3::MODE_STORE_SHRINK : CanvasSdfShaderGLES3::MODE_STORE;
	success = sdf_shader.shader.version_bind_shader(sdf_shader.shader_version, variant);
	if (!success) {
		return;
	}

	sdf_shader.shader.version_set_uniform(CanvasSdfShaderGLES3::BASE_SIZE, r.size, sdf_shader.shader_version, variant);
	sdf_shader.shader.version_set_uniform(CanvasSdfShaderGLES3::SIZE, size, sdf_shader.shader_version, variant);
	sdf_shader.shader.version_set_uniform(CanvasSdfShaderGLES3::STRIDE, stride, sdf_shader.shader_version, variant);
	sdf_shader.shader.version_set_uniform(CanvasSdfShaderGLES3::SHIFT, shift, sdf_shader.shader_version, variant);

	glBindTexture(GL_TEXTURE_2D, 0);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, rt->sdf_texture_read, 0);
	glBindTexture(GL_TEXTURE_2D, rt->sdf_texture_process[swap ? 1 : 0]);

	copy_effects->draw_screen_triangle();

	glBindTexture(GL_TEXTURE_2D, 0);
	glBindFramebuffer(GL_FRAMEBUFFER, system_fbo);
	glDeleteFramebuffers(1, &temp_fb);
	glDisable(GL_SCISSOR_TEST);
}

void TextureStorage::render_target_copy_to_back_buffer(RID in_render_target, const Rect2i &in_region_arg, bool in_gen_mipmaps) {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_IF_NULL(rt);
	RETURN_IF(rt->direct_to_screen);

	if (rt->backbuffer_fbo == 0) {
		_create_render_target_backbuffer(rt);
	}

	Rect2i region;
	if (in_region_arg == Rect2i()) {
		region.size = rt->size;
	} else {
		region = Rect2i(Size2i(), rt->size).intersection(in_region_arg);
		if (region.size == Size2i()) {
			return; //nothing to do
		}
	}

	glDisable(GL_BLEND);
	// Single texture copy for backbuffer.
	glBindFramebuffer(GL_FRAMEBUFFER, rt->backbuffer_fbo);
	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, rt->color);
	Rect2 normalized_region = region;
	normalized_region.position = normalized_region.position / Size2(rt->size);
	normalized_region.size = normalized_region.size / Size2(rt->size);
	GLES3::CopyEffects::get_singleton()->copy_to_and_from_rect(normalized_region);

	if (in_gen_mipmaps) {
		GLES3::CopyEffects::get_singleton()->gaussian_blur(rt->backbuffer, rt->mipmap_count, region, rt->size);
		glBindFramebuffer(GL_FRAMEBUFFER, rt->backbuffer_fbo);
	}

	glEnable(GL_BLEND); // 2D starts with blend enabled.
}

void TextureStorage::render_target_clear_back_buffer(RID in_render_target, const Rect2i &in_region_arg, const Color &in_color) {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_IF_NULL(rt);
	RETURN_IF(rt->direct_to_screen);

	if (rt->backbuffer_fbo == 0) {
		_create_render_target_backbuffer(rt);
	}

	Rect2i region;
	if (in_region_arg == Rect2i()) {
		// Just do a full screen clear;
		glBindFramebuffer(GL_FRAMEBUFFER, rt->backbuffer_fbo);
		glClearColor(in_color.r, in_color.g, in_color.b, in_color.a);
		glClear(GL_COLOR_BUFFER_BIT);
	} else {
		region = Rect2i(Size2i(), rt->size).intersection(in_region_arg);
		if (region.size == Size2i()) {
			return; //nothing to do
		}
		glBindFramebuffer(GL_FRAMEBUFFER, rt->backbuffer_fbo);
		GLES3::CopyEffects::get_singleton()->set_color(in_color, region);
	}
}

void TextureStorage::render_target_gen_back_buffer_mipmaps(RID in_render_target, const Rect2i &in_region_arg) {
	RenderTarget *rt = render_target_owner.get_or_null(in_render_target);
	RETURN_IF_NULL(rt);

	if (rt->backbuffer_fbo == 0) {
		_create_render_target_backbuffer(rt);
	}

	Rect2i region;
	if (in_region_arg == Rect2i()) {
		region.size = rt->size;
	} else {
		region = Rect2i(Size2i(), rt->size).intersection(in_region_arg);
		if (region.size == Size2i()) {
			return; //nothing to do
		}
	}
	glDisable(GL_BLEND);
	GLES3::CopyEffects::get_singleton()->gaussian_blur(rt->backbuffer, rt->mipmap_count, region, rt->size);
	glEnable(GL_BLEND); // 2D starts with blend enabled.

	glBindFramebuffer(GL_FRAMEBUFFER, rt->backbuffer_fbo);
}

#endif // GLES3_ENABLED
