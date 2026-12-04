/**************************************************************************/
/*  texture_storage.h                                                     */

#pragma once

#ifdef GLES3_ENABLED

#include "backends/opengl/shaders/canvas_sdf.glsl.gen.h"
#include "backends/opengl/storage/config.h"
#include "core/containers/paged_array.h"
#include "core/containers/rb_map.h"
#include "core/containers/rid_owner.h"
#include "core/io/image.h"
#include "core/math/transform_spatial.h"
#include "systems/rendering/rendering_system_enums.h"
#include "systems/rendering/rendering_system_types.h"
#include "systems/rendering/storage/texture_storage.h"
#include "systems/rendering/storage/utilities.h"

#include <platform_gl.h>

namespace GLES3 {

#define _GL_TEXTURE_MAX_ANISOTROPY_EXT 0x84FE
#define _GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT 0x84FF

#define _EXT_COMPRESSED_RGB_S3TC_DXT1_EXT 0x83F0
#define _EXT_COMPRESSED_RGBA_S3TC_DXT1_EXT 0x83F1
#define _EXT_COMPRESSED_RGBA_S3TC_DXT3_EXT 0x83F2
#define _EXT_COMPRESSED_RGBA_S3TC_DXT5_EXT 0x83F3

#define _EXT_COMPRESSED_RED_RGTC1_EXT 0x8DBB
#define _EXT_COMPRESSED_RED_RGTC1 0x8DBB
#define _EXT_COMPRESSED_SIGNED_RED_RGTC1 0x8DBC
#define _EXT_COMPRESSED_RG_RGTC2 0x8DBD
#define _EXT_COMPRESSED_SIGNED_RG_RGTC2 0x8DBE
#define _EXT_COMPRESSED_SIGNED_RED_RGTC1_EXT 0x8DBC
#define _EXT_COMPRESSED_RED_GREEN_RGTC2_EXT 0x8DBD
#define _EXT_COMPRESSED_SIGNED_RED_GREEN_RGTC2_EXT 0x8DBE
#define _EXT_ETC1_RGB8_OES 0x8D64

#define _EXT_COMPRESSED_RGBA_BPTC_UNORM 0x8E8C
#define _EXT_COMPRESSED_SRGB_ALPHA_BPTC_UNORM 0x8E8D
#define _EXT_COMPRESSED_RGB_BPTC_SIGNED_FLOAT 0x8E8E
#define _EXT_COMPRESSED_RGB_BPTC_UNSIGNED_FLOAT 0x8E8F

#define _EXT_COMPRESSED_R11_EAC 0x9270
#define _EXT_COMPRESSED_SIGNED_R11_EAC 0x9271
#define _EXT_COMPRESSED_RG11_EAC 0x9272
#define _EXT_COMPRESSED_SIGNED_RG11_EAC 0x9273
#define _EXT_COMPRESSED_RGB8_ETC2 0x9274
#define _EXT_COMPRESSED_SRGB8_ETC2 0x9275
#define _EXT_COMPRESSED_RGB8_PUNCHTHROUGH_ALPHA1_ETC2 0x9276
#define _EXT_COMPRESSED_SRGB8_PUNCHTHROUGH_ALPHA1_ETC2 0x9277
#define _EXT_COMPRESSED_RGBA8_ETC2_EAC 0x9278
#define _EXT_COMPRESSED_SRGB8_ALPHA8_ETC2_EAC 0x9279

#define _EXT_COMPRESSED_RGBA_ASTC_4x4_KHR 0x93B0
#define _EXT_COMPRESSED_RGBA_ASTC_5x4_KHR 0x93B1
#define _EXT_COMPRESSED_RGBA_ASTC_5x5_KHR 0x93B2
#define _EXT_COMPRESSED_RGBA_ASTC_6x5_KHR 0x93B3
#define _EXT_COMPRESSED_RGBA_ASTC_6x6_KHR 0x93B4
#define _EXT_COMPRESSED_RGBA_ASTC_8x5_KHR 0x93B5
#define _EXT_COMPRESSED_RGBA_ASTC_8x6_KHR 0x93B6
#define _EXT_COMPRESSED_RGBA_ASTC_8x8_KHR 0x93B7
#define _EXT_COMPRESSED_RGBA_ASTC_10x5_KHR 0x93B8
#define _EXT_COMPRESSED_RGBA_ASTC_10x6_KHR 0x93B9
#define _EXT_COMPRESSED_RGBA_ASTC_10x8_KHR 0x93BA
#define _EXT_COMPRESSED_RGBA_ASTC_10x10_KHR 0x93BB
#define _EXT_COMPRESSED_RGBA_ASTC_12x10_KHR 0x93BC
#define _EXT_COMPRESSED_RGBA_ASTC_12x12_KHR 0x93BD

#define _EXT_COMPRESSED_SRGB8_ALPHA8_ASTC_4x4_KHR 0x93D0
#define _EXT_COMPRESSED_SRGB8_ALPHA8_ASTC_5x4_KHR 0x93D1
#define _EXT_COMPRESSED_SRGB8_ALPHA8_ASTC_5x5_KHR 0x93D2
#define _EXT_COMPRESSED_SRGB8_ALPHA8_ASTC_6x5_KHR 0x93D3
#define _EXT_COMPRESSED_SRGB8_ALPHA8_ASTC_6x6_KHR 0x93D4
#define _EXT_COMPRESSED_SRGB8_ALPHA8_ASTC_8x5_KHR 0x93D5
#define _EXT_COMPRESSED_SRGB8_ALPHA8_ASTC_8x6_KHR 0x93D6
#define _EXT_COMPRESSED_SRGB8_ALPHA8_ASTC_8x8_KHR 0x93D7
#define _EXT_COMPRESSED_SRGB8_ALPHA8_ASTC_10x5_KHR 0x93D8
#define _EXT_COMPRESSED_SRGB8_ALPHA8_ASTC_10x6_KHR 0x93D9
#define _EXT_COMPRESSED_SRGB8_ALPHA8_ASTC_10x8_KHR 0x93DA
#define _EXT_COMPRESSED_SRGB8_ALPHA8_ASTC_10x10_KHR 0x93DB
#define _EXT_COMPRESSED_SRGB8_ALPHA8_ASTC_12x10_KHR 0x93DC
#define _EXT_COMPRESSED_SRGB8_ALPHA8_ASTC_12x12_KHR 0x93DD

#define _GL_TEXTURE_EXTERNAL_OES 0x8D65

#define _EXT_TEXTURE_CUBE_MAP_SEAMLESS 0x884F

#define _EXT_R16 0x822A
#define _EXT_RG16 0x822C
#define _EXT_RGB16 0x8054
#define _EXT_RGBA16 0x805B

enum DefaultGLTexture {
	DEFAULT_GL_TEXTURE_WHITE,
	DEFAULT_GL_TEXTURE_BLACK,
	DEFAULT_GL_TEXTURE_TRANSPARENT,
	DEFAULT_GL_TEXTURE_NORMAL,
	DEFAULT_GL_TEXTURE_ANISO,
	DEFAULT_GL_TEXTURE_DEPTH,
	DEFAULT_GL_TEXTURE_CUBEMAP_BLACK,
	//DEFAULT_GL_TEXTURE_CUBEMAP_ARRAY_BLACK, // Cubemap Arrays not supported in GL 3.3 or GL ES 3.0
	DEFAULT_GL_TEXTURE_CUBEMAP_WHITE,
	DEFAULT_GL_TEXTURE_CUBEMAP_TRANSPARENT,
	DEFAULT_GL_TEXTURE_3D_WHITE,
	DEFAULT_GL_TEXTURE_3D_BLACK,
	DEFAULT_GL_TEXTURE_3D_TRANSPARENT,
	DEFAULT_GL_TEXTURE_2D_ARRAY_WHITE,
	DEFAULT_GL_TEXTURE_2D_ARRAY_BLACK,
	DEFAULT_GL_TEXTURE_2D_ARRAY_TRANSPARENT,
	DEFAULT_GL_TEXTURE_2D_UINT,
	DEFAULT_GL_TEXTURE_EXT,
	DEFAULT_GL_TEXTURE_MAX
};

struct CanvasTexture {
	RID diffuse;
	RID normal_map;
	RID specular;
	Color specular_color = Color(1, 1, 1, 1);
	float shininess = 1.0;

	RenderingSystemEnums::CanvasItemTextureFilter texture_filter = RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_DEFAULT;
	RenderingSystemEnums::CanvasItemTextureRepeat texture_repeat = RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DEFAULT;
};

struct RenderTarget;

struct Texture {
	RID self;

	bool is_proxy = false;
	bool is_from_native_handle = false;
	bool is_render_target = false;

	RID proxy_to;
	LocalVector<RID> proxies;

	String path;
	int width = 0;
	int height = 0;
	int depth = 0;
	int mipmaps = 1;
	int layers = 1;
	int alloc_width = 0;
	int alloc_height = 0;
	Image::Format format = Image::FORMAT_R8;
	Image::Format real_format = Image::FORMAT_R8;

	enum Type {
		TYPE_2D,
		TYPE_LAYERED,
		TYPE_3D
	};

	Type type = TYPE_2D;
	RenderingSystemEnums::TextureLayeredType layered_type = RenderingSystemEnums::TEXTURE_LAYERED_2D_ARRAY;
	RenderingSystemEnums::TextureDrawableFormat drawable_type = RenderingSystemEnums::TEXTURE_DRAWABLE_FORMAT_RGBA8;

	GLenum target = GL_TEXTURE_2D;
	GLenum gl_format_cache = 0;
	GLenum gl_internal_format_cache = 0;
	GLenum gl_type_cache = 0;

	int total_data_size = 0;

	bool compressed = false;

	bool resize_to_po2 = false;

	bool active = false;
	GLuint tex_id = 0;

	uint16_t stored_cube_sides = 0;

	RenderTarget *render_target = nullptr;

	Ref<Image> image_cache_2d;
	Vector<Ref<Image>> image_cache_3d;

	bool redraw_if_visible = false;

	RenderingSystemTypes::TextureDetectCallback detect_3d_callback = nullptr;
	void *detect_3d_callback_ud = nullptr;

	RenderingSystemTypes::TextureDetectCallback detect_normal_callback = nullptr;
	void *detect_normal_callback_ud = nullptr;

	RenderingSystemTypes::TextureDetectRoughnessCallback detect_roughness_callback = nullptr;
	void *detect_roughness_callback_ud = nullptr;

	CanvasTexture *canvas_texture = nullptr;

	void copy_from(const Texture &o) {
		proxy_to = o.proxy_to;
		is_proxy = o.is_proxy;
		is_from_native_handle = o.is_from_native_handle;
		width = o.width;
		height = o.height;
		alloc_width = o.alloc_width;
		alloc_height = o.alloc_height;
		format = o.format;
		type = o.type;
		layered_type = o.layered_type;
		target = o.target;
		total_data_size = o.total_data_size;
		compressed = o.compressed;
		mipmaps = o.mipmaps;
		resize_to_po2 = o.resize_to_po2;
		active = o.active;
		tex_id = o.tex_id;
		stored_cube_sides = o.stored_cube_sides;
		render_target = o.render_target;
		is_render_target = o.is_render_target;
		redraw_if_visible = o.redraw_if_visible;
		detect_3d_callback = o.detect_3d_callback;
		detect_3d_callback_ud = o.detect_3d_callback_ud;
		detect_normal_callback = o.detect_normal_callback;
		detect_normal_callback_ud = o.detect_normal_callback_ud;
		detect_roughness_callback = o.detect_roughness_callback;
		detect_roughness_callback_ud = o.detect_roughness_callback_ud;
	}

	// texture state
	void gl_set_filter(RenderingSystemEnums::CanvasItemTextureFilter in_filter) {
		if (in_filter == state_filter) {
			return;
		}
		Config *config = Config::get_singleton();
		state_filter = in_filter;
		GLenum pmin = GL_NEAREST;
		GLenum pmag = GL_NEAREST;
		GLint max_lod = 0;
		GLfloat anisotropy = 1.0f;
		switch (state_filter) {
			case RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_NEAREST: {
				pmin = GL_NEAREST;
				pmag = GL_NEAREST;
				max_lod = 0;
			} break;
			case RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_LINEAR: {
				pmin = GL_LINEAR;
				pmag = GL_LINEAR;
				max_lod = 0;
			} break;
			case RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_NEAREST_WITH_MIPMAPS_ANISOTROPIC: {
				anisotropy = config->anisotropic_level;
			};
				[[fallthrough]];
			case RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_NEAREST_WITH_MIPMAPS: {
				pmag = GL_NEAREST;
				if (mipmaps <= 1) {
					pmin = GL_NEAREST;
					max_lod = 0;
				} else if (config->use_nearest_mip_filter) {
					pmin = GL_NEAREST_MIPMAP_NEAREST;
					max_lod = mipmaps - 1;
				} else {
					pmin = GL_NEAREST_MIPMAP_LINEAR;
					max_lod = mipmaps - 1;
				}
			} break;
			case RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_LINEAR_WITH_MIPMAPS_ANISOTROPIC: {
				anisotropy = config->anisotropic_level;
			};
				[[fallthrough]];
			case RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_LINEAR_WITH_MIPMAPS: {
				pmag = GL_LINEAR;
				if (mipmaps <= 1) {
					pmin = GL_LINEAR;
					max_lod = 0;
				} else if (config->use_nearest_mip_filter) {
					pmin = GL_LINEAR_MIPMAP_NEAREST;
					max_lod = mipmaps - 1;
				} else {
					pmin = GL_LINEAR_MIPMAP_LINEAR;
					max_lod = mipmaps - 1;
				}
			} break;
			default: {
				return;
			} break;
		}
		glTexParameteri(target, GL_TEXTURE_MIN_FILTER, pmin);
		glTexParameteri(target, GL_TEXTURE_MAG_FILTER, pmag);
		glTexParameteri(target, GL_TEXTURE_BASE_LEVEL, 0);
		glTexParameteri(target, GL_TEXTURE_MAX_LEVEL, max_lod);
		if (config->support_anisotropic_filter) {
			glTexParameterf(target, _GL_TEXTURE_MAX_ANISOTROPY_EXT, anisotropy);
		}
	}
	void gl_set_repeat(RenderingSystemEnums::CanvasItemTextureRepeat in_repeat) {
		if (in_repeat == state_repeat) {
			return;
		}
		state_repeat = in_repeat;
		GLenum prep = GL_CLAMP_TO_EDGE;
		switch (state_repeat) {
			case RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED: {
				prep = GL_CLAMP_TO_EDGE;
			} break;
			case RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_ENABLED: {
				prep = GL_REPEAT;
			} break;
			case RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_MIRROR: {
				prep = GL_MIRRORED_REPEAT;
			} break;
			default: {
				return;
			} break;
		}
		glTexParameteri(target, GL_TEXTURE_WRAP_T, prep);
		glTexParameteri(target, GL_TEXTURE_WRAP_R, prep);
		glTexParameteri(target, GL_TEXTURE_WRAP_S, prep);
	}

private:
	RenderingSystemEnums::CanvasItemTextureFilter state_filter = RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_MAX;
	RenderingSystemEnums::CanvasItemTextureRepeat state_repeat = RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_MAX;
};

struct Decal {
	Vector3 size = Vector3(2, 2, 2);
	RID textures[RenderingSystemEnums::DECAL_TEXTURE_MAX];
	float emission_energy = 1.0;
	float albedo_mix = 1.0;
	Color modulate = Color(1, 1, 1, 1);
	uint32_t cull_mask = (1 << 20) - 1;
	float upper_fade = 0.3;
	float lower_fade = 0.3;
	bool distance_fade = false;
	float distance_fade_begin = 40.0;
	float distance_fade_length = 10.0;
	float normal_fade = 0.0;

	Dependency dependency;
};

#define MAX_DECAL_CULL 8

struct DecalInstance {
	RID decal;
	Transform3D transform;
	float sorting_offset = 0.0;
	uint32_t cull_mask = 0;
	int32_t decal_id = -1;
};

struct DecalData {
	float xform[16];
	float inv_extents[3];
	float albedo_mix;
	float albedo_rect[4];
	float normal_rect[4];
	float orm_rect[4];
	float emission_rect[4];
	float modulate[4];
	float emission_energy;
	uint32_t mask;
	float upper_fade;
	float lower_fade;
	float normal_xform[12];
	float normal[3];
	float normal_fade;
};

struct RenderTarget {
	Point2i position = Point2i(0, 0);
	Size2i size = Size2i(0, 0);
	uint32_t view_count = 1;
	int mipmap_count = 1;
	RID self;
	GLuint fbo = 0;
	GLuint color = 0;
	GLuint depth = 0;
	GLuint backbuffer_fbo = 0;
	GLuint backbuffer = 0;
	GLuint backbuffer_depth = 0;
	bool depth_has_stencil = true;

	Size2i velocity_target_size;

	bool hdr = false; // For Compatibility this effects both 2D and 3D rendering!
	GLuint color_internal_format = GL_RGBA8;
	GLuint color_format = GL_RGBA;
	GLuint color_type = GL_UNSIGNED_BYTE;
	uint32_t color_format_size = 4;
	Image::Format image_format = Image::FORMAT_RGBA8;

	GLuint sdf_texture_write = 0;
	GLuint sdf_texture_write_fb = 0;
	GLuint sdf_texture_process[2] = { 0, 0 };
	GLuint sdf_texture_read = 0;
	RenderingSystemEnums::ViewportSDFOversize sdf_oversize = RenderingSystemEnums::VIEWPORT_SDF_OVERSIZE_120_PERCENT;
	RenderingSystemEnums::ViewportSDFScale sdf_scale = RenderingSystemEnums::VIEWPORT_SDF_SCALE_50_PERCENT;
	Size2i process_size;
	bool sdf_enabled = false;

	bool is_transparent = false;
	bool direct_to_screen = false;

	bool used_in_frame = false;
	RenderingSystemEnums::ViewportMSAA msaa = RenderingSystemEnums::VIEWPORT_MSAA_DISABLED;
	bool reattach_textures = false;

	Rect2i render_region;

	struct RTOverridden {
		bool is_overridden = false;
		bool depth_has_stencil = false;
		RID color;
		RID depth;
		RID velocity;
		RID velocity_depth;

		struct FBOCacheEntry {
			GLuint fbo = 0;
			GLuint color = 0;
			GLuint depth = 0;
			Size2i size;
			Vector<GLuint> allocated_textures;
			bool depth_has_stencil = false;
		};
		RBMap<uint32_t, FBOCacheEntry> fbo_cache;

		GLuint velocity_fbo = 0;
		RBMap<uint32_t, GLuint> velocity_fbo_cache;
	} overridden;

	RID texture;

	Color clear_color = Color(1, 1, 1, 1);
	bool clear_requested = false;

	RenderTarget() {
	}
};

class TextureStorage : public RendererTextureStorage {
private:
	static TextureStorage *singleton;

	RID default_gl_textures[DEFAULT_GL_TEXTURE_MAX];

	/* Canvas Texture API */

	RID_Owner<CanvasTexture, true> canvas_texture_owner;

	/* Texture API */
	// Textures can be created from threads, so this RID_Owner is thread safe.
	mutable RID_Owner<Texture, true> texture_owner;

	Ref<Image> _get_gl_image_and_format(const Ref<Image> &in_image_arg, Image::Format in_format_arg, Image::Format &out_real_format, GLenum &out_gl_format, GLenum &out_gl_internal_format, GLenum &out_gl_type, bool &out_compressed, bool in_force_decompress) const;

	/* DECAL API */

	struct DecalAtlas {
		struct Texture {
			int users;
			Rect2 uv_rect;
		};

		struct SortItem {
			RID texture;
			Size2i pixel_size;
			Size2i size;
			Point2i pos;

			bool operator<(const SortItem &in_item) const {
				//sort larger to smaller
				if (size.height == in_item.size.height) {
					return size.width > in_item.size.width;
				} else {
					return size.height > in_item.size.height;
				}
			}
		};

		HashMap<RID, Texture> textures;
		bool dirty = true;
		int mipmaps = 5;

		GLuint texture = 0;
		GLuint framebuffer = 0;
		Size2i size;
		RenderingSystemEnums::DecalFilter filter_state = RenderingSystemEnums::DECAL_FILTER_NEAREST;
	} decal_atlas;

	mutable RID_Owner<Decal, true> decal_owner;

	/* DECAL INSTANCE API */

	struct DecalIDAllocator {
		LocalVector<bool> allocations;
		LocalVector<uint8_t> map;
		LocalVector<uint64_t> last_pass;
	} decal_id_allocator;

	int32_t allocate_decal_id();
	void free_decal_id(int32_t in_id_arg);
	void map_decal_id(int32_t in_id_arg, uint32_t in_index, uint64_t in_last_pass);

	mutable RID_Owner<DecalInstance> decal_instance_owner;

	/* DECAL DATA (UBO) */

	struct DecalInstanceSort {
		float depth;
		DecalInstance *decal_instance;
		Decal *decal;
		bool operator<(const DecalInstanceSort &in_sort) const {
			return depth < in_sort.depth;
		}
	};

	uint32_t max_decals = 0;
	uint32_t decal_count = 0;
	DecalData *decals = nullptr;
	DecalInstanceSort *decal_sort = nullptr;
	GLuint decal_buffer = 0;

	/* TEXTURE ATLAS API */

	struct TextureAtlas {
		struct Texture {
			int users;
			Rect2 uv_rect;
			bool drawn = false;
		};

		struct SortItem {
			RID texture;
			Size2i pixel_size;
			Size2i size;
			Point2i pos;

			bool operator<(const SortItem &in_item) const {
				//sort larger to smaller
				if (size.height == in_item.size.height) {
					return size.width > in_item.size.width;
				} else {
					return size.height > in_item.size.height;
				}
			}
		};

		HashMap<RID, Texture> textures;
		bool dirty = true;
		bool draw_dirty = false;

		GLuint texture = 0;
		GLuint framebuffer = 0;
		Size2i size;
	} texture_atlas;

	/* Render Target API */

	mutable RID_Owner<RenderTarget> render_target_owner;

	void _clear_render_target(RenderTarget *rt);
	void _update_render_target_color(RenderTarget *rt);
	void _update_render_target_velocity(RenderTarget *rt);
	void _create_render_target_backbuffer(RenderTarget *rt);
	void _render_target_allocate_sdf(RenderTarget *rt);
	void _render_target_clear_sdf(RenderTarget *rt);
	Rect2i _render_target_get_sdf_rect(const RenderTarget *rt) const;

	void _texture_set_data(RID in_texture, const Ref<Image> &in_image_arg, int in_layer, bool in_initialize);
	void _texture_set_3d_data(RID in_texture, const Vector<Ref<Image>> &in_data_arg, bool in_initialize);
	void _texture_set_swizzle(Texture *in_texture, Image::Format in_real_format);
	Vector<Ref<Image>> _texture_3d_read_framebuffer(Texture *in_texture) const;

	struct RenderTargetSDF {
		CanvasSdfShaderGLES3 shader;
		RID shader_version;
	} sdf_shader;

	/* Texture Blit Shader API */

	struct TexBlitShader {
		bool initialized = false;
		RID default_shader;
		RID default_material;
		RID default_shader_version;
	} tex_blit_shader;

	GLuint tex_blit_fbo;
	GLuint tex_blit_quad;
	GLuint tex_blit_quad_array;

public:
	static TextureStorage *get_singleton();

	void _tex_blit_shader_initialize();
	void _tex_blit_shader_free();

	TextureStorage();
	virtual ~TextureStorage();

	_FORCE_INLINE_ RID texture_gl_get_default(DefaultGLTexture in_texture) {
		return default_gl_textures[in_texture];
	}

	/* Canvas Texture API */

	CanvasTexture *get_canvas_texture(RID in_rid) { return canvas_texture_owner.get_or_null(in_rid); }
	bool owns_canvas_texture(RID in_rid) { return canvas_texture_owner.owns(in_rid); }

	virtual RID canvas_texture_allocate() override;
	virtual void canvas_texture_initialize(RID in_rid) override;
	virtual void canvas_texture_free(RID in_rid) override;

	virtual void canvas_texture_set_channel(RID in_canvas_texture, RenderingSystemEnums::CanvasTextureChannel in_channel, RID in_texture) override;
	virtual void canvas_texture_set_shading_parameters(RID in_canvas_texture, const Color &in_base_color, float in_shininess) override;

	virtual void canvas_texture_set_texture_filter(RID in_item, RenderingSystemEnums::CanvasItemTextureFilter in_filter) override;
	virtual void canvas_texture_set_texture_repeat(RID in_item, RenderingSystemEnums::CanvasItemTextureRepeat in_repeat) override;

	/* Texture API */

	Texture *get_texture(RID in_rid) const {
		Texture *texture = texture_owner.get_or_null(in_rid);
		if (texture && texture->is_proxy) {
			return texture_owner.get_or_null(texture->proxy_to);
		}
		return texture;
	}
	bool owns_texture(RID in_rid) { return texture_owner.owns(in_rid); }

	void texture_2d_initialize_from_texture(RID in_texture, Texture &in_tex) {
		texture_owner.initialize_rid(in_texture, in_tex);
	}

	virtual RID texture_allocate() override;
	virtual void texture_free(RID in_rid) override;

	virtual void texture_2d_initialize(RID in_texture, const Ref<Image> &in_image_arg) override;
	virtual void texture_2d_layered_initialize(RID in_texture, const Vector<Ref<Image>> &in_layers, RenderingSystemEnums::TextureLayeredType in_layered_type) override;
	virtual void texture_3d_initialize(RID in_texture, Image::Format, int in_width_arg, int in_height_arg, int in_depth, bool in_mipmaps, const Vector<Ref<Image>> &in_data_arg) override;
	virtual void texture_external_initialize(RID in_texture, int in_width_arg, int in_height_arg, uint64_t in_external_buffer) override;
	virtual void texture_proxy_initialize(RID in_texture, RID in_base) override; //all slices, then all the mipmaps, must be coherent
	virtual void texture_drawable_initialize(RID in_texture, int in_width_arg, int in_height_arg, RenderingSystemEnums::TextureDrawableFormat in_format_arg, const Color &in_color, bool in_with_mipmaps) override;

	virtual RID texture_create_from_native_handle(RenderingSystemEnums::TextureType in_type_arg, Image::Format in_format_arg, uint64_t in_native_handle, int in_width_arg, int in_height_arg, int in_depth, int in_layers = 1, RenderingSystemEnums::TextureLayeredType in_layered_type = RenderingSystemEnums::TEXTURE_LAYERED_2D_ARRAY) override;

	virtual void texture_2d_update(RID in_texture, const Ref<Image> &in_image_arg, int in_layer = 0) override;
	virtual void texture_3d_update(RID in_texture, const Vector<Ref<Image>> &in_data_arg) override;
	virtual void texture_external_update(RID in_texture, int in_width_arg, int in_height_arg, uint64_t in_external_buffer) override;
	virtual void texture_proxy_update(RID in_proxy, RID in_base) override;
	void texture_remap_proxies(RID in_from_texture, RID in_to_texture);

	virtual void texture_drawable_blit_rect(const TypedArray<RID> &in_textures, const Rect2i &in_rect_arg, RID in_material, const Color &in_modulate, const TypedArray<RID> &in_source_textures, int in_to_mipmap) override;

	Ref<Image> texture_2d_placeholder;
	Vector<Ref<Image>> texture_2d_array_placeholder;
	Vector<Ref<Image>> cubemap_placeholder;
	Vector<Ref<Image>> texture_3d_placeholder;

	//these two APIs can be used together or in combination with the others.
	virtual void texture_2d_placeholder_initialize(RID in_texture) override;
	virtual void texture_2d_layered_placeholder_initialize(RID in_texture, RenderingSystemEnums::TextureLayeredType in_layered_type) override;
	virtual void texture_3d_placeholder_initialize(RID in_texture) override;

	virtual Ref<Image> texture_2d_get(RID in_texture) const override;
	virtual Ref<Image> texture_2d_layer_get(RID in_texture, int in_layer) const override;
	virtual Vector<Ref<Image>> texture_3d_get(RID in_texture) const override;

	virtual void texture_drawable_generate_mipmaps(RID in_texture) override;
	virtual RID texture_drawable_get_default_material() const override;

	virtual void texture_replace(RID in_texture, RID in_by_texture) override;
	virtual void texture_replace_compatible(RID in_texture, RID in_by_texture) override {
		texture_replace(in_texture, in_by_texture);
	}
	virtual void texture_set_size_override(RID in_texture, int in_width_arg, int in_height_arg) override;

	virtual void texture_set_path(RID in_texture, const String &in_path) override;
	virtual String texture_get_path(RID in_texture) const override;

	virtual void texture_set_detect_3d_callback(RID in_texture, RenderingSystemTypes::TextureDetectCallback in_callback, void *in_userdata) override;
	void texture_set_detect_srgb_callback(RID in_texture, RenderingSystemTypes::TextureDetectCallback in_callback, void *in_userdata);
	virtual void texture_set_detect_normal_callback(RID in_texture, RenderingSystemTypes::TextureDetectCallback in_callback, void *in_userdata) override;
	virtual void texture_set_detect_roughness_callback(RID in_texture, RenderingSystemTypes::TextureDetectRoughnessCallback in_callback, void *in_userdata) override;

	virtual void texture_debug_usage(List<RenderingSystemTypes::TextureInfo> *out_info_arg) override;

	virtual void texture_set_force_redraw_if_visible(RID in_texture, bool in_enable) override;

	virtual Size2 texture_size_with_proxy(RID in_proxy) override;

	virtual void texture_rd_initialize(RID in_texture, const RID &in_rd_texture, const RenderingSystemEnums::TextureLayeredType in_layer_type = RenderingSystemEnums::TEXTURE_LAYERED_2D_ARRAY) override;
	virtual RID texture_get_rd_texture(RID in_texture, bool in_srgb = false) const override;
	virtual uint64_t texture_get_native_handle(RID in_texture, bool in_srgb = false) const override;

	void texture_set_data(RID in_texture, const Ref<Image> &in_image_arg, int in_layer = 0);
	virtual Image::Format texture_get_format(RID in_texture) const override;
	uint32_t texture_get_texid(RID in_texture) const;
	Vector3i texture_get_size(RID in_texture) const;
	uint32_t texture_get_width(RID in_texture) const;
	uint32_t texture_get_height(RID in_texture) const;
	uint32_t texture_get_depth(RID in_texture) const;
	void texture_bind(RID in_texture, uint32_t in_texture_no);

	/* TEXTURE ATLAS API */

	void update_texture_atlas();
	void texture_atlas_redraw_textures();

	GLuint texture_atlas_get_texture() const;
	_FORCE_INLINE_ Rect2 texture_atlas_get_texture_rect(RID in_texture) {
		TextureAtlas::Texture *t = texture_atlas.textures.getptr(in_texture);
		if (!t) {
			return Rect2();
		}

		return t->uv_rect;
	}

	void texture_add_to_texture_atlas(RID in_texture);
	void texture_remove_from_texture_atlas(RID in_texture);
	void texture_atlas_mark_dirty_on_texture(RID in_texture);
	void texture_atlas_mark_draw_on_texture(RID in_texture);
	void texture_atlas_remove_texture(RID in_texture);

	/* AREA LIGHT ATLAS API */
	virtual void texture_add_to_area_light_atlas(RID in_texture) override {}
	virtual void texture_remove_from_area_light_atlas(RID in_texture) override {}

	/* DECAL API */

	bool owns_decal(RID in_rid) const { return decal_owner.owns(in_rid); }

	virtual RID decal_allocate() override;
	virtual void decal_initialize(RID in_decal) override;
	virtual void decal_free(RID in_decal) override;

	virtual void decal_set_size(RID in_decal, const Vector3 &in_size_arg) override;
	virtual void decal_set_texture(RID in_decal, RenderingSystemEnums::DecalTexture in_type_arg, RID in_texture) override;
	virtual void decal_set_emission_energy(RID in_decal, float in_energy) override;
	virtual void decal_set_albedo_mix(RID in_decal, float in_mix) override;
	virtual void decal_set_modulate(RID in_decal, const Color &in_modulate) override;
	virtual void decal_set_cull_mask(RID in_decal, uint32_t in_layers) override;
	virtual void decal_set_distance_fade(RID in_decal, bool in_enabled, float in_begin, float in_length_arg) override;
	virtual void decal_set_fade(RID in_decal, float in_above, float in_below) override;
	virtual void decal_set_normal_fade(RID in_decal, float in_fade) override;

	virtual AABB decal_get_aabb(RID in_decal) const override;
	virtual uint32_t decal_get_cull_mask(RID in_decal) const override;

	Dependency *decal_get_dependency(RID in_decal);

	/* DECAL ATLAS API */

	void update_decal_atlas();

	GLuint decal_atlas_get_texture() const;
	_FORCE_INLINE_ Rect2 decal_atlas_get_texture_rect(RID in_texture) {
		DecalAtlas::Texture *t = decal_atlas.textures.getptr(in_texture);
		if (!t) {
			return Rect2();
		}

		return t->uv_rect;
	}
	void decal_atlas_set_filter(RenderingSystemEnums::DecalFilter in_filter, bool in_force = false);

	virtual void texture_add_to_decal_atlas(RID in_texture, bool in_panorama_to_dp = false) override;
	virtual void texture_remove_from_decal_atlas(RID in_texture, bool in_panorama_to_dp = false) override;
	void decal_atlas_mark_dirty_on_texture(RID in_texture);
	void decal_atlas_remove_texture(RID in_texture);

	/* DECAL INSTANCE */

	bool owns_decal_instance(RID in_rid) const { return decal_instance_owner.owns(in_rid); }

	virtual RID decal_instance_create(RID in_decal) override;
	virtual void decal_instance_free(RID in_decal_instance) override;
	virtual void decal_instance_set_transform(RID in_decal_instance, const Transform3D &in_transform) override;
	virtual void decal_instance_set_sorting_offset(RID in_decal_instance, float in_sorting_offset) override;

	_FORCE_INLINE_ RID decal_instance_get_base(RID in_decal_instance) const {
		DecalInstance *di = decal_instance_owner.get_or_null(in_decal_instance);
		return di->decal;
	}

	_FORCE_INLINE_ Transform3D decal_instance_get_transform(RID in_decal_instance) const {
		DecalInstance *di = decal_instance_owner.get_or_null(in_decal_instance);
		return di->transform;
	}

	_FORCE_INLINE_ int32_t decal_instance_get_decal_id(RID in_decal_instance) const {
		DecalInstance *di = decal_instance_owner.get_or_null(in_decal_instance);
		return di->decal_id;
	}

	_FORCE_INLINE_ void decal_instance_set_cullmask(RID in_decal_instance, uint32_t in_cull_mask) const {
		DecalInstance *di = decal_instance_owner.get_or_null(in_decal_instance);
		di->cull_mask = in_cull_mask;
	}

	_FORCE_INLINE_ uint64_t get_decal_last_pass(int32_t in_decal_id) {
		return decal_id_allocator.last_pass[in_decal_id];
	}

	_FORCE_INLINE_ uint8_t get_decal_map(int32_t in_decal_id) {
		return decal_id_allocator.map[in_decal_id];
	}

	/* DECAL DATA API */

	void free_decal_data();
	void set_max_decals(const uint32_t in_max_decals);
	GLuint get_decal_buffer() { return decal_buffer; }
	void update_decal_buffer(const PagedArray<RID> &in_decals, const Transform3D &in_camera_xform);

	/* RENDER TARGET API */

	static GLuint system_fbo;

	RenderTarget *get_render_target(RID in_rid) { return render_target_owner.get_or_null(in_rid); }
	bool owns_render_target(RID in_rid) { return render_target_owner.owns(in_rid); }

	virtual RID render_target_create() override;
	virtual void render_target_free(RID in_rid) override;

	virtual void render_target_set_position(RID in_render_target, int in_x_arg, int in_y_arg) override;
	virtual Point2i render_target_get_position(RID in_render_target) const override;
	virtual void render_target_set_size(RID in_render_target, int in_width_arg, int in_height_arg, uint32_t in_view_count) override;
	virtual Size2i render_target_get_size(RID in_render_target) const override;
	virtual void render_target_set_transparent(RID in_render_target, bool in_is_transparent) override;
	virtual bool render_target_get_transparent(RID in_render_target) const override;
	virtual void render_target_set_direct_to_screen(RID in_render_target, bool in_direct_to_screen) override;
	virtual bool render_target_get_direct_to_screen(RID in_render_target) const override;
	virtual bool render_target_was_used(RID in_render_target) const override;
	void render_target_clear_used(RID in_render_target);
	virtual void render_target_set_msaa(RID in_render_target, RenderingSystemEnums::ViewportMSAA in_msaa) override;
	virtual RenderingSystemEnums::ViewportMSAA render_target_get_msaa(RID in_render_target) const override;
	virtual void render_target_set_msaa_needs_resolve(RID in_render_target, bool in_needs_resolve) override {}
	virtual bool render_target_get_msaa_needs_resolve(RID in_render_target) const override { return false; }
	virtual void render_target_do_msaa_resolve(RID in_render_target) override {}
	virtual void render_target_set_use_hdr(RID in_render_target, bool in_use_hdr_2d) override;
	virtual bool render_target_is_using_hdr(RID in_render_target) const override;
	virtual void render_target_set_use_debanding(RID in_render_target, bool in_use_debanding) override {}
	virtual bool render_target_is_using_debanding(RID in_render_target) const override { return false; }

	// new
	void render_target_set_as_unused(RID in_render_target) override {
		render_target_clear_used(in_render_target);
	}

	GLuint render_target_get_color_internal_format(RID in_render_target) const;
	GLuint render_target_get_color_format(RID in_render_target) const;
	GLuint render_target_get_color_type(RID in_render_target) const;
	uint32_t render_target_get_color_format_size(RID in_render_target) const;

	void render_target_request_clear(RID in_render_target, const Color &in_clear_color) override;
	bool render_target_is_clear_requested(RID in_render_target) override;
	Color render_target_get_clear_request_color(RID in_render_target) override;
	void render_target_disable_clear_request(RID in_render_target) override;
	void render_target_do_clear_request(RID in_render_target) override;

	GLuint render_target_get_fbo(RID in_render_target) const;
	GLuint render_target_get_color(RID in_render_target) const;
	GLuint render_target_get_depth(RID in_render_target) const;
	bool render_target_get_depth_has_stencil(RID in_render_target) const;
	void render_target_set_reattach_textures(RID in_render_target, bool in_reattach_textures) const;
	bool render_target_is_reattach_textures(RID in_render_target) const;

	virtual void render_target_set_sdf_size_and_scale(RID in_render_target, RenderingSystemEnums::ViewportSDFOversize in_size_arg, RenderingSystemEnums::ViewportSDFScale in_scale) override;
	virtual Rect2i render_target_get_sdf_rect(RID in_render_target) const override;
	GLuint render_target_get_sdf_texture(RID in_render_target);
	GLuint render_target_get_sdf_framebuffer(RID in_render_target);
	void render_target_sdf_process(RID in_render_target);
	virtual void render_target_mark_sdf_enabled(RID in_render_target, bool in_enabled) override;
	bool render_target_is_sdf_enabled(RID in_render_target) const;

	void render_target_copy_to_back_buffer(RID in_render_target, const Rect2i &in_region_arg, bool in_gen_mipmaps);
	void render_target_clear_back_buffer(RID in_render_target, const Rect2i &in_region_arg, const Color &in_color);
	void render_target_gen_back_buffer_mipmaps(RID in_render_target, const Rect2i &in_region_arg);

	virtual void render_target_set_vrs_mode(RID in_render_target, RenderingSystemEnums::ViewportVRSMode in_mode) override {}
	virtual RenderingSystemEnums::ViewportVRSMode render_target_get_vrs_mode(RID in_render_target) const override { return RenderingSystemEnums::VIEWPORT_VRS_DISABLED; }
	virtual void render_target_set_vrs_update_mode(RID in_render_target, RenderingSystemEnums::ViewportVRSUpdateMode in_mode) override {}
	virtual RenderingSystemEnums::ViewportVRSUpdateMode render_target_get_vrs_update_mode(RID in_render_target) const override { return RenderingSystemEnums::VIEWPORT_VRS_UPDATE_DISABLED; }
	virtual void render_target_set_vrs_texture(RID in_render_target, RID in_texture) override {}
	virtual RID render_target_get_vrs_texture(RID in_render_target) const override { return RID(); }

	virtual void render_target_set_override(RID in_render_target, RID in_color_texture, RID in_depth_texture, RID in_velocity_texture, RID in_velocity_depth_texture) override;
	virtual RID render_target_get_override_color(RID in_render_target) const override;
	virtual RID render_target_get_override_depth(RID in_render_target) const override;
	virtual RID render_target_get_override_velocity(RID in_render_target) const override;
	virtual RID render_target_get_override_velocity_depth(RID in_render_target) const override;

	virtual void render_target_set_render_region(RID in_render_target, const Rect2i &in_render_region) override;
	virtual Rect2i render_target_get_render_region(RID in_render_target) const override;

	virtual void render_target_set_subsampled_enabled(RID in_render_target, bool in_enabled) override {}
	virtual bool render_target_is_subsampled_enabled(RID in_render_target) const override { return false; }

	virtual void render_target_set_subsampled_allowed(RID in_render_target, bool in_allowed) override {}
	virtual bool render_target_is_subsampled_allowed(RID in_render_target) const override { return false; }

	virtual RID render_target_get_texture(RID in_render_target) override;

	virtual void render_target_set_velocity_target_size(RID in_render_target, const Size2i &in_target_size) override;
	virtual Size2i render_target_get_velocity_target_size(RID in_render_target) const override;

	void bind_framebuffer(GLuint framebuffer) {
		glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
	}

	void bind_framebuffer_system() {
		glBindFramebuffer(GL_FRAMEBUFFER, GLES3::TextureStorage::system_fbo);
	}

	String get_framebuffer_error(GLenum in_status);

	virtual void texture_2d_attach_streaming_state(RID in_texture, RID in_streaming_state) override {}
};

inline String TextureStorage::get_framebuffer_error(GLenum in_status) {
#if defined(DEBUG_ENABLED) && defined(GL_API_ENABLED)
	if (in_status == GL_FRAMEBUFFER_INCOMPLETE_ATTACHMENT) {
		return "GL_FRAMEBUFFER_INCOMPLETE_ATTACHMENT";
	} else if (in_status == GL_FRAMEBUFFER_INCOMPLETE_MISSING_ATTACHMENT) {
		return "GL_FRAMEBUFFER_INCOMPLETE_MISSING_ATTACHMENT";
	} else if (in_status == GL_FRAMEBUFFER_INCOMPLETE_DRAW_BUFFER) {
		return "GL_FRAMEBUFFER_INCOMPLETE_DRAW_BUFFER";
	} else if (in_status == GL_FRAMEBUFFER_INCOMPLETE_READ_BUFFER) {
		return "GL_FRAMEBUFFER_INCOMPLETE_READ_BUFFER";
	}
#endif
	return itos(in_status);
}

} // namespace GLES3

#endif // GLES3_ENABLED
