/**************************************************************************/
/*  texture_storage.h                                                     */

#pragma once

#include "core/containers/paged_array.h"
#include "core/containers/rid_owner.h"
#include "systems/rendering/renderer_rendering_device/shaders/canvas_sdf.glsl.gen.h"
#include "systems/rendering/renderer_rendering_device/shaders/tex_blit.glsl.gen.h"
#include "systems/rendering/renderer_rendering_device/storage_rendering_device/forward_id_storage.h"
#include "systems/rendering/rendering_system_types.h"
#include "systems/rendering/shader_compiler.h"
#include "systems/rendering/storage/texture_storage.h"
#include "systems/rendering/storage/utilities.h"

namespace RendererRD {

class LightStorage;
class MaterialStorage;

class TextureStorage : public RendererTextureStorage {
public:
	const int BLIT_TEXTURE_SAMPLERS_BINDING_FIRST_INDEX = 5;

	enum DefaultRDTexture {
		DEFAULT_RD_TEXTURE_WHITE,
		DEFAULT_RD_TEXTURE_BLACK,
		DEFAULT_RD_TEXTURE_TRANSPARENT,
		DEFAULT_RD_TEXTURE_NORMAL,
		DEFAULT_RD_TEXTURE_ANISO,
		DEFAULT_RD_TEXTURE_DEPTH,
		DEFAULT_RD_TEXTURE_MULTIMESH_BUFFER,
		DEFAULT_RD_TEXTURE_CUBEMAP_BLACK,
		DEFAULT_RD_TEXTURE_CUBEMAP_ARRAY_BLACK,
		DEFAULT_RD_TEXTURE_CUBEMAP_WHITE,
		DEFAULT_RD_TEXTURE_CUBEMAP_ARRAY_WHITE,
		DEFAULT_RD_TEXTURE_CUBEMAP_TRANSPARENT,
		DEFAULT_RD_TEXTURE_CUBEMAP_ARRAY_TRANSPARENT,
		DEFAULT_RD_TEXTURE_3D_WHITE,
		DEFAULT_RD_TEXTURE_3D_BLACK,
		DEFAULT_RD_TEXTURE_3D_TRANSPARENT,
		DEFAULT_RD_TEXTURE_2D_ARRAY_WHITE,
		DEFAULT_RD_TEXTURE_2D_ARRAY_BLACK,
		DEFAULT_RD_TEXTURE_2D_ARRAY_TRANSPARENT,
		DEFAULT_RD_TEXTURE_2D_ARRAY_NORMAL,
		DEFAULT_RD_TEXTURE_2D_ARRAY_DEPTH,
		DEFAULT_RD_TEXTURE_2D_UINT,
		DEFAULT_RD_TEXTURE_VRS,
		DEFAULT_RD_TEXTURE_MAX
	};

	enum TextureType {
		TYPE_2D,
		TYPE_LAYERED,
		TYPE_3D
	};

	struct CanvasTextureInfo {
		RID diffuse;
		RID normal;
		RID specular;
		RID sampler;
		Size2i size;
		Color specular_color;

		bool use_normal = false;
		bool use_specular = false;

		_FORCE_INLINE_ bool is_valid() const { return diffuse.is_valid(); }
		_FORCE_INLINE_ bool is_null() const { return diffuse.is_null(); }
	};

	typedef void (*InvalidationCallback)(bool in_deleted, void *in_userdata);

private:
	friend class LightStorage;
	friend class MaterialStorage;

	static TextureStorage *singleton;

	RID default_rd_textures[DEFAULT_RD_TEXTURE_MAX];

	/* Canvas Texture API */

	struct CanvasTextureCache {
		RID diffuse;
		RID normal;
		RID specular;
	};

	class CanvasTexture {
	public:
		RID diffuse;
		RID normal_map;
		RID specular;
		Color specular_color = Color(1, 1, 1, 1);
		float shininess = 1.0;

		RenderingSystemEnums::CanvasItemTextureFilter texture_filter = RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_DEFAULT;
		RenderingSystemEnums::CanvasItemTextureRepeat texture_repeat = RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DEFAULT;
		CanvasTextureCache info_cache[2];

		InvalidationCallback invalidated_callback = nullptr;
		void *invalidated_callback_userdata = nullptr;

		Size2i size_cache = Size2i(1, 1);
		bool use_normal_cache = false;
		bool use_specular_cache = false;

		void clear_cache();
		~CanvasTexture();
	};

	RID_Owner<CanvasTexture, true> canvas_texture_owner;

	/* Texture API */

	struct RenderTarget;

	class Texture {
	public:
		TextureType type;
		RenderingSystemEnums::TextureLayeredType layered_type = RenderingSystemEnums::TEXTURE_LAYERED_2D_ARRAY;
		RenderingSystemEnums::TextureDrawableFormat drawable_type = RenderingSystemEnums::TEXTURE_DRAWABLE_FORMAT_RGBA8;

		RenderingDevice::TextureType rd_type;
		RID rd_texture;
		RID rd_texture_srgb;
		RenderingDevice::DataFormat rd_format;
		RenderingDevice::DataFormat rd_format_srgb;
		Vector<RID> cached_rd_slices;

		RenderingDevice::TextureView rd_view;

		Image::Format format;
		Image::Format validated_format;

		int width;
		int height;
		int depth;
		int layers;
		int mipmaps;

		int height_2d;
		int width_2d;

		struct BufferSlice3D {
			Size2i size;
			uint32_t offset = 0;
			uint32_t buffer_size = 0;
		};
		Vector<BufferSlice3D> buffer_slices_3d;
		uint32_t buffer_size_3d = 0;

		RenderTarget *render_target = nullptr;
		bool is_render_target;
		bool is_proxy;

		Ref<Image> image_cache_2d;
		String path;

		RID proxy_to;
		Vector<RID> proxies;

		HashSet<RID> lightmap_users;

		RenderingSystemTypes::TextureDetectCallback detect_3d_callback = nullptr;
		void *detect_3d_callback_ud = nullptr;

		RenderingSystemTypes::TextureDetectCallback detect_normal_callback = nullptr;
		void *detect_normal_callback_ud = nullptr;

		RenderingSystemTypes::TextureDetectRoughnessCallback detect_roughness_callback = nullptr;
		void *detect_roughness_callback_ud = nullptr;

		CanvasTexture *canvas_texture = nullptr;

		RID streaming_state;

		void cleanup();
	};

	// Textures can be created from threads, so this RID_Owner is thread safe.
	mutable RID_Owner<Texture, true> texture_owner;
	Texture *get_texture(RID in_rid) { return texture_owner.get_or_null(in_rid); }

	struct TextureToRDFormat {
		RenderingDevice::DataFormat format;
		RenderingDevice::DataFormat format_srgb;
		RenderingDevice::TextureSwizzle swizzle_r;
		RenderingDevice::TextureSwizzle swizzle_g;
		RenderingDevice::TextureSwizzle swizzle_b;
		RenderingDevice::TextureSwizzle swizzle_a;
		TextureToRDFormat() {
			format = RenderingDevice::DATA_FORMAT_MAX;
			format_srgb = RenderingDevice::DATA_FORMAT_MAX;
			swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_G;
			swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_B;
			swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_A;
		}
	};

	Ref<Image> _validate_texture_format(const Ref<Image> &in_image_arg, TextureToRDFormat &out_format);
	void _texture_2d_update(RID in_texture, const Ref<Image> &in_image_arg, int in_layer = 0, bool in_immediate = false);

	struct TextureFromRDFormat {
		Image::Format image_format;
		RenderingDevice::DataFormat rd_format;
		RenderingDevice::DataFormat rd_format_srgb;
		RenderingDevice::TextureSwizzle swizzle_r;
		RenderingDevice::TextureSwizzle swizzle_g;
		RenderingDevice::TextureSwizzle swizzle_b;
		RenderingDevice::TextureSwizzle swizzle_a;
		TextureFromRDFormat() {
			image_format = Image::FORMAT_MAX;
			rd_format = RenderingDevice::DATA_FORMAT_MAX;
			rd_format_srgb = RenderingDevice::DATA_FORMAT_MAX;
			swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_R;
			swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_G;
			swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_B;
			swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_A;
		}
	};

	void _texture_format_from_rd(RenderingDevice::DataFormat in_rd_format, TextureFromRDFormat &out_format);

	/* AREA LIGHT ATLAS API */

	struct AreaLightAtlas {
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
		int mipmaps = 8;

		RID texture;
		struct MipMap {
			RID fb;
			RID texture;
			Size2i size;
		};
		Vector<MipMap> texture_mipmaps;

		Size2i size;
	} area_light_atlas;

	/* DECAL API */

	struct DecalAtlas {
		struct Texture {
			int panorama_to_dp_users;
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
		int mipmaps = 5;

		RID texture;
		RID texture_srgb;
		struct MipMap {
			RID fb;
			RID texture;
			Size2i size;
		};
		Vector<MipMap> texture_mipmaps;

		Size2i size;
	} decal_atlas;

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

	mutable RID_Owner<Decal, true> decal_owner;

	/* DECAL INSTANCE */

	struct DecalInstance {
		RID decal;
		Transform3D transform;
		float sorting_offset = 0.0;
		uint32_t cull_mask = 0;
		RendererRD::ForwardID forward_id = -1;
	};

	mutable RID_Owner<DecalInstance> decal_instance_owner;

	/* DECAL DATA (UBO) */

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
	RID decal_buffer;

	/* RENDER TARGET API */

	struct RenderTarget {
		Size2i size;
		uint32_t view_count;
		RID color;
		Vector<RID> color_slices;
		RID color_multisample; // Needed when 2D MSAA is enabled.

		RenderingSystemEnums::ViewportMSAA msaa = RenderingSystemEnums::VIEWPORT_MSAA_DISABLED; // 2D MSAA mode
		bool msaa_needs_resolve = false; // 2D MSAA needs resolved

		//used for retrieving from CPU
		RenderingDevice::DataFormat color_format = RenderingDevice::DATA_FORMAT_R4G4_UNORM_PACK8;
		RenderingDevice::DataFormat color_format_srgb = RenderingDevice::DATA_FORMAT_R4G4_UNORM_PACK8;
		Image::Format image_format = Image::FORMAT_L8;

		bool is_transparent = false;
		bool use_hdr = false;
		bool use_debanding = false;

		bool sdf_enabled = false;

		RID backbuffer; //used for effects
		RID backbuffer_fb;
		RID backbuffer_mipmap0;

		Vector<RID> backbuffer_mipmaps;

		RID framebuffer_uniform_set;
		RID backbuffer_uniform_set;

		RID sdf_buffer_write;
		RID sdf_buffer_write_fb;
		RID sdf_buffer_process[2];
		RID sdf_buffer_read;
		RID sdf_buffer_process_uniform_sets[2];
		RenderingSystemEnums::ViewportSDFOversize sdf_oversize = RenderingSystemEnums::VIEWPORT_SDF_OVERSIZE_120_PERCENT;
		RenderingSystemEnums::ViewportSDFScale sdf_scale = RenderingSystemEnums::VIEWPORT_SDF_SCALE_50_PERCENT;
		Size2i process_size;

		// VRS
		RenderingSystemEnums::ViewportVRSMode vrs_mode = RenderingSystemEnums::VIEWPORT_VRS_DISABLED;
		RenderingSystemEnums::ViewportVRSUpdateMode vrs_update_mode = RenderingSystemEnums::VIEWPORT_VRS_UPDATE_ONCE;
		RID vrs_texture;

		Rect2i render_region;
		bool subsampled_enabled = false;
		bool subsampled_allowed = true;

		// overridden textures
		struct RTOverridden {
			RID color;
			RID depth;
			RID velocity;
			RID velocity_depth;

			// In a multiview scenario, which is the most likely where we
			// override our destination textures, we need to obtain slices
			// for each layer of these textures.
			// These are likely changing every frame as we loop through
			// texture chains hence we add a cache to manage these slices.
			// For this we define a key using the RID of the texture and
			// the layer for which we create a slice.
			struct SliceKey {
				RID rid;
				uint32_t layer = 0;

				bool operator==(const SliceKey &in_val) const {
					return (rid == in_val.rid) && (layer == in_val.layer);
				}

				static uint32_t hash(const SliceKey &in_val) {
					uint32_t h = hash_one_uint64(in_val.rid.get_id());
					h = hash_murmur3_one_32(in_val.layer, h);
					return hash_fmix32(h);
				}

				SliceKey() {}
				SliceKey(RID in_rid, uint32_t in_layer) {
					rid = in_rid;
					layer = in_layer;
				}
			};

			mutable HashMap<SliceKey, RID, SliceKey> cached_slices;
		} overridden;

		//texture generated for this owner (nor RenderingDevice).
		RID texture;
		bool was_used;

		//clear request
		bool clear_requested;
		Color clear_color;

		RID get_framebuffer();
	};

	mutable RID_Owner<RenderTarget> render_target_owner;
	RenderTarget *get_render_target(RID in_rid) const { return render_target_owner.get_or_null(in_rid); }

	void _clear_render_target(RenderTarget *rt);
	void _update_render_target(RenderTarget *rt);
	void _create_render_target_backbuffer(RenderTarget *rt);
	void _render_target_allocate_sdf(RenderTarget *rt);
	void _render_target_clear_sdf(RenderTarget *rt);
	Rect2i _render_target_get_sdf_rect(const RenderTarget *rt) const;

	struct RenderTargetSDF {
		enum {
			SHADER_LOAD,
			SHADER_LOAD_SHRINK,
			SHADER_PROCESS,
			SHADER_PROCESS_OPTIMIZED,
			SHADER_STORE,
			SHADER_STORE_SHRINK,
			SHADER_MAX
		};

		struct PushConstant {
			int32_t size[2];
			int32_t stride;
			int32_t shift;
			int32_t base_size[2];
			int32_t pad[2];
		};

		CanvasSdfShaderRD shader;
		RID shader_version;
		RID pipelines[SHADER_MAX];
	} rt_sdf;

	struct TextureBlitShader {
		TexBlitShaderRD shader;
		ShaderCompiler compiler;

		bool initialized = false;
		RID default_shader;
		RID default_material;
		RID default_shader_version;
	} tex_blit_shader;

	struct TexBlitPushConstant {
		float offset[2]; // 8 - 8
		float size[2]; // 8 - 16
		float modulate[4]; // 16 - 32
		float pad[2]; // 8 - 40
		uint32_t convert_to_srgb; // 4 - 44
		float time; // 4 - 48
		// 128 is the max size of a push constant. We can replace "pad" but we can't add any more.
	};

public:
	static TextureStorage *get_singleton();

	void _tex_blit_shader_initialize();
	void _tex_blit_shader_free();

	_FORCE_INLINE_ RID texture_rd_get_default(DefaultRDTexture in_texture) {
		return default_rd_textures[in_texture];
	}

	TextureStorage();
	virtual ~TextureStorage();

	bool free(RID in_rid);

	/* Canvas Texture API */

	bool owns_canvas_texture(RID in_rid) { return canvas_texture_owner.owns(in_rid); }

	virtual RID canvas_texture_allocate() override;
	virtual void canvas_texture_initialize(RID in_rid) override;
	virtual void canvas_texture_free(RID in_rid) override;

	virtual void canvas_texture_set_channel(RID in_canvas_texture, RenderingSystemEnums::CanvasTextureChannel in_channel, RID in_texture) override;
	virtual void canvas_texture_set_shading_parameters(RID in_canvas_texture, const Color &in_base_color, float in_shininess) override;

	virtual void canvas_texture_set_texture_filter(RID in_item, RenderingSystemEnums::CanvasItemTextureFilter in_filter) override;
	virtual void canvas_texture_set_texture_repeat(RID in_item, RenderingSystemEnums::CanvasItemTextureRepeat in_repeat) override;

	CanvasTextureInfo canvas_texture_get_info(RID in_texture, RenderingSystemEnums::CanvasItemTextureFilter in_base_filter, RenderingSystemEnums::CanvasItemTextureRepeat in_base_repeat, bool in_use_srgb, bool in_texture_is_data);
	void canvas_texture_set_invalidation_callback(RID in_canvas_texture, InvalidationCallback in_callback, void *in_userdata);

	/* Texture API */

	bool owns_texture(RID in_rid) const { return texture_owner.owns(in_rid); }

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
	virtual void texture_replace_compatible(RID in_texture, RID in_by_texture) override;
	virtual void texture_set_size_override(RID in_texture, int in_width_arg, int in_height_arg) override;

	virtual void texture_set_path(RID in_texture, const String &in_path) override;
	virtual String texture_get_path(RID in_texture) const override;

	virtual Image::Format texture_get_format(RID in_texture) const override;

	virtual void texture_set_detect_3d_callback(RID in_texture, RenderingSystemTypes::TextureDetectCallback in_callback, void *in_userdata) override;
	virtual void texture_set_detect_normal_callback(RID in_texture, RenderingSystemTypes::TextureDetectCallback in_callback, void *in_userdata) override;
	virtual void texture_set_detect_roughness_callback(RID in_texture, RenderingSystemTypes::TextureDetectRoughnessCallback in_callback, void *in_userdata) override;

	virtual void texture_debug_usage(List<RenderingSystemTypes::TextureInfo> *out_info_arg) override;

	virtual void texture_set_force_redraw_if_visible(RID in_texture, bool in_enable) override;

	virtual Size2 texture_size_with_proxy(RID in_proxy) override;

	virtual void texture_rd_initialize(RID in_texture, const RID &in_rd_texture, const RenderingSystemEnums::TextureLayeredType in_layer_type = RenderingSystemEnums::TEXTURE_LAYERED_2D_ARRAY) override;

	virtual RID texture_get_rd_texture(RID in_texture, bool in_srgb = false) const override;
	virtual uint64_t texture_get_native_handle(RID in_texture, bool in_srgb = false) const override;

	//internal usage
	_FORCE_INLINE_ TextureType texture_get_type(RID in_texture) {
		RendererRD::TextureStorage::Texture *tex = texture_owner.get_or_null(in_texture);
		if (tex == nullptr) {
			return TYPE_2D;
		}

		return tex->type;
	}

	_FORCE_INLINE_ int texture_get_layers(RID in_texture) {
		RendererRD::TextureStorage::Texture *tex = texture_owner.get_or_null(in_texture);
		if (tex == nullptr) {
			return 1;
		}

		return tex->layers;
	}

	_FORCE_INLINE_ Size2i texture_2d_get_size(RID in_texture) {
		if (in_texture.is_null()) {
			return Size2i();
		}
		RendererRD::TextureStorage::Texture *tex = texture_owner.get_or_null(in_texture);

		if (!tex) {
			return Size2i();
		}
		return Size2i(tex->width_2d, tex->height_2d);
	}

	/* AREA LIGHT API */
	void update_area_light_atlas();

	RID area_light_atlas_get_texture() const;

	_FORCE_INLINE_ Rect2 area_light_atlas_get_texture_rect(RID in_texture) {
		AreaLightAtlas::Texture *t = area_light_atlas.textures.getptr(in_texture);
		if (!t) {
			return Rect2();
		}

		return t->uv_rect;
	}

	_FORCE_INLINE_ int area_light_atlas_get_mipmaps() {
		return area_light_atlas.mipmaps;
	}
	_FORCE_INLINE_ Size2i area_light_atlas_get_size() {
		return area_light_atlas.size;
	}

	void area_light_atlas_mark_dirty_on_texture(RID in_texture);
	void area_light_atlas_remove_texture(RID in_texture);

	virtual void texture_add_to_area_light_atlas(RID in_texture) override;
	virtual void texture_remove_from_area_light_atlas(RID in_texture) override;

	/* DECAL API */

	void update_decal_atlas();

	bool owns_decal(RID in_rid) const { return decal_owner.owns(in_rid); }

	RID decal_atlas_get_texture() const;
	RID decal_atlas_get_texture_srgb() const;
	_FORCE_INLINE_ Rect2 decal_atlas_get_texture_rect(RID in_texture) {
		DecalAtlas::Texture *t = decal_atlas.textures.getptr(in_texture);
		if (!t) {
			return Rect2();
		}

		return t->uv_rect;
	}

	virtual RID decal_allocate() override;
	virtual void decal_initialize(RID in_decal) override;
	virtual void decal_free(RID in_rid) override;

	virtual void decal_set_size(RID in_decal, const Vector3 &in_size_arg) override;
	virtual void decal_set_texture(RID in_decal, RenderingSystemEnums::DecalTexture in_type_arg, RID in_texture) override;
	virtual void decal_set_emission_energy(RID in_decal, float in_energy) override;
	virtual void decal_set_albedo_mix(RID in_decal, float in_mix) override;
	virtual void decal_set_modulate(RID in_decal, const Color &in_modulate) override;
	virtual void decal_set_cull_mask(RID in_decal, uint32_t in_layers) override;
	virtual void decal_set_distance_fade(RID in_decal, bool in_enabled, float in_begin, float in_length_arg) override;
	virtual void decal_set_fade(RID in_decal, float in_above, float in_below) override;
	virtual void decal_set_normal_fade(RID in_decal, float in_fade) override;

	void decal_atlas_mark_dirty_on_texture(RID in_texture);
	void decal_atlas_mark_draw_on_texture(RID in_texture);
	void decal_atlas_remove_texture(RID in_texture);
	void decal_atlas_redraw_textures();

	virtual void texture_add_to_decal_atlas(RID in_texture, bool in_panorama_to_dp = false) override;
	virtual void texture_remove_from_decal_atlas(RID in_texture, bool in_panorama_to_dp = false) override;

	_FORCE_INLINE_ Vector3 decal_get_size(RID in_decal) {
		const Decal *decal = decal_owner.get_or_null(in_decal);
		return decal->size;
	}

	_FORCE_INLINE_ RID decal_get_texture(RID in_decal, RenderingSystemEnums::DecalTexture in_texture) {
		const Decal *decal = decal_owner.get_or_null(in_decal);
		return decal->textures[in_texture];
	}

	_FORCE_INLINE_ Color decal_get_modulate(RID in_decal) {
		const Decal *decal = decal_owner.get_or_null(in_decal);
		return decal->modulate;
	}

	_FORCE_INLINE_ float decal_get_emission_energy(RID in_decal) {
		const Decal *decal = decal_owner.get_or_null(in_decal);
		return decal->emission_energy;
	}

	_FORCE_INLINE_ float decal_get_albedo_mix(RID in_decal) {
		const Decal *decal = decal_owner.get_or_null(in_decal);
		return decal->albedo_mix;
	}

	_FORCE_INLINE_ uint32_t decal_get_cull_mask(RID in_decal) {
		const Decal *decal = decal_owner.get_or_null(in_decal);
		return decal->cull_mask;
	}

	_FORCE_INLINE_ float decal_get_upper_fade(RID in_decal) {
		const Decal *decal = decal_owner.get_or_null(in_decal);
		return decal->upper_fade;
	}

	_FORCE_INLINE_ float decal_get_lower_fade(RID in_decal) {
		const Decal *decal = decal_owner.get_or_null(in_decal);
		return decal->lower_fade;
	}

	_FORCE_INLINE_ float decal_get_normal_fade(RID in_decal) {
		const Decal *decal = decal_owner.get_or_null(in_decal);
		return decal->normal_fade;
	}

	_FORCE_INLINE_ bool decal_is_distance_fade_enabled(RID in_decal) {
		const Decal *decal = decal_owner.get_or_null(in_decal);
		return decal->distance_fade;
	}

	_FORCE_INLINE_ float decal_get_distance_fade_begin(RID in_decal) {
		const Decal *decal = decal_owner.get_or_null(in_decal);
		return decal->distance_fade_begin;
	}

	_FORCE_INLINE_ float decal_get_distance_fade_length(RID in_decal) {
		const Decal *decal = decal_owner.get_or_null(in_decal);
		return decal->distance_fade_length;
	}

	virtual AABB decal_get_aabb(RID in_decal) const override;
	virtual uint32_t decal_get_cull_mask(RID in_decal) const override;
	Dependency *decal_get_dependency(RID in_decal);

	/* DECAL INSTANCE API */

	bool owns_decal_instance(RID in_rid) const { return decal_instance_owner.owns(in_rid); }

	virtual RID decal_instance_create(RID in_decal) override;
	virtual void decal_instance_free(RID in_decal_instance) override;
	virtual void decal_instance_set_transform(RID in_decal_instance, const Transform3D &in_transform) override;
	virtual void decal_instance_set_sorting_offset(RID in_decal_instance, float in_sorting_offset) override;

	_FORCE_INLINE_ RID decal_instance_get_base(RID in_decal_instance) const {
		DecalInstance *di = decal_instance_owner.get_or_null(in_decal_instance);
		return di->decal;
	}

	_FORCE_INLINE_ RendererRD::ForwardID decal_instance_get_forward_id(RID in_decal_instance) const {
		DecalInstance *di = decal_instance_owner.get_or_null(in_decal_instance);
		return di->forward_id;
	}

	_FORCE_INLINE_ Transform3D decal_instance_get_transform(RID in_decal_instance) const {
		DecalInstance *di = decal_instance_owner.get_or_null(in_decal_instance);
		return di->transform;
	}

	_FORCE_INLINE_ ForwardID decal_instance_get_forward_id(RID in_decal_instance) {
		DecalInstance *di = decal_instance_owner.get_or_null(in_decal_instance);
		return di->forward_id;
	}

	_FORCE_INLINE_ void decal_instance_set_cullmask(RID in_decal_instance, uint32_t in_cull_mask) const {
		DecalInstance *di = decal_instance_owner.get_or_null(in_decal_instance);
		di->cull_mask = in_cull_mask;
	}

	/* DECAL DATA API */

	void free_decal_data();
	void set_max_decals(const uint32_t in_max_decals);
	RID get_decal_buffer() { return decal_buffer; }
	void update_decal_buffer(const PagedArray<RID> &in_decals, const Transform3D &in_camera_xform);

	/* RENDER TARGET API */

	bool owns_render_target(RID in_rid) const { return render_target_owner.owns(in_rid); }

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
	virtual void render_target_set_as_unused(RID in_render_target) override;
	virtual void render_target_set_msaa(RID in_render_target, RenderingSystemEnums::ViewportMSAA in_msaa) override;
	virtual RenderingSystemEnums::ViewportMSAA render_target_get_msaa(RID in_render_target) const override;
	virtual void render_target_set_msaa_needs_resolve(RID in_render_target, bool in_needs_resolve) override;
	virtual bool render_target_get_msaa_needs_resolve(RID in_render_target) const override;
	virtual void render_target_do_msaa_resolve(RID in_render_target) override;
	virtual void render_target_set_use_hdr(RID in_render_target, bool in_use_hdr) override;
	virtual bool render_target_is_using_hdr(RID in_render_target) const override;
	virtual void render_target_set_use_debanding(RID in_render_target, bool in_use_debanding) override;
	virtual bool render_target_is_using_debanding(RID in_render_target) const override;

	void render_target_copy_to_back_buffer(RID in_render_target, const Rect2i &in_region_arg, bool in_gen_mipmaps);
	void render_target_clear_back_buffer(RID in_render_target, const Rect2i &in_region_arg, const Color &in_color);
	void render_target_gen_back_buffer_mipmaps(RID in_render_target, const Rect2i &in_region_arg);
	RID render_target_get_back_buffer_uniform_set(RID in_render_target, RID in_base_shader);

	virtual void render_target_request_clear(RID in_render_target, const Color &in_clear_color) override;
	virtual bool render_target_is_clear_requested(RID in_render_target) override;
	virtual Color render_target_get_clear_request_color(RID in_render_target) override;
	virtual void render_target_disable_clear_request(RID in_render_target) override;
	virtual void render_target_do_clear_request(RID in_render_target) override;

	virtual void render_target_set_sdf_size_and_scale(RID in_render_target, RenderingSystemEnums::ViewportSDFOversize in_size_arg, RenderingSystemEnums::ViewportSDFScale in_scale) override;
	RID render_target_get_sdf_texture(RID in_render_target);
	RID render_target_get_sdf_framebuffer(RID in_render_target);
	void render_target_sdf_process(RID in_render_target);
	virtual Rect2i render_target_get_sdf_rect(RID in_render_target) const override;
	virtual void render_target_mark_sdf_enabled(RID in_render_target, bool in_enabled) override;
	bool render_target_is_sdf_enabled(RID in_render_target) const;

	virtual void render_target_set_vrs_mode(RID in_render_target, RenderingSystemEnums::ViewportVRSMode in_mode) override;
	virtual RenderingSystemEnums::ViewportVRSMode render_target_get_vrs_mode(RID in_render_target) const override;
	virtual void render_target_set_vrs_update_mode(RID in_render_target, RenderingSystemEnums::ViewportVRSUpdateMode in_mode) override;
	virtual RenderingSystemEnums::ViewportVRSUpdateMode render_target_get_vrs_update_mode(RID in_render_target) const override;
	virtual void render_target_set_vrs_texture(RID in_render_target, RID in_texture) override;
	virtual RID render_target_get_vrs_texture(RID in_render_target) const override;

	virtual void render_target_set_override(RID in_render_target, RID in_color_texture, RID in_depth_texture, RID in_velocity_texture, RID in_velocity_depth_texture) override;
	virtual RID render_target_get_override_color(RID in_render_target) const override;
	virtual RID render_target_get_override_depth(RID in_render_target) const override;
	RID render_target_get_override_depth_slice(RID in_render_target, const uint32_t in_layer) const;
	virtual RID render_target_get_override_velocity(RID in_render_target) const override;
	RID render_target_get_override_velocity_slice(RID in_render_target, const uint32_t in_layer) const;
	virtual RID render_target_get_override_velocity_depth(RID in_render_target) const override;

	virtual void render_target_set_render_region(RID in_render_target, const Rect2i &in_render_region) override;
	virtual Rect2i render_target_get_render_region(RID in_render_target) const override;

	virtual void render_target_set_subsampled_enabled(RID in_render_target, bool in_enabled) override;
	virtual bool render_target_is_subsampled_enabled(RID in_render_target) const override;

	virtual void render_target_set_subsampled_allowed(RID in_render_target, bool in_allowed) override;
	virtual bool render_target_is_subsampled_allowed(RID in_render_target) const override;

	virtual RID render_target_get_texture(RID in_render_target) override;

	virtual void render_target_set_velocity_target_size(RID in_render_target, const Size2i &in_target_size) override {}
	virtual Size2i render_target_get_velocity_target_size(RID in_render_target) const override { return Size2i(0, 0); }

	RID render_target_get_rd_framebuffer(RID in_render_target);
	RID render_target_get_rd_texture(RID in_render_target);
	RID render_target_get_rd_texture_slice(RID in_render_target, uint32_t in_layer);
	RID render_target_get_rd_texture_msaa(RID in_render_target);
	RID render_target_get_rd_backbuffer(RID in_render_target);
	RID render_target_get_rd_backbuffer_framebuffer(RID in_render_target);

	RID render_target_get_framebuffer_uniform_set(RID in_render_target);
	RID render_target_get_backbuffer_uniform_set(RID in_render_target);

	void render_target_set_framebuffer_uniform_set(RID in_render_target, RID in_uniform_set);
	void render_target_set_backbuffer_uniform_set(RID in_render_target, RID in_uniform_set);

	static RenderingDevice::DataFormat render_target_get_color_format(bool in_use_hdr, bool in_srgb);
	static uint32_t render_target_get_color_usage_bits(bool in_msaa);

	virtual void texture_2d_attach_streaming_state(RID in_texture, RID in_streaming_state) override;
};

} // namespace RendererRD
