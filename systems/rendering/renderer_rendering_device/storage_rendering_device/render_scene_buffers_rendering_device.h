/**************************************************************************/
/*  render_scene_buffers_rendering_device.h                                             */

#pragma once

#include "core/containers/hash_map.h"
#include "systems/rendering/renderer_rendering_device/effects/vrs.h"
#include "systems/rendering/renderer_rendering_device/storage_rendering_device/material_storage.h"
#include "systems/rendering/renderer_rendering_device/storage_rendering_device/render_buffer_custom_data_rendering_device.h"
#include "systems/rendering/rendering_device.h"
#include "systems/rendering/storage/render_scene_buffers.h"

#ifdef METAL_ENABLED
#include "systems/rendering/renderer_rendering_device/effects/metal_fx.h"
#endif

#define RB_SCOPE_BUFFERS CACHED_NAME("render_buffers")
#define RB_SCOPE_VRS CACHED_NAME("VRS")

#define RB_TEXTURE CACHED_NAME("texture")
#define RB_TEX_COLOR CACHED_NAME("color")
#define RB_TEX_COLOR_MSAA CACHED_NAME("color_msaa")
#define RB_TEX_COLOR_UPSCALED CACHED_NAME("color_upscaled")
#define RB_TEX_COLOR_SUBSAMPLED CACHED_NAME("color_subsampled")
#define RB_TEX_COLOR_MSAA_SUBSAMPLED CACHED_NAME("color_msaa_subsampled")
#define RB_TEX_DEPTH CACHED_NAME("depth")
#define RB_TEX_DEPTH_MSAA CACHED_NAME("depth_msaa")
#define RB_TEX_DEPTH_SUBSAMPLED CACHED_NAME("depth_subsampled")
#define RB_TEX_DEPTH_MSAA_SUBSAMPLED CACHED_NAME("depth_msaa_subsampled")
#define RB_TEX_VELOCITY CACHED_NAME("velocity")
#define RB_TEX_VELOCITY_MSAA CACHED_NAME("velocity_msaa")

#define RB_TEX_BLUR_0 CACHED_NAME("blur_0")
#define RB_TEX_BLUR_1 CACHED_NAME("blur_1")

#define RB_TEX_BACK_COLOR CACHED_NAME("back_color")
#define RB_TEX_BACK_DEPTH CACHED_NAME("back_depth")

class RenderSceneBuffersRD : public RenderSceneBuffers {
	ORBLIT_CLASS(RenderSceneBuffersRD, RenderSceneBuffers);

private:
	bool can_be_storage = true;
	bool force_hdr = false;
	uint32_t max_cluster_elements = 512;
	RenderingDevice::DataFormat preferred_data_format = RenderingDevice::DATA_FORMAT_MAX;
	RendererRD::VRS *vrs = nullptr;
	uint64_t auto_exposure_version = 1;
	RenderingSystemEnums::ViewportVRSMode vrs_mode = RenderingSystemEnums::VIEWPORT_VRS_DISABLED;

	// Our render target represents our final destination that we display on screen.
	RID render_target;
	Size2i target_size = Size2i(0, 0);
	uint32_t view_count = 1;

	// The internal size of the textures we render 3D to in case we render at a lower resolution and upscale
	Size2i internal_size = Size2i(0, 0);
	RenderingSystemEnums::ViewportScaling3DMode scaling_3d_mode = RenderingSystemEnums::VIEWPORT_SCALING_3D_MODE_OFF;
	float fsr_sharpness = 0.2f;
	float texture_mipmap_bias = 0.0f;
	RenderingSystemEnums::ViewportAnisotropicFiltering anisotropic_filtering_level = RenderingSystemEnums::VIEWPORT_ANISOTROPY_4X;

#ifdef METAL_ENABLED
	RendererRD::MFXSpatialContext *mfx_spatial_context = nullptr;
#endif

	// Aliasing settings
	RenderingSystemEnums::ViewportMSAA msaa_3d = RenderingSystemEnums::VIEWPORT_MSAA_DISABLED;
	RenderingSystemEnums::ViewportScreenSpaceAA screen_space_aa = RenderingSystemEnums::VIEWPORT_SCREEN_SPACE_AA_DISABLED;
	bool use_taa = false;
	bool use_debanding = false;
	RenderingDevice::TextureSamples texture_samples = RenderingDevice::TEXTURE_SAMPLES_1;

	// Named Textures

	struct NTKey {
		StringName context;
		StringName buffer_name;

		bool operator==(const NTKey &in_val) const {
			return (context == in_val.context) && (buffer_name == in_val.buffer_name);
		}

		static uint32_t hash(const NTKey &in_val) {
			uint32_t h = in_val.context.hash();
			h = hash_murmur3_one_32(in_val.buffer_name.hash(), h);
			return hash_fmix32(h);
		}

		NTKey() {}
		NTKey(const StringName &in_context_arg, const StringName &in_texture_name) {
			context = in_context_arg;
			buffer_name = in_texture_name;
		}
	};

	struct NTSliceKey {
		uint32_t layer;
		uint32_t layers;
		uint32_t mipmap;
		uint32_t mipmaps;
		RenderingDevice::TextureView texture_view;
		RenderingDevice::TextureSliceType slice_type;

		bool operator==(const NTSliceKey &in_val) const {
			return (layer == in_val.layer) && (layers == in_val.layers) && (mipmap == in_val.mipmap) && (mipmaps == in_val.mipmaps) && (texture_view == in_val.texture_view) && (slice_type == in_val.slice_type);
		}

		static uint32_t hash(const NTSliceKey &in_val) {
			uint32_t h = hash_murmur3_one_32(in_val.layer);
			h = hash_murmur3_one_32(in_val.layers, h);
			h = hash_murmur3_one_32(in_val.mipmap, h);
			h = hash_murmur3_one_32(in_val.mipmaps, h);
			h = hash_murmur3_one_32(in_val.texture_view.format_override, h);
			h = hash_murmur3_one_32(in_val.texture_view.swizzle_r, h);
			h = hash_murmur3_one_32(in_val.texture_view.swizzle_g, h);
			h = hash_murmur3_one_32(in_val.texture_view.swizzle_b, h);
			h = hash_murmur3_one_32(in_val.texture_view.swizzle_a, h);
			h = hash_murmur3_one_32(in_val.slice_type, h);
			return hash_fmix32(h);
		}

		NTSliceKey() {}
		NTSliceKey(uint32_t in_layer, uint32_t in_layers, uint32_t in_mipmap, uint32_t in_mipmaps, RenderingDevice::TextureView in_texture_view, RenderingDevice::TextureSliceType in_slice_type) {
			layer = in_layer;
			layers = in_layers;
			mipmap = in_mipmap;
			mipmaps = in_mipmaps;
			texture_view = in_texture_view;
			slice_type = in_slice_type;
		}
	};

	struct NamedTexture {
		// Cache the data used to create our texture
		RenderingDevice::TextureFormat format;
		bool is_unique; // If marked as unique, we return it into our pool

		// Our texture objects, slices are lazy (i.e. only created when requested).
		RID texture;
		mutable HashMap<NTSliceKey, RID, NTSliceKey> slices;
		Vector<Size2i> sizes;
	};

	mutable HashMap<NTKey, NamedTexture, NTKey> named_textures;
	void update_sizes(NamedTexture &in_named_texture);
	void free_named_texture(NamedTexture &in_named_texture);

	// Data buffers
	mutable HashMap<StringName, Ref<RenderBufferCustomDataRD>> data_buffers;

	// Samplers.
	RendererRD::MaterialStorage::Samplers samplers;

	void update_samplers();

protected:
	static void register_members();

public:
	RenderSceneBuffersRD();
	virtual ~RenderSceneBuffersRD();

	// info from our renderer
	void set_can_be_storage(const bool in_can_be_storage) { can_be_storage = in_can_be_storage; }
	bool get_can_be_storage() const { return can_be_storage; }
	void set_max_cluster_elements(const uint32_t in_max_elements) { max_cluster_elements = in_max_elements; }
	uint32_t get_max_cluster_elements() { return max_cluster_elements; }
	void set_preferred_data_format(const RenderingDevice::DataFormat in_preferred_data_format) { preferred_data_format = in_preferred_data_format; }
	RenderingDevice::DataFormat get_preferred_data_format() const { return preferred_data_format; }
	RenderingDevice::DataFormat get_base_data_format() const { return force_hdr ? RenderingDevice::DATA_FORMAT_R16G16B16A16_SFLOAT : preferred_data_format; }
	float get_luminance_multiplier() const;
	void set_vrs(RendererRD::VRS *in_vrs) { vrs = in_vrs; }
	RenderingSystemEnums::ViewportVRSMode get_vrs_mode() { return vrs_mode; }

	void cleanup();
	virtual void configure(const RenderSceneBuffersConfiguration *in_config) override;
	void configure_for_reflections(const Size2i in_reflection_size);
	virtual void set_fsr_sharpness(float in_fsr_sharpness) override;
	virtual void set_texture_mipmap_bias(float in_texture_mipmap_bias) override;
	virtual void set_anisotropic_filtering_level(RenderingSystemEnums::ViewportAnisotropicFiltering in_anisotropic_filtering_level) override;
	virtual void set_use_debanding(bool in_use_debanding) override;

#ifdef METAL_ENABLED
	void ensure_mfx(RendererRD::MFXSpatialEffect *in_effect);
	_FORCE_INLINE_ RendererRD::MFXSpatialContext *get_mfx_spatial_context() const { return mfx_spatial_context; }
#endif

	// Named Textures

	bool has_texture(const StringName &in_context_arg, const StringName &in_texture_name) const;
	RID create_texture(const StringName &in_context_arg, const StringName &in_texture_name, const RenderingDevice::DataFormat in_data_format, const uint32_t in_usage_bits, const RenderingDevice::TextureSamples in_texture_samples = RenderingDevice::TEXTURE_SAMPLES_1, const Size2i in_size_arg = Size2i(0, 0), const uint32_t in_layers = 0, const uint32_t in_mipmaps = 1, bool in_unique = true, bool in_discardable = false);
	RID create_texture_from_format(const StringName &in_context_arg, const StringName &in_texture_name, const RenderingDevice::TextureFormat &in_texture_format, RenderingDevice::TextureView in_view = RenderingDevice::TextureView(), bool in_unique = true);
	RID create_texture_view(const StringName &in_context_arg, const StringName &in_texture_name, const StringName &in_view_name, RenderingDevice::TextureView in_view = RenderingDevice::TextureView());
	RID get_texture(const StringName &in_context_arg, const StringName &in_texture_name) const;
	const RenderingDevice::TextureFormat get_texture_format(const StringName &in_context_arg, const StringName &in_texture_name) const;
	RID get_texture_slice(const StringName &in_context_arg, const StringName &in_texture_name, const uint32_t in_layer, const uint32_t in_mipmap, const uint32_t in_layers = 1, const uint32_t in_mipmaps = 1);
	RID get_texture_slice_view(const StringName &in_context_arg, const StringName &in_texture_name, const uint32_t in_layer, const uint32_t in_mipmap, const uint32_t in_layers = 1, const uint32_t in_mipmaps = 1, RenderingDevice::TextureView in_view = RenderingDevice::TextureView());
	Size2i get_texture_slice_size(const StringName &in_context_arg, const StringName &in_texture_name, const uint32_t in_mipmap);

	void clear_context(const StringName &in_context_arg);

	// Allocate shared buffers
	void allocate_blur_textures();

	// Custom data
	bool has_custom_data(const StringName &in_name_arg);
	void set_custom_data(const StringName &in_name_arg, Ref<RenderBufferCustomDataRD> in_data_arg);
	Ref<RenderBufferCustomDataRD> get_custom_data(const StringName &in_name_arg) const;

	// Getters

	_FORCE_INLINE_ RID get_render_target() const { return render_target; }
	_FORCE_INLINE_ uint32_t get_view_count() const { return view_count; }
	_FORCE_INLINE_ Size2i get_internal_size() const { return internal_size; }
	_FORCE_INLINE_ Size2i get_target_size() const { return target_size; }
	_FORCE_INLINE_ RenderingSystemEnums::ViewportScaling3DMode get_scaling_3d_mode() const { return scaling_3d_mode; }
	_FORCE_INLINE_ float get_fsr_sharpness() const { return fsr_sharpness; }
	_FORCE_INLINE_ RenderingSystemEnums::ViewportMSAA get_msaa_3d() const { return msaa_3d; }
	_FORCE_INLINE_ RenderingDevice::TextureSamples get_texture_samples() const { return texture_samples; }
	_FORCE_INLINE_ RenderingSystemEnums::ViewportScreenSpaceAA get_screen_space_aa() const { return screen_space_aa; }
	_FORCE_INLINE_ bool get_use_taa() const { return use_taa; }
	_FORCE_INLINE_ bool get_use_debanding() const { return use_debanding; }

	uint64_t get_auto_exposure_version() const { return auto_exposure_version; }
	void set_auto_exposure_version(const uint64_t in_auto_exposure_version) { auto_exposure_version = in_auto_exposure_version; }

	// For our internal textures we provide some easy access methods.

	_FORCE_INLINE_ bool has_internal_texture() const {
		return has_texture(RB_SCOPE_BUFFERS, RB_TEX_COLOR);
	}
	_FORCE_INLINE_ RID get_internal_texture() const {
		return get_texture(RB_SCOPE_BUFFERS, RB_TEX_COLOR);
	}
	_FORCE_INLINE_ RID get_internal_texture(const uint32_t in_layer) {
		return get_texture_slice(RB_SCOPE_BUFFERS, RB_TEX_COLOR, in_layer, 0);
	}
	_FORCE_INLINE_ RID get_internal_texture_reactive(const uint32_t in_layer) {
		RenderingDevice::TextureView alpha_only_view;
		alpha_only_view.swizzle_r = RenderingDevice::TEXTURE_SWIZZLE_A;
		alpha_only_view.swizzle_g = RenderingDevice::TEXTURE_SWIZZLE_A;
		alpha_only_view.swizzle_b = RenderingDevice::TEXTURE_SWIZZLE_A;
		alpha_only_view.swizzle_a = RenderingDevice::TEXTURE_SWIZZLE_A;
		return get_texture_slice_view(RB_SCOPE_BUFFERS, RB_TEX_COLOR, in_layer, 0, 1, 1, alpha_only_view);
	}
	_FORCE_INLINE_ RID get_color_msaa() const {
		return get_texture(RB_SCOPE_BUFFERS, RB_TEX_COLOR_MSAA);
	}
	_FORCE_INLINE_ RID get_color_msaa(uint32_t in_layer) {
		return get_texture_slice(RB_SCOPE_BUFFERS, RB_TEX_COLOR_MSAA, in_layer, 0);
	}

	bool has_depth_texture();
	RID get_depth_texture();
	RID get_depth_texture(const uint32_t in_layer);

	RID get_depth_msaa() const {
		return get_texture(RB_SCOPE_BUFFERS, RB_TEX_DEPTH_MSAA);
	}
	RID get_depth_msaa(uint32_t in_layer) {
		return get_texture_slice(RB_SCOPE_BUFFERS, RB_TEX_DEPTH_MSAA, in_layer, 0);
	}

	RID get_color_subsampled();
	RID get_color_msaa_subsampled();
	RID get_depth_subsampled();
	RID get_depth_msaa_subsampled();

	// back buffer (color)
	RID get_back_buffer_texture() const {
		// Prefer returning the dedicated backbuffer color texture if it was created. Return the reused blur texture otherwise.
		if (has_texture(RB_SCOPE_BUFFERS, RB_TEX_BACK_COLOR)) {
			return get_texture(RB_SCOPE_BUFFERS, RB_TEX_BACK_COLOR);
		} else if (has_texture(RB_SCOPE_BUFFERS, RB_TEX_BLUR_0)) {
			return get_texture(RB_SCOPE_BUFFERS, RB_TEX_BLUR_0);
		} else {
			return RID();
		}
	}

	// Upscaled.
	void ensure_upscaled();

	_FORCE_INLINE_ bool has_upscaled_texture() const {
		return has_texture(RB_SCOPE_BUFFERS, RB_TEX_COLOR_UPSCALED);
	}
	_FORCE_INLINE_ RID get_upscaled_texture() const {
		return get_texture(RB_SCOPE_BUFFERS, RB_TEX_COLOR_UPSCALED);
	}
	_FORCE_INLINE_ RID get_upscaled_texture(const uint32_t in_layer) {
		return get_texture_slice(RB_SCOPE_BUFFERS, RB_TEX_COLOR_UPSCALED, in_layer, 0);
	}

	// Velocity, currently only used by TAA (Clustered) but we'll be using this in other places soon too.

	void ensure_velocity();
	bool has_velocity_buffer(bool in_has_msaa);
	RID get_velocity_buffer(bool in_get_msaa);
	RID get_velocity_buffer(bool in_get_msaa, uint32_t in_layer);

	RID get_velocity_depth_buffer();

	// Samplers adjusted with the mipmap bias that is best fit for the configuration of these render buffers.

	_FORCE_INLINE_ RendererRD::MaterialStorage::Samplers get_samplers() const {
		return samplers;
	}

	_FORCE_INLINE_ static RenderingDevice::TextureSamples msaa_to_samples(RenderingSystemEnums::ViewportMSAA in_msaa) {
		switch (in_msaa) {
			case RenderingSystemEnums::VIEWPORT_MSAA_DISABLED:
				return RenderingDevice::TEXTURE_SAMPLES_1;
			case RenderingSystemEnums::VIEWPORT_MSAA_2X:
				return RenderingDevice::TEXTURE_SAMPLES_2;
			case RenderingSystemEnums::VIEWPORT_MSAA_4X:
				return RenderingDevice::TEXTURE_SAMPLES_4;
			case RenderingSystemEnums::VIEWPORT_MSAA_8X:
				return RenderingDevice::TEXTURE_SAMPLES_8;
			default:
				ASSERT_IN_DEV_BUILD(false && "Unknown MSAA option.");
				return RenderingDevice::TEXTURE_SAMPLES_1;
		}
	}

	static uint32_t get_color_usage_bits(bool in_resolve, bool in_msaa, bool in_storage_arg);
	static RenderingDevice::DataFormat get_depth_format(bool in_resolve, bool in_msaa, bool in_storage_arg);
	static uint32_t get_depth_usage_bits(bool in_resolve, bool in_msaa, bool in_storage_arg);
	static RenderingDevice::DataFormat get_velocity_format();
	static uint32_t get_velocity_usage_bits(bool in_resolve, bool in_msaa, bool in_storage_arg);
	static RenderingDevice::DataFormat get_vrs_format();
	static uint32_t get_vrs_usage_bits();

private:
	////////////////////////////////////////////////////////////////////////////////////////////////////////////
	// Our classDB doesn't support calling our normal exposed functions

	RID _create_texture_from_format(const StringName &in_context_arg, const StringName &in_texture_name, const Ref<RDTextureFormat> &in_texture_format, const Ref<RDTextureView> &in_view = Ref<RDTextureView>(), bool in_unique = true);
	RID _create_texture_view(const StringName &in_context_arg, const StringName &in_texture_name, const StringName &in_view_name, const Ref<RDTextureView> in_view = Ref<RDTextureView>());
	Ref<RDTextureFormat> _get_texture_format(const StringName &in_context_arg, const StringName &in_texture_name) const;
	RID _get_texture_slice_view(const StringName &in_context_arg, const StringName &in_texture_name, const uint32_t in_layer, const uint32_t in_mipmap, const uint32_t in_layers = 1, const uint32_t in_mipmaps = 1, const Ref<RDTextureView> in_view = Ref<RDTextureView>());

	// For color and depth as exposed to extensions:
	// - we need separately named functions to access the layer,
	// - we don't output an error for missing buffers but just return an empty RID.
	RID _get_color_texture(bool in_msaa = false) {
		if (in_msaa) {
			if (has_texture(RB_SCOPE_BUFFERS, RB_TEX_COLOR_MSAA)) {
				return get_texture(RB_SCOPE_BUFFERS, RB_TEX_COLOR_MSAA);
			} else {
				return RID();
			}
		} else if (has_internal_texture()) {
			return get_internal_texture();
		} else {
			return RID();
		}
	}

	RID _get_color_layer(const uint32_t in_layer, bool in_msaa = false) {
		if (in_msaa) {
			if (has_texture(RB_SCOPE_BUFFERS, RB_TEX_COLOR_MSAA)) {
				return get_texture_slice(RB_SCOPE_BUFFERS, RB_TEX_COLOR_MSAA, in_layer, 0);
			} else {
				return RID();
			}
		} else if (has_internal_texture()) {
			return get_internal_texture(in_layer);
		} else {
			return RID();
		}
	}

	RID _get_depth_texture(bool in_msaa = false) {
		if (in_msaa) {
			if (has_texture(RB_SCOPE_BUFFERS, RB_TEX_DEPTH_MSAA)) {
				return get_texture(RB_SCOPE_BUFFERS, RB_TEX_DEPTH_MSAA);
			} else {
				return RID();
			}
		} else if (has_depth_texture()) {
			return get_depth_texture();
		} else {
			return RID();
		}
	}

	RID _get_depth_layer(const uint32_t in_layer, bool in_msaa = false) {
		if (in_msaa) {
			if (has_texture(RB_SCOPE_BUFFERS, RB_TEX_DEPTH_MSAA)) {
				return get_texture_slice(RB_SCOPE_BUFFERS, RB_TEX_DEPTH_MSAA, in_layer, 0);
			} else {
				return RID();
			}
		} else if (has_depth_texture()) {
			return get_depth_texture(in_layer);
		} else {
			return RID();
		}
	}

	RID _get_velocity_texture(bool in_msaa = false) {
		if (has_velocity_buffer(in_msaa)) {
			return get_velocity_buffer(in_msaa);
		} else {
			return RID();
		}
	}

	RID _get_velocity_layer(const uint32_t in_layer, bool in_msaa = false) {
		if (has_velocity_buffer(in_msaa)) {
			return get_velocity_buffer(in_msaa, in_layer);
		} else {
			return RID();
		}
	}

	////////////////////////////////////////////////////////////////////////////////////////////////////////////
	// Everything after this needs to be re-evaluated, this is all old implementation
public:
	struct WeightBuffers {
		RID weight;
		RID fb; // FB with both texture and weight writing into one level lower
	};

	// 2 full size, 2 half size
	WeightBuffers weight_buffers[4]; // Only used in raster
};
